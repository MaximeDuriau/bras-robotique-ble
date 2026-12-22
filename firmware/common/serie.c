/**
 * @file serie.c
 * @brief Liaison série WB09KE ⇄ RA4E2. Voir serie.h.
 */
#include "serie.h"

#include <string.h>

#define TYPE_DE_LA_RA4E2 0x80U /* bit 7 : message RA4E2 → WB09KE (doc 03 § 5) */

/* Les octets doivent être en RAM avant l'indice qui les annonce. */
static void barriere(void)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static size_t libre(const ser_tampon_t *t)
{
    /* Une case reste vide : plein ne doit pas ressembler à vide. */
    return ((t->lecture + SER_TAILLE) - t->ecriture - 1U) % SER_TAILLE;
}

/* À appeler après libre(). */
static void ecrire(ser_tampon_t *t, const uint8_t *octets, size_t n)
{
    uint32_t e = t->ecriture;
    for (size_t i = 0U; i < n; i++)
    {
        t->octets[e] = octets[i];
        e = (e + 1U) % SER_TAILLE;
    }
    barriere();
    t->ecriture = e; /* d'un coup : l'autre côté ne voit jamais une trame à moitié écrite */
}

void ser_init(serie_t *s, ser_cote_t cote)
{
    if (s != NULL)
    {
        (void)memset(s, 0, sizeof *s);
        s->cote = cote;
        trame_rx_init(&s->rx);
    }
}

bool ser_octet_recu(serie_t *s, uint8_t octet)
{
    if (s == NULL)
    {
        return false;
    }
    if (libre(&s->reception) == 0U)
    {
        s->perdus++;
        return true; /* la tâche doit vider le tampon */
    }
    ecrire(&s->reception, &octet, 1U);
    return octet == 0U;
}

void ser_erreur(serie_t *s)
{
    if (s != NULL)
    {
        s->erreurs++;
    }
}

size_t ser_bloc(const serie_t *s, const uint8_t **octets)
{
    if ((s == NULL) || (octets == NULL))
    {
        return 0U;
    }
    const ser_tampon_t *t = &s->emission;
    const uint32_t e = t->ecriture;
    const uint32_t l = t->lecture;
    barriere();
    *octets = &t->octets[l];
    return (e >= l) ? (e - l) : (SER_TAILLE - l); /* jusqu'à la fin du tampon ; la suite au bloc suivant */
}

void ser_bloc_envoye(serie_t *s, size_t n)
{
    if (s != NULL)
    {
        ser_tampon_t *t = &s->emission;
        t->lecture = (t->lecture + (uint32_t)n) % SER_TAILLE;
    }
}

bool ser_recevoir(serie_t *s, paquet_t *paquet)
{
    if ((s == NULL) || (paquet == NULL))
    {
        return false;
    }
    ser_tampon_t *t = &s->reception;
    while (t->lecture != t->ecriture)
    {
        barriere();
        const uint8_t octet = t->octets[t->lecture];
        barriere();
        t->lecture = (t->lecture + 1U) % SER_TAILLE;
        if (!trame_rx_octet(&s->rx, octet, paquet))
        {
            continue;
        }
        const bool de_la_ra4e2 = paquet->type >= TYPE_DE_LA_RA4E2;
        if (de_la_ra4e2 == (s->cote == SER_RA4E2))
        {
            s->echos++;
            continue;
        }
        s->autre_vue = true;
        return true;
    }
    return false;
}

bool ser_emettre(serie_t *s, const paquet_t *paquet)
{
    if (s == NULL)
    {
        return false;
    }
    uint8_t ligne[TRAME_LIGNE_MAX];
    const size_t n = trame_encoder(paquet, ligne, sizeof ligne);
    if ((n == 0U) || (n > libre(&s->emission)))
    {
        s->jetees++;
        return false;
    }
    ecrire(&s->emission, ligne, n);
    s->envoyees++;
    return true;
}
