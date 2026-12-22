/**
 * @file test_supervision.c
 * @brief Tests de firmware/ra4e2/taches/supervision (cycle de 20 ms, doc 02 § 5 et § 6, ES-09).
 */
#include <string.h>

#include "commande.h"
#include "supervision.h"
#include "unity.h"

#define N CMD_NB_ARTICULATIONS

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const int16_t repos[N] = {0, 700, -1300, 600, 0};
static const int16_t cible[N] = {300, 500, -900, 200, 450};
/* seuil_ecart 10°, seuil_charge 80 %, seuil_temperature 55 °C */
static const msg_params_t PARAMS = {600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};

static controleur_t c;
static supervision_t sup;
static sup_mesures_t mes;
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
    sup_init(&sup);
    memset(&mes, 0, sizeof mes);
    memset(mes.temperature, 35, sizeof mes.temperature);
    memset(mes.charge, 20, sizeof mes.charge);
    mes.tension_mv = 7400U;
    t_ms = 1000U;
}

void tearDown(void) {}

static void maintien(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&c.machine, 2U, true));
}

static bool cycle(void)
{
    t_ms += SUP_PERIODE_MS;
    return sup_cycle(&sup, &c, &mes, t_ms);
}

/* Cycles pendant `duree_ms` ; rend true si l'état a quitté `etat` en route. */
static bool quitte_pendant(etat_t etat, uint32_t duree_ms)
{
    for (uint32_t t = 0U; t < duree_ms; t += SUP_PERIODE_MS)
    {
        (void)cycle();
        if (c.machine.etat != etat)
        {
            return true;
        }
    }
    return false;
}

/* --- Rien d'anormal ---------------------------------------------------------------------- */

static void test_sans_defaut_rien_ne_change(void)
{
    maintien();
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_MAINTIEN, 1000U));
    TEST_ASSERT_EQUAL_HEX16(0U, c.defauts.causes);
    TEST_ASSERT_EQUAL_HEX16(0U, c.machine.defauts);
}

/* --- Watchdog (ES-09) -------------------------------------------------------------------- */

static void test_watchdog_attend_toutes_les_taches(void)
{
    TEST_ASSERT_FALSE(cycle()); /* aucune tâche signalée */
    sup_signaler_vivante(&sup, SUP_TACHE_COMMANDE);
    TEST_ASSERT_FALSE(cycle());
    sup_signaler_vivante(&sup, (uint8_t)(SUP_TACHE_LIAISON | 0x80U)); /* un bit inconnu ne compte pas */
    TEST_ASSERT_FALSE(cycle());
    sup_signaler_vivante(&sup, SUP_TACHE_MESURES);
    TEST_ASSERT_TRUE(cycle());

    /* Rafraîchi : il faut de nouveau toutes les tâches. */
    TEST_ASSERT_FALSE(cycle());
    sup_signaler_vivante(&sup, (uint8_t)(SUP_TACHE_COMMANDE | SUP_TACHE_MESURES));
    TEST_ASSERT_FALSE(cycle());
    sup_signaler_vivante(&sup, SUP_TACHE_LIAISON);
    TEST_ASSERT_TRUE(cycle());
}

/* Tâches à 10 ms, 20 ms et 50 ms : le watchdog est rafraîchi au moins toutes les 60 ms. */
static void test_watchdog_rythme_normal(void)
{
    uint32_t dernier = t_ms;
    uint32_t plus_long = 0U;
    for (uint32_t t = 0U; t < 2000U; t += SUP_PERIODE_MS)
    {
        sup_signaler_vivante(&sup, (uint8_t)(SUP_TACHE_COMMANDE | SUP_TACHE_MESURES));
        if ((t % 50U) < SUP_PERIODE_MS)
        {
            sup_signaler_vivante(&sup, SUP_TACHE_LIAISON);
        }
        if (cycle())
        {
            plus_long = ((t_ms - dernier) > plus_long) ? (t_ms - dernier) : plus_long;
            dernier = t_ms;
        }
    }
    TEST_ASSERT_TRUE(plus_long > 0U);
    TEST_ASSERT_TRUE(plus_long <= 60U);
}

/* --- Défauts ----------------------------------------------------------------------------- */

/* Écart de suivi > 10° pendant 100 ms : collision, arrêt immédiat. */
static void test_collision(void)
{
    maintien();
    mes.ecart[2] = 101U;
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_MAINTIEN, 80U));
    TEST_ASSERT_TRUE(quitte_pendant(ETAT_MAINTIEN, 60U));
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_COLLISION, c.machine.defauts);
    TEST_ASSERT_BITS_HIGH(DEFAUT_COLLISION, c.defauts.causes); /* télémétrie : causes présentes */
}

/* Bras relâché : on le guide à la main, l'écart n'est pas une collision. */
static void test_pas_de_collision_couple_coupe(void)
{
    mes.ecart[0] = 900U;
    memset(mes.charge, 100, sizeof mes.charge);
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_RELACHE, 1000U));
}

/* Charge > 80 % pendant 200 ms sur une articulation ; la pince peut serrer fort. */
static void test_surcharge_sauf_la_pince(void)
{
    maintien();
    mes.charge[5] = 100U;
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_MAINTIEN, 1000U));
    mes.charge[4] = 81U;
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_MAINTIEN, 180U));
    TEST_ASSERT_TRUE(quitte_pendant(ETAT_MAINTIEN, 60U));
    TEST_ASSERT_BITS_HIGH(DEFAUT_SURCHARGE, c.machine.defauts);
}

/* La température de la pince compte aussi. */
static void test_surchauffe_de_la_pince(void)
{
    maintien();
    mes.temperature[5] = 56U;
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_SURCHAUFFE, c.machine.defauts);
}

static void test_surchauffe_d_une_articulation(void)
{
    maintien();
    mes.temperature[0] = 56U;
    (void)cycle();
    TEST_ASSERT_BITS_HIGH(DEFAUT_SURCHAUFFE, c.machine.defauts);
}

/* Sous-tension pendant un mouvement : arrêt contrôlé d'abord. */
static void test_sous_tension_en_mouvement(void)
{
    maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&c.machine, &c.config, SOURCE_CONSOLE, repos, cible, 0U, &c.mvt));
    mes.tension_mv = 5900U;
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    TEST_ASSERT_TRUE(c.machine.defaut_en_attente);
}

static void test_arret_d_urgence(void)
{
    maintien();
    mes.tension_mv = 0U;
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&c.machine));
    TEST_ASSERT_BITS_HIGH(DEFAUT_ARRET_URGENCE, c.machine.defauts);
}

static void test_servo_muet(void)
{
    maintien();
    mes.servos_muets = 0x20U;
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_SERVO_MUET, c.machine.defauts);
}

static void test_servo_en_erreur(void)
{
    maintien();
    mes.servos_en_erreur = 0x01U;
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_ERREUR_SERVO, c.machine.defauts);
}

/* Nouveaux seuils (SET_PARAMS) pris en compte. */
static void test_seuils_des_params(void)
{
    maintien();
    mes.temperature[2] = 50U;
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    const defauts_seuils_t bas = {100U, 80U, 45U};
    defauts_regler(&c.defauts, &bas);
    (void)cycle();
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, c.machine.etat);
}

/* --- Homme mort et liaison --------------------------------------------------------------- */

static void test_homme_mort(void)
{
    maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, me_jog(&c.machine, SOURCE_CONSOLE, t_ms));
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_MANUEL, 180U));
    TEST_ASSERT_TRUE(quitte_pendant(ETAT_MANUEL, 40U));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
}

/* Liaison muette 300 ms pendant un mouvement qu'elle a lancé : arrêt contrôlé (ES-02). */
static void test_liaison_perdue(void)
{
    maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&c.machine, &c.config, SOURCE_LIAISON, repos, cible, 0U, &c.mvt));
    c.liaison_active = true;
    c.derniere_trame_ms = t_ms;
    TEST_ASSERT_FALSE(quitte_pendant(ETAT_MOUVEMENT, 280U));
    TEST_ASSERT_TRUE(quitte_pendant(ETAT_MOUVEMENT, 40U));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    TEST_ASSERT_BITS_HIGH(DEFAUT_LIAISON_PERDUE, c.machine.defauts);
}

/* --- Avec le cycle de commande ----------------------------------------------------------- */

/* Bras bloqué pendant un mouvement : l'écart grandit, collision, arrêt sur la position mesurée. */
static void test_bras_bloque_de_bout_en_bout(void)
{
    commande_t cmd;
    cmd_mesures_t pos;
    cmd_sortie_t sortie;
    cmd_init(&cmd);
    memcpy(pos.angles, repos, sizeof pos.angles);
    pos.pince = 0;
    maintien();
    memcpy(c.consigne, repos, sizeof c.consigne);
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&c.machine, &c.config, SOURCE_CONSOLE, repos, cible, 0U, &c.mvt));

    unsigned n = 0U;
    while (c.machine.etat != ETAT_DEFAUT)
    {
        /* Deux cycles de commande par cycle de supervision ; le bras ne bouge pas. */
        cmd_cycle(&cmd, &c, &pos, &sortie);
        cmd_cycle(&cmd, &c, &pos, &sortie);
        memcpy(mes.ecart, sortie.ecart, sizeof mes.ecart);
        (void)cycle();
        TEST_ASSERT_TRUE(++n < 200U);
    }
    TEST_ASSERT_BITS_HIGH(DEFAUT_COLLISION, c.machine.defauts);
    cmd_cycle(&cmd, &c, &pos, &sortie);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, sortie.angles, N);
    TEST_ASSERT_EQUAL_UINT8(DEFAUTS_COUPLE_REDUIT_POURCENT, sortie.couple_max);
}

static void test_pointeurs_nuls(void)
{
    sup_init(NULL);
    sup_signaler_vivante(NULL, SUP_TACHES_SURVEILLEES);
    sup_signaler_vivante(&sup, SUP_TACHES_SURVEILLEES);
    TEST_ASSERT_FALSE(sup_cycle(NULL, &c, &mes, t_ms));
    TEST_ASSERT_FALSE(sup_cycle(&sup, NULL, &mes, t_ms));
    TEST_ASSERT_FALSE(sup_cycle(&sup, &c, NULL, t_ms));
    TEST_ASSERT_TRUE(cycle()); /* rien n'a été consommé */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sans_defaut_rien_ne_change);
    RUN_TEST(test_watchdog_attend_toutes_les_taches);
    RUN_TEST(test_watchdog_rythme_normal);
    RUN_TEST(test_collision);
    RUN_TEST(test_pas_de_collision_couple_coupe);
    RUN_TEST(test_surcharge_sauf_la_pince);
    RUN_TEST(test_surchauffe_de_la_pince);
    RUN_TEST(test_surchauffe_d_une_articulation);
    RUN_TEST(test_sous_tension_en_mouvement);
    RUN_TEST(test_arret_d_urgence);
    RUN_TEST(test_servo_muet);
    RUN_TEST(test_servo_en_erreur);
    RUN_TEST(test_seuils_des_params);
    RUN_TEST(test_homme_mort);
    RUN_TEST(test_liaison_perdue);
    RUN_TEST(test_bras_bloque_de_bout_en_bout);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
