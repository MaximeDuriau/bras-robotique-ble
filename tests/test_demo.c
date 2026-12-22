/**
 * @file test_demo.c
 * @brief Tests de firmware/ra4e2/demo : faux bras, scénario, et toute la chaîne au rythme des tâches.
 */
#include <stdio.h>
#include <string.h>

#include "bras_simule.h"
#include "scenario.h"
#include "unity.h"

#define N CMD_NB_ARTICULATIONS

static controleur_t c;
static commande_t cmd;
static supervision_t sup;
static bras_simule_t bras;
static scenario_t scn;
static cmd_sortie_t sortie;
static uint32_t t_ms;
static unsigned rafraichis;
static uint32_t visites; /* bit n : état n vu */

void setUp(void)
{
    disp_config_t cfg;
    bras_config(&cfg);
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&c, &cfg));
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&c.machine, 0U));
    cmd_init(&cmd);
    sup_init(&sup);
    bras_init(&bras);
    scn_init(&scn);
    memset(&sortie, 0, sizeof sortie);
    t_ms = 0U;
    rafraichis = 0U;
    visites = 0U;
}

void tearDown(void) {}

/* Une milliseconde de carte : les tâches dans l'ordre de leur priorité, comme app.c. */
static void ms(void)
{
    t_ms++;
    if ((t_ms % 10U) == 0U)
    {
        cmd_mesures_t m;
        bras_lire(&bras, &m);
        cmd_cycle(&cmd, &c, &m, &sortie);
        bras_appliquer(&bras, &sortie);
        sup_signaler_vivante(&sup, SUP_TACHE_COMMANDE);
    }
    if ((t_ms % SUP_PERIODE_MS) == 0U)
    {
        sup_mesures_t m;
        memcpy(m.ecart, sortie.ecart, sizeof m.ecart);
        bras_diagnostic(&bras, &m);
        rafraichis += sup_cycle(&sup, &c, &m, t_ms) ? 1U : 0U;
        sup_signaler_vivante(&sup, SUP_TACHE_MESURES);
    }
    if ((t_ms % SCN_PERIODE_MS) == 0U)
    {
        paquet_t p;
        disp_mesures_t m;
        disp_reponses_t r;
        memcpy(m.angles, bras.angles, sizeof m.angles);
        m.pince = bras.pince;
        m.alimentation_presente = true;
        scn_cycle(&scn, c.machine.etat, &p);
        bras.bloque = scn_bras_bloque(&scn);
        disp_traiter(&c, &p, &m, t_ms, &r);
        scn_reponses(&scn, &r);
        sup_signaler_vivante(&sup, SUP_TACHE_LIAISON);
    }
    visites |= 1UL << (unsigned)c.machine.etat;
}

/* --- Faux bras --------------------------------------------------------------------------- */

static void test_bras_vers_la_consigne(void)
{
    memcpy(sortie.angles, bras.angles, sizeof sortie.angles);
    sortie.angles[0] = 30;
    sortie.angles[1] = (int16_t)(bras.angles[1] - 30);
    sortie.pince = 50;
    const int16_t depart = bras.angles[1];

    bras_appliquer(&bras, &sortie); /* couple coupé : immobile */
    TEST_ASSERT_EQUAL_INT16(0, bras.angles[0]);

    sortie.couple = true;
    bras_appliquer(&bras, &sortie);
    TEST_ASSERT_EQUAL_INT16(BRAS_PAS_MAX, bras.angles[0]);
    TEST_ASSERT_EQUAL_INT16(depart - BRAS_PAS_MAX, bras.angles[1]);
    TEST_ASSERT_EQUAL_INT16(BRAS_PAS_PINCE_MAX, bras.pince);

    bras.bloque = true;
    bras_appliquer(&bras, &sortie);
    TEST_ASSERT_EQUAL_INT16(BRAS_PAS_MAX, bras.angles[0]);

    bras.bloque = false;
    for (int i = 0; i < 3; i++)
    {
        bras_appliquer(&bras, &sortie);
    }
    cmd_mesures_t m;
    bras_lire(&bras, &m);
    TEST_ASSERT_EQUAL_INT16_ARRAY(sortie.angles, m.angles, N);
    TEST_ASSERT_EQUAL_INT16(50, m.pince);
}

/* --- Toute la chaîne --------------------------------------------------------------------- */

/* Deux tours complets : tous les états attendus, aucun refus, watchdog toujours rafraîchi. */
static void test_deux_tours(void)
{
    while ((scn.tours < 2U) && (t_ms < 60000U))
    {
        ms();
    }
    TEST_ASSERT_EQUAL_UINT32(2U, scn.tours);
    TEST_ASSERT_EQUAL(SCN_ARTICULAIRE, scn.etape); /* le SET_MODE n'est envoyé qu'une fois */
    TEST_ASSERT_TRUE(c.client_connecte);
    TEST_ASSERT_EQUAL_UINT32(0U, scn.refus);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    TEST_ASSERT_EQUAL_HEX16(0U, c.machine.defauts);
    TEST_ASSERT_EQUAL_HEX32((1UL << ETAT_RELACHE) | (1UL << ETAT_MAINTIEN) | (1UL << ETAT_MOUVEMENT) |
                                (1UL << ETAT_DEFAUT),
                            visites);
    TEST_ASSERT_TRUE(rafraichis >= (t_ms / 60U) - 1U);
}

/* Chaque étape amène le bras au bon endroit. */
static void test_positions_des_etapes(void)
{
    static const int16_t cible[N] = {300, 500, -900, 200, 450};
    disp_config_t cfg;
    bras_config(&cfg);
    while ((scn.etape != SCN_LIGNE) && (t_ms < 60000U))
    {
        ms();
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible, bras.angles, N);

    cine_pose_t avant;
    cine_pose_t apres;
    float q[N];
    for (unsigned j = 0U; j < N; j++)
    {
        q[j] = cine_rad(bras.angles[j]);
    }
    cine_directe(&CINE_GEOMETRIE_SO101, q, &avant);
    while ((scn.etape != SCN_HOME) && (t_ms < 60000U))
    {
        ms();
    }
    for (unsigned j = 0U; j < N; j++)
    {
        q[j] = cine_rad(bras.angles[j]);
    }
    cine_directe(&CINE_GEOMETRIE_SO101, q, &apres);
    char pose[120];
    (void)snprintf(pose, sizeof pose, "avant la ligne : %.1f %.1f %.1f tangage %.1f roulis %.1f", (double)avant.x,
                   (double)avant.y, (double)avant.z, (double)avant.tangage * 57.29578, (double)avant.roulis * 57.29578);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.0F, avant.x, apres.x, pose);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.0F, avant.y, apres.y, pose);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.0F, avant.z - 40.0F, apres.z, pose);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.02F, avant.tangage, apres.tangage, pose);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.02F, avant.roulis, apres.roulis, pose);

    while ((scn.etape != SCN_COLLISION) && (t_ms < 60000U))
    {
        ms();
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(cfg.repos, bras.angles, N);
}

/* Bras bloqué : collision détectée, et le bras n'a pas bougé. */
static void test_collision(void)
{
    while ((c.machine.etat != ETAT_DEFAUT) && (t_ms < 60000U))
    {
        ms();
    }
    disp_config_t cfg;
    bras_config(&cfg);
    TEST_ASSERT_EQUAL(SCN_COLLISION, scn.etape);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_COLLISION, c.machine.defauts);
    TEST_ASSERT_EQUAL_INT16_ARRAY(cfg.repos, bras.angles, N);
}

/* Un défaut imprévu (hors collision) : le scénario n'avance plus. */
static void test_defaut_imprevu(void)
{
    paquet_t p;
    scn.etape = SCN_HOME;
    scn.envoyee = true;
    for (int i = 0; i < 100; i++)
    {
        scn_cycle(&scn, ETAT_DEFAUT, &p);
        TEST_ASSERT_EQUAL_HEX8(MSG_HEARTBEAT, p.type);
    }
    TEST_ASSERT_EQUAL(SCN_HOME, scn.etape);
}

static void test_refus_comptes(void)
{
    paquet_t p;
    disp_mesures_t m;
    disp_reponses_t r;
    memset(&m, 0, sizeof m);
    scn.etape = SCN_HOME; /* refusé en RELACHE */
    scn_cycle(&scn, c.machine.etat, &p);
    disp_traiter(&c, &p, &m, 0U, &r);
    scn_reponses(&scn, &r);
    TEST_ASSERT_EQUAL_UINT32(1U, scn.refus);
}

/* Doc 03 § 4 : HEARTBEAT a son propre compteur, sinon une commande peut passer pour un doublon. */
static void test_seq_separes(void)
{
    paquet_t p;
    scn_cycle(&scn, ETAT_RELACHE, &p);
    TEST_ASSERT_EQUAL_HEX8(MSG_SET_MODE, p.type);
    TEST_ASSERT_EQUAL_UINT8(0U, p.seq);
    for (unsigned i = 0U; i < 255U; i++) /* avec un compteur commun, la suite retomberait sur 0 */
    {
        scn_battement(&scn, &p);
        TEST_ASSERT_EQUAL_HEX8(MSG_HEARTBEAT, p.type);
        TEST_ASSERT_EQUAL_UINT8(i, p.seq);
        TEST_ASSERT_EQUAL_HEX8(0x01U, p.payload[0]);
    }
    scn_relancer(&scn);
    scn_cycle(&scn, ETAT_RELACHE, &p);
    TEST_ASSERT_EQUAL_HEX8(MSG_SET_MODE, p.type); /* depuis le début, tout de suite */
    TEST_ASSERT_EQUAL_UINT8(1U, p.seq);
}

/* Arrêté puis relancé au milieu d'une étape : il refait des tours, et les compteurs continuent. */
static void test_relancer(void)
{
    while ((scn.etape != SCN_LIGNE) && (t_ms < 60000U))
    {
        ms();
    }
    while (!scn.envoyee && (t_ms < 60000U))
    {
        ms();
    }
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&c.machine));
    while ((c.machine.etat != ETAT_MAINTIEN) && (t_ms < 60000U))
    {
        ms();
    }
    scn_relancer(&scn);
    TEST_ASSERT_EQUAL(SCN_MAINTIEN, scn.etape);
    const uint32_t tours = scn.tours;
    while ((scn.tours == tours) && (t_ms < 60000U))
    {
        ms();
    }
    TEST_ASSERT_EQUAL_UINT32(tours + 1U, scn.tours);
    TEST_ASSERT_EQUAL_UINT32(0U, scn.refus);
}

static void test_pointeurs_nuls(void)
{
    cmd_mesures_t mes;
    sup_mesures_t diag;
    paquet_t p;
    bras_config(NULL);
    bras_init(NULL);
    bras_lire(NULL, &mes);
    bras_lire(&bras, NULL);
    bras_appliquer(NULL, &sortie);
    bras_appliquer(&bras, NULL);
    bras_diagnostic(NULL, &diag);
    bras_diagnostic(&bras, NULL);
    scn_init(NULL);
    scn_relancer(NULL);
    scn_battement(NULL, &p);
    scn_battement(&scn, NULL);
    TEST_ASSERT_EQUAL_UINT8(0U, scn.seq_battement);
    scn_cycle(NULL, ETAT_INIT, &p);
    scn_cycle(&scn, ETAT_INIT, NULL);
    scn_reponses(NULL, NULL);
    scn_reponses(&scn, NULL);
    TEST_ASSERT_FALSE(scn_bras_bloque(NULL));
    TEST_ASSERT_EQUAL_UINT8(0U, scn.seq);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bras_vers_la_consigne);
    RUN_TEST(test_deux_tours);
    RUN_TEST(test_positions_des_etapes);
    RUN_TEST(test_collision);
    RUN_TEST(test_defaut_imprevu);
    RUN_TEST(test_refus_comptes);
    RUN_TEST(test_seq_separes);
    RUN_TEST(test_relancer);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
