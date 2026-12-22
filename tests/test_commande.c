/**
 * @file test_commande.c
 * @brief Tests de firmware/ra4e2/taches/commande (cycle de 10 ms, doc 02 § 4.3 et § 6).
 *
 * Le contrôleur est piloté comme sur la cible : commandes de la liaison (disp_traiter),
 * supervision (me_superviser), et un cmd_cycle() toutes les 10 ms.
 */
#include <stdlib.h>
#include <string.h>

#include "commande.h"
#include "unity.h"

#define N         CMD_NB_ARTICULATIONS
#define MAX_CYCLE 5000U

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const int16_t repos[N] = {0, 700, -1300, 600, 0};
static const int16_t cible[N] = {300, 500, -900, 200, 450};
static const msg_params_t PARAMS = {600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};

static controleur_t c;
static commande_t cmd;
static cmd_mesures_t mes;
static cmd_sortie_t sortie;
static uint8_t seq;
static uint32_t t_ms;

void setUp(void)
{
    disp_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.geo = &CINE_GEOMETRIE_SO101;
    cfg.butees = &butees;
    memcpy(cfg.repos, repos, sizeof repos);
    cfg.params = PARAMS;
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&c, &cfg));
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&c.machine, 0U));
    cmd_init(&cmd);
    memset(&mes, 0, sizeof mes);
    memcpy(mes.angles, repos, sizeof repos);
    mes.pince = 200;
    seq = 0U;
    t_ms = 1000U;
}

void tearDown(void) {}

/* Commande reçue de la liaison ; rend le statut (dernier_statut, JOG compris). */
static statut_t envoyer(msg_commande_t m)
{
    paquet_t p;
    disp_reponses_t rep;
    m.seq = seq++;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&m, &p));
    const disp_mesures_t dm = {{mes.angles[0], mes.angles[1], mes.angles[2], mes.angles[3], mes.angles[4]},
                               mes.pince, true};
    disp_traiter(&c, &p, &dm, t_ms, &rep);
    return c.dernier_statut;
}

static msg_commande_t commande(uint8_t type)
{
    msg_commande_t m;
    memset(&m, 0, sizeof m);
    m.type = type;
    return m;
}

static void maintien(void)
{
    msg_commande_t m = commande(MSG_SET_MODE);
    m.u.mode = 2U;
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));
}

static void move_joints(const int16_t angles[N])
{
    msg_commande_t m = commande(MSG_MOVE_JOINTS);
    memcpy(m.u.articulaire.angles, angles, sizeof m.u.articulaire.angles);
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));
}

/* Un cycle de 10 ms : supervision (sans défaut), puis commande ; la sortie est cohérente. */
static void cycle(void)
{
    t_ms += 10U;
    me_superviser(&c.machine, 0U, t_ms);
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_INT16_ARRAY(c.consigne, sortie.angles, N);
    TEST_ASSERT_EQUAL_INT16(c.pince, sortie.pince);
    TEST_ASSERT_EQUAL(me_couple_actif(&c.machine), sortie.couple);
}

/* Cycles jusqu'à l'état voulu ; rend leur nombre. */
static unsigned jusqu_a(etat_t etat)
{
    unsigned n = 0U;
    while (c.machine.etat != etat)
    {
        cycle();
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    return n;
}

static void cycles(unsigned n)
{
    for (unsigned k = 0U; k < n; k++)
    {
        cycle();
    }
}

/* --- Hors mouvement ---------------------------------------------------------------------- */

static void test_relache_la_consigne_suit_la_mesure(void)
{
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
    mes.angles[1] = 812;
    mes.pince = 640;
    cycle();
    TEST_ASSERT_EQUAL_INT16_ARRAY(mes.angles, sortie.angles, N);
    TEST_ASSERT_EQUAL_INT16(640, sortie.pince);
    TEST_ASSERT_FALSE(sortie.couple);

    /* Passage en MAINTIEN : le couple s'applique là où est le bras. */
    maintien();
    cycle();
    TEST_ASSERT_TRUE(sortie.couple);
    TEST_ASSERT_EQUAL_INT16_ARRAY(mes.angles, sortie.angles, N);
}

static void test_maintien_tient_la_consigne(void)
{
    maintien();
    mes.angles[0] = 40; /* le bras est poussé */
    mes.angles[3] = 550;
    mes.pince = 900;
    cycle();
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, sortie.angles, N);
    TEST_ASSERT_EQUAL_INT16(200, sortie.pince);
    TEST_ASSERT_TRUE(sortie.couple);
    TEST_ASSERT_EQUAL_UINT8(CMD_COUPLE_PLEIN, sortie.couple_max);
    TEST_ASSERT_EQUAL_UINT8(50U, sortie.couple_max_pince);
    TEST_ASSERT_EQUAL_UINT16(40U, sortie.ecart[0]);
    TEST_ASSERT_EQUAL_UINT16(0U, sortie.ecart[1]);
    TEST_ASSERT_EQUAL_UINT16(50U, sortie.ecart[3]);
}

/* L'écart compare la mesure à la consigne du cycle précédent, sans débordement. */
static void test_ecart_de_suivi(void)
{
    maintien();
    move_joints(cible);
    for (unsigned k = 0U; k < 30U; k++)
    {
        int16_t precedente[N];
        memcpy(precedente, c.consigne, sizeof precedente);
        cycle();
        for (unsigned j = 0U; j < N; j++)
        {
            TEST_ASSERT_EQUAL_UINT16((uint16_t)abs(precedente[j] - mes.angles[j]), sortie.ecart[j]);
        }
    }
    c.consigne[2] = 32767;
    mes.angles[2] = -32768;
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_UINT16(65535U, sortie.ecart[2]);
}

/* --- Mouvements -------------------------------------------------------------------------- */

static void test_move_joints_jusqu_au_maintien(void)
{
    maintien();
    move_joints(cible);
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    const unsigned n = jusqu_a(ETAT_MAINTIEN);
    TEST_ASSERT_TRUE(n > 50U);
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible, sortie.angles, N);
    TEST_ASSERT_FALSE(c.mvt.actif);
}

static void test_stop_pendant_un_mouvement(void)
{
    maintien();
    move_joints(cible);
    cycles(40U);
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(commande(MSG_STOP)));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    TEST_ASSERT_TRUE(jusqu_a(ETAT_MAINTIEN) > 5U);
    TEST_ASSERT_NOT_EQUAL(cible[0], sortie.angles[0]);
    TEST_ASSERT_FALSE(c.mvt.actif);
}

/* Jog renouvelé, puis plus d'ordre : homme mort, décélération, MAINTIEN. */
static void test_jog_puis_homme_mort(void)
{
    maintien();
    msg_commande_t m = commande(MSG_JOG);
    m.u.jog.repere = 0U;
    m.u.jog.axe = 1U;
    m.u.jog.vitesse = 300;
    for (unsigned k = 0U; k < 10U; k++)
    {
        TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));
        cycles(5U);
    }
    TEST_ASSERT_EQUAL(ETAT_MANUEL, c.machine.etat);
    TEST_ASSERT_TRUE(sortie.angles[0] > 50);
    const int16_t avant_arret = sortie.angles[0];

    TEST_ASSERT_TRUE(jusqu_a(ETAT_ARRET_CONTROLE) > 10U); /* 200 ms sans JOG */
    TEST_ASSERT_TRUE(jusqu_a(ETAT_MAINTIEN) > 5U);
    TEST_ASSERT_TRUE(sortie.angles[0] > avant_arret); /* décéléré, pas arrêté net */
    TEST_ASSERT_FALSE(c.jog.actif);
    for (unsigned j = 1U; j < N; j++)
    {
        TEST_ASSERT_EQUAL_INT16(repos[j], sortie.angles[j]);
    }
}

static void test_rejeu_de_sequence(void)
{
    const int16_t p2[N] = {-200, 900, -1200, -100, -300};
    maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, cible, 800));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, p2, 100));
    msg_commande_t m = commande(MSG_SEQUENCE);
    m.u.sequence.action = DISP_SEQ_REJOUER;
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));

    bool pince_ouverte = false;
    unsigned n = 0U;
    while (c.machine.etat != ETAT_MAINTIEN)
    {
        cycle();
        pince_ouverte = pince_ouverte || (sortie.pince == 800);
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    TEST_ASSERT_TRUE(pince_ouverte);
    TEST_ASSERT_EQUAL_INT16_ARRAY(p2, sortie.angles, N);
    TEST_ASSERT_EQUAL_INT16(100, sortie.pince);
    TEST_ASSERT_FALSE(c.lecteur.actif);
}

/* Les trajets suivants du rejeu prennent les params en cours (ici limités par l'accélération). */
static unsigned cycles_de_trajet(const int16_t depart[N], const int16_t arrivee[N], const traj_limites_t *lim)
{
    traj_t ref;
    int16_t sortie_ref[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&ref, depart, arrivee, 0U, lim));
    unsigned n = 1U;
    while (!traj_avancer(&ref, sortie_ref))
    {
        n++;
    }
    return n;
}

static void test_rejeu_avec_les_params(void)
{
    const int16_t p2[N] = {-200, 900, -1200, -100, -300};
    maintien();
    msg_commande_t m = commande(MSG_SET_PARAMS);
    m.u.params = PARAMS;
    m.u.params.v_max_articulaire = 300U;
    m.u.params.a_max_articulaire = 10U;
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, cible, 0));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, p2, 0));
    m = commande(MSG_SEQUENCE);
    m.u.sequence.action = DISP_SEQ_REJOUER;
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));

    const traj_limites_t lim = {300U, 10U};
    const unsigned attendu =
        cycles_de_trajet(repos, cible, &lim) + cycles_de_trajet(cible, p2, &lim) + (2U * SEQ_PAUSE_CYCLES);
    TEST_ASSERT_EQUAL_UINT(attendu, jusqu_a(ETAT_MAINTIEN));
}

/* Si deux mouvements étaient actifs (le dispatcher l'empêche), un seul avance : le rejeu. */
static void test_un_seul_mouvement_avance(void)
{
    maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 0U, &butees, cible, 0));
    machine_t copie = c.machine;
    mouvement_t home;
    mvt_init(&home);
    TEST_ASSERT_EQUAL(STATUT_OK, plan_home(&copie, &c.config, SOURCE_LIAISON, cible, &home));
    msg_commande_t m = commande(MSG_SEQUENCE);
    m.u.sequence.action = DISP_SEQ_REJOUER;
    TEST_ASSERT_EQUAL(STATUT_OK, envoyer(m));
    c.mvt = home; /* annulé par le dispatcher : on force le cas */
    cycle();
    TEST_ASSERT_TRUE(c.lecteur.traj.t_ms > 0.0f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, c.mvt.traj.t_ms);

    /* Sans rejeu, le mouvement passe avant le jog. */
    c.lecteur.actif = false;
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&c.jog, c.config.geo, c.config.butees, c.consigne));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&c.jog, 0U, 1U, 300));
    cycle();
    TEST_ASSERT_TRUE(c.mvt.traj.t_ms > 0.0f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, c.jog.v);
}

/* Jamais bloqué en MOUVEMENT ou ARRET_CONTROLE sans rien à faire avancer. */
static void test_mouvement_sans_rien_d_actif(void)
{
    maintien();
    c.machine.etat = ETAT_MOUVEMENT;
    cycle();
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, sortie.angles, N);

    c.machine.etat = ETAT_ARRET_CONTROLE;
    c.machine.defaut_en_attente = true;
    cycle();
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
}

/* MANUEL sans jog actif : le bras tient, l'homme mort finit par ramener en MAINTIEN. */
static void test_manuel_sans_jog(void)
{
    maintien();
    c.machine.etat = ETAT_MANUEL;
    c.machine.dernier_jog_ms = t_ms;
    cycle();
    TEST_ASSERT_EQUAL(ETAT_MANUEL, c.machine.etat);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, sortie.angles, N);
    (void)jusqu_a(ETAT_MAINTIEN);
}

/* Hors mouvement, rien ne reste actif. */
static void test_hors_mouvement_plus_rien_d_actif(void)
{
    maintien();
    c.mvt.actif = true;
    c.lecteur.actif = true;
    c.jog.actif = true;
    cycle();
    TEST_ASSERT_FALSE(c.mvt.actif);
    TEST_ASSERT_FALSE(c.lecteur.actif);
    TEST_ASSERT_FALSE(c.jog.actif);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, sortie.angles, N);
}

/* --- Défauts ----------------------------------------------------------------------------- */

/* Collision en mouvement : arrêt immédiat sur la position mesurée, couple réduit. */
static void test_defaut_arret_immediat(void)
{
    maintien();
    c.pince = 550;
    move_joints(cible);
    cycles(40U);
    const int16_t bloque[N] = {100, 650, -1200, 500, 120};
    memcpy(mes.angles, bloque, sizeof bloque);
    me_superviser(&c.machine, DEFAUT_COLLISION, t_ms);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_INT16_ARRAY(bloque, sortie.angles, N);
    TEST_ASSERT_EQUAL_INT16(550, sortie.pince); /* l'objet tenu n'est pas lâché */
    TEST_ASSERT_EQUAL_UINT8(DEFAUTS_COUPLE_REDUIT_POURCENT, sortie.couple_max);
    TEST_ASSERT_FALSE(c.mvt.actif);

    /* Ensuite, la position est tenue : la consigne ne suit plus la mesure. */
    mes.angles[0] = 140;
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_INT16(100, sortie.angles[0]);

    /* Acquitté : MAINTIEN, couple plein. */
    TEST_ASSERT_EQUAL(STATUT_OK, me_acquitter(&c.machine, 0U));
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_EQUAL_UINT8(CMD_COUPLE_PLEIN, sortie.couple_max);
    TEST_ASSERT_EQUAL_INT16(100, sortie.angles[0]);
}

/* Servo muet : arrêt immédiat aussi, mais couple plein. */
static void test_defaut_servo_muet(void)
{
    maintien();
    move_joints(cible);
    cycles(40U);
    mes.angles[4] = 77;
    me_superviser(&c.machine, DEFAUT_SERVO_MUET, t_ms);
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_INT16_ARRAY(mes.angles, sortie.angles, N);
    TEST_ASSERT_EQUAL_UINT8(CMD_COUPLE_PLEIN, sortie.couple_max);
}

/* Surchauffe en mouvement : décélération, puis DEFAUT là où le bras s'est arrêté. */
static void test_defaut_arret_controle(void)
{
    maintien();
    move_joints(cible);
    cycles(40U);
    me_superviser(&c.machine, DEFAUT_SURCHAUFFE, t_ms);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    mes.angles[0] = -500; /* mesure éloignée : la consigne ne doit pas la suivre */
    unsigned n = 0U;
    while (c.machine.etat != ETAT_DEFAUT)
    {
        cmd_cycle(&cmd, &c, &mes, &sortie);
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    TEST_ASSERT_TRUE(n > 5U);
    int16_t arret[N];
    memcpy(arret, sortie.angles, sizeof arret);
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_INT16_ARRAY(arret, sortie.angles, N);
    TEST_ASSERT_TRUE(sortie.angles[0] > 0);
    TEST_ASSERT_EQUAL_UINT8(CMD_COUPLE_PLEIN, sortie.couple_max);
}

/* Surchauffe à l'arrêt : DEFAUT tout de suite, position tenue (pas d'arrêt immédiat). */
static void test_defaut_surchauffe_a_l_arret(void)
{
    maintien();
    mes.angles[0] = 30;
    me_superviser(&c.machine, DEFAUT_SURCHAUFFE, t_ms);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, sortie.angles, N);
}

/* Arrêt d'urgence : couple coupé, la consigne suit la mesure. */
static void test_arret_d_urgence(void)
{
    maintien();
    me_superviser(&c.machine, DEFAUT_ARRET_URGENCE, t_ms);
    cmd_cycle(&cmd, &c, &mes, &sortie);
    mes.angles[1] = 400; /* le bras tombe */
    mes.pince = 0;
    cmd_cycle(&cmd, &c, &mes, &sortie);
    TEST_ASSERT_FALSE(sortie.couple);
    TEST_ASSERT_EQUAL_INT16_ARRAY(mes.angles, sortie.angles, N);
    TEST_ASSERT_EQUAL_INT16(0, sortie.pince);
}

static void test_pointeurs_nuls(void)
{
    cmd_init(NULL);
    memset(&sortie, 0x5A, sizeof sortie);
    cmd_cycle(NULL, &c, &mes, &sortie);
    cmd_cycle(&cmd, NULL, &mes, &sortie);
    cmd_cycle(&cmd, &c, NULL, &sortie);
    cmd_cycle(&cmd, &c, &mes, NULL);
    TEST_ASSERT_EQUAL_HEX8(0x5A, ((const uint8_t *)&sortie)[0]);
    TEST_ASSERT_EQUAL(ETAT_RELACHE, c.machine.etat);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_relache_la_consigne_suit_la_mesure);
    RUN_TEST(test_maintien_tient_la_consigne);
    RUN_TEST(test_ecart_de_suivi);
    RUN_TEST(test_move_joints_jusqu_au_maintien);
    RUN_TEST(test_stop_pendant_un_mouvement);
    RUN_TEST(test_jog_puis_homme_mort);
    RUN_TEST(test_rejeu_de_sequence);
    RUN_TEST(test_rejeu_avec_les_params);
    RUN_TEST(test_un_seul_mouvement_avance);
    RUN_TEST(test_mouvement_sans_rien_d_actif);
    RUN_TEST(test_manuel_sans_jog);
    RUN_TEST(test_hors_mouvement_plus_rien_d_actif);
    RUN_TEST(test_defaut_arret_immediat);
    RUN_TEST(test_defaut_servo_muet);
    RUN_TEST(test_defaut_arret_controle);
    RUN_TEST(test_defaut_surchauffe_a_l_arret);
    RUN_TEST(test_arret_d_urgence);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
