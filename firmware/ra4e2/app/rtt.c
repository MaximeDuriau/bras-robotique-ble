/**
 * @file rtt.c
 * @brief SEGGER RTT minimal. Voir rtt.h.
 */
#include "rtt.h"

#include <string.h>

rtt_bloc_t g_rtt;

static char montant[RTT_TAILLE_MONTANT];
static char descendant[RTT_TAILLE_DESCENDANT];

/* Les données doivent être en RAM avant l'indice qui les annonce (DMB sur la cible). */
static void barriere(void)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static void tampon_init(rtt_tampon_t *t, char *donnees, uint32_t taille)
{
    t->nom = "console";
    t->donnees = donnees;
    t->taille = taille;
    t->ecriture = 0U;
    t->lecture = 0U;
    t->mode = 0U;
}

void rtt_init(void)
{
    /* En deux morceaux : l'identifiant complet ne doit exister que dans le bloc. */
    static const char DEBUT[] = "SEGGER";
    static const char FIN[] = " RTT";

    (void)memset(&g_rtt, 0, sizeof g_rtt);
    g_rtt.nb_montants = 1;
    g_rtt.nb_descendants = 1;
    tampon_init(&g_rtt.montant, montant, RTT_TAILLE_MONTANT);
    tampon_init(&g_rtt.descendant, descendant, RTT_TAILLE_DESCENDANT);
    (void)memcpy(&g_rtt.identifiant[sizeof DEBUT - 1U], FIN, sizeof FIN - 1U);
    barriere();
    (void)memcpy(g_rtt.identifiant, DEBUT, sizeof DEBUT - 1U);
    barriere();
}

bool rtt_ecrire(const char *texte, size_t longueur)
{
    rtt_tampon_t *t = &g_rtt.montant;
    uint32_t e = t->ecriture;
    const uint32_t l = t->lecture;
    /* `lecture` vient du PC : hors du tampon, elle n'a pas de sens. */
    if ((texte == NULL) || (l >= RTT_TAILLE_MONTANT))
    {
        return false;
    }
    /* Une case reste vide : plein ne doit pas ressembler à vide. */
    const uint32_t libre = ((l + RTT_TAILLE_MONTANT) - e - 1U) % RTT_TAILLE_MONTANT;
    if (longueur > libre)
    {
        return false;
    }
    for (size_t i = 0U; i < longueur; i++)
    {
        montant[e] = texte[i];
        e = (e + 1U) % RTT_TAILLE_MONTANT;
    }
    barriere();
    t->ecriture = e;
    return true;
}

bool rtt_lire(char *car)
{
    rtt_tampon_t *t = &g_rtt.descendant;
    const uint32_t l = t->lecture;
    const uint32_t e = t->ecriture;
    /* `ecriture` vient du PC : hors du tampon, elle est ignorée. */
    if ((car == NULL) || (e == l) || (e >= RTT_TAILLE_DESCENDANT))
    {
        return false;
    }
    barriere();
    *car = descendant[l];
    barriere();
    t->lecture = (l + 1U) % RTT_TAILLE_DESCENDANT;
    return true;
}
