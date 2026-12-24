/**
 * @file appairage.c
 * @brief Règles de l'appairage Bluetooth. Voir appairage.h.
 */
#include "appairage.h"

#include <stddef.h>
#include <string.h>

#define NB_CODES (APR_CODE_MAX + 1U)

/* File pleine : la plus ancienne nouvelle est perdue, jamais la dernière. */
static void annoncer(appairage_t *a, apr_nouvelle_t n)
{
    if (a->n_file == APR_FILE_MAX)
    {
        a->n_file--;
        (void)memmove(&a->file[0], &a->file[1], a->n_file);
    }
    a->file[a->n_file] = (uint8_t)n;
    a->n_file++;
}

void apr_init(appairage_t *a)
{
    if (a != NULL)
    {
        (void)memset(a, 0, sizeof *a);
    }
}

void apr_ouvrir(appairage_t *a, uint32_t maintenant_ms)
{
    if (a == NULL)
    {
        return;
    }
    a->fenetre = true;
    a->t_fenetre = maintenant_ms;
    annoncer(a, APR_OUVERTE);
}

void apr_fermer(appairage_t *a, uint32_t maintenant_ms)
{
    if ((a != NULL) && a->fenetre)
    {
        a->fenetre = false;
        a->t_sursis = maintenant_ms;
    }
}

void apr_connexion(appairage_t *a, bool connecte, uint32_t maintenant_ms)
{
    if (a == NULL)
    {
        return;
    }
    if (a->en_cours)
    {
        a->en_cours = false; /* parti sans finir : la pile ne l'annonce pas toujours */
        a->code = 0U;
        annoncer(a, APR_ECHOUEE);
    }
    a->connecte = connecte;
    a->securise = false;
    a->expulse = false;
    a->t_sursis = maintenant_ms;
}

bool apr_demande(appairage_t *a, uint32_t maintenant_ms)
{
    if ((a == NULL) || !a->connecte)
    {
        return false;
    }
    if (!a->fenetre || ((maintenant_ms - a->t_fenetre) >= APR_FENETRE_MS))
    {
        annoncer(a, APR_REFUSEE);
        return false;
    }
    a->en_cours = true;
    a->code = 0U;
    return true;
}

bool apr_tirer(appairage_t *a, uint32_t alea)
{
    /* 2^32 n'est pas un multiple de 10^6 : au-delà de cette limite, les petits codes sortiraient plus. */
    const uint32_t limite = (UINT32_MAX / NB_CODES) * NB_CODES;
    if ((a == NULL) || !a->en_cours || (alea >= limite))
    {
        return false;
    }
    a->code = alea % NB_CODES;
    annoncer(a, APR_CODE);
    return true;
}

void apr_fin(appairage_t *a, bool reussi, uint32_t maintenant_ms)
{
    if ((a == NULL) || !a->en_cours)
    {
        return;
    }
    a->en_cours = false;
    a->code = 0U;
    a->t_sursis = maintenant_ms;
    if (reussi)
    {
        a->fenetre = false; /* un appui long, un seul nouvel appareil */
    }
    annoncer(a, reussi ? APR_REUSSIE : APR_ECHOUEE);
}

void apr_cle_perdue(appairage_t *a)
{
    if ((a != NULL) && a->connecte)
    {
        annoncer(a, APR_CLE_PERDUE);
    }
}

void apr_securiser(appairage_t *a)
{
    if ((a != NULL) && a->connecte)
    {
        a->securise = true;
    }
}

bool apr_cycle(appairage_t *a, uint32_t maintenant_ms)
{
    if (a == NULL)
    {
        return false;
    }
    if (a->fenetre && ((maintenant_ms - a->t_fenetre) >= APR_FENETRE_MS))
    {
        apr_fermer(a, maintenant_ms);
        if (!a->en_cours)
        {
            annoncer(a, APR_EXPIREE);
        }
    }
    if (!a->connecte || a->securise || a->expulse || a->fenetre || a->en_cours ||
        ((maintenant_ms - a->t_sursis) < APR_SURSIS_MS))
    {
        return false;
    }
    a->expulse = true;
    annoncer(a, APR_EXPULSE);
    return true;
}

apr_nouvelle_t apr_nouvelle(appairage_t *a)
{
    if ((a == NULL) || (a->n_file == 0U))
    {
        return APR_RIEN;
    }
    const apr_nouvelle_t n = (apr_nouvelle_t)a->file[0];
    a->n_file--;
    (void)memmove(&a->file[0], &a->file[1], a->n_file);
    return n;
}
