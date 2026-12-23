/**
 * @file stockage.c
 * @brief Fiches en double dans la data flash. Voir stockage.h.
 */
#include "stockage.h"

#include <stddef.h>
#include <string.h>

#include "crc16.h"

#define ENTETE       12U
#define CRC          2U
#define PARAMS       12U /* octets */
#define POINT        12U /* octets */
#define FICHE_PARAMS 0U
#define COPIES       2U
#define DONNEES_MAX  (SEQ_NB_POINTS * POINT)

_Static_assert((ENTETE + DONNEES_MAX + CRC) <= (STO_BLOCS_SEQUENCE * STO_BLOC), "une séquence pleine tient dans sa copie");
_Static_assert((COPIES * (1U + (SEQ_NB_SEQUENCES * STO_BLOCS_SEQUENCE))) <= STO_NB_BLOCS, "tout tient dans la data flash");

/* --- Octets ------------------------------------------------------------------------------- */

static void poser16(uint8_t *o, uint16_t v)
{
    o[0] = (uint8_t)(v & 0xFFU);
    o[1] = (uint8_t)(v >> 8);
}

static uint16_t prendre16(const uint8_t *o)
{
    return (uint16_t)(o[0] | ((uint16_t)o[1] << 8));
}

static void poser32(uint8_t *o, uint32_t v)
{
    poser16(o, (uint16_t)(v & 0xFFFFU));
    poser16(&o[2], (uint16_t)(v >> 16));
}

static uint32_t prendre32(const uint8_t *o)
{
    return prendre16(o) | ((uint32_t)prendre16(&o[2]) << 16);
}

/* --- Copies ------------------------------------------------------------------------------- */

/* Blocs 0 et 1 : paramètres. Puis 7 blocs par copie, séquence après séquence. */
static uint32_t premier_bloc(uint8_t fiche, uint8_t copie)
{
    return (fiche == FICHE_PARAMS) ? copie
                                   : (COPIES + ((((fiche - 1U) * COPIES) + copie) * STO_BLOCS_SEQUENCE));
}

static bool longueur_possible(uint8_t fiche, uint32_t n)
{
    return (fiche == FICHE_PARAMS) ? (n == PARAMS) : ((n <= DONNEES_MAX) && ((n % POINT) == 0U));
}

/* Lit une copie dans l'image. Une zone effacée donne des octets quelconques : tout est vérifié. */
static bool lire_copie(sto_t *sto, uint8_t fiche, uint8_t copie, uint32_t *numero, uint32_t *n)
{
    const sto_memoire_t *m = &sto->memoire;
    const uint32_t adresse = premier_bloc(fiche, copie) * STO_BLOC;
    uint8_t *o = sto->image;
    m->lire(m->ctx, adresse, o, ENTETE);
    *numero = prendre32(&o[4]);
    *n = prendre16(&o[8]);
    if ((o[0] != (uint8_t)'B') || (o[1] != (uint8_t)'R') || (o[2] != STO_VERSION) || (o[3] != fiche) ||
        !longueur_possible(fiche, *n))
    {
        return false;
    }
    m->lire(m->ctx, adresse + ENTETE, &o[ENTETE], *n + CRC);
    return crc16_compute(o, ENTETE + *n) == prendre16(&o[ENTETE + *n]);
}

/* Copie valide la plus récente. false : aucune. */
static bool trouver(sto_t *sto, uint8_t fiche, uint8_t *copie, uint32_t *numero)
{
    bool trouvee = false;
    for (uint8_t i = 0U; i < COPIES; i++)
    {
        uint32_t k;
        uint32_t n;
        if (lire_copie(sto, fiche, i, &k, &n) && (!trouvee || (k > *numero)))
        {
            trouvee = true;
            *copie = i;
            *numero = k;
        }
    }
    return trouvee;
}

/* Copie la plus récente dans l'image. Les données commencent à ENTETE. */
static bool lire_fiche(sto_t *sto, uint8_t fiche, uint32_t *n)
{
    sto_fiche_t *f = &sto->fiches[fiche];
    uint8_t copie = 0U;
    uint32_t numero = 0U;
    (void)memset(f, 0, sizeof *f); /* STO_VIDE */
    if (!trouver(sto, fiche, &copie, &numero) || !lire_copie(sto, fiche, copie, &numero, n))
    {
        return false;
    }
    f->numero = numero;
    return true;
}

static void pause_courte(const sto_memoire_t *m)
{
    if (m->pause != NULL)
    {
        m->pause(m->ctx);
    }
}

/* Écrit l'image bloc par bloc : aucune autre tâche n'attend longtemps. Puis relit et compare. */
static bool ecrire_image(const sto_t *sto, uint32_t bloc, uint32_t total)
{
    const sto_memoire_t *m = &sto->memoire;
    for (uint32_t fait = 0U; fait < total; fait += STO_BLOC, bloc++)
    {
        const uint32_t reste = total - fait;
        const uint32_t n = (reste < STO_BLOC) ? reste : STO_BLOC;
        const bool efface = m->effacer(m->ctx, bloc);
        pause_courte(m);
        if (!efface)
        {
            return false;
        }
        const bool ecrit = m->ecrire(m->ctx, bloc * STO_BLOC, &sto->image[fait], n);
        pause_courte(m);
        uint8_t relu[STO_BLOC];
        m->lire(m->ctx, bloc * STO_BLOC, relu, n);
        if (!ecrit || (memcmp(relu, &sto->image[fait], n) != 0))
        {
            return false;
        }
    }
    return true;
}

/* À appeler avant de remplir les données : trouver() se sert de l'image. */
static uint8_t preparer_image(sto_t *sto, uint8_t fiche, uint32_t n, uint32_t *numero)
{
    uint8_t copie = 1U; /* rien : on commence par la copie 0 */
    *numero = 0U;
    (void)trouver(sto, fiche, &copie, numero);
    (*numero)++;
    uint8_t *o = sto->image;
    (void)memset(o, 0, sizeof sto->image);
    o[0] = (uint8_t)'B';
    o[1] = (uint8_t)'R';
    o[2] = STO_VERSION;
    o[3] = fiche;
    poser32(&o[4], *numero);
    poser16(&o[8], (uint16_t)n);
    return (uint8_t)(1U - copie);
}

static bool terminer(sto_t *sto, uint8_t fiche, uint8_t copie, uint32_t n, uint32_t numero)
{
    poser16(&sto->image[ENTETE + n], crc16_compute(sto->image, ENTETE + n));
    const uint32_t total = (ENTETE + n + CRC + 3U) & ~3U; /* on écrit par 4 octets */
    if (!ecrire_image(sto, premier_bloc(fiche, copie), total))
    {
        return false;
    }
    const sto_fiche_t f = {STO_GARDEE, numero, (uint8_t)((fiche == FICHE_PARAMS) ? 0U : (n / POINT))};
    sto->fiches[fiche] = f;
    return true;
}

/* --- Interface ---------------------------------------------------------------------------- */

void sto_init(sto_t *sto, const sto_memoire_t *memoire)
{
    if ((sto == NULL) || (memoire == NULL))
    {
        return;
    }
    (void)memset(sto, 0, sizeof *sto);
    sto->memoire = *memoire;
}

sto_etat_t sto_lire_params(sto_t *sto, msg_params_t *params)
{
    uint32_t n;
    if ((sto == NULL) || (params == NULL) || !lire_fiche(sto, FICHE_PARAMS, &n))
    {
        return STO_VIDE;
    }
    const uint8_t *o = &sto->image[ENTETE];
    const msg_params_t lus = {.v_max_articulaire = prendre16(&o[0]),
                              .a_max_articulaire = prendre16(&o[2]),
                              .v_max_cartesienne = prendre16(&o[4]),
                              .seuil_ecart = prendre16(&o[6]),
                              .seuil_charge = o[8],
                              .seuil_temperature = o[9],
                              .couple_max_pince = o[10],
                              .reserve = o[11]};
    sto_fiche_t *f = &sto->fiches[FICHE_PARAMS];
    f->etat = STO_REFUSEE;
    if (msg_params_valides(&lus) == STATUT_OK)
    {
        *params = lus;
        f->etat = STO_GARDEE;
    }
    return f->etat;
}

sto_etat_t sto_lire_sequence(sto_t *sto, uint8_t numero, const butees_t *butees, seq_banque_t *banque)
{
    if ((sto == NULL) || (butees == NULL) || (seq_vider(banque, numero) != STATUT_OK))
    {
        return STO_VIDE;
    }
    const uint8_t fiche = (uint8_t)(numero + 1U);
    uint32_t n;
    if (!lire_fiche(sto, fiche, &n))
    {
        return STO_VIDE;
    }
    sto_fiche_t *f = &sto->fiches[fiche];
    f->points = (uint8_t)(n / POINT);
    f->etat = STO_GARDEE;
    for (uint32_t i = 0U; i < f->points; i++)
    {
        const uint8_t *o = &sto->image[ENTETE + (i * POINT)];
        int16_t angles[SEQ_NB_ARTICULATIONS];
        for (uint32_t j = 0U; j < SEQ_NB_ARTICULATIONS; j++)
        {
            angles[j] = (int16_t)prendre16(&o[2U * j]);
        }
        if (seq_ajouter(banque, numero, butees, angles, (int16_t)prendre16(&o[2U * SEQ_NB_ARTICULATIONS])) != STATUT_OK)
        {
            (void)seq_vider(banque, numero); /* un programme à trous serait dangereux */
            f->etat = STO_REFUSEE;
            break;
        }
    }
    return f->etat;
}

bool sto_ecrire_params(sto_t *sto, const msg_params_t *params)
{
    if ((sto == NULL) || (params == NULL))
    {
        return false;
    }
    uint32_t numero;
    const uint8_t copie = preparer_image(sto, FICHE_PARAMS, PARAMS, &numero);
    uint8_t *o = &sto->image[ENTETE];
    poser16(&o[0], params->v_max_articulaire);
    poser16(&o[2], params->a_max_articulaire);
    poser16(&o[4], params->v_max_cartesienne);
    poser16(&o[6], params->seuil_ecart);
    o[8] = params->seuil_charge;
    o[9] = params->seuil_temperature;
    o[10] = params->couple_max_pince;
    o[11] = params->reserve;
    return terminer(sto, FICHE_PARAMS, copie, PARAMS, numero);
}

bool sto_ecrire_sequence(sto_t *sto, uint8_t numero, const sequence_t *sequence)
{
    if ((sto == NULL) || (sequence == NULL) || (numero >= SEQ_NB_SEQUENCES) || (sequence->n > SEQ_NB_POINTS))
    {
        return false;
    }
    const uint8_t fiche = (uint8_t)(numero + 1U);
    const uint32_t n = sequence->n * POINT;
    uint32_t ecriture;
    const uint8_t copie = preparer_image(sto, fiche, n, &ecriture);
    for (uint32_t i = 0U; i < sequence->n; i++)
    {
        uint8_t *o = &sto->image[ENTETE + (i * POINT)];
        for (uint32_t j = 0U; j < SEQ_NB_ARTICULATIONS; j++)
        {
            poser16(&o[2U * j], (uint16_t)sequence->points[i].angles[j]);
        }
        poser16(&o[2U * SEQ_NB_ARTICULATIONS], (uint16_t)sequence->points[i].pince);
    }
    return terminer(sto, fiche, copie, n, ecriture);
}

bool sto_effacer(sto_t *sto)
{
    if (sto == NULL)
    {
        return false;
    }
    const sto_memoire_t *m = &sto->memoire;
    bool ok = true;
    for (uint32_t bloc = 0U; bloc < STO_NB_BLOCS; bloc++)
    {
        ok = m->effacer(m->ctx, bloc) && ok;
        pause_courte(m);
    }
    /* Relu, pour dire vrai même après un échec. */
    for (uint8_t fiche = 0U; fiche < STO_NB_FICHES; fiche++)
    {
        uint32_t n;
        if (lire_fiche(sto, fiche, &n))
        {
            sto->fiches[fiche].etat = STO_GARDEE;
            sto->fiches[fiche].points = (uint8_t)((fiche == FICHE_PARAMS) ? 0U : (n / POINT));
            ok = false;
        }
    }
    return ok;
}

void sto_executer(sto_t *sto, disp_preparation_t *prep)
{
    if ((sto == NULL) || (prep == NULL) || !prep->utile || !prep->a_ecrire)
    {
        return;
    }
    const bool ok = (prep->commande.type == MSG_SAVE_PARAMS)
                        ? sto_ecrire_params(sto, &prep->params)
                        : sto_ecrire_sequence(sto, prep->commande.u.sequence.numero, &prep->sequence);
    prep->statut = ok ? STATUT_OK : STATUT_ERREUR_INTERNE;
}
