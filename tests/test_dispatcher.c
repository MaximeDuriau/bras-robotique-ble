/**
 * @file test_dispatcher.c
 * @brief Tests de firmware/ra4e2/liaison/dispatcher (doc 03 § 4, § 5.4 et § 7).
 */
#include <stdlib.h>
#include <string.h>

#include "dispatcher.h"
#include "unity.h"

#define N PLAN_NB_ARTICULATIONS

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const int16_t repos[N] = {0, 700, -1300, 600, 0};
static const int16_t cible_art[N] = {300, 500, -900, 200, 450};
static const msg_params_t PARAMS = {600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};
static const msg_info_t INFO = {0U, 1U, 0U, 1U, 0x3FU, 0x05U, 7400U};

static controleur_t c;
static disp_mesures_t mes;
static disp_reponses_t rep;
static uint8_t seq;
static uint32_t t_ms;

static disp_config_t config_defaut(void)
{
    disp_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.geo = &CINE_GEOMETRIE_SO101;
    cfg.butees = &butees;
    memcpy(cfg.repos, repos, sizeof repos);
    cfg.params = PARAMS;
    cfg.info = INFO;
    return cfg;
}

void setUp(void)
{
    const disp_config_t cfg = config_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&c, &cfg));
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&c.machine, 0U));
    memset(&mes, 0, sizeof mes);
    memcpy(mes.angles, repos, sizeof repos);
    mes.alimentation_presente = true;
    seq = 0U;
    t_ms = 1000U;
}

void tearDown(void) {}

static msg_commande_t cmd(uint8_t type)
{
    msg_commande_t m;
    memset(&m, 0, sizeof m);
    m.type = type;
    return m;
}

/* Envoie un paquet brut tel quel. */
static void envoyer_paquet(const paquet_t *p)
{
    memset(&rep, 0xEE, sizeof rep);
    disp_traiter(&c, p, &mes, t_ms, &rep);
}

/* Encode et envoie une commande avec le SEQ suivant ; rend le paquet envoyé. */
static paquet_t envoyer(msg_commande_t m)
{
    paquet_t p;
    m.seq = seq;
    seq++;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&m, &p));
    envoyer_paquet(&p);
    return p;
}

/* Statut de l'ACK reçu, qui doit reprendre le SEQ de la commande. */
static statut_t ack_de(const paquet_t *envoye)
{
    msg_reponse_t r;
    TEST_ASSERT_TRUE(rep.n >= 1U);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&rep.paquets[0], &r));
    TEST_ASSERT_EQUAL_HEX8(MSG_ACK, r.type);
    TEST_ASSERT_EQUAL_UINT8(envoye->seq, r.seq);
    return (statut_t)r.u.statut;
}

/* Envoie une commande acquittée et rend le statut de son ACK (un seul paquet attendu). */
static statut_t commander(msg_commande_t m)
{
    const paquet_t p = envoyer(m);
    TEST_ASSERT_EQUAL_UINT8(1U, rep.n);
    return ack_de(&p);
}

static statut_t set_mode(uint8_t mode)
{
    msg_commande_t m = cmd(MSG_SET_MODE);
    m.u.mode = mode;
    return commander(m);
}

static msg_commande_t move_joints(const int16_t angles[N], uint16_t duree)
{
    msg_commande_t m = cmd(MSG_MOVE_JOINTS);
    memcpy(m.u.articulaire.angles, angles, sizeof m.u.articulaire.angles);
    m.u.articulaire.duree = duree;
    return m;
}

static msg_commande_t jog(uint8_t repere, uint8_t axe, int16_t vitesse)
{
    msg_commande_t m = cmd(MSG_JOG);
    m.u.jog.repere = repere;
    m.u.jog.axe = axe;
    m.u.jog.vitesse = vitesse;
    return m;
}

static void heartbeat(uint8_t flags)
{
    msg_commande_t m = cmd(MSG_HEARTBEAT);
    m.u.flags = flags;
    (void)envoyer(m);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
}

/* Fait tourner la tâche commande jusqu'à la fin du mouvement. */
static void executer(void)
{
    for (unsigned i = 0U; i < 2000U; i++)
    {
        if (mvt_avancer(&c.mvt, c.machine.etat == ETAT_ARRET_CONTROLE, c.consigne))
        {
            me_arret_atteint(&c.machine);
            return;
        }
    }
    TEST_FAIL_MESSAGE("mouvement sans fin");
}

/* --- Modes et mouvements ---------------------------------------------------------------- */

static void test_set_mode_maintien_fixe_la_consigne(void)
{
    const int16_t mesures[N] = {10, 20, 30, 40, 50};
    memcpy(mes.angles, mesures, sizeof mesures);
    mes.pince = 123;
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_EQUAL_INT16_ARRAY(mesures, c.consigne, N); /* ES-08 : pas de saut au passage en couple */
    TEST_ASSERT_EQUAL_INT16(123, c.pince);
    TEST_ASSERT_EQUAL(STATUT_OK, c.dernier_statut);

    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(1U));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
}

static void test_set_mode_refus(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, set_mode(3U));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, c.dernier_statut);
    mes.alimentation_presente = false;
    mes.angles[0] = 77;
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, set_mode(2U));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
    TEST_ASSERT_EQUAL_INT16(0, c.consigne[0]); /* consigne inchangée sur refus */
}

static void test_move_joints(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(move_joints(cible_art, 0U))); /* en RELACHE */
    TEST_ASSERT_FALSE(c.mvt.actif);

    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    const int16_t hors[N] = {1101, 500, -900, 200, 450};
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(move_joints(hors, 0U)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(move_joints(cible_art, 10U))); /* durée trop courte */
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);

    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, c.machine.source);
    executer();
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible_art, c.consigne, N);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
}

static void test_mouvement_part_de_la_consigne(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    /* Les mesures bougent un peu ; le trajet part quand même de la consigne tenue. */
    const int16_t bruit[N] = {40, 740, -1260, 640, 40};
    memcpy(mes.angles, bruit, sizeof bruit);
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
    (void)mvt_avancer(&c.mvt, false, c.consigne);
    for (size_t i = 0U; i < N; i++)
    {
        TEST_ASSERT_INT_WITHIN(2, repos[i], c.consigne[i]);
    }
}

static void test_move_pose(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    msg_commande_t m = cmd(MSG_MOVE_POSE);
    const msg_cible_pose_t loin = {1000, 0, 0, 0, 0, 0U, 0U};
    m.u.pose = loin;
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, commander(m));
    m.u.pose.type = 2U;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(m));

    const msg_cible_pose_t ligne = {250, 80, 180, -300, 200, 0U, 1U};
    m.u.pose = ligne;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(m));
    TEST_ASSERT_EQUAL(MVT_LIGNE, c.mvt.type);
    executer();
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);

    /* L'outil est bien arrivé à la pose demandée (x, y, z dans le bon ordre). */
    float q[N];
    cine_pose_t atteinte;
    for (size_t i = 0U; i < N; i++)
    {
        q[i] = cine_rad(c.consigne[i]);
    }
    cine_directe(&CINE_GEOMETRIE_SO101, q, &atteinte);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 250.0f, atteinte.x);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 80.0f, atteinte.y);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 180.0f, atteinte.z);
}

static void test_home(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(cmd(MSG_HOME)));
    memcpy(mes.angles, cible_art, sizeof cible_art);
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(cmd(MSG_HOME)));
    executer();
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, c.consigne, N);
}

static void test_stop(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, commander(cmd(MSG_STOP))); /* sans effet à l'arrêt */
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
    for (unsigned i = 0U; i < 20U; i++)
    {
        (void)mvt_avancer(&c.mvt, false, c.consigne);
    }
    TEST_ASSERT_EQUAL(STATUT_OK, commander(cmd(MSG_STOP)));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    executer();
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_NOT_EQUAL(cible_art[0], c.consigne[0]); /* arrêté avant la cible */
}

/* --- Pince, paramètres, informations ---------------------------------------------------- */

static void test_pince(void)
{
    msg_commande_t m = cmd(MSG_SET_GRIPPER);
    m.u.ouverture = 500;
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(m)); /* couple coupé */
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    m.u.ouverture = 1001;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(m));
    m.u.ouverture = -1;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(m));
    TEST_ASSERT_EQUAL_INT16(0, c.pince);
    m.u.ouverture = 1000;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(m));
    TEST_ASSERT_EQUAL_INT16(1000, c.pince);
    m.u.ouverture = 0;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(m));
    TEST_ASSERT_EQUAL_INT16(0, c.pince);
}

static void test_set_params(void)
{
    msg_commande_t m = cmd(MSG_SET_PARAMS);
    const msg_params_t nouveaux = {300U, 100U, 40U, 150U, 70U, 50U, 60U, 0U};
    m.u.params = nouveaux;
    m.u.params.reserve = 1U;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(m));
    TEST_ASSERT_EQUAL_MEMORY(&PARAMS, &c.params, sizeof PARAMS);

    m.u.params = nouveaux;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(m));
    TEST_ASSERT_EQUAL_MEMORY(&nouveaux, &c.params, sizeof nouveaux);
    TEST_ASSERT_EQUAL_UINT16(300U, c.config.limites.v_max_articulaire);
    TEST_ASSERT_EQUAL_UINT16(100U, c.config.limites.a_max_articulaire);
    TEST_ASSERT_EQUAL_UINT16(40U, c.config.limites.v_max_cartesienne);
    TEST_ASSERT_EQUAL_UINT16(150U, c.defauts.seuils.seuil_ecart);
    TEST_ASSERT_EQUAL_UINT8(70U, c.defauts.seuils.seuil_charge);
    TEST_ASSERT_EQUAL_UINT8(50U, c.defauts.seuils.seuil_temperature);

    /* Les mouvements suivants respectent les nouvelles limites, plus lentes. */
    const traj_limites_t anciennes = {600U, 200U};
    const traj_limites_t lentes = {300U, 100U};
    uint32_t d_anciennes = 0U;
    uint32_t d_lentes = 0U;
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(repos, cible_art, &anciennes, &d_anciennes));
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(repos, cible_art, &lentes, &d_lentes));
    TEST_ASSERT_TRUE(d_lentes - 1U >= d_anciennes); /* acceptée avec les anciennes limites */
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(move_joints(cible_art, (uint16_t)(d_lentes - 1U))));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, (uint16_t)d_lentes)));
}

static void test_get_params_et_info(void)
{
    msg_reponse_t r;
    const paquet_t p = envoyer(cmd(MSG_GET_PARAMS));
    TEST_ASSERT_EQUAL_UINT8(2U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_OK, ack_de(&p));
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&rep.paquets[1], &r));
    TEST_ASSERT_EQUAL_HEX8(MSG_PARAMS, r.type);
    TEST_ASSERT_EQUAL_UINT8(p.seq, r.seq);
    TEST_ASSERT_EQUAL_MEMORY(&PARAMS, &r.u.params, sizeof PARAMS);

    const paquet_t q = envoyer(cmd(MSG_GET_INFO));
    TEST_ASSERT_EQUAL_UINT8(2U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_OK, ack_de(&q));
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&rep.paquets[1], &r));
    TEST_ASSERT_EQUAL_HEX8(MSG_INFO, r.type);
    TEST_ASSERT_EQUAL_UINT8(q.seq, r.seq);
    msg_info_t info = INFO;
    info.sequences_non_vides = 0U; /* rien de relu au démarrage */
    TEST_ASSERT_EQUAL_MEMORY(&info, &r.u.info, sizeof info);

    /* GET_INFO réémis (ACK perdu) : ACK et INFO renvoyés. */
    envoyer_paquet(&q);
    TEST_ASSERT_EQUAL_UINT8(2U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&rep.paquets[1], &r));
    TEST_ASSERT_EQUAL_HEX8(MSG_INFO, r.type);
}

static void test_acquittement_des_defauts(void)
{
    c.defauts.causes = DEFAUT_SURCHAUFFE;
    me_superviser(&c.machine, c.defauts.causes, t_ms);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(cmd(MSG_ACK_FAULT))); /* cause encore présente */
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    c.defauts.causes = 0U;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(cmd(MSG_ACK_FAULT)));
    TEST_ASSERT_NOT_EQUAL(ETAT_DEFAUT, c.machine.etat);
}

static msg_commande_t sequence(uint8_t action, uint8_t numero)
{
    msg_commande_t m = cmd(MSG_SEQUENCE);
    m.u.sequence.action = action;
    m.u.sequence.numero = numero;
    return m;
}

static void test_sequence_valeurs(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(sequence(DISP_SEQ_VIDER, 4U)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(sequence(0U, 3U)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(sequence(6U, 3U)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(sequence(DISP_SEQ_REJOUER, 4U)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(sequence(DISP_SEQ_SAUVER, 4U)));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_VIDER, 3U)));
}

/* Apprentissage couple coupé : le point est la position mesurée du bras guidé à la main. */
static void test_sequence_apprentissage_en_relache(void)
{
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
    memcpy(mes.angles, cible_art, sizeof mes.angles);
    mes.pince = 700;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_AJOUTER, 1U)));
    TEST_ASSERT_EQUAL_UINT8(1U, c.sequences.sequences[1].n);
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible_art, c.sequences.sequences[1].points[0].angles, N);
    TEST_ASSERT_EQUAL_INT16(700, c.sequences.sequences[1].points[0].pince);
    TEST_ASSERT_EQUAL_HEX8(0x02U, c.info.sequences_non_vides); /* INFO à jour */

    mes.angles[2] = 101; /* bras poussé au-delà d'une butée : refusé */
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(sequence(DISP_SEQ_AJOUTER, 1U)));
    TEST_ASSERT_EQUAL_UINT8(1U, c.sequences.sequences[1].n);

    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_VIDER, 1U)));
    TEST_ASSERT_EQUAL_UINT8(0U, c.sequences.sequences[1].n);
    TEST_ASSERT_EQUAL_HEX8(0x00U, c.info.sequences_non_vides);
}

/* En MAINTIEN (bras amené par jog ou mouvement) : le point est la consigne tenue. */
static void test_sequence_apprentissage_en_maintien(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    memcpy(c.consigne, cible_art, sizeof c.consigne);
    c.pince = 450;
    mes.angles[0] = 7; /* la mesure s'écarte un peu de la consigne */
    mes.pince = 440;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_AJOUTER, 3U)));
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible_art, c.sequences.sequences[3].points[0].angles, N);
    TEST_ASSERT_EQUAL_INT16(450, c.sequences.sequences[3].points[0].pince);
    TEST_ASSERT_EQUAL_HEX8(0x08U, c.info.sequences_non_vides);
}

/* Fait tourner le rejeu comme la tâche commande, jusqu'au retour en MAINTIEN. */
static void rejouer_jusqu_au_bout(void)
{
    const traj_limites_t lim = {c.config.limites.v_max_articulaire, c.config.limites.a_max_articulaire};
    for (unsigned i = 0U; i < 5000U; i++)
    {
        if (seq_avancer(&c.lecteur, &c.sequences, &lim, c.machine.etat == ETAT_ARRET_CONTROLE, c.consigne,
                        &c.pince))
        {
            me_arret_atteint(&c.machine);
            return;
        }
    }
    TEST_FAIL_MESSAGE("rejeu sans fin");
}

static void test_sequence_rejeu(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_REJOUER, 0U))); /* RELACHE */
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_REJOUER, 0U))); /* vide */

    const int16_t p2[N] = {-200, 900, -1200, -100, -300};
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, cible_art, 800));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, p2, 100));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_REJOUER, 0U)));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, c.machine.source);
    TEST_ASSERT_TRUE(c.lecteur.actif);
    TEST_ASSERT_FALSE(c.lecteur.boucle);

    /* Pendant le rejeu, la banque ne change pas. */
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_VIDER, 0U)));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_AJOUTER, 0U)));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_REJOUER, 0U)));
    TEST_ASSERT_EQUAL_UINT8(2U, c.sequences.sequences[0].n);

    rejouer_jusqu_au_bout();
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_EQUAL_INT16_ARRAY(p2, c.consigne, N);
    TEST_ASSERT_EQUAL_INT16(100, c.pince);

    /* En boucle, jusqu'au STOP. */
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_BOUCLE, 0U)));
    TEST_ASSERT_TRUE(c.lecteur.boucle);
    TEST_ASSERT_EQUAL(STATUT_OK, commander(cmd(MSG_STOP)));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    rejouer_jusqu_au_bout();
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
}

/* Les limites du rejeu sont les params en cours. */
static void test_sequence_rejeu_avec_les_params(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 2U, &butees, cible_art, 0));
    msg_commande_t m = cmd(MSG_SET_PARAMS);
    m.u.params = PARAMS;
    m.u.params.v_max_articulaire = 300U;
    m.u.params.a_max_articulaire = 10U; /* trajet limité par l'accélération */
    TEST_ASSERT_EQUAL(STATUT_OK, commander(m));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_REJOUER, 2U)));

    uint32_t attendu;
    const traj_limites_t lentes = {300U, 10U};
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(repos, cible_art, &lentes, &attendu));
    TEST_ASSERT_EQUAL_FLOAT((float)attendu, c.lecteur.traj.duree_ms);
}

/* Personne n'a écrit entre la photo et la réponse : jamais un faux OK. */
static void test_sauvegarde_sans_ecriture(void)
{
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, commander(sequence(DISP_SEQ_SAUVER, 0U)));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, commander(cmd(MSG_SAVE_PARAMS)));
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, commander(sequence(DISP_SEQ_SAUVER, 0U)));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, commander(cmd(MSG_SAVE_PARAMS)));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(cmd(MSG_SAVE_PARAMS))); /* pas pendant un mouvement */
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_SAUVER, 0U)));
}

/*
 * Un défaut qui coupe le couple laisse un mouvement non terminé. Au démarrage suivant,
 * seul le nouveau mouvement reste actif.
 */
static void interrompu_par_un_defaut(void)
{
    c.machine.etat = ETAT_MAINTIEN;
    c.machine.source = SOURCE_AUCUNE;
    c.mvt.actif = true;
    c.lecteur.actif = true;
}

static void test_un_seul_mouvement(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, cible_art, 0));

    interrompu_par_un_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
    TEST_ASSERT_TRUE(c.mvt.actif);
    TEST_ASSERT_FALSE(c.lecteur.actif);

    interrompu_par_un_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, commander(cmd(MSG_HOME)));
    TEST_ASSERT_TRUE(c.mvt.actif);
    TEST_ASSERT_FALSE(c.lecteur.actif);

    interrompu_par_un_defaut();
    msg_commande_t m = cmd(MSG_MOVE_POSE);
    const msg_cible_pose_t pose = {250, 80, 180, -300, 200, 0U, 0U};
    m.u.pose = pose;
    TEST_ASSERT_EQUAL(STATUT_OK, commander(m));
    TEST_ASSERT_TRUE(c.mvt.actif);
    TEST_ASSERT_FALSE(c.lecteur.actif);

    interrompu_par_un_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, commander(sequence(DISP_SEQ_REJOUER, 0U)));
    TEST_ASSERT_FALSE(c.mvt.actif);
    TEST_ASSERT_TRUE(c.lecteur.actif);

    interrompu_par_un_defaut();
    (void)envoyer(jog(0U, 1U, 100));
    TEST_ASSERT_EQUAL(STATUT_OK, c.dernier_statut);
    TEST_ASSERT_FALSE(c.mvt.actif);
    TEST_ASSERT_FALSE(c.lecteur.actif);
    TEST_ASSERT_TRUE(c.jog.actif);

    /* Un refus n'annule rien. */
    c.machine.etat = ETAT_MAINTIEN;
    c.mvt.actif = true;
    c.lecteur.actif = true;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, commander(move_joints((const int16_t[N]){0, 0, 200, 0, 0}, 0U)));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(sequence(DISP_SEQ_REJOUER, 1U)));
    TEST_ASSERT_TRUE(c.mvt.actif);
    TEST_ASSERT_TRUE(c.lecteur.actif);
}

/* --- JOG : jamais acquitté, résultat dans dernier_statut -------------------------------- */

static statut_t jog_statut(msg_commande_t m)
{
    (void)envoyer(m);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    return c.dernier_statut;
}

static void test_jog_valeurs(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(0U, 0U, 10)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(0U, 6U, 10)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(1U, 5U, 10)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(2U, 1U, 10)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(0U, 1U, 601)));    /* v_max_articulaire = 600 */
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(0U, 5U, -601)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(0U, 1U, -32768))); /* pas de débordement de |v| */
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(1U, 0U, 81)));     /* v_max_cartesienne = 80 */
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(1U, 2U, -81)));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_statut(jog(1U, 4U, 601)));    /* angles : 0,1°/s */
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);                         /* aucun refus n'a bougé le bras */

    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(1U, 3U, 600)));
    TEST_ASSERT_EQUAL(ETAT_MANUEL, c.machine.etat);
    TEST_ASSERT_TRUE(c.jog.actif);
    TEST_ASSERT_EQUAL_UINT8(3U, c.jog.axe);
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(0U, 1U, -600)));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(0U, 5U, 600)));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(1U, 0U, 80)));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(1U, 2U, -80)));
    TEST_ASSERT_EQUAL_UINT8(1U, c.jog.repere);
    TEST_ASSERT_EQUAL_UINT8(2U, c.jog.axe);
    TEST_ASSERT_EQUAL_INT16(-80, c.jog.vitesse);
    TEST_ASSERT_EQUAL_UINT32(t_ms, c.machine.dernier_jog_ms);
}

static void test_jog_repart_de_la_consigne(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(0U, 1U, 300)));
    int16_t consigne[PLAN_NB_ARTICULATIONS];
    for (unsigned k = 0U; k < 10U; k++)
    {
        (void)jog_avancer(&c.jog, &c.config.limites, false, consigne);
    }
    TEST_ASSERT_TRUE(c.jog.v > 0.0f);

    /* Un défaut a interrompu le jog sans le terminer ; le bras est revenu en maintien ailleurs. */
    c.machine.etat = ETAT_MAINTIEN;
    c.machine.source = SOURCE_AUCUNE;
    c.consigne[0] = 250;
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(0U, 2U, 100)));
    TEST_ASSERT_EQUAL_FLOAT(250.0f, c.jog.q[0]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, c.jog.v);

    /* Renouvelé en MANUEL : le jog continue, il ne repart pas. */
    (void)jog_avancer(&c.jog, &c.config.limites, false, consigne);
    const float q1 = c.jog.q[1];
    TEST_ASSERT_EQUAL(STATUT_OK, jog_statut(jog(0U, 2U, 100)));
    TEST_ASSERT_EQUAL_FLOAT(q1, c.jog.q[1]);
    TEST_ASSERT_TRUE(c.jog.v > 0.0f);
}

static void test_jog_refuse_en_relache(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, jog_statut(jog(0U, 1U, 100)));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
    TEST_ASSERT_EQUAL_INT16(0, c.jog.vitesse);
}

/* --- Anti-doublon ----------------------------------------------------------------------- */

static void test_reemission_pas_reexecutee(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    const paquet_t p = envoyer(move_joints(cible_art, 0U));
    TEST_ASSERT_EQUAL(STATUT_OK, ack_de(&p));
    for (unsigned i = 0U; i < 10U; i++)
    {
        (void)mvt_avancer(&c.mvt, false, c.consigne);
    }
    mouvement_t avant;
    memcpy(&avant, &c.mvt, sizeof avant);
    const machine_t m_avant = c.machine;

    envoyer_paquet(&p); /* ACK perdu : la WB09KE réémet avec le même SEQ */
    TEST_ASSERT_EQUAL_UINT8(1U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_OK, ack_de(&p));
    TEST_ASSERT_EQUAL_MEMORY(&avant, &c.mvt, sizeof avant); /* trajet pas recommencé */
    TEST_ASSERT_EQUAL_MEMORY(&m_avant, &c.machine, sizeof m_avant);
}

static void test_reemission_rend_le_meme_refus(void)
{
    const paquet_t p = envoyer(move_joints(cible_art, 0U));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, ack_de(&p));
    /* Le bras passe en MAINTIEN par un autre chemin ; la réémission rend quand même le premier ACK. */
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&c.machine, 2U, true));
    memcpy(c.consigne, repos, sizeof repos);
    c.dernier_statut = STATUT_OK;
    envoyer_paquet(&p);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, ack_de(&p));
    TEST_ASSERT_FALSE(c.mvt.actif);
    TEST_ASSERT_EQUAL(STATUT_OK, c.dernier_statut); /* une réémission n'est pas une nouvelle commande */

    /* Nouveau SEQ : exécutée. */
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
}

static void test_premiere_commande_seq_0(void)
{
    /* La WB09KE commence à SEQ = 0 : la première commande est exécutée. */
    TEST_ASSERT_EQUAL_UINT8(0U, seq);
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
}

/* --- Paquets refusés -------------------------------------------------------------------- */

static void test_paquets_mal_formes(void)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    p.type = MSG_MOVE_JOINTS;
    p.seq = 40U;
    p.len = 11U;
    envoyer_paquet(&p);
    TEST_ASSERT_EQUAL_UINT8(1U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, ack_de(&p));
    TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, c.dernier_statut);

    p.type = 0x20U;
    p.seq = 41U;
    p.len = 0U;
    envoyer_paquet(&p);
    TEST_ASSERT_EQUAL_UINT8(1U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, ack_de(&p));

    p.type = MSG_ACK; /* une réponse reçue par la RA4E2 : type inconnu ici */
    p.seq = 42U;
    p.len = 1U;
    envoyer_paquet(&p);
    TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, ack_de(&p));

    /* JOG mal formé : pas d'ACK, mais visible dans la télémétrie. */
    p.type = MSG_JOG;
    p.seq = 43U;
    p.len = 3U;
    c.dernier_statut = STATUT_OK;
    envoyer_paquet(&p);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, c.dernier_statut);

    /* HEARTBEAT mal formé : ni ACK ni statut. */
    p.type = MSG_HEARTBEAT;
    p.len = 0U;
    c.dernier_statut = STATUT_OK;
    envoyer_paquet(&p);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    TEST_ASSERT_EQUAL(STATUT_OK, c.dernier_statut);
}

static void test_heartbeat_sans_reponse_ni_statut(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, set_mode(3U));
    heartbeat(0x01U);
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, c.dernier_statut);
    TEST_ASSERT_TRUE(c.client_connecte);
}

/* --- Surveillance de la liaison (doc 03 § 7) -------------------------------------------- */

static void demarrer_mouvement(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
}

static void test_liaison_perdue(void)
{
    disp_surveiller(&c, 100000U); /* jamais rien reçu : rien n'est perdu */
    TEST_ASSERT_EQUAL_UINT16(0U, c.machine.defauts);

    demarrer_mouvement(); /* dernière trame à t = 1000 ms */
    disp_surveiller(&c, 1299U);
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    disp_surveiller(&c, 1300U);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_LIAISON_PERDUE, c.machine.defauts);
    TEST_ASSERT_FALSE(c.liaison_active);

    /* Signalé une seule fois par perte. */
    (void)me_acquitter(&c.machine, 0U);
    TEST_ASSERT_BITS_LOW(DEFAUT_LIAISON_PERDUE, c.machine.defauts);
    disp_surveiller(&c, 1400U);
    TEST_ASSERT_BITS_LOW(DEFAUT_LIAISON_PERDUE, c.machine.defauts);

    /* La liaison revient, puis se tait à nouveau. */
    t_ms = 1500U;
    heartbeat(0x01U);
    TEST_ASSERT_TRUE(c.liaison_active);
    disp_surveiller(&c, 1799U);
    TEST_ASSERT_BITS_LOW(DEFAUT_LIAISON_PERDUE, c.machine.defauts);
    disp_surveiller(&c, 1800U);
    TEST_ASSERT_BITS_HIGH(DEFAUT_LIAISON_PERDUE, c.machine.defauts);
}

static void test_liaison_perdue_horloge_qui_reboucle(void)
{
    t_ms = 0xFFFFFF00U;
    heartbeat(0x01U);
    disp_surveiller(&c, 0x2BU); /* 299 ms plus tard */
    TEST_ASSERT_TRUE(c.liaison_active);
    disp_surveiller(&c, 0x2CU);
    TEST_ASSERT_FALSE(c.liaison_active);
    TEST_ASSERT_BITS_HIGH(DEFAUT_LIAISON_PERDUE, c.machine.defauts);
}

static void test_client_ble_perdu(void)
{
    heartbeat(0x01U);
    demarrer_mouvement();
    heartbeat(0x03U); /* toujours connecté */
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    heartbeat(0x02U); /* bit 0 à 0 : client parti */
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_CLIENT_BLE_PERDU, c.machine.defauts);
    TEST_ASSERT_FALSE(c.client_connecte);

    /* Signalé au passage de 1 à 0 seulement. */
    (void)me_acquitter(&c.machine, 0U);
    heartbeat(0x00U);
    TEST_ASSERT_BITS_LOW(DEFAUT_CLIENT_BLE_PERDU, c.machine.defauts);
}

static void test_client_jamais_connecte(void)
{
    heartbeat(0x00U);
    heartbeat(0x00U);
    TEST_ASSERT_EQUAL_UINT16(0U, c.machine.defauts);
}

static void test_client_oublie_apres_perte_de_liaison(void)
{
    heartbeat(0x01U);
    disp_surveiller(&c, t_ms + DISP_DELAI_LIAISON_MS);
    TEST_ASSERT_FALSE(c.client_connecte);
    (void)me_acquitter(&c.machine, 0U);
    heartbeat(0x00U); /* la WB09KE revient sans client : déjà compté avec la liaison */
    TEST_ASSERT_BITS_LOW(DEFAUT_CLIENT_BLE_PERDU, c.machine.defauts);
}

/* --- Démarrage et pointeurs nuls -------------------------------------------------------- */

static void test_init(void)
{
    controleur_t d;
    disp_config_t cfg = config_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&d, &cfg));
    TEST_ASSERT_EQUAL(ETAT_INIT, d.machine.etat);
    TEST_ASSERT_FALSE(d.mvt.actif);
    TEST_ASSERT_FALSE(d.liaison_active);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, d.config.repos, N);
    TEST_ASSERT_EQUAL_UINT16(600U, d.config.limites.v_max_articulaire);
    TEST_ASSERT_EQUAL_UINT16(200U, d.config.limites.a_max_articulaire);
    TEST_ASSERT_EQUAL_UINT16(80U, d.config.limites.v_max_cartesienne);
    TEST_ASSERT_EQUAL_UINT16(100U, d.defauts.seuils.seuil_ecart);
    TEST_ASSERT_EQUAL_UINT8(80U, d.defauts.seuils.seuil_charge);
    TEST_ASSERT_EQUAL_UINT8(55U, d.defauts.seuils.seuil_temperature);
    msg_info_t info = INFO;
    info.sequences_non_vides = 0U;
    TEST_ASSERT_EQUAL_MEMORY(&info, &d.info, sizeof info);
    TEST_ASSERT_FALSE(d.lecteur.actif);
    TEST_ASSERT_EQUAL_UINT8(0U, d.sequences.sequences[0].n);

    cfg.params.seuil_temperature = 60U;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, disp_init(&d, &cfg));
    cfg = config_defaut();
    const butees_t inversees = {{0, 0, 0, 0, 100}, {0, 0, 0, 0, 0}};
    cfg.butees = &inversees;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, disp_init(&d, &cfg));
    cfg = config_defaut();
    cfg.geo = NULL;
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_init(&d, &cfg));
    cfg = config_defaut();
    cfg.butees = NULL;
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_init(&d, &cfg));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_init(NULL, &cfg));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_init(&d, NULL));
}

static void test_pointeurs_nuls(void)
{
    paquet_t p;
    msg_commande_t m = cmd(MSG_STOP);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&m, &p));
    rep.n = 7U;
    disp_traiter(NULL, &p, &mes, t_ms, &rep);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    rep.n = 7U;
    disp_traiter(&c, NULL, &mes, t_ms, &rep);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    rep.n = 7U;
    disp_traiter(&c, &p, NULL, t_ms, &rep);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    disp_traiter(&c, &p, &mes, t_ms, NULL);
    TEST_ASSERT_FALSE(c.liaison_active); /* rien n'a été traité */
    disp_surveiller(NULL, t_ms);
}

/* --- Préparation hors verrou (doc 02 § 4.4) ----------------------------------------------- */

static disp_preparation_t prep;

/* Les trois mouvements préparés hors verrou : articulaire, ligne droite, HOME. */
static msg_commande_t mouvement(unsigned i)
{
    if (i == 0U)
    {
        return move_joints(cible_art, 0U);
    }
    msg_commande_t m = cmd((i == 1U) ? MSG_MOVE_POSE : MSG_HOME);
    if (i == 1U)
    {
        const msg_cible_pose_t pose = {250, 80, 180, -300, 200, 0U, PLAN_POSE_LIGNE};
        m.u.pose = pose;
    }
    return m;
}

static paquet_t paquet(msg_commande_t m)
{
    paquet_t p;
    m.seq = seq;
    seq++;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&m, &p));
    return p;
}

/* Photo et calcul ; le contrôleur ne doit pas bouger. */
static paquet_t preparer(msg_commande_t m)
{
    static controleur_t avant;
    const paquet_t p = paquet(m);
    memcpy(&avant, &c, sizeof c);
    memset(&prep, 0xEE, sizeof prep);
    disp_photographier(&c, &p, &prep);
    disp_calculer(&prep);
    TEST_ASSERT_EQUAL_MEMORY(&avant, &c, sizeof c);
    return p;
}

static statut_t installer(const paquet_t *p)
{
    memset(&rep, 0xEE, sizeof rep);
    disp_installer(&c, p, &mes, t_ms, &prep, &rep);
    TEST_ASSERT_EQUAL_UINT8(1U, rep.n);
    return ack_de(p);
}

static void test_preparation_en_trois_temps(void)
{
    for (unsigned i = 0U; i < 3U; i++)
    {
        setUp();
        TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
        const paquet_t p = preparer(mouvement(i));
        TEST_ASSERT_TRUE(prep.utile);
        TEST_ASSERT_EQUAL(STATUT_OK, prep.statut);
        c.lecteur.actif = true; /* un rejeu inachevé doit être annulé */
        TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
        TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
        TEST_ASSERT_EQUAL(SOURCE_LIAISON, c.machine.source);
        TEST_ASSERT_TRUE(c.mvt.actif);
        TEST_ASSERT_EQUAL((i == 1U) ? MVT_LIGNE : MVT_ARTICULAIRE, c.mvt.type);
        TEST_ASSERT_FALSE(c.lecteur.actif);
    }
}

/* Un défaut arrive pendant le calcul : le mouvement ne part pas. */
static void test_preparation_defaut_pendant_le_calcul(void)
{
    for (unsigned i = 0U; i < 3U; i++)
    {
        setUp();
        TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
        const paquet_t p = preparer(mouvement(i));
        me_superviser(&c.machine, DEFAUT_COLLISION, t_ms);
        TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, installer(&p));
        TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
        TEST_ASSERT_FALSE(c.mvt.actif);
    }
}

/* Un événement mémorisé pendant le calcul n'est pas effacé par l'installation. */
static void test_preparation_garde_les_evenements(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    const paquet_t p = preparer(mouvement(0U));
    me_signaler(&c.machine, DEFAUT_RESET_WATCHDOG);
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_RESET_WATCHDOG, c.machine.defauts);
}

/* Consigne ou limites changées pendant le calcul : trajet périmé, refusé. */
static void test_preparation_perimee(void)
{
    for (unsigned i = 0U; i < (N + 3U); i++)
    {
        setUp();
        TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
        const paquet_t p = preparer(mouvement(1U));
        if (i < N)
        {
            c.consigne[i]++;
        }
        else if (i == N)
        {
            c.config.limites.v_max_articulaire--;
        }
        else if (i == (N + 1U))
        {
            c.config.limites.a_max_articulaire--;
        }
        else
        {
            c.config.limites.v_max_cartesienne--;
        }
        TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, installer(&p));
        TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
        TEST_ASSERT_FALSE(c.mvt.actif);
    }
}

/* Le refus du calcul est rendu tel quel. */
static void test_preparation_refusee(void)
{
    msg_commande_t loin = mouvement(1U);
    loin.u.pose.x = 600;
    const paquet_t relache = preparer(loin); /* l'état passe avant l'atteinte */
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, installer(&relache));
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    const paquet_t p = preparer(loin);
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, installer(&p));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_FALSE(c.mvt.actif);
}

/* Réémission : rien à calculer, même ACK, et le mouvement ne repart pas. */
static void test_preparation_reemission(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    const paquet_t p = preparer(mouvement(1U));
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
    executer();
    disp_photographier(&c, &p, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    disp_calculer(&prep);
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
}

/* Les autres commandes, ou un paquet illisible, n'ont rien à préparer. */
static void test_preparation_inutile(void)
{
    msg_commande_t m = cmd(MSG_SET_MODE);
    m.u.mode = 2U;
    const paquet_t p = preparer(m);
    TEST_ASSERT_FALSE(prep.utile);
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);

    paquet_t court = paquet(mouvement(0U));
    court.len--;
    disp_photographier(&c, &court, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, installer(&court));
}

/* Préparation d'un autre paquet : jamais installée. */
static void test_preparation_d_un_autre_paquet(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    (void)preparer(mouvement(0U));
    const paquet_t suivant = paquet(mouvement(0U)); /* même type, autre SEQ */
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, installer(&suivant));

    msg_commande_t home = mouvement(2U);
    home.seq = prep.commande.seq; /* même SEQ, autre type */
    paquet_t p;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&home, &p));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, installer(&p));

    prep.utile = false;
    const paquet_t q = paquet(mouvement(0U));
    prep.commande.seq = q.seq;
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, installer(&q));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
}

/* La photo garde ce qui était là : la suite n'y change rien, et l'ACK donne le résultat de l'écriture. */
static void test_sauvegarde_en_trois_temps(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 2U, &butees, cible_art, 40));
    const paquet_t p = preparer(sequence(DISP_SEQ_SAUVER, 2U));
    TEST_ASSERT_TRUE(prep.utile);
    TEST_ASSERT_TRUE(prep.a_ecrire);
    TEST_ASSERT_EQUAL_UINT8(1U, prep.sequence.n);
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible_art, prep.sequence.points[0].angles, N);
    TEST_ASSERT_EQUAL_INT16(40, prep.sequence.points[0].pince);
    prep.statut = STATUT_OK;
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);

    const paquet_t q = preparer(cmd(MSG_SAVE_PARAMS));
    TEST_ASSERT_TRUE(prep.a_ecrire);
    TEST_ASSERT_EQUAL_MEMORY(&PARAMS, &prep.params, sizeof PARAMS);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, installer(&q)); /* l'écriture a échoué */

    /* Écrite, puis un défaut avant la réponse : le résultat reste vrai. */
    const paquet_t r = preparer(cmd(MSG_SAVE_PARAMS));
    prep.statut = STATUT_OK;
    me_signaler(&c.machine, DEFAUT_RESET_WATCHDOG);
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&r));
}

static void test_sauvegarde_refusee_a_la_photo(void)
{
    (void)preparer(sequence(DISP_SEQ_SAUVER, 4U));
    TEST_ASSERT_FALSE(prep.a_ecrire);
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, commander(move_joints(cible_art, 0U)));
    const paquet_t p = preparer(cmd(MSG_SAVE_PARAMS));
    TEST_ASSERT_FALSE(prep.a_ecrire);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, installer(&p));
    /* Rien à écrire pour les autres commandes. */
    (void)preparer(sequence(DISP_SEQ_AJOUTER, 0U));
    TEST_ASSERT_FALSE(prep.a_ecrire);
    (void)preparer(cmd(MSG_HOME));
    TEST_ASSERT_FALSE(prep.a_ecrire);
    /* Console : la même préparation sert encore et encore. */
    prep.a_ecrire = true;
    const msg_commande_t home = cmd(MSG_HOME);
    disp_preparer(&c, &home, SOURCE_CONSOLE, &prep);
    TEST_ASSERT_TRUE(prep.utile);
    TEST_ASSERT_FALSE(prep.a_ecrire);
}

/* La WB09KE réémet pendant une écriture longue : même ACK, une seule écriture. */
static void test_sauvegarde_reemise(void)
{
    const paquet_t p = preparer(cmd(MSG_SAVE_PARAMS));
    prep.statut = STATUT_OK;
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
    prep.a_ecrire = true;
    disp_photographier(&c, &p, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    TEST_ASSERT_FALSE(prep.a_ecrire);
    TEST_ASSERT_EQUAL(STATUT_OK, installer(&p));
}

/* Le OK d'une sauvegarde ne sert jamais pour une autre commande. */
static void test_sauvegarde_d_une_autre_preparation(void)
{
    (void)preparer(cmd(MSG_SAVE_PARAMS));
    prep.statut = STATUT_OK;
    const paquet_t p = paquet(cmd(MSG_SAVE_PARAMS));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, installer(&p));
    (void)preparer(cmd(MSG_SAVE_PARAMS));
    prep.statut = STATUT_OK;
    const paquet_t q = paquet(sequence(DISP_SEQ_SAUVER, 1U));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, installer(&q));
}

static void test_sequences_relues(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 3U, &butees, cible_art, 0));
    TEST_ASSERT_EQUAL_HEX8(0U, c.info.sequences_non_vides);
    disp_sequences_relues(&c);
    TEST_ASSERT_EQUAL_HEX8(0x08U, c.info.sequences_non_vides);
    disp_sequences_relues(NULL);
}

static void test_preparation_pointeurs_nuls(void)
{
    const paquet_t p = paquet(mouvement(0U));
    disp_photographier(&c, &p, NULL);
    disp_calculer(NULL);
    prep.utile = true;
    disp_photographier(NULL, &p, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    prep.utile = true;
    disp_photographier(&c, NULL, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    rep.n = 9U;
    disp_installer(&c, &p, &mes, t_ms, NULL, &rep);
    TEST_ASSERT_EQUAL_UINT8(0U, rep.n);
    TEST_ASSERT_FALSE(c.liaison_active);
}

/* --- Commandes de la console --------------------------------------------------------------- */

static statut_t console(msg_commande_t m)
{
    disp_preparer(&c, &m, SOURCE_CONSOLE, &prep);
    disp_calculer(&prep);
    return disp_executer(&c, &m, SOURCE_CONSOLE, &mes, t_ms, &prep);
}

static msg_commande_t console_sequence(uint8_t action)
{
    msg_commande_t m = cmd(MSG_SEQUENCE);
    m.u.sequence.action = action;
    m.u.sequence.numero = 0U;
    return m;
}

/* Chaque façon de bouger retient la console comme source. */
static void test_console_source(void)
{
    msg_commande_t pose = cmd(MSG_MOVE_POSE);
    pose.u.pose.x = 310;
    pose.u.pose.y = 179;
    pose.u.pose.z = 64;
    pose.u.pose.tangage = -200;
    pose.u.pose.roulis = 450;
    const msg_commande_t departs[] = {move_joints(cible_art, 0U), pose, cmd(MSG_HOME), jog(0U, 1U, 100),
                                      console_sequence(DISP_SEQ_REJOUER)};
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, console(console_sequence(DISP_SEQ_AJOUTER)));
    for (size_t i = 0U; i < (sizeof departs / sizeof departs[0]); i++)
    {
        TEST_ASSERT_EQUAL(STATUT_OK, console(departs[i]));
        TEST_ASSERT_EQUAL(SOURCE_CONSOLE, c.machine.source);
        TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, commander(cmd(MSG_HOME))); /* le téléphone attend son tour */
        TEST_ASSERT_EQUAL(STATUT_OK, console(cmd(MSG_STOP)));
        me_arret_atteint(&c.machine);
        TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    }
}

/* La console ne fait pas croire que la liaison vit, et ne touche ni l'anti-doublon ni le statut du téléphone. */
static void test_console_ne_touche_pas_la_liaison(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, console(cmd(MSG_HOME)));
    TEST_ASSERT_EQUAL(STATUT_OK, console(cmd(MSG_STOP)));
    TEST_ASSERT_FALSE(c.liaison_active);
    TEST_ASSERT_FALSE(c.derniere.valide);
    TEST_ASSERT_EQUAL(STATUT_OK, c.dernier_statut);
    TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, console(cmd(MSG_HEARTBEAT)));
    TEST_ASSERT_FALSE(c.client_connecte);
}

/* ES-02 : perdre le téléphone n'arrête pas un mouvement lancé par la console. */
static void test_console_survit_a_la_perte_de_liaison(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    TEST_ASSERT_EQUAL(STATUT_OK, console(move_joints(cible_art, 0U)));
    t_ms += DISP_DELAI_LIAISON_MS;
    disp_surveiller(&c, t_ms);
    TEST_ASSERT_FALSE(c.liaison_active);
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
}

static void test_console_preparation_d_une_autre_source(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, set_mode(2U));
    const msg_commande_t m = move_joints(cible_art, 0U);
    disp_preparer(&c, &m, SOURCE_LIAISON, &prep);
    disp_calculer(&prep);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_executer(&c, &m, SOURCE_CONSOLE, &mes, t_ms, &prep));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
}

static void test_console_pointeurs_nuls(void)
{
    const msg_commande_t m = cmd(MSG_HOME);
    disp_preparer(&c, &m, SOURCE_CONSOLE, NULL);
    prep.utile = true;
    disp_preparer(NULL, &m, SOURCE_CONSOLE, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    prep.utile = true;
    disp_preparer(&c, NULL, SOURCE_CONSOLE, &prep);
    TEST_ASSERT_FALSE(prep.utile);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_executer(NULL, &m, SOURCE_CONSOLE, &mes, 0U, &prep));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_executer(&c, NULL, SOURCE_CONSOLE, &mes, 0U, &prep));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_executer(&c, &m, SOURCE_CONSOLE, NULL, 0U, &prep));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, disp_executer(&c, &m, SOURCE_CONSOLE, &mes, 0U, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_set_mode_maintien_fixe_la_consigne);
    RUN_TEST(test_set_mode_refus);
    RUN_TEST(test_move_joints);
    RUN_TEST(test_mouvement_part_de_la_consigne);
    RUN_TEST(test_move_pose);
    RUN_TEST(test_home);
    RUN_TEST(test_stop);
    RUN_TEST(test_pince);
    RUN_TEST(test_set_params);
    RUN_TEST(test_get_params_et_info);
    RUN_TEST(test_acquittement_des_defauts);
    RUN_TEST(test_sequence_valeurs);
    RUN_TEST(test_sequence_apprentissage_en_relache);
    RUN_TEST(test_sequence_apprentissage_en_maintien);
    RUN_TEST(test_sequence_rejeu);
    RUN_TEST(test_sequence_rejeu_avec_les_params);
    RUN_TEST(test_sauvegarde_sans_ecriture);
    RUN_TEST(test_sauvegarde_en_trois_temps);
    RUN_TEST(test_sauvegarde_refusee_a_la_photo);
    RUN_TEST(test_sauvegarde_reemise);
    RUN_TEST(test_sauvegarde_d_une_autre_preparation);
    RUN_TEST(test_sequences_relues);
    RUN_TEST(test_un_seul_mouvement);
    RUN_TEST(test_jog_valeurs);
    RUN_TEST(test_jog_repart_de_la_consigne);
    RUN_TEST(test_jog_refuse_en_relache);
    RUN_TEST(test_reemission_pas_reexecutee);
    RUN_TEST(test_reemission_rend_le_meme_refus);
    RUN_TEST(test_premiere_commande_seq_0);
    RUN_TEST(test_paquets_mal_formes);
    RUN_TEST(test_heartbeat_sans_reponse_ni_statut);
    RUN_TEST(test_liaison_perdue);
    RUN_TEST(test_liaison_perdue_horloge_qui_reboucle);
    RUN_TEST(test_client_ble_perdu);
    RUN_TEST(test_client_jamais_connecte);
    RUN_TEST(test_client_oublie_apres_perte_de_liaison);
    RUN_TEST(test_init);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_preparation_en_trois_temps);
    RUN_TEST(test_preparation_defaut_pendant_le_calcul);
    RUN_TEST(test_preparation_garde_les_evenements);
    RUN_TEST(test_preparation_perimee);
    RUN_TEST(test_preparation_refusee);
    RUN_TEST(test_preparation_reemission);
    RUN_TEST(test_preparation_inutile);
    RUN_TEST(test_preparation_d_un_autre_paquet);
    RUN_TEST(test_preparation_pointeurs_nuls);
    RUN_TEST(test_console_source);
    RUN_TEST(test_console_ne_touche_pas_la_liaison);
    RUN_TEST(test_console_survit_a_la_perte_de_liaison);
    RUN_TEST(test_console_preparation_d_une_autre_source);
    RUN_TEST(test_console_pointeurs_nuls);
    return UNITY_END();
}
