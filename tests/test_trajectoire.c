/**
 * @file test_trajectoire.c
 * @brief Tests de firmware/ra4e2/robot/trajectoire (doc 08 § 4.1, § 4.3 et § 6).
 */
#include <math.h>
#include <stddef.h>

#include "trajectoire.h"
#include "unity.h"

#define N          TRAJ_NB_ARTICULATIONS
#define DT_S       ((float)TRAJ_PERIODE_MS / 1000.0f)
#define MAX_CYCLES 100000U

static const traj_limites_t limites = {900U, 180U}; /* 90°/s, 180°/s² */
static const float v_max = 900.0f;                  /* 0,1°/s */
static const float a_max = 1800.0f;                 /* 0,1°/s² */

static const int16_t zero[N] = {0, 0, 0, 0, 0};
static const int16_t depart[N] = {100, -200, 300, 0, -1000};
static const int16_t arrivee[N] = {1000, -650, 600, 0, 200}; /* Δ = 900, −450, 300, 0, 1200 */

static traj_t traj;

void setUp(void) {}
void tearDown(void) {}

/* Tolérance sur les maxima (calcul en float). */
static float marge(float valeur)
{
    return valeur * 1.001f + 0.5f;
}

/* --- Profil ------------------------------------------------------------------------- */

static void test_profil_bornes_et_milieu(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj_profil(0.0f));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, traj_profil(1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, traj_profil(0.5f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj_profil(-0.3f)); /* borné */
    TEST_ASSERT_EQUAL_FLOAT(1.0f, traj_profil(1.7f));
}

static void test_profil_vitesse_nulle_aux_bouts(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj_profil_derivee(0.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj_profil_derivee(1.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.875f, traj_profil_derivee(0.5f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj_profil_derivee(-1.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj_profil_derivee(2.0f));
}

static void test_profil_acceleration_nulle_aux_bouts(void)
{
    /* Dérivée seconde estimée par différences finies : nulle aux deux bouts. */
    const float h = 1e-4f;
    TEST_ASSERT_FLOAT_WITHIN(1e-2f, 0.0f, (traj_profil_derivee(h) - traj_profil_derivee(0.0f)) / h);
    TEST_ASSERT_FLOAT_WITHIN(1e-2f, 0.0f, (traj_profil_derivee(1.0f) - traj_profil_derivee(1.0f - h)) / h);
}

static void test_profil_coherent_avec_sa_derivee(void)
{
    const float h = 1e-3f;
    for (unsigned i = 1U; i < 100U; i++)
    {
        const float tau = (float)i / 100.0f;
        const float pente = (traj_profil(tau + h) - traj_profil(tau - h)) / (2.0f * h);
        TEST_ASSERT_FLOAT_WITHIN(2e-3f, traj_profil_derivee(tau), pente);
    }
}

static void test_profil_croissant(void)
{
    float avant = traj_profil(0.0f);
    for (unsigned i = 1U; i <= 1000U; i++)
    {
        const float s = traj_profil((float)i / 1000.0f);
        TEST_ASSERT_TRUE(s >= avant);
        avant = s;
    }
}

/* --- Durée minimale ------------------------------------------------------------------ */

static void test_duree_min_limitee_par_la_vitesse(void)
{
    const int16_t cible[N] = {900, 0, 0, 0, 0};
    uint32_t duree = 0U;
    /* 1,875 × 900 / 900 = 1,875 s ; √(5,77 × 900 / 1800) = 1,70 s */
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(zero, cible, &limites, &duree));
    TEST_ASSERT_EQUAL_UINT32(1875U, duree);
}

static void test_duree_min_limitee_par_l_acceleration(void)
{
    const traj_limites_t lentes = {900U, 10U}; /* 10°/s² */
    const int16_t cible[N] = {0, 0, -900, 0, 0};
    uint32_t duree = 0U;
    /* √(5,7735 × 900 / 100) = 7,2084 s */
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(zero, cible, &lentes, &duree));
    TEST_ASSERT_EQUAL_UINT32(7209U, duree);
}

static void test_duree_min_prend_l_articulation_la_plus_lente(void)
{
    uint32_t duree = 0U;
    /* La plus grande course, 1200 : 1,875 × 1200 / 900 = 2,5 s. */
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(depart, arrivee, &limites, &duree));
    TEST_ASSERT_EQUAL_UINT32(2500U, duree);
}

static void test_duree_min_sans_mouvement(void)
{
    uint32_t duree = 99U;
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(depart, depart, &limites, &duree));
    TEST_ASSERT_EQUAL_UINT32(0U, duree);
}

static void test_duree_min_limites_nulles(void)
{
    const traj_limites_t sans_vitesse = {0U, 180U};
    const traj_limites_t sans_acceleration = {900U, 0U};
    uint32_t duree = 99U;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, traj_duree_min(depart, arrivee, &sans_vitesse, &duree));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, traj_duree_min(depart, arrivee, &sans_acceleration, &duree));
}

/* --- Préparation ---------------------------------------------------------------------- */

static void test_duree_trop_courte_refusee(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, traj_preparer(&traj, depart, arrivee, 2499U, &limites));
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 2500U, &limites));
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 65535U, &limites));
}

static void test_duree_nulle_prend_la_plus_courte(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    TEST_ASSERT_EQUAL_FLOAT(2500.0f, traj.duree_ms);
}

static void test_preparer_limites_nulles(void)
{
    const traj_limites_t nulles = {0U, 0U};
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, traj_preparer(&traj, depart, arrivee, 5000U, &nulles));
}

/* --- Déroulement ----------------------------------------------------------------------- */

/* Déroule la trajectoire ; vérifie vitesse et accélération à chaque cycle. Rend le nombre de cycles. */
static unsigned derouler(int16_t fin[N])
{
    float v_avant[N] = {0};
    unsigned cycles = 0U;
    bool fini = false;

    while (!fini && (cycles < MAX_CYCLES))
    {
        float v[N];
        fini = traj_avancer(&traj, fin);
        traj_vitesses(&traj, v);
        cycles++;
        for (unsigned i = 0U; i < N; i++)
        {
            TEST_ASSERT_TRUE(fabsf(v[i]) <= marge(v_max));
            TEST_ASSERT_TRUE(fabsf(v[i] - v_avant[i]) / DT_S <= marge(a_max));
            v_avant[i] = v[i];
        }
    }
    TEST_ASSERT_TRUE(fini);
    return cycles;
}

static void test_arrive_exactement_a_la_cible(void)
{
    int16_t fin[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    TEST_ASSERT_EQUAL_UINT(250U, derouler(fin)); /* 2,5 s en cycles de 10 ms */
    TEST_ASSERT_EQUAL_INT16_ARRAY(arrivee, fin, N);

    /* Après la fin : on reste sur la cible. */
    TEST_ASSERT_TRUE(traj_avancer(&traj, fin));
    TEST_ASSERT_EQUAL_INT16_ARRAY(arrivee, fin, N);
}

static void test_duree_imposee_plus_longue(void)
{
    int16_t fin[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 4005U, &limites));
    TEST_ASSERT_EQUAL_UINT(401U, derouler(fin)); /* dernier cycle partiel compris */
    TEST_ASSERT_EQUAL_INT16_ARRAY(arrivee, fin, N);
}

static void test_articulations_synchronisees(void)
{
    int16_t c[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 5000U, &limites));
    for (unsigned i = 0U; i < 250U; i++) /* t = 2,5 s : la moitié du temps, donc la moitié du chemin */
    {
        TEST_ASSERT_FALSE(traj_avancer(&traj, c));
    }
    for (unsigned i = 0U; i < N; i++)
    {
        const int32_t milieu = depart[i] + (arrivee[i] - depart[i]) / 2;
        TEST_ASSERT_INT32_WITHIN(1, milieu, c[i]);
    }
}

static void test_chaque_articulation_monotone(void)
{
    int16_t c[N];
    int16_t avant[N];
    for (unsigned i = 0U; i < N; i++)
    {
        avant[i] = depart[i];
    }
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    bool fini = false;
    while (!fini)
    {
        fini = traj_avancer(&traj, c);
        for (unsigned i = 0U; i < N; i++)
        {
            if (arrivee[i] >= depart[i])
            {
                TEST_ASSERT_TRUE(c[i] >= avant[i]);
            }
            else
            {
                TEST_ASSERT_TRUE(c[i] <= avant[i]);
            }
            avant[i] = c[i];
        }
    }
}

static void test_sans_mouvement_fini_tout_de_suite(void)
{
    int16_t c[N];
    float v[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, depart, 0U, &limites));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, traj.duree_ms);
    traj_vitesses(&traj, v);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, v[0]);
    TEST_ASSERT_TRUE(traj_avancer(&traj, c));
    TEST_ASSERT_EQUAL_INT16_ARRAY(depart, c, N);
}

static void test_grande_course_aux_limites_les_plus_lentes(void)
{
    /* Toute la course (−180° → +179,9°) avec les limites minimales de params. */
    const traj_limites_t lentes = {10U, 10U}; /* 1°/s, 10°/s² */
    const int16_t a[N] = {-1800, -1800, -1800, -1800, -1800};
    const int16_t b[N] = {1799, 1799, 1799, 1799, 1799};
    uint32_t duree = 0U;
    int16_t c[N];

    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(a, b, &lentes, &duree));
    TEST_ASSERT_EQUAL_UINT32(674813U, duree); /* 1,875 × 3599 / 10 = 674,8 s */
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, traj_preparer(&traj, a, b, 65535U, &lentes)); /* > 65,5 s */
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, a, b, 0U, &lentes));
    unsigned cycles = 0U;
    while (!traj_avancer(&traj, c) && (cycles < MAX_CYCLES))
    {
        cycles++;
    }
    TEST_ASSERT_EQUAL_UINT(67481U, cycles); /* 67 482 cycles, le dernier rend true */
    TEST_ASSERT_EQUAL_INT16_ARRAY(b, c, N);
}

/* --- Arrêt contrôlé (doc 08 § 4.3) ------------------------------------------------------ */

/* Vérifie que les articulations restent sur le chemin prévu : même fraction de leur course. */
static void verifier_sur_le_chemin(const int16_t c[N])
{
    const float ref = (float)(c[4] - depart[4]) / (float)(arrivee[4] - depart[4]);
    for (unsigned i = 0U; i < N; i++)
    {
        const int32_t course = arrivee[i] - depart[i];
        if (course == 0)
        {
            TEST_ASSERT_EQUAL_INT16(depart[i], c[i]);
        }
        else
        {
            const float f = (float)(c[i] - depart[i]) / (float)course;
            TEST_ASSERT_FLOAT_WITHIN(1.0f / fabsf((float)course) + 1.0f / 1200.0f + 1e-4f, ref, f);
        }
    }
}

static void test_arret_controle_en_pleine_vitesse(void)
{
    int16_t c[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    for (unsigned i = 0U; i < 100U; i++)
    {
        TEST_ASSERT_FALSE(traj_avancer(&traj, c));
    }
    float v[N];
    traj_vitesses(&traj, v);
    TEST_ASSERT_TRUE(fabsf(v[4]) > 800.0f); /* bien lancé : 829 */

    traj_arreter(&traj);
    float v_avant[N];
    traj_vitesses(&traj, v_avant);
    const int16_t position_au_stop = c[4];
    const float v0 = v_avant[4];
    unsigned cycles = 0U;
    bool fini = false;
    while (!fini && (cycles < 1000U))
    {
        fini = traj_avancer(&traj, c);
        traj_vitesses(&traj, v);
        cycles++;
        for (unsigned i = 0U; i < N; i++)
        {
            TEST_ASSERT_TRUE(fabsf(v[i] - v_avant[i]) / DT_S <= marge(a_max));
            TEST_ASSERT_TRUE(fabsf(v[i]) <= fabsf(v_avant[i]) + 1e-3f); /* ne fait que ralentir */
            v_avant[i] = v[i];
        }
        verifier_sur_le_chemin(c);
    }
    TEST_ASSERT_TRUE(fini);
    /* Il faut au moins v / a_max = 0,46 s pour s'arrêter, et on n'en prend pas beaucoup plus. */
    TEST_ASSERT_TRUE(cycles >= 46U);
    TEST_ASSERT_TRUE(cycles <= 60U);
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_EQUAL_FLOAT(0.0f, v[i]);
    }
    TEST_ASSERT_TRUE(c[4] < arrivee[4]); /* arrêté avant la cible */
    /* Distance de freinage : v² / (2 a_max) = 191 (19,1°). Le bras ralentit vraiment. */
    const float freinage = (float)(c[4] - position_au_stop);
    TEST_ASSERT_TRUE(freinage >= (v0 * v0) / (2.0f * a_max) - 2.0f);
    TEST_ASSERT_TRUE(freinage <= 1.1f * (v0 * v0) / (2.0f * a_max) + 2.0f);

    /* Arrêté : on ne bouge plus. */
    int16_t encore[N];
    TEST_ASSERT_TRUE(traj_avancer(&traj, encore));
    TEST_ASSERT_EQUAL_INT16_ARRAY(c, encore, N);
}

static void test_arret_controle_en_sens_negatif(void)
{
    /* Trajet inverse : l'articulation qui limite le freinage (course 1200) descend. */
    int16_t c[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, arrivee, depart, 0U, &limites));
    for (unsigned i = 0U; i < 100U; i++)
    {
        (void)traj_avancer(&traj, c);
    }
    traj_arreter(&traj);
    float v_avant[N];
    float v[N];
    traj_vitesses(&traj, v_avant);
    TEST_ASSERT_TRUE(v_avant[4] < -800.0f);
    unsigned cycles = 0U;
    while (!traj_avancer(&traj, c) && (cycles < 1000U))
    {
        traj_vitesses(&traj, v);
        cycles++;
        for (unsigned i = 0U; i < N; i++)
        {
            TEST_ASSERT_TRUE(fabsf(v[i] - v_avant[i]) / DT_S <= marge(a_max));
            v_avant[i] = v[i];
        }
    }
    TEST_ASSERT_TRUE(cycles >= 45U);
}

static void test_arret_avant_le_depart(void)
{
    int16_t c[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    traj_arreter(&traj);
    TEST_ASSERT_TRUE(traj_avancer(&traj, c));
    TEST_ASSERT_EQUAL_INT16_ARRAY(depart, c, N);
}

static void test_arret_tout_pres_de_l_arrivee(void)
{
    int16_t c[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    for (unsigned i = 0U; i < 248U; i++)
    {
        (void)traj_avancer(&traj, c);
    }
    traj_arreter(&traj);
    unsigned cycles = 0U;
    while (!traj_avancer(&traj, c) && (cycles < 1000U))
    {
        cycles++;
    }
    TEST_ASSERT_TRUE(cycles < 5U);
    for (unsigned i = 0U; i < N; i++) /* presque arrivé : à moins de 0,1° de la cible */
    {
        TEST_ASSERT_INT32_WITHIN(1, arrivee[i], c[i]);
    }
}

static void test_arret_apres_la_fin_sans_effet(void)
{
    int16_t c[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    (void)derouler(c);
    traj_arreter(&traj);
    TEST_ASSERT_TRUE(traj_avancer(&traj, c));
    TEST_ASSERT_EQUAL_INT16_ARRAY(arrivee, c, N);
}

/* --- Arguments invalides -------------------------------------------------------------- */

static void test_pointeurs_nuls(void)
{
    uint32_t duree = 0U;
    int16_t c[N];
    float v[N];

    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, traj_duree_min(NULL, arrivee, &limites, &duree));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, traj_duree_min(depart, NULL, &limites, &duree));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, traj_duree_min(depart, arrivee, NULL, &duree));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, traj_duree_min(depart, arrivee, &limites, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, traj_preparer(NULL, depart, arrivee, 0U, &limites));
    TEST_ASSERT_TRUE(traj_avancer(NULL, c));
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&traj, depart, arrivee, 0U, &limites));
    TEST_ASSERT_TRUE(traj_avancer(&traj, NULL));
    traj_arreter(NULL);
    traj_vitesses(NULL, v);
    traj_vitesses(&traj, NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_profil_bornes_et_milieu);
    RUN_TEST(test_profil_vitesse_nulle_aux_bouts);
    RUN_TEST(test_profil_acceleration_nulle_aux_bouts);
    RUN_TEST(test_profil_coherent_avec_sa_derivee);
    RUN_TEST(test_profil_croissant);
    RUN_TEST(test_duree_min_limitee_par_la_vitesse);
    RUN_TEST(test_duree_min_limitee_par_l_acceleration);
    RUN_TEST(test_duree_min_prend_l_articulation_la_plus_lente);
    RUN_TEST(test_duree_min_sans_mouvement);
    RUN_TEST(test_duree_min_limites_nulles);
    RUN_TEST(test_duree_trop_courte_refusee);
    RUN_TEST(test_duree_nulle_prend_la_plus_courte);
    RUN_TEST(test_preparer_limites_nulles);
    RUN_TEST(test_arrive_exactement_a_la_cible);
    RUN_TEST(test_duree_imposee_plus_longue);
    RUN_TEST(test_articulations_synchronisees);
    RUN_TEST(test_chaque_articulation_monotone);
    RUN_TEST(test_sans_mouvement_fini_tout_de_suite);
    RUN_TEST(test_grande_course_aux_limites_les_plus_lentes);
    RUN_TEST(test_arret_controle_en_pleine_vitesse);
    RUN_TEST(test_arret_controle_en_sens_negatif);
    RUN_TEST(test_arret_avant_le_depart);
    RUN_TEST(test_arret_tout_pres_de_l_arrivee);
    RUN_TEST(test_arret_apres_la_fin_sans_effet);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
