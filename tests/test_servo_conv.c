/**
 * @file test_servo_conv.c
 * @brief Tests de firmware/ra4e2/servo/servo_conv (doc 07 § 5.3).
 */
#include <stdlib.h>

#include "servo_conv.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static uint16_t vers_pas(int16_t angle, servo_sens_t sens)
{
    uint16_t pas = 0xFFFFU;

    TEST_ASSERT_TRUE_MESSAGE(servo_conv_angle_vers_pas(angle, sens, &pas), "conversion refusée");
    return pas;
}

static int16_t vers_angle(uint16_t pas, servo_sens_t sens)
{
    int16_t angle = INT16_MIN;

    TEST_ASSERT_TRUE_MESSAGE(servo_conv_pas_vers_angle(pas, sens, &angle), "conversion refusée");
    return angle;
}

/* --- Angle → pas ------------------------------------------------------------- */

static void test_angles_remarquables(void)
{
    TEST_ASSERT_EQUAL_UINT16(2048U, vers_pas(0, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(2048U, vers_pas(0, SERVO_SENS_INVERSE));
    TEST_ASSERT_EQUAL_UINT16(3072U, vers_pas(900, SERVO_SENS_DIRECT)); /* +90° = un quart de tour */
    TEST_ASSERT_EQUAL_UINT16(1024U, vers_pas(-900, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(1024U, vers_pas(900, SERVO_SENS_INVERSE));
    TEST_ASSERT_EQUAL_UINT16(0U, vers_pas(-1800, SERVO_SENS_DIRECT));   /* -180° */
    TEST_ASSERT_EQUAL_UINT16(4095U, vers_pas(1799, SERVO_SENS_DIRECT)); /* 2046,9 pas arrondis à 2047 */
}

static void test_arrondi_au_plus_proche_et_symetrique(void)
{
    /* 0,1° = 1,14 pas → 1 ; 0,4° = 4,55 pas → 5 ; 0,5° = 5,69 pas → 6. */
    TEST_ASSERT_EQUAL_UINT16(2049U, vers_pas(1, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(2053U, vers_pas(4, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(2043U, vers_pas(-4, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(2054U, vers_pas(5, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(2042U, vers_pas(-5, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_UINT16(2042U, vers_pas(5, SERVO_SENS_INVERSE));
}

static void test_angle_hors_de_la_course_refuse(void)
{
    uint16_t pas = 1234U;

    /* +180° donnerait 4096, qui ne tient pas sur 12 bits. */
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(1800, SERVO_SENS_DIRECT, &pas));
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(-1801, SERVO_SENS_DIRECT, &pas));
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(-1800, SERVO_SENS_INVERSE, &pas));
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(INT16_MAX, SERVO_SENS_DIRECT, &pas));
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(INT16_MIN, SERVO_SENS_INVERSE, &pas));
    TEST_ASSERT_EQUAL_UINT16(1234U, pas); /* rien n'est écrit en cas de refus */
    TEST_ASSERT_EQUAL_UINT16(0U, vers_pas(1800, SERVO_SENS_INVERSE));
}

static void test_angle_vers_pas_croissant_sans_saut(void)
{
    uint16_t precedent = 0U;

    for (int16_t angle = -1800; angle < 1800; angle++)
    {
        const uint16_t pas = vers_pas(angle, SERVO_SENS_DIRECT);
        TEST_ASSERT_TRUE(pas >= precedent);
        TEST_ASSERT_TRUE((unsigned)(pas - precedent) <= 2U); /* 0,1° = 1,14 pas : 1 ou 2 pas */
        precedent = pas;
    }
}

/* --- Pas → angle ------------------------------------------------------------- */

static void test_positions_remarquables(void)
{
    TEST_ASSERT_EQUAL_INT16(0, vers_angle(2048U, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_INT16(900, vers_angle(3072U, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_INT16(-900, vers_angle(3072U, SERVO_SENS_INVERSE));
    TEST_ASSERT_EQUAL_INT16(-1800, vers_angle(0U, SERVO_SENS_DIRECT));
    TEST_ASSERT_EQUAL_INT16(1800, vers_angle(0U, SERVO_SENS_INVERSE));
    TEST_ASSERT_EQUAL_INT16(1799, vers_angle(4095U, SERVO_SENS_DIRECT)); /* 179,91° */
    TEST_ASSERT_EQUAL_INT16(-1, vers_angle(2047U, SERVO_SENS_DIRECT));   /* -0,088° → -0,1° */
}

static void test_position_impossible_refusee(void)
{
    int16_t angle = 42;

    TEST_ASSERT_FALSE(servo_conv_pas_vers_angle(4096U, SERVO_SENS_DIRECT, &angle));
    TEST_ASSERT_FALSE(servo_conv_pas_vers_angle(0xFFFFU, SERVO_SENS_DIRECT, &angle));
    TEST_ASSERT_EQUAL_INT16(42, angle);
}

/* --- Allers-retours ---------------------------------------------------------- */

static void test_aller_retour_exact_pour_chaque_angle(void)
{
    /* Un pas (0,088°) est plus fin que 0,1° : on retrouve toujours l'angle de départ. */
    for (int16_t angle = -1800; angle < 1800; angle++)
    {
        const int16_t oppose = (int16_t)-angle;

        TEST_ASSERT_EQUAL_INT16(angle, vers_angle(vers_pas(angle, SERVO_SENS_DIRECT), SERVO_SENS_DIRECT));
        TEST_ASSERT_EQUAL_INT16(oppose, vers_angle(vers_pas(oppose, SERVO_SENS_INVERSE), SERVO_SENS_INVERSE));
    }
}

static void test_aller_retour_a_un_pas_pres_pour_chaque_position(void)
{
    /* Dans l'autre sens on perd un peu : 0,1° vaut 1,14 pas, certains pas n'ont pas d'angle à eux. */
    for (uint16_t pas = 0U; pas <= SERVO_CONV_PAS_MAX; pas++)
    {
        const uint16_t retour = vers_pas(vers_angle(pas, SERVO_SENS_DIRECT), SERVO_SENS_DIRECT);

        TEST_ASSERT_TRUE(abs((int)retour - (int)pas) <= 1);
    }
}

static void test_sens_et_pointeurs_invalides(void)
{
    uint16_t pas = 0U;
    int16_t angle = 0;

    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(0, (servo_sens_t)0, &pas));
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(0, (servo_sens_t)2, &pas));
    TEST_ASSERT_FALSE(servo_conv_pas_vers_angle(2048U, (servo_sens_t)0, &angle));
    TEST_ASSERT_FALSE(servo_conv_angle_vers_pas(0, SERVO_SENS_DIRECT, NULL));
    TEST_ASSERT_FALSE(servo_conv_pas_vers_angle(2048U, SERVO_SENS_DIRECT, NULL));
}

/* --- Pince ------------------------------------------------------------------- */

static const servo_conv_pince_t pince = {1500U, 2600U};     /* s'ouvre vers les pas croissants */
static const servo_conv_pince_t pince_inv = {2600U, 1500U}; /* montée dans l'autre sens */

static void test_pince_extremites_et_milieu(void)
{
    uint16_t pas = 0U;

    TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(0, &pince, &pas));
    TEST_ASSERT_EQUAL_UINT16(1500U, pas);
    TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(1000, &pince, &pas));
    TEST_ASSERT_EQUAL_UINT16(2600U, pas);
    TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(500, &pince, &pas));
    TEST_ASSERT_EQUAL_UINT16(2050U, pas);

    TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(0, &pince_inv, &pas));
    TEST_ASSERT_EQUAL_UINT16(2600U, pas);
    TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(1000, &pince_inv, &pas));
    TEST_ASSERT_EQUAL_UINT16(1500U, pas);
    TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(250, &pince_inv, &pas));
    TEST_ASSERT_EQUAL_UINT16(2325U, pas);
}

static void test_pince_mesuree(void)
{
    int16_t ouverture = -1;

    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(2050U, &pince, &ouverture));
    TEST_ASSERT_EQUAL_INT16(500, ouverture);
    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(2325U, &pince_inv, &ouverture));
    TEST_ASSERT_EQUAL_INT16(250, ouverture);
    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(1501U, &pince, &ouverture));
    TEST_ASSERT_EQUAL_INT16(1, ouverture); /* 0,9 → arrondi à 1 */
}

static void test_pince_mesuree_bornee(void)
{
    int16_t ouverture = -1;

    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(1400U, &pince, &ouverture)); /* un peu plus loin que fermée */
    TEST_ASSERT_EQUAL_INT16(0, ouverture);
    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(0U, &pince, &ouverture));
    TEST_ASSERT_EQUAL_INT16(0, ouverture);
    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(4095U, &pince, &ouverture));
    TEST_ASSERT_EQUAL_INT16(1000, ouverture);
    TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(1400U, &pince_inv, &ouverture));
    TEST_ASSERT_EQUAL_INT16(1000, ouverture);
}

static void test_pince_aller_retour(void)
{
    for (int16_t ouverture = 0; ouverture <= SERVO_CONV_PINCE_MAX; ouverture++)
    {
        uint16_t pas = 0U;
        int16_t retour = -1;

        TEST_ASSERT_TRUE(servo_conv_pince_vers_pas(ouverture, &pince_inv, &pas));
        TEST_ASSERT_TRUE(servo_conv_pas_vers_pince(pas, &pince_inv, &retour));
        TEST_ASSERT_EQUAL_INT16(ouverture, retour); /* 1100 pas pour 1000 crans : exact */
    }
}

static void test_pince_refus(void)
{
    const servo_conv_pince_t identique = {2000U, 2000U};
    const servo_conv_pince_t hors_course = {1000U, 4096U};
    uint16_t pas = 7U;
    int16_t ouverture = 7;

    TEST_ASSERT_TRUE(servo_conv_pince_valide(&pince));
    TEST_ASSERT_FALSE(servo_conv_pince_valide(&identique));
    TEST_ASSERT_FALSE(servo_conv_pince_valide(&hors_course));
    TEST_ASSERT_FALSE(servo_conv_pince_valide(NULL));

    TEST_ASSERT_FALSE(servo_conv_pince_vers_pas(-1, &pince, &pas));
    TEST_ASSERT_FALSE(servo_conv_pince_vers_pas(1001, &pince, &pas));
    TEST_ASSERT_FALSE(servo_conv_pince_vers_pas(500, &identique, &pas));
    TEST_ASSERT_FALSE(servo_conv_pince_vers_pas(500, &pince, NULL));
    TEST_ASSERT_EQUAL_UINT16(7U, pas);

    TEST_ASSERT_FALSE(servo_conv_pas_vers_pince(4096U, &pince, &ouverture));
    TEST_ASSERT_FALSE(servo_conv_pas_vers_pince(2000U, &hors_course, &ouverture));
    TEST_ASSERT_FALSE(servo_conv_pas_vers_pince(2000U, &pince, NULL));
    TEST_ASSERT_EQUAL_INT16(7, ouverture);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_angles_remarquables);
    RUN_TEST(test_arrondi_au_plus_proche_et_symetrique);
    RUN_TEST(test_angle_hors_de_la_course_refuse);
    RUN_TEST(test_angle_vers_pas_croissant_sans_saut);
    RUN_TEST(test_positions_remarquables);
    RUN_TEST(test_position_impossible_refusee);
    RUN_TEST(test_aller_retour_exact_pour_chaque_angle);
    RUN_TEST(test_aller_retour_a_un_pas_pres_pour_chaque_position);
    RUN_TEST(test_sens_et_pointeurs_invalides);
    RUN_TEST(test_pince_extremites_et_milieu);
    RUN_TEST(test_pince_mesuree);
    RUN_TEST(test_pince_mesuree_bornee);
    RUN_TEST(test_pince_aller_retour);
    RUN_TEST(test_pince_refus);
    return UNITY_END();
}
