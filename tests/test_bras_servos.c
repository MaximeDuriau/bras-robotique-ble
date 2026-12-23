/**
 * @file test_bras_servos.c
 * @brief Tests de firmware/ra4e2/taches/bras_servos avec six faux servos (doc 07 § 5.2 et § 6).
 */
#include <string.h>

#include "bras_servos.h"
#include "fake_servos.h"
#include "sts3215_registres.h"
#include "unity.h"

#define TOUS SERVO_BUS_ALL_MASK
#define BANC 0x06U

static fake_servos_t fake;
static bras_servos_t bras;
static cmd_mesures_t mes;
static cmd_sortie_t sortie;
static uint8_t trouves;

static bsv_config_t configuration(uint8_t presents)
{
    const bsv_config_t c = {.io = fake_servos_io(&fake),
                            .delai_us = 1000U,
                            .presents = presents,
                            .sens = {SERVO_SENS_DIRECT, SERVO_SENS_INVERSE, SERVO_SENS_DIRECT, SERVO_SENS_DIRECT,
                                     SERVO_SENS_DIRECT},
                            .pince = {2048U, 3072U},
                            .calibre = true,
                            .repos = {0, 700, -1300, 600, 0}};
    return c;
}

static bool demarrer(uint8_t presents)
{
    const bsv_config_t c = configuration(presents);
    return bsv_demarrer(&bras, &c, &trouves);
}

/* Un cycle de 10 ms. Couple coupé, la consigne suit la mesure, comme dans cmd_cycle(). */
static void cycle(bool couple)
{
    bsv_lire(&bras, &mes);
    if (!couple)
    {
        memcpy(sortie.angles, mes.angles, sizeof sortie.angles);
        sortie.pince = mes.pince;
    }
    sortie.couple = couple;
    bsv_appliquer(&bras, &sortie);
    bsv_diagnostiquer(&bras);
}

static uint8_t couple_servo(uint8_t id)
{
    return fake.memoire[id - 1U][STS_REG_TORQUE_ENABLE];
}

static uint16_t position(uint8_t id)
{
    return fake_servos_u16(&fake, id, STS_REG_PRESENT_POSITION);
}

void setUp(void)
{
    fake_servos_init(&fake);
    memset(&sortie, 0, sizeof sortie);
    sortie.couple_max = 100U;
    sortie.couple_max_pince = 50U;
}

void tearDown(void)
{
    TEST_ASSERT_EQUAL_MESSAGE(0U, fake.ecritures_eeprom, "l'EEPROM ne doit jamais être écrite");
}

/* --- Démarrage ----------------------------------------------------------------- */

static void test_demarrage(void)
{
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        fake.memoire[id - 1U][STS_REG_TORQUE_ENABLE] = 1U; /* la carte vient de redémarrer, pas les servos */
        fake.memoire[id - 1U][STS_REG_ACCELERATION] = 50U;
    }
    TEST_ASSERT_TRUE(demarrer(TOUS));
    TEST_ASSERT_EQUAL_HEX8(TOUS, trouves);
    TEST_ASSERT_TRUE(bsv_pret(&bras));
    TEST_ASSERT_FALSE(bras.bus.cfg.echo);
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        TEST_ASSERT_EQUAL(0U, couple_servo(id));
        TEST_ASSERT_EQUAL(0U, fake.memoire[id - 1U][STS_REG_ACCELERATION]);
    }
}

static void test_demarrage_avec_echo(void)
{
    fake.echo = true;
    TEST_ASSERT_TRUE(demarrer(TOUS));
    TEST_ASSERT_TRUE(bras.bus.cfg.echo);
    TEST_ASSERT_TRUE(bsv_pret(&bras));
}

static void test_demarrage_servo_absent(void)
{
    fake.branches = (uint8_t)(TOUS & (uint8_t)~SERVO_BUS_BIT(4U));
    TEST_ASSERT_FALSE(demarrer(TOUS));
    TEST_ASSERT_EQUAL_HEX8(fake.branches, trouves);
    TEST_ASSERT_FALSE(bsv_pret(&bras));

    /* Même si le couple est demandé, il reste coupé partout. */
    for (int i = 0; i < 5; i++)
    {
        cycle(true);
    }
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        TEST_ASSERT_EQUAL(0U, couple_servo(id));
    }
    sup_mesures_t sup;
    bsv_diagnostic(&bras, &sup);
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(4U), sup.servos_muets);
}

static void test_arguments_invalides(void)
{
    bsv_config_t c = configuration(TOUS);
    TEST_ASSERT_FALSE(bsv_demarrer(NULL, &c, &trouves));
    TEST_ASSERT_FALSE(bsv_demarrer(&bras, NULL, &trouves));
    TEST_ASSERT_FALSE(bsv_demarrer(&bras, &c, NULL));
    c.presents = 0x40U;
    TEST_ASSERT_FALSE(bsv_demarrer(&bras, &c, &trouves));
    bsv_lire(NULL, &mes);
    bsv_lire(&bras, NULL);
    bsv_appliquer(NULL, &sortie);
    bsv_appliquer(&bras, NULL);
    bsv_diagnostiquer(NULL);
    bsv_diagnostic(NULL, NULL);
    TEST_ASSERT_FALSE(bsv_pret(NULL));
    TEST_ASSERT_EQUAL(0U, fake.emissions);
}

/* --- Positions ----------------------------------------------------------------- */

static void test_lecture(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    fake_servos_ecrire_u16(&fake, 1U, STS_REG_PRESENT_POSITION, 3072U); /* +90° */
    fake_servos_ecrire_u16(&fake, 2U, STS_REG_PRESENT_POSITION, 3072U); /* monté à l'envers : -90° */
    fake_servos_ecrire_u16(&fake, 6U, STS_REG_PRESENT_POSITION, 2560U); /* pince à moitié */
    bsv_lire(&bras, &mes);
    TEST_ASSERT_EQUAL_INT16(900, mes.angles[0]);
    TEST_ASSERT_EQUAL_INT16(-900, mes.angles[1]);
    TEST_ASSERT_EQUAL_INT16(0, mes.angles[2]);
    TEST_ASSERT_EQUAL_INT16(500, mes.pince);
}

static void test_position_impossible_ou_perdue(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    fake_servos_ecrire_u16(&fake, 1U, STS_REG_PRESENT_POSITION, 3072U);
    bsv_lire(&bras, &mes);
    fake_servos_ecrire_u16(&fake, 1U, STS_REG_PRESENT_POSITION, 0x8005U);
    bsv_lire(&bras, &mes);
    TEST_ASSERT_EQUAL_INT16(900, mes.angles[0]);
    TEST_ASSERT_EQUAL(1U, bras.hors_plage);
    fake.perdre = 1U;
    bsv_lire(&bras, &mes);
    TEST_ASSERT_EQUAL_INT16(900, mes.angles[0]);
}

/* --- Couple -------------------------------------------------------------------- */

/* ES-08 : le couple arrive sans que rien ne bouge, puis les servos suivent la consigne. */
static void test_couple_sans_saut(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        fake_servos_ecrire_u16(&fake, id, STS_REG_PRESENT_POSITION, (uint16_t)(2100U + (50U * id)));
    }
    cycle(false);
    cycle(true);
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        TEST_ASSERT_EQUAL(1U, couple_servo(id));
        TEST_ASSERT_EQUAL_UINT16(2100U + (50U * id), position(id));
    }
    sortie.angles[0] = 900;
    sortie.angles[1] = 900;
    sortie.pince = 1000;
    cycle(true);
    TEST_ASSERT_EQUAL_UINT16(3072U, position(1U));
    TEST_ASSERT_EQUAL_UINT16(1024U, position(2U));
    TEST_ASSERT_EQUAL_UINT16(3072U, position(6U));
    TEST_ASSERT_EQUAL_UINT16(0U, fake_servos_u16(&fake, 1U, STS_REG_GOAL_VELOCITY));
}

static void test_limites_de_couple(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    cycle(true);
    TEST_ASSERT_EQUAL_UINT16(1000U, fake_servos_u16(&fake, 1U, STS_REG_TORQUE_LIMIT));
    TEST_ASSERT_EQUAL_UINT16(1000U, fake_servos_u16(&fake, 5U, STS_REG_TORQUE_LIMIT));
    TEST_ASSERT_EQUAL_UINT16(500U, fake_servos_u16(&fake, 6U, STS_REG_TORQUE_LIMIT));
    sortie.couple_max = 30U;
    cycle(true);
    TEST_ASSERT_EQUAL_UINT16(300U, fake_servos_u16(&fake, 3U, STS_REG_TORQUE_LIMIT));
}

/* SYNC_WRITE n'est pas acquitté : l'ordre de couper est répété. */
static void test_couper_malgre_une_trame_perdue(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    cycle(true);
    sortie.couple = false;
    fake.perdre = 1U;
    bsv_appliquer(&bras, &sortie);
    TEST_ASSERT_EQUAL(1U, couple_servo(1U));
    cycle(false);
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        TEST_ASSERT_EQUAL(0U, couple_servo(id));
    }
}

static void test_pas_de_couple_sans_calibrage(void)
{
    bsv_config_t c = configuration(TOUS);
    c.calibre = false;
    TEST_ASSERT_TRUE(bsv_demarrer(&bras, &c, &trouves));
    TEST_ASSERT_FALSE(bsv_pret(&bras));
    cycle(false);
    cycle(true);
    cycle(true);
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        TEST_ASSERT_EQUAL(0U, couple_servo(id));
    }
}

/* Un WRITE perdu est refait au cycle suivant ; en attendant, ce servo ne suit pas la consigne. */
static void test_allumage_reessaye(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    bsv_lire(&bras, &mes);
    sortie.couple = true;
    sortie.angles[0] = 0;
    fake.perdre = 2U; /* les consignes et le WRITE du servo 1 */
    bsv_appliquer(&bras, &sortie);
    TEST_ASSERT_EQUAL(0U, couple_servo(1U));
    TEST_ASSERT_EQUAL(1U, couple_servo(2U));
    TEST_ASSERT_EQUAL_HEX8(TOUS & 0xFEU, bras.couple);
    sortie.angles[0] = 100;
    cycle(true);
    TEST_ASSERT_EQUAL(1U, couple_servo(1U));
    TEST_ASSERT_EQUAL_UINT16(2048U, position(1U));
}

/* Un servo muet qui revient (alimentation coupée un instant) ne saute pas vers l'ancienne consigne. */
static void test_servo_revenu_ne_saute_pas(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    cycle(true);
    fake.branches = (uint8_t)(TOUS & (uint8_t)~SERVO_BUS_BIT(3U));
    for (int i = 0; i < 4; i++)
    {
        cycle(true);
    }
    TEST_ASSERT_FALSE(bsv_pret(&bras));
    sortie.angles[2] = 900;
    fake_servos_redemarrer(&fake, 3U);
    fake_servos_ecrire_u16(&fake, 3U, STS_REG_PRESENT_POSITION, 1500U); /* tombé */
    for (int i = 0; i < 5; i++)
    {
        cycle(true);
    }
    TEST_ASSERT_EQUAL(0U, couple_servo(3U));
    TEST_ASSERT_EQUAL_UINT16(1500U, fake_servos_u16(&fake, 3U, STS_REG_GOAL_POSITION));
    TEST_ASSERT_EQUAL(1U, couple_servo(2U)); /* les autres tiennent */

    /* RELACHE puis MAINTIEN : rallumé, là où il est. */
    cycle(false);
    cycle(true);
    TEST_ASSERT_EQUAL(1U, couple_servo(3U));
    TEST_ASSERT_EQUAL_UINT16(1500U, position(3U));
}

/* Même revenu dès le cycle suivant, avec des essais d'allumage encore disponibles : pas rallumé tout seul. */
static void test_servo_vite_revenu_reste_eteint(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    cycle(true);
    fake.branches = (uint8_t)(TOUS & (uint8_t)~SERVO_BUS_BIT(3U));
    while (servo_bus_mute_mask(&bras.bus) == 0U)
    {
        bsv_lire(&bras, &mes);
    }
    bsv_appliquer(&bras, &sortie);
    fake_servos_redemarrer(&fake, 3U);
    cycle(true);
    cycle(true);
    TEST_ASSERT_EQUAL(0U, couple_servo(3U));
}

static void test_consigne_impossible(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    cycle(true);
    sortie.angles[0] = 1800; /* 4096 pas : n'existe pas */
    cycle(true);
    TEST_ASSERT_EQUAL_UINT16(2048U, position(1U));
    TEST_ASSERT_EQUAL(1U, bras.hors_plage);
}

/* --- Banc de deux servos ------------------------------------------------------- */

static void test_banc(void)
{
    fake.branches = BANC;
    TEST_ASSERT_TRUE(demarrer(BANC));
    TEST_ASSERT_TRUE(bsv_pret(&bras));
    bsv_lire(&bras, &mes);
    TEST_ASSERT_EQUAL_INT16(600, mes.angles[3]); /* absent : le repos */
    cycle(false);
    cycle(true);
    sortie.angles[3] = 250;
    sortie.pince = 400;
    sortie.angles[1] = 100;
    cycle(true);
    bsv_lire(&bras, &mes);
    TEST_ASSERT_EQUAL_INT16(250, mes.angles[3]); /* absent : suit sans écart */
    TEST_ASSERT_EQUAL_INT16(400, mes.pince);
    TEST_ASSERT_EQUAL_INT16(100, mes.angles[1]);

    sup_mesures_t sup;
    bsv_diagnostic(&bras, &sup);
    TEST_ASSERT_EQUAL_HEX8(0U, sup.servos_muets);
}

/* --- Diagnostic ---------------------------------------------------------------- */

static void test_diagnostic(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    sup_mesures_t sup;
    memset(&sup, 0, sizeof sup);
    sup.ecart[0] = 77U;
    bsv_diagnostic(&bras, &sup);
    TEST_ASSERT_EQUAL_UINT16(0U, sup.tension_mv); /* rien lu : inconnue */

    fake_servos_ecrire_u16(&fake, 2U, STS_REG_PRESENT_LOAD, 455U);
    fake_servos_ecrire_u16(&fake, 3U, STS_REG_PRESENT_LOAD, 0x0400U | 800U); /* dans l'autre sens */
    fake.memoire[4][STS_REG_PRESENT_TEMPERATURE] = 61U;
    fake.memoire[3][STS_REG_PRESENT_VOLTAGE] = 59U;
    fake.erreur[1] = 0x20U;
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        bsv_diagnostiquer(&bras);
        TEST_ASSERT_EQUAL(id, fake.derniere_lecture);
    }
    bsv_diagnostiquer(&bras);
    TEST_ASSERT_EQUAL(1U, fake.derniere_lecture);
    bsv_diagnostic(&bras, &sup);
    TEST_ASSERT_EQUAL(45U, sup.charge[1]);
    TEST_ASSERT_EQUAL(80U, sup.charge[2]);
    TEST_ASSERT_EQUAL(61U, sup.temperature[4]);
    TEST_ASSERT_EQUAL_UINT16(5900U, sup.tension_mv);
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(2U), sup.servos_en_erreur);
    TEST_ASSERT_EQUAL_UINT16(77U, sup.ecart[0]);

    /* Le servo 4 devient muet : sa vieille tension ne compte plus. */
    fake.branches = (uint8_t)(TOUS & (uint8_t)~SERVO_BUS_BIT(4U));
    for (int i = 0; i < 3; i++)
    {
        bsv_lire(&bras, &mes);
    }
    bsv_diagnostic(&bras, &sup);
    TEST_ASSERT_EQUAL_UINT16(7400U, sup.tension_mv);
}

static void test_servos_qui_repondent(void)
{
    TEST_ASSERT_FALSE(bsv_repondent(NULL));
    TEST_ASSERT_TRUE(demarrer(TOUS));
    TEST_ASSERT_TRUE(bsv_repondent(&bras));
    memset(bras.bus.stats, 0, sizeof bras.bus.stats); /* aucun échange : rien ne prouve qu'ils sont alimentés */
    TEST_ASSERT_FALSE(bsv_repondent(&bras));
    fake.branches = 0U;
    TEST_ASSERT_FALSE(demarrer(BANC));
    TEST_ASSERT_FALSE(bsv_repondent(&bras));
    fake.branches = 0x01U; /* le servo 1 est alimenté, mais il n'est pas dans la configuration */
    (void)servo_bus_ping(&bras.bus, 1U);
    TEST_ASSERT_FALSE(bsv_repondent(&bras));
    fake.branches = 0x04U; /* un seul suffit */
    bsv_lire(&bras, &mes);
    TEST_ASSERT_TRUE(bsv_repondent(&bras));
    fake.branches = 0U;
    bsv_lire(&bras, &mes); /* un seul silence suffit pour ne plus l'affirmer */
    TEST_ASSERT_FALSE(bsv_repondent(&bras));
}

static void test_diagnostic_du_banc(void)
{
    fake.branches = BANC;
    TEST_ASSERT_TRUE(demarrer(BANC));
    bsv_diagnostiquer(&bras);
    TEST_ASSERT_EQUAL(2U, fake.derniere_lecture);
    bsv_diagnostiquer(&bras);
    TEST_ASSERT_EQUAL(3U, fake.derniere_lecture);
    bsv_diagnostiquer(&bras);
    TEST_ASSERT_EQUAL(2U, fake.derniere_lecture);
}

/* Doc 07 § 6 : octets d'un cycle établi, à 10 us chacun. Sous 3 ms avec les délais des servos (EP-03). */
static void test_budget_du_bus(void)
{
    TEST_ASSERT_TRUE(demarrer(TOUS));
    cycle(false);
    cycle(true);
    fake.octets = 0U;
    cycle(true);
    TEST_ASSERT_EQUAL(14U + 48U + 62U + 8U + 17U, fake.octets);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_demarrage);
    RUN_TEST(test_demarrage_avec_echo);
    RUN_TEST(test_demarrage_servo_absent);
    RUN_TEST(test_arguments_invalides);
    RUN_TEST(test_lecture);
    RUN_TEST(test_position_impossible_ou_perdue);
    RUN_TEST(test_couple_sans_saut);
    RUN_TEST(test_limites_de_couple);
    RUN_TEST(test_couper_malgre_une_trame_perdue);
    RUN_TEST(test_pas_de_couple_sans_calibrage);
    RUN_TEST(test_allumage_reessaye);
    RUN_TEST(test_servo_revenu_ne_saute_pas);
    RUN_TEST(test_servo_vite_revenu_reste_eteint);
    RUN_TEST(test_consigne_impossible);
    RUN_TEST(test_banc);
    RUN_TEST(test_diagnostic);
    RUN_TEST(test_diagnostic_du_banc);
    RUN_TEST(test_servos_qui_repondent);
    RUN_TEST(test_budget_du_bus);
    return UNITY_END();
}
