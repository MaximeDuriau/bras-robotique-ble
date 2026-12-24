/* Cause du dernier redémarrage de la WB09KE. */
#include "redemarrage.h"
#include "unity.h"

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_une_seule_cause(void)
{
    TEST_ASSERT_EQUAL_UINT8(0U, red_cause(0x08000000U));
    TEST_ASSERT_EQUAL_UINT8(1U, red_cause(0x20000000U));
    TEST_ASSERT_EQUAL_UINT8(2U, red_cause(0x10000000U));
    TEST_ASSERT_EQUAL_UINT8(3U, red_cause(0x04000000U));
    TEST_ASSERT_EQUAL_UINT8(4U, red_cause(0x40000000U));
}

static void test_priorites(void)
{
    /* Mise sous tension : les autres bits n'ont pas de sens. */
    TEST_ASSERT_EQUAL_UINT8(RED_ALIMENTATION, red_cause(0x7C000000U));
    TEST_ASSERT_EQUAL_UINT8(RED_WATCHDOG, red_cause(0x74000000U));
    TEST_ASSERT_EQUAL_UINT8(RED_PLANTAGE, red_cause(0x54000000U));
    TEST_ASSERT_EQUAL_UINT8(RED_LOGICIEL, red_cause(0x14000000U));
}

static void test_inconnue(void)
{
    TEST_ASSERT_EQUAL_UINT8(255U, red_cause(0U));
    TEST_ASSERT_EQUAL_UINT8(255U, red_cause(0x83FFFFFFU)); /* tous les autres bits du registre */
}

static void test_noms(void)
{
    TEST_ASSERT_EQUAL_STRING("mise sous tension", red_nom(RED_ALIMENTATION));
    TEST_ASSERT_EQUAL_STRING("watchdog, le programme était bloqué", red_nom(RED_WATCHDOG));
    TEST_ASSERT_EQUAL_STRING("logiciel", red_nom(RED_LOGICIEL));
    TEST_ASSERT_EQUAL_STRING("bouton reset", red_nom(RED_BROCHE));
    TEST_ASSERT_EQUAL_STRING("plantage du processeur", red_nom(RED_PLANTAGE));
    TEST_ASSERT_EQUAL_STRING("inconnue", red_nom(RED_INCONNUE));
    TEST_ASSERT_EQUAL_STRING("inconnue", red_nom(5U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_une_seule_cause);
    RUN_TEST(test_priorites);
    RUN_TEST(test_inconnue);
    RUN_TEST(test_noms);
    return UNITY_END();
}
