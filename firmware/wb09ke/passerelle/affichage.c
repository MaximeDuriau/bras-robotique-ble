/**
 * @file affichage.c
 * @brief Textes de la WB09KE pour le PC. Voir affichage.h.
 */
#include "affichage.h"

#include <stdio.h>
#include <stdlib.h>

#define NB(t) (sizeof(t) / sizeof((t)[0]))

static const char *nom(const char *const *noms, size_t n, size_t i)
{
    return (i < n) ? noms[i] : "?";
}

/* Dixièmes vers « -12.3 ». Le signe à part : -5 donne « -0.5 ». */
typedef struct
{
    char t[10];
} dixieme_t;

static dixieme_t dixieme(int16_t v)
{
    dixieme_t d;
    const int a = abs((int)v);
    (void)snprintf(d.t, sizeof d.t, "%s%d.%d", (v < 0) ? "-" : "", (a / 10) % 10000, a % 10);
    return d;
}

void aff_etat(char *dst, size_t taille, const passerelle_t *p, const serie_t *s, uint16_t eveille)
{
    static const char *const STATUTS[] = {"ok", "injoignable", "redémarrée", "sans réponse"};
    static const char *const ETATS[] = {"INIT", "RELACHE", "MAINTIEN", "MOUVEMENT", "MANUEL", "ARRET_CONTROLE", "DEFAUT"};
    if ((dst == NULL) || (taille == 0U) || (p == NULL) || (s == NULL))
    {
        return;
    }
    const pas_statut_t statut = pas_statut(p);
    int n;
    if (statut == PAS_INJOIGNABLE)
    {
        n = snprintf(dst, taille, "RA4E2 injoignable");
    }
    else
    {
        const int16_t *a = p->articulaire.angles;
        n = snprintf(dst, taille, "RA4E2 %s | %s | angles %s %s %s %s %s | pince %s %%", nom(STATUTS, NB(STATUTS), statut),
                     nom(ETATS, NB(ETATS), p->articulaire.etat), dixieme(a[0]).t, dixieme(a[1]).t, dixieme(a[2]).t,
                     dixieme(a[3]).t, dixieme(a[4]).t, dixieme(p->articulaire.pince).t);
    }
    if ((n >= 0) && ((size_t)n < taille))
    {
        (void)snprintf(&dst[n], taille - (size_t)n,
                       " | reçues %lu, perdues %lu | CRC %lu, COBS %lu, port %lu | réémises %lu, abandons %lu | éveillée %u.%u %%\r\n",
                       (unsigned long)s->rx.trames_ok, (unsigned long)p->trames_perdues, (unsigned long)s->rx.erreurs_crc,
                       (unsigned long)s->rx.erreurs_cobs, (unsigned long)s->erreurs, (unsigned long)p->reemissions,
                       (unsigned long)p->timeouts, (unsigned)eveille / 10U, (unsigned)eveille % 10U);
    }
}

void aff_resultat(char *dst, size_t taille, const pas_resultat_t *r)
{
    static const char *const COMMANDES[] = {"SET_MODE", "SET_GRIPPER", "MOVE_JOINTS", "MOVE_POSE",  "JOG",
                                            "STOP",     "HOME",        "ACK_FAULT",   "SEQUENCE",   "SET_PARAMS",
                                            "SAVE_PARAMS", "GET_PARAMS", "GET_INFO"};
    static const char *const STATUTS[] = {"ok",           "type inconnu",   "longueur invalide", "hors limites",
                                          "refusée (état)", "erreur interne", "hors d'atteinte"};
    if ((dst == NULL) || (taille == 0U) || (r == NULL))
    {
        return;
    }
    const char *issue = "annulée";
    if (r->issue == PAS_ACQUITTEE)
    {
        issue = nom(STATUTS, NB(STATUTS), (size_t)r->statut);
    }
    else if (r->issue == PAS_ABANDONNEE)
    {
        issue = "aucune réponse";
    }
    (void)snprintf(dst, taille, "%s : %s\r\n", nom(COMMANDES, NB(COMMANDES), (size_t)r->type - MSG_SET_MODE), issue);
}

void aff_appairage(char *dst, size_t taille, apr_nouvelle_t nouvelle, uint32_t code)
{
    static const char *const TEXTES[] = {
        [APR_OUVERTE] = "ouvert pendant 30 s. Connecte le nouvel appareil",
        [APR_EXPIREE] = "fermé, aucun nouvel appareil",
        [APR_REFUSEE] = "refusé. Garde B2 enfoncé 2 s pour autoriser un nouvel appareil",
        [APR_REUSSIE] = "réussi, cet appareil est autorisé",
        [APR_ECHOUEE] = "échoué (mauvais code ou abandon)",
        [APR_CLE_PERDUE] = "cet appareil n'est plus autorisé ici. Supprime ArmCtrl de ses réglages Bluetooth, puis recommence",
        [APR_EXPULSE] = "client non autorisé, déconnecté"};
    if ((dst == NULL) || (taille == 0U))
    {
        return;
    }
    if (nouvelle == APR_CODE)
    {
        (void)snprintf(dst, taille, "\r\n    CODE À TAPER : %03lu %03lu\r\n\r\n", (unsigned long)(code / 1000U),
                       (unsigned long)(code % 1000U));
        return;
    }
    const char *texte = ((size_t)nouvelle < NB(TEXTES)) ? TEXTES[nouvelle] : NULL;
    (void)snprintf(dst, taille, "Appairage : %s\r\n", (texte != NULL) ? texte : "?");
}
