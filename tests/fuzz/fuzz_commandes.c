/**
 * @file fuzz_commandes.c
 * @brief RA4E2 complète sur le bras simulé : suites de commandes, pannes et coupures quelconques.
 *
 * Règles, vérifiées à chaque commande et à chaque cycle de 10 ms :
 *  - couple actif, une consigne ne sort jamais des butées (le bras a pu être posé dehors à la main :
 *    elle ne s'éloigne alors jamais plus) ;
 *  - elle ne saute pas : au plus la vitesse permise, sauf pour reprendre la position mesurée ;
 *  - hors mouvement, elle ne bouge pas ;
 *  - une commande refusée ou réémise ne change rien ;
 *  - chaque commande reçoit exactement un ACK, sauf HEARTBEAT et JOG ;
 *  - pilotage manuel : sans JOG accepté pendant 200 ms, il s'arrête ;
 *  - STOP est toujours accepté ; STOP, client parti ou liaison muette : le bras finit arrêté ;
 *  - alimentation coupée : plus de couple.
 */
#include <string.h>

#include "bras_simule.h"
#include "cinematique.h"
#include "fuzz.h"
#include "trame.h"

#define N CMD_NB_ARTICULATIONS
/* De 360 °/s à 10 °/s² : 36 s de freinage au pire, donc 3 600 cycles. */
#define CYCLES_ARRET 4000U
#define DIXIEMES_PAR_RADIAN 572.957795f

static const uint8_t TYPES[] = {
    MSG_HEARTBEAT, MSG_SET_MODE, MSG_SET_GRIPPER, MSG_MOVE_JOINTS, MSG_MOVE_POSE,  MSG_JOG,         MSG_STOP,       MSG_HOME,
    MSG_ACK_FAULT, MSG_SEQUENCE, MSG_SET_PARAMS,  MSG_SAVE_PARAMS, MSG_GET_PARAMS, MSG_GET_INFO};
/* Longueurs de la doc 03 § 5, écrites ici exprès une seconde fois. */
static const uint8_t LONGUEURS[] = {1U, 1U, 2U, 12U, 13U, 4U, 0U, 0U, 0U, 2U, 12U, 0U, 0U, 0U};
#define NB_TYPES (sizeof TYPES)
static const uint8_t ACTIONS[8] = {DISP_SEQ_AJOUTER, DISP_SEQ_AJOUTER, DISP_SEQ_AJOUTER, DISP_SEQ_REJOUER,
                                   DISP_SEQ_REJOUER, DISP_SEQ_BOUCLE,  DISP_SEQ_VIDER,   DISP_SEQ_SAUVER};

static controleur_t c;
static controleur_t avant;
static disp_config_t cfg;
static commande_t cmd;
static supervision_t sup;
static bras_simule_t bras;
static sup_mesures_t diag;
static uint32_t t;
static unsigned cycles;
static uint8_t seq;
static uint32_t t_jog;     /* dernier JOG accepté */
static bool deja_repondu;  /* une commande acquittée a été traitée, avec ce SEQ : */
static uint8_t seq_repondu;
static uint16_t v_max; /* la plus grande vitesse permise depuis le dernier arrêt, 0,1°/s */

static bool bouge(const controleur_t *k)
{
    return (k->machine.etat == ETAT_MOUVEMENT) || (k->machine.etat == ETAT_MANUEL) ||
           (k->machine.etat == ETAT_ARRET_CONTROLE);
}

/* Distance hors des butées, 0 dedans. */
static int32_t dehors(size_t j, int16_t q)
{
    if (q > cfg.butees->max[j])
    {
        return (int32_t)q - cfg.butees->max[j];
    }
    return (q < cfg.butees->min[j]) ? ((int32_t)cfg.butees->min[j] - q) : 0;
}

static void suivre_vitesse(void)
{
    if (!bouge(&c) || (c.params.v_max_articulaire > v_max))
    {
        v_max = c.params.v_max_articulaire;
    }
}

static void cycle(void)
{
    cmd_mesures_t mes;
    cmd_sortie_t sortie;
    t += 10U;
    cycles++;
    bras_lire(&bras, &mes);
    suivre_vitesse();
    const bool bougeait = bouge(&c);
    int16_t q[N];
    memcpy(q, c.consigne, sizeof q);

    cmd_cycle(&cmd, &c, &mes, &sortie);

    VERIFIER((unsigned)c.machine.etat <= (unsigned)ETAT_DEFAUT);
    VERIFIER(!bouge(&c) || c.machine.couple);
    VERIFIER((c.machine.etat != ETAT_RELACHE) || !sortie.couple);
    VERIFIER((c.machine.etat != ETAT_MAINTIEN) || sortie.couple);
    VERIFIER((sortie.pince >= 0) && (sortie.pince <= 1000));
    VERIFIER((sortie.couple_max <= 100U) && (sortie.couple_max_pince >= 10U) && (sortie.couple_max_pince <= 100U));
    if (memcmp(sortie.angles, mes.angles, sizeof sortie.angles) != 0) /* sinon : position mesurée reprise */
    {
        /* Le jog cartésien a droit à 1,25 × la vitesse (jog.h) ; + 1 pour l'arrondi. */
        const int32_t pas_max = ((((int32_t)v_max * 5) / 4) / 100) + 2;
        for (size_t j = 0U; j < N; j++)
        {
            const int32_t d = (int32_t)sortie.angles[j] - q[j];
            VERIFIER((d <= pas_max) && (d >= -pas_max));
            VERIFIER(dehors(j, sortie.angles[j]) <= dehors(j, q[j]));
            VERIFIER(bougeait || (d == 0));
        }
    }
    bras_appliquer(&bras, &sortie);

    if ((cycles % 2U) == 0U)
    {
        memcpy(diag.ecart, sortie.ecart, sizeof diag.ecart);
        sup_signaler_vivante(&sup, SUP_TACHES_SURVEILLEES);
        VERIFIER(sup_cycle(&sup, &c, &diag, t));
        VERIFIER((diag.tension_mv >= DEFAUTS_TENSION_AU_MV) || !c.machine.couple);
        VERIFIER((c.machine.etat != ETAT_MANUEL) || ((uint32_t)(t - t_jog) < ME_DELAI_JOG_MS)); /* homme mort */
    }
}

static void avancer(unsigned n)
{
    for (unsigned k = 0U; k < n; k++)
    {
        cycle();
    }
}

/* Tout ce qu'une commande refusée n'a pas le droit de changer. */
static void verifier_inchange(void)
{
    VERIFIER(memcmp(&c.machine, &avant.machine, sizeof c.machine) == 0);
    VERIFIER(memcmp(c.consigne, avant.consigne, sizeof c.consigne) == 0);
    VERIFIER(c.pince == avant.pince);
    VERIFIER(memcmp(&c.params, &avant.params, sizeof c.params) == 0);
    VERIFIER(memcmp(&c.sequences, &avant.sequences, sizeof c.sequences) == 0);
    VERIFIER((c.mvt.actif == avant.mvt.actif) && (c.lecteur.actif == avant.lecteur.actif));
    VERIFIER((c.jog.actif == avant.jog.actif) && (c.jog.repere == avant.jog.repere) && (c.jog.axe == avant.jog.axe) &&
             (c.jog.vitesse == avant.jog.vitesse));
}

static statut_t statut_attendu(const paquet_t *p)
{
    for (size_t k = 0U; k < NB_TYPES; k++)
    {
        if (TYPES[k] == p->type)
        {
            return (LONGUEURS[k] == p->len) ? STATUT_OK : STATUT_LONGUEUR_INVALIDE;
        }
    }
    return STATUT_TYPE_INCONNU;
}

static int16_t mot_signe(const uint8_t *o)
{
    return (int16_t)(uint16_t)(o[0] | (uint16_t)((uint16_t)o[1] << 8));
}

static void verifier_reponses(const paquet_t *p, const disp_reponses_t *rep, bool reemission)
{
    uint8_t ligne[TRAME_LIGNE_MAX];
    const statut_t forme = statut_attendu(p);
    VERIFIER(rep->n <= DISP_REPONSES_MAX);
    for (uint8_t k = 0U; k < rep->n; k++)
    {
        VERIFIER(rep->paquets[k].seq == p->seq);
        VERIFIER(trame_encoder(&rep->paquets[k], ligne, sizeof ligne) > 0U);
    }
    if ((p->type == MSG_HEARTBEAT) || (p->type == MSG_JOG))
    {
        VERIFIER(rep->n == 0U);
        if ((p->type == MSG_JOG) && (c.dernier_statut != STATUT_OK))
        {
            verifier_inchange();
        }
        else if (p->type == MSG_JOG)
        {
            const int32_t v = mot_signe(&p->payload[2]);
            const bool en_mm = (p->payload[0] == 1U) && (p->payload[1] <= 2U);
            const int32_t v_permise = en_mm ? c.params.v_max_cartesienne : c.params.v_max_articulaire;
            VERIFIER((v <= v_permise) && (v >= -v_permise));
        }
        else
        {
            /* HEARTBEAT */
        }
        return;
    }
    VERIFIER((rep->n >= 1U) && (rep->paquets[0].type == MSG_ACK) && (rep->paquets[0].len == 1U));
    const uint8_t statut = rep->paquets[0].payload[0];
    VERIFIER(statut <= (uint8_t)STATUT_HORS_ATTEINTE);
    const bool donnees = (statut == STATUT_OK) && ((p->type == MSG_GET_PARAMS) || (p->type == MSG_GET_INFO));
    VERIFIER(rep->n == (donnees ? 2U : 1U));
    VERIFIER(!donnees || (rep->paquets[1].type == ((p->type == MSG_GET_INFO) ? MSG_INFO : MSG_PARAMS)));
    if (reemission || (statut != STATUT_OK))
    {
        verifier_inchange();
    }
    if (reemission)
    {
        return;
    }
    VERIFIER((forme == STATUT_OK) || (statut == (uint8_t)forme));
    if (p->type == MSG_STOP)
    {
        VERIFIER((forme != STATUT_OK) || (statut == STATUT_OK));
        VERIFIER((forme != STATUT_OK) || ((c.machine.etat != ETAT_MOUVEMENT) && (c.machine.etat != ETAT_MANUEL)));
    }
    if ((p->type == MSG_MOVE_JOINTS) && (statut == STATUT_OK))
    {
        for (size_t j = 0U; j < N; j++)
        {
            VERIFIER(dehors(j, mot_signe(&p->payload[2U * j])) == 0);
        }
    }
}

static void lire_mesures(disp_mesures_t *mes)
{
    cmd_mesures_t lues;
    bras_lire(&bras, &lues);
    memcpy(mes->angles, lues.angles, sizeof mes->angles);
    mes->pince = lues.pince;
    mes->alimentation_presente = diag.tension_mv >= DEFAUTS_TENSION_AU_MV;
}

/* La même commande, tapée dans la console de la carte. */
static void taper(const paquet_t *p)
{
    msg_commande_t ordre;
    disp_mesures_t mes;
    disp_preparation_t prep;
    if (msg_decoder_commande(p, &ordre) != STATUT_OK)
    {
        return;
    }
    lire_mesures(&mes);
    disp_preparer(&c, &ordre, SOURCE_CONSOLE, &prep);
    disp_calculer(&prep);
    avant = c;
    if (disp_executer(&c, &ordre, SOURCE_CONSOLE, &mes, t, &prep) != STATUT_OK)
    {
        verifier_inchange();
    }
    else if (ordre.type == MSG_JOG)
    {
        t_jog = t;
    }
    else
    {
        /* acceptée */
    }
    suivre_vitesse();
}

/* Pendant le calcul d'un mouvement, fait sans verrou : `entre_temps` cycles, et une commande de la console. */
static void envoyer(const paquet_t *p, unsigned entre_temps, const paquet_t *console)
{
    disp_mesures_t mes;
    disp_reponses_t rep;
    disp_preparation_t prep;
    disp_photographier(&c, p, &prep);
    disp_calculer(&prep);
    avancer(entre_temps);
    if (console != NULL)
    {
        taper(console);
    }
    lire_mesures(&mes);
    avant = c;
    /* Un type inconnu reçoit une réponse, mais n'est pas une commande : rien à retenir. */
    const bool acquittee =
        (p->type != MSG_HEARTBEAT) && (p->type != MSG_JOG) && (statut_attendu(p) != STATUT_TYPE_INCONNU);
    const bool reemission = acquittee && deja_repondu && (p->seq == seq_repondu);
    disp_installer(&c, p, &mes, t, &prep, &rep);
    verifier_reponses(p, &rep, reemission);
    if (acquittee)
    {
        deja_repondu = true;
        seq_repondu = p->seq;
    }
    if ((p->type == MSG_JOG) && (c.dernier_statut == STATUT_OK))
    {
        t_jog = t;
    }
    suivre_vitesse();
}

static void ecrire(paquet_t *p, int32_t v)
{
    p->payload[p->len] = (uint8_t)((uint32_t)v & 0xFFU);
    p->payload[p->len + 1U] = (uint8_t)(((uint32_t)v >> 8) & 0xFFU);
    p->len = (uint8_t)(p->len + 2U);
}

/* Près de la pose actuelle trois fois sur quatre : sinon, presque aucune ligne droite ne serait acceptée. */
static void pose(entree_t *e, paquet_t *p)
{
    cine_pose_t ici = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    int32_t ecart = 400;
    if ((octet(e) & 3U) != 0U)
    {
        float q[N];
        for (size_t j = 0U; j < N; j++)
        {
            q[j] = (float)c.consigne[j] / DIXIEMES_PAR_RADIAN;
        }
        cine_directe(cfg.geo, q, &ici);
        ici.tangage *= DIXIEMES_PAR_RADIAN;
        ici.roulis *= DIXIEMES_PAR_RADIAN;
        ecart = 120;
    }
    ecrire(p, (int32_t)ici.x + entre(e, -ecart, ecart));
    ecrire(p, (int32_t)ici.y + entre(e, -ecart, ecart));
    ecrire(p, (int32_t)ici.z + entre(e, -ecart, ecart));
    ecrire(p, (int32_t)ici.tangage + entre(e, -3 * ecart, 3 * ecart));
    ecrire(p, (int32_t)ici.roulis + entre(e, -3 * ecart, 3 * ecart));
    ecrire(p, 0);
    p->payload[p->len] = ((octet(e) & 3U) != 0U) ? 1U : 0U;
    p->len++;
}

/* Commande bien formée, aux valeurs proches de ce qui est permis : le hasard seul serait presque toujours refusé. */
static paquet_t plausible(entree_t *e)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    p.type = TYPES[octet(e) % NB_TYPES];
    seq++;
    p.seq = seq;
    switch (p.type)
    {
    case MSG_HEARTBEAT:
        p.payload[0] = octet(e) & 3U;
        p.len = 1U;
        break;
    case MSG_SET_MODE:
        p.payload[0] = (uint8_t)(((octet(e) & 15U) == 0U) ? ETAT_RELACHE : ETAT_MAINTIEN);
        p.len = 1U;
        break;
    case MSG_SET_GRIPPER:
        ecrire(&p, entre(e, -50, 1050));
        break;
    case MSG_MOVE_JOINTS:
        for (size_t j = 0U; j < N; j++)
        {
            ecrire(&p, entre(e, cfg.butees->min[j] - 10, cfg.butees->max[j] + 10));
        }
        ecrire(&p, ((octet(e) & 3U) == 0U) ? entre(e, 0, 20000) : 0);
        break;
    case MSG_MOVE_POSE:
        pose(e, &p);
        break;
    case MSG_JOG:
        p.payload[0] = octet(e) & 1U;
        p.payload[1] = octet(e) % 6U;
        p.len = 2U;
        ecrire(&p, entre(e, -(int32_t)c.params.v_max_articulaire, c.params.v_max_articulaire) *
                       (((octet(e) & 7U) == 0U) ? 8 : 1) / ((p.payload[0] == 1U) ? 8 : 1)); /* parfois trop vite */
        break;
    case MSG_SEQUENCE:
        /* surtout ajouter et rejouer, dans les deux premières séquences */
        p.payload[0] = ACTIONS[octet(e) & 7U];
        p.payload[1] = octet(e) & 1U;
        p.len = 2U;
        break;
    case MSG_SET_PARAMS:
        ecrire(&p, entre(e, 10, 3600));
        ecrire(&p, entre(e, 10, 2000));
        ecrire(&p, entre(e, 5, 300));
        ecrire(&p, entre(e, 20, 300));
        p.payload[p.len] = (uint8_t)entre(e, 20, 100);
        p.payload[p.len + 1U] = (uint8_t)entre(e, 40, 55);
        p.payload[p.len + 2U] = (uint8_t)entre(e, 10, 101);
        p.len = (uint8_t)(p.len + 4U);
        break;
    default:
        break;
    }
    return p;
}

static void environnement(entree_t *e)
{
    switch (octet(e) & 7U)
    {
    case 0U:
        diag.tension_mv = mot(e) % 9000U;
        break;
    case 1U:
        diag.servos_muets = octet(e) & 0x3FU;
        break;
    case 2U:
        diag.servos_en_erreur = octet(e) & 0x3FU;
        break;
    case 3U:
        diag.temperature[octet(e) % SUP_NB_SERVOS] = octet(e);
        break;
    case 4U:
        diag.charge[octet(e) % SUP_NB_SERVOS] = octet(e);
        break;
    case 5U:
        bras.bloque = !bras.bloque;
        break;
    case 6U: /* tout va mieux */
        bras_diagnostic(&bras, &diag);
        bras.bloque = false;
        break;
    default: /* bras libre, posé à la main n'importe où, même hors des butées */
        if (!c.machine.couple)
        {
            for (size_t j = 0U; j < N; j++)
            {
                bras.angles[j] = (int16_t)entre(e, BUTEES_ANGLE_MIN, BUTEES_ANGLE_MAX);
            }
            bras.pince = (int16_t)entre(e, 0, 1000);
        }
        break;
    }
}

/* Plus aucune panne, défaut acquitté, couple actif : sinon le bras resterait presque toujours en DEFAUT. */
static void remettre_en_service(void)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    bras_diagnostic(&bras, &diag);
    bras.bloque = false;
    avancer(2U);
    seq++;
    p.type = MSG_ACK_FAULT;
    p.seq = seq;
    envoyer(&p, 0U, NULL);
    seq++;
    p.type = MSG_SET_MODE;
    p.seq = seq;
    p.len = 1U;
    p.payload[0] = (uint8_t)ETAT_MAINTIEN;
    envoyer(&p, 0U, NULL);
}

/* Aucune source ne demande plus rien : le bras doit finir arrêté, et le rester. */
static void verifier_arret(bool muette)
{
    for (unsigned k = 0U; (k < CYCLES_ARRET) && (bouge(&c) || (k < 40U)); k++)
    {
        if (!muette) /* la liaison vit encore, mais sans client */
        {
            const paquet_t battement = {MSG_HEARTBEAT, 0U, 1U, {0U}};
            envoyer(&battement, 0U, NULL);
        }
        cycle();
    }
    VERIFIER(!bouge(&c));
}

int LLVMFuzzerTestOneInput(const uint8_t *donnees, size_t taille)
{
    entree_t e = {donnees, taille, 0U};
    const uint8_t depart = octet(&e);

    memset(&c, 0, sizeof c);
    bras_config(&cfg);
    bras_init(&bras);
    memset(&diag, 0, sizeof diag);
    bras_diagnostic(&bras, &diag);
    cmd_init(&cmd);
    sup_init(&sup);
    t = ((depart & 1U) != 0U) ? 0xFFFFFC00U : 5000U; /* l'horloge peut reboucler pendant l'essai */
    cycles = 0U;
    seq = 0U;
    deja_repondu = false;
    VERIFIER(disp_init(&c, &cfg) == STATUT_OK);
    v_max = c.params.v_max_articulaire;
    VERIFIER(me_fin_init(&c.machine, 0U) == STATUT_OK);
    avancer(2U);
    if ((depart & 8U) != 0U)
    {
        remettre_en_service();
    }

    paquet_t p;
    memset(&p, 0, sizeof p);
    while (!fini(&e))
    {
        const uint8_t action = octet(&e);
        const unsigned n = action >> 3;
        switch (action & 7U)
        {
        case 0U:
        case 1U:
        case 2U:
            p = plausible(&e);
            if ((n & 7U) == 6U)
            {
                taper(&p);
            }
            else if ((n & 7U) == 5U)
            {
                const paquet_t console = plausible(&e);
                envoyer(&p, 0U, &console);
            }
            else
            {
                envoyer(&p, ((n & 7U) == 7U) ? 3U : 0U, NULL);
            }
            break;
        case 3U: /* n'importe quoi */
            p.type = ((n & 1U) != 0U) ? octet(&e) : TYPES[octet(&e) % NB_TYPES];
            p.seq = octet(&e);
            p.len = (uint8_t)(octet(&e) % (TRAME_PAYLOAD_MAX + 1U));
            remplir(&e, p.payload, p.len);
            envoyer(&p, 0U, NULL);
            break;
        case 4U:
            envoyer(&p, 0U, NULL); /* réémission, ou JOG répété */
            break;
        case 5U:
            if (n < 6U)
            {
                environnement(&e);
            }
            else
            {
                remettre_en_service();
            }
            break;
        default:
            avancer(1U + (n * (((action & 1U) != 0U) ? 8U : 1U)));
            break;
        }
    }

    /* Un mouvement de la console ne dépend pas de la liaison : seul STOP l'arrête. */
    const bool arreter = ((depart & 2U) != 0U) || (c.machine.source == SOURCE_CONSOLE);
    if (arreter)
    {
        memset(&p, 0, sizeof p);
        p.type = MSG_STOP;
        p.seq = (uint8_t)(seq_repondu + 1U);
        envoyer(&p, 0U, NULL);
    }
    else if ((depart & 4U) != 0U) /* le client était là, et part */
    {
        memset(&p, 0, sizeof p);
        p.type = MSG_HEARTBEAT;
        p.len = 1U;
        p.payload[0] = 1U;
        envoyer(&p, 0U, NULL);
        p.payload[0] = 0U;
        envoyer(&p, 0U, NULL);
    }
    else
    {
        /* la liaison se tait */
    }
    verifier_arret(!arreter && ((depart & 4U) == 0U));
    return 0;
}
