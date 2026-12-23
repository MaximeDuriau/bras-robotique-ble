/**
 * @file test_tension.c
 * @brief Tests de firmware/ra4e2/safety/tension (ES-10, doc 05 § 5).
 */
#include "defauts.h"
#include "tension.h"
#include "unity.h"

static tension_t t;

/* Mesure brute pour une tension des servos en mV. */
static uint16_t brut(uint32_t mv)
{
    return (uint16_t)(((mv * TENSION_BRUT_MAX) + (TENSION_PLEINE_MV / 2U)) / TENSION_PLEINE_MV);
}

static uint16_t ajouter(uint32_t mv)
{
    tension_ajouter(&t, brut(mv));
    return tension_filtree(&t);
}

void setUp(void)
{
    tension_init(&t);
}

void tearDown(void) {}

static void test_conversion(void)
{
    TEST_ASSERT_EQUAL_UINT16(0U, tension_convertir(0U));
    TEST_ASSERT_EQUAL_UINT16(13300U, tension_convertir(4095U));
    TEST_ASSERT_EQUAL_UINT16(13300U, tension_convertir(65535U)); /* jamais plus */
    /* 7,4 V : 1,836 V sur A0, soit 2278 (calcul à la main avec 10 k / 3,3 k). */
    TEST_ASSERT_UINT16_WITHIN(4U, 7400U, tension_convertir(2278U));
    TEST_ASSERT_UINT16_WITHIN(4U, 2200U, tension_convertir(677U));
    /* Un pas de l'ADC vaut 3,2 mV : l'aller-retour ne perd rien de plus. */
    for (uint32_t mv = 0U; mv <= TENSION_PLEINE_MV; mv += 50U)
    {
        TEST_ASSERT_UINT16_WITHIN(2U, mv, tension_convertir(brut(mv)));
    }
}

static void test_sans_mesure(void)
{
    TEST_ASSERT_EQUAL_UINT16(0U, tension_filtree(&t));
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, ajouter(7400U)); /* utilisable dès la première */
    TEST_ASSERT_UINT16_WITHIN(2U, 7300U, ajouter(7300U));
}

static void test_mediane(void)
{
    static const uint16_t ORDRES[6][3] = {{7000U, 7200U, 7400U}, {7000U, 7400U, 7200U}, {7200U, 7000U, 7400U},
                                          {7200U, 7400U, 7000U}, {7400U, 7000U, 7200U}, {7400U, 7200U, 7000U}};
    for (uint32_t i = 0U; i < 6U; i++)
    {
        tension_init(&t);
        (void)ajouter(ORDRES[i][0]);
        (void)ajouter(ORDRES[i][1]);
        TEST_ASSERT_UINT16_WITHIN(2U, 7200U, ajouter(ORDRES[i][2]));
    }
}

/* Une mesure fausse isolée ne déclenche rien ; une vraie coupure est vue à la deuxième. */
static void test_parasite_et_coupure(void)
{
    for (int i = 0; i < 5; i++)
    {
        (void)ajouter(7400U);
    }
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, ajouter(0U));
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, ajouter(7400U));
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, ajouter(7400U));
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, ajouter(0U));
    TEST_ASSERT_EQUAL_UINT16(0U, ajouter(0U));
}

static void test_echecs_de_l_adc(void)
{
    for (int i = 0; i < 3; i++)
    {
        (void)ajouter(7400U);
    }
    tension_echec(&t);
    tension_echec(&t);
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, tension_filtree(&t));
    (void)ajouter(7400U); /* le compte des échecs de suite repart de 0 */
    tension_echec(&t);
    tension_echec(&t);
    TEST_ASSERT_UINT16_WITHIN(2U, 7400U, tension_filtree(&t));
    tension_echec(&t);
    TEST_ASSERT_EQUAL_UINT16(0U, tension_filtree(&t));
    for (int i = 0; i < 300; i++)
    {
        tension_echec(&t);
        TEST_ASSERT_EQUAL_UINT16(0U, tension_filtree(&t));
    }
    TEST_ASSERT_EQUAL_UINT32(305U, t.echecs_total);
    TEST_ASSERT_UINT16_WITHIN(2U, 3000U, ajouter(3000U)); /* les 7,4 V d'avant sont oubliés */
}

static void test_recoupement(void)
{
    /* Aucun servo ne répond : la mesure seule. */
    TEST_ASSERT_EQUAL_UINT16(0U, tension_recouper(0U, 7400U, false));
    TEST_ASSERT_EQUAL_UINT16(7400U, tension_recouper(7400U, 0U, false));
    /* Les servos répondent : la plus basse des deux. */
    TEST_ASSERT_EQUAL_UINT16(7100U, tension_recouper(7400U, 7100U, true));
    TEST_ASSERT_EQUAL_UINT16(7000U, tension_recouper(7000U, 7100U, true));
    TEST_ASSERT_EQUAL_UINT16(7000U, tension_recouper(7000U, 0U, true));
}

/* Fil de A0 débranché, servos alimentés : arrêt contrôlé, mais jamais le couple coupé. */
static void test_fil_debranche_ne_fait_pas_tomber_le_bras(void)
{
    defauts_t d;
    const defauts_seuils_t seuils = {100U, 80U, 55U};
    defauts_mesures_t m = {.couple_actif = true, .temperature_max = 30U};
    defauts_init(&d, &seuils);
    m.tension_mv = tension_recouper(0U, 7400U, true);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SOUS_TENSION, defauts_evaluer(&d, &m, 0U));
    m.tension_mv = tension_recouper(0U, 7400U, false);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_ARRET_URGENCE, defauts_evaluer(&d, &m, 20U));
}

static void test_pointeurs_nuls(void)
{
    tension_init(NULL);
    tension_ajouter(NULL, 1U);
    tension_echec(NULL);
    TEST_ASSERT_EQUAL_UINT16(0U, tension_filtree(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_conversion);
    RUN_TEST(test_sans_mesure);
    RUN_TEST(test_mediane);
    RUN_TEST(test_parasite_et_coupure);
    RUN_TEST(test_echecs_de_l_adc);
    RUN_TEST(test_recoupement);
    RUN_TEST(test_fil_debranche_ne_fait_pas_tomber_le_bras);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
