/**
 * @file test_butees.c
 * @brief Tests de firmware/ra4e2/robot/butees (EF-04).
 */
#include <stddef.h>

#include "butees.h"
#include "unity.h"

static butees_t b;

void setUp(void)
{
    const butees_t defaut = {{-1100, -900, -1600, -950, -1500}, {1100, 900, 100, 950, 1500}};
    b = defaut;
}

void tearDown(void) {}

static void test_butees_valides(void)
{
    TEST_ASSERT_TRUE(butees_valides(&b));
}

static void test_butees_extremes_valides(void)
{
    for (unsigned i = 0U; i < BUTEES_NB_ARTICULATIONS; i++)
    {
        b.min[i] = BUTEES_ANGLE_MIN;
        b.max[i] = BUTEES_ANGLE_MAX;
    }
    TEST_ASSERT_TRUE(butees_valides(&b));
}

static void test_butees_invalides(void)
{
    b.min[2] = b.max[2]; /* min = max : aucune position possible */
    TEST_ASSERT_FALSE(butees_valides(&b));
    setUp();
    b.min[0] = 200;
    b.max[0] = 100;
    TEST_ASSERT_FALSE(butees_valides(&b));
    setUp();
    b.min[4] = -1801; /* hors de la course du servo */
    TEST_ASSERT_FALSE(butees_valides(&b));
    setUp();
    b.max[3] = 1800;
    TEST_ASSERT_FALSE(butees_valides(&b));
    TEST_ASSERT_FALSE(butees_valides(NULL));
}

static void test_angles_dans_les_butees(void)
{
    const int16_t angles[BUTEES_NB_ARTICULATIONS] = {0, 450, -800, 0, 1499};
    TEST_ASSERT_TRUE(butees_respectees(&b, angles));
}

static void test_bornes_comprises(void)
{
    TEST_ASSERT_TRUE(butees_respectees(&b, b.min));
    TEST_ASSERT_TRUE(butees_respectees(&b, b.max));
}

static void test_chaque_articulation_hors_butees(void)
{
    for (unsigned i = 0U; i < BUTEES_NB_ARTICULATIONS; i++)
    {
        int16_t angles[BUTEES_NB_ARTICULATIONS] = {0, 0, 0, 0, 0};
        angles[i] = (int16_t)(b.max[i] + 1);
        TEST_ASSERT_FALSE(butees_respectees(&b, angles));
        angles[i] = (int16_t)(b.min[i] - 1);
        TEST_ASSERT_FALSE(butees_respectees(&b, angles));
    }
}

static void test_butees_invalides_refusent_tout(void)
{
    const int16_t angles[BUTEES_NB_ARTICULATIONS] = {0, 0, 0, 0, 0};
    b.min[1] = 1000; /* min > max */
    TEST_ASSERT_FALSE(butees_respectees(&b, angles));

    /* Angle entre min et max, mais min hors de la course du servo : refusé quand même. */
    setUp();
    b.min[0] = -1900;
    const int16_t entre[BUTEES_NB_ARTICULATIONS] = {-1850, 0, 0, 0, 0};
    TEST_ASSERT_FALSE(butees_respectees(&b, entre));
}

static void test_pointeurs_nuls(void)
{
    const int16_t angles[BUTEES_NB_ARTICULATIONS] = {0, 0, 0, 0, 0};
    TEST_ASSERT_FALSE(butees_respectees(NULL, angles));
    TEST_ASSERT_FALSE(butees_respectees(&b, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_butees_valides);
    RUN_TEST(test_butees_extremes_valides);
    RUN_TEST(test_butees_invalides);
    RUN_TEST(test_angles_dans_les_butees);
    RUN_TEST(test_bornes_comprises);
    RUN_TEST(test_chaque_articulation_hors_butees);
    RUN_TEST(test_butees_invalides_refusent_tout);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
