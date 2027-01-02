/**
 * @file fuzz_bluetooth.c
 * @brief WB09KE : écritures Bluetooth, départs du client et réponses de la RA4E2, quelconques (wb09ke/passerelle).
 *
 * Règles :
 *  - une écriture de mauvaise longueur ou sur une caractéristique en lecture seule est refusée ;
 *  - tout ce qui part vers la RA4E2 est une commande bien formée, que le client a demandée, une seule fois ;
 *  - client parti ou RA4E2 perdue : rien de ce qui attendait ne part ensuite ;
 *  - après STOP, aucune commande plus ancienne ne part ;
 *  - une lecture ou une notification ne dépasse jamais SRV_VALEUR_MAX octets.
 */
#include <string.h>

#include "fuzz.h"
#include "service.h"
#include "trame.h"

/* Longueurs de la doc 04 § 3, écrites ici exprès une seconde fois. 0 : lecture seule. */
static const uint8_t LONGUEURS[SRV_NB] = {1U, 2U, 12U, 13U, 4U, 1U, 2U, 0U, 0U, 12U, 0U, 0U};
static const uint8_t COMMANDES[] = {0U, MSG_ACK_FAULT, MSG_SAVE_PARAMS, MSG_STOP, MSG_HOME};
#define CMD_STOP 3U

static passerelle_t p;
static service_t s;
static uint32_t t;

/* Ce que le client a demandé et qui n'est pas encore parti, dans l'ordre. */
static uint8_t demandes[PAS_FILE + 1U];
static size_t n_demandes;
static bool jog_demande;
static bool deja_parti; /* commande en cours : peut être réémise */
static uint8_t type_parti;
static uint8_t seq_parti;

static void oublier(void)
{
    n_demandes = 0U;
    jog_demande = false;
    deja_parti = false;
}

/* Présence du client et liaison : tout changement annule ce qui attendait. */
typedef struct
{
    uint8_t flags;
    bool joignable;
} situation_t;

static situation_t situation(void)
{
    const situation_t r = {p.flags, p.joignable};
    return r;
}

static void comparer(situation_t avant)
{
    if ((avant.flags != p.flags) || (avant.joignable && !p.joignable))
    {
        oublier();
    }
}

static uint8_t type_de(srv_carac_t carac, uint8_t premier)
{
    static const uint8_t TYPES[SRV_NB] = {MSG_SET_MODE, MSG_SET_GRIPPER, MSG_MOVE_JOINTS, MSG_MOVE_POSE, MSG_JOG,        0U,
                                          MSG_SEQUENCE, 0U,              0U,              MSG_SET_PARAMS, 0U,             0U};
    return (carac == SRV_COMMANDE) ? COMMANDES[premier] : TYPES[carac];
}

static void ecrire(entree_t *e)
{
    const srv_carac_t carac = (srv_carac_t)(octet(e) % (uint8_t)SRV_NB);
    const uint8_t choix = octet(e);
    /* Trois fois sur quatre la bonne longueur ; jusqu'à 255 octets sinon. */
    const size_t n = ((choix & 3U) != 0U) ? LONGUEURS[carac] : octet(e);
    uint8_t *octets = malloc((n > 0U) ? n : 1U); /* taille exacte : ASan voit un octet lu de trop */
    if (octets == NULL)
    {
        return;
    }
    remplir(e, octets, n);
    if ((carac == SRV_COMMANDE) && (n > 0U) && ((choix & 4U) != 0U))
    {
        octets[0] %= 7U;
    }
    const uint8_t premier = (n > 0U) ? octets[0] : 0U;

    const situation_t avant = situation();
    const srv_code_t code = srv_ecrire(&s, carac, octets, n);
    free(octets);
    comparer(avant);

    if (LONGUEURS[carac] == 0U)
    {
        VERIFIER(code == SRV_ECRITURE_INTERDITE);
        return;
    }
    if (n != LONGUEURS[carac])
    {
        VERIFIER(code == SRV_LONGUEUR);
        return;
    }
    if (carac == SRV_COMMANDE)
    {
        if (premier == SRV_CMD_PRESENCE)
        {
            VERIFIER(code == SRV_OK);
            return;
        }
        if ((premier == 0U) || (premier > SRV_CMD_PRESENCE))
        {
            VERIFIER(code == SRV_VALEUR);
            return;
        }
    }
    VERIFIER((code == SRV_OK) || (code == SRV_INJOIGNABLE) || (code == SRV_OCCUPE));
    VERIFIER((code == SRV_INJOIGNABLE) == !p.joignable);
    if (code != SRV_OK)
    {
        return;
    }
    if (carac == SRV_JOG)
    {
        jog_demande = true;
        return;
    }
    if ((carac == SRV_COMMANDE) && (premier == CMD_STOP))
    {
        oublier(); /* STOP annule ce qui attendait */
    }
    VERIFIER(n_demandes < sizeof demandes);
    demandes[n_demandes] = type_de(carac, premier);
    n_demandes++;
}

static void verifier_parti(const paquet_t *paquet)
{
    uint8_t ligne[TRAME_LIGNE_MAX];
    msg_commande_t cmd;
    VERIFIER(msg_decoder_commande(paquet, &cmd) == STATUT_OK);
    VERIFIER(trame_encoder(paquet, ligne, sizeof ligne) > 0U);
    switch (paquet->type)
    {
    case MSG_HEARTBEAT:
        VERIFIER((cmd.u.flags & 1U) == (s.present ? 1U : 0U));
        return;
    case MSG_GET_INFO: /* demandes de la passerelle elle-même */
    case MSG_GET_PARAMS:
        deja_parti = false;
        return;
    case MSG_JOG:
        VERIFIER(jog_demande);
        jog_demande = false;
        return;
    default:
        break;
    }
    VERIFIER(paquet->seq != 0U);
    if (deja_parti && (type_parti == paquet->type) && (seq_parti == paquet->seq))
    {
        return; /* réémission */
    }
    VERIFIER((n_demandes > 0U) && (demandes[0] == paquet->type));
    n_demandes--;
    memmove(&demandes[0], &demandes[1], n_demandes);
    deja_parti = true;
    type_parti = paquet->type;
    seq_parti = paquet->seq;
}

/* Un tour de la boucle principale. */
static void tour(uint32_t ms)
{
    paquet_t paquet;
    pas_resultat_t resultat;
    situation_t avant = situation();
    t += ms;
    srv_cycle(&s, t);
    comparer(avant);
    for (unsigned k = 0U;; k++)
    {
        avant = situation();
        const uint32_t abandons = p.timeouts;
        const bool parti = pas_prochain(&p, t, &paquet);
        comparer(avant);
        if ((p.timeouts != abandons) && p.a_synchroniser)
        {
            oublier(); /* la RA4E2 n'acquitte rien : la file est vidée */
        }
        if (!parti)
        {
            break;
        }
        VERIFIER(k < 4U); /* HEARTBEAT, JOG et une commande : pas de boucle sans fin */
        verifier_parti(&paquet);
    }
    VERIFIER((p.n_file <= PAS_FILE) && (p.n_resultats <= PAS_RESULTATS));
    while (((t & 1U) != 0U) && pas_resultat(&p, &resultat))
    {
        VERIFIER((unsigned)resultat.issue <= (unsigned)PAS_ANNULEE);
    }
}

static void recevoir(const paquet_t *paquet)
{
    const uint32_t redemarrages = p.redemarrages;
    const bool info_de_demarrage = (paquet->type == MSG_INFO) && (paquet->seq == 0U) && (paquet->len == 8U);
    pas_recu(&p, paquet, t);
    srv_recu(&s, paquet);
    if (info_de_demarrage || (p.redemarrages != redemarrages))
    {
        oublier();
    }
}

/* Une réponse de la RA4E2, le plus souvent crédible. */
static void reponse(entree_t *e)
{
    static const uint8_t TYPES[] = {MSG_ACK, MSG_TELEMETRY_JOINTS, MSG_TELEMETRY_POSE, MSG_PARAMS, MSG_INFO};
    static const uint8_t TAILLES[] = {1U, 20U, 20U, 12U, 8U};
    paquet_t r;
    memset(&r, 0, sizeof r);
    const uint8_t choix = octet(e);
    const size_t k = (choix >> 3) % sizeof TYPES;
    r.type = TYPES[k];
    r.len = TAILLES[k];
    r.seq = octet(e);
    if ((choix & 7U) == 0U)
    {
        r.type = octet(e);
        r.len = (uint8_t)(octet(e) % (TRAME_PAYLOAD_MAX + 1U));
    }
    else if (((choix & 1U) != 0U) && (r.type == MSG_ACK))
    {
        r.seq = p.en_cours.seq;
    }
    else
    {
        /* SEQ quelconque */
    }
    remplir(e, r.payload, r.len);
    recevoir(&r);
}

static void telemetrie(void)
{
    paquet_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_JOINTS;
    r.seq = (uint8_t)(p.seq_tele + 1U);
    r.len = 20U;
    recevoir(&r);
}

static void lire(entree_t *e)
{
    const srv_carac_t carac = (srv_carac_t)(octet(e) % ((uint8_t)SRV_NB + 1U)); /* une de trop, exprès */
    srv_carac_t quoi = SRV_NB;
    size_t n = 99U;
    uint8_t *octets = malloc(SRV_VALEUR_MAX);
    if (octets == NULL)
    {
        return;
    }
    const srv_code_t code = srv_lire(&s, carac, octets, &n);
    VERIFIER((n <= SRV_VALEUR_MAX) && ((code == SRV_OK) == (n > 0U)));
    if (srv_notification(&s, &quoi, octets, &n))
    {
        VERIFIER((n > 0U) && (n <= SRV_VALEUR_MAX));
        VERIFIER((quoi == SRV_STATUT) || (quoi == SRV_TELE_ARTICULAIRE) || (quoi == SRV_TELE_POSE));
        VERIFIER(s.abonne[quoi]);
        srv_notifiee(&s, quoi);
    }
    free(octets);
}

int LLVMFuzzerTestOneInput(const uint8_t *donnees, size_t taille)
{
    entree_t e = {donnees, taille, 0U};
    t = ((octet(&e) & 1U) != 0U) ? 0xFFFFFF00U : 1000U;
    pas_init(&p);
    srv_init(&s, &p);
    oublier();

    while (!fini(&e))
    {
        const uint8_t action = octet(&e);
        const situation_t avant = situation();
        switch (action & 7U)
        {
        case 0U:
        case 1U:
            if (s.connecte) /* la pile Bluetooth ne transmet rien sans client */
            {
                ecrire(&e);
            }
            else
            {
                srv_connexion(&s, true);
                comparer(avant);
            }
            break;
        case 2U:
            reponse(&e);
            break;
        case 3U:
            telemetrie();
            break;
        case 4U:
            lire(&e);
            break;
        case 5U:
            srv_abonner(&s, (srv_carac_t)(octet(&e) % (uint8_t)SRV_NB), (action & 8U) != 0U);
            comparer(avant);
            break;
        case 6U:
            if ((action >> 3) == 0U)
            {
                srv_connexion(&s, !s.connecte);
                comparer(avant);
            }
            else if ((action >> 3) < 6U)
            {
                tour(100U * (uint32_t)(action >> 3));
            }
            else if ((action >> 3) < 8U)
            {
                tour(SRV_SILENCE_MS + 1U); /* client muet */
            }
            else
            {
                tour(1U);
            }
            break;
        default:
            tour((uint32_t)(action >> 3));
            break;
        }
    }

    /* Le client part : plus aucune commande de sa part. */
    srv_connexion(&s, true);
    srv_connexion(&s, false);
    oublier();
    for (unsigned k = 0U; k < 30U; k++)
    {
        telemetrie();
        tour(20U);
    }
    VERIFIER(!s.present);
    return 0;
}
