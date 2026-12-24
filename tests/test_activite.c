/* Part du temps où le processeur de la WB09KE est éveillé. */
#include "activite.h"
#include "unity.h"

#define PAR_MS 32000U /* 32 MHz */

static activite_t a;

void setUp(void)
{
    act_init(&a, 5000U);
}

void tearDown(void)
{
}

static void test_ecoules(void)
{
    TEST_ASSERT_EQUAL_UINT32(300U, act_ecoules(1000U, 700U, PAR_MS));
    TEST_ASSERT_EQUAL_UINT32(0U, act_ecoules(700U, 700U, PAR_MS));
    /* Le compteur passe par 0 : 100 → 0, puis 31999 → 31900. */
    TEST_ASSERT_EQUAL_UINT32(200U, act_ecoules(100U, 31900U, PAR_MS));
    TEST_ASSERT_EQUAL_UINT32(1U, act_ecoules(0U, PAR_MS - 1U, PAR_MS));
}

static void test_jamais_dormi(void)
{
    TEST_ASSERT_EQUAL_UINT16(1000U, act_eveille(&a, 6000U, PAR_MS));
}

static void test_part_et_remise_a_zero(void)
{
    for (unsigned ms = 0U; ms < 1000U; ms++)
    {
        act_dormi(&a, 28800U); /* 90 % de chaque milliseconde */
    }
    TEST_ASSERT_EQUAL_UINT16(100U, act_eveille(&a, 6000U, PAR_MS));
    /* La mesure suivante ne compte que la seconde suivante. */
    act_dormi(&a, 16000000U);
    TEST_ASSERT_EQUAL_UINT16(500U, act_eveille(&a, 7000U, PAR_MS));
}

static void test_limites(void)
{
    /* Aucun temps écoulé : pas de division par zéro. */
    act_dormi(&a, 10U);
    TEST_ASSERT_EQUAL_UINT16(1000U, act_eveille(&a, 5000U, PAR_MS));
    /* Un peu plus de sommeil que de temps, à cause de l'arrondi. */
    act_dormi(&a, PAR_MS + 1U);
    TEST_ASSERT_EQUAL_UINT16(0U, act_eveille(&a, 5001U, PAR_MS));
    /* L'horloge en ms repasse par 0. */
    act_init(&a, UINT32_MAX - 499U);
    act_dormi(&a, 8000000U);
    TEST_ASSERT_EQUAL_UINT16(750U, act_eveille(&a, 500U, PAR_MS));
}

/* Pas de lignes d'état pendant un appairage : la mesure peut durer plusieurs minutes. */
static void test_longue_duree(void)
{
    for (unsigned s = 0U; s < 600U; s++)
    {
        act_dormi(&a, 30400000U);
    }
    TEST_ASSERT_EQUAL_UINT16(50U, act_eveille(&a, 605000U, PAR_MS));
}

static void test_pointeur_nul(void)
{
    act_init(NULL, 0U);
    act_dormi(NULL, 1U);
    TEST_ASSERT_EQUAL_UINT16(1000U, act_eveille(NULL, 1U, PAR_MS));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ecoules);
    RUN_TEST(test_jamais_dormi);
    RUN_TEST(test_part_et_remise_a_zero);
    RUN_TEST(test_limites);
    RUN_TEST(test_longue_duree);
    RUN_TEST(test_pointeur_nul);
    return UNITY_END();
}
