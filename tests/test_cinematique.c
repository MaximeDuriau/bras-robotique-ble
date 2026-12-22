/**
 * @file test_cinematique.c
 * @brief Tests de firmware/ra4e2/robot/cinematique (doc 08 § 2, § 3 et § 6).
 */
#include <math.h>
#include <stddef.h>

#include "cinematique.h"
#include "unity.h"

#define N      CINE_NB_ARTICULATIONS
#define PI_F   3.14159265f
#define DEG(x) ((x) * PI_F / 180.0f)

void setUp(void) {}
void tearDown(void) {}

static const cine_geometrie_t *const so101 = &CINE_GEOMETRIE_SO101;

/* Géométrie de test : longueurs rondes, décalages non nuls, épaule décalée. */
static const cine_geometrie_t geo_test = {100.0f, 20.0f, 120.0f, 110.0f, 60.0f, {0.10f, -0.05f, 0.02f}};

/* Écart angulaire ramené dans [−π, π]. */
static float ecart_angle(float a, float b)
{
    return remainderf(a - b, 2.0f * PI_F);
}

/* 0,01° */
#define TOL_ANGLE DEG(0.01f)

/* --- Cinématique directe ------------------------------------------------------------- */

static void test_directe_bras_tendu(void)
{
    const cine_geometrie_t geo = {116.6f, 30.4f, 116.0f, 135.0f, 159.4f, {0.0f, 0.0f, 0.0f}};
    const float q[N] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    cine_pose_t p;
    cine_directe(&geo, q, &p);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 30.4f + 116.0f + 135.0f + 159.4f, p.x); /* x = r0 + L1 + L2 + L3 */
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, p.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 116.6f, p.z);                          /* z = h0 */
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, p.tangage);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, p.roulis);
}

static void test_directe_base_tournee_et_bras_vertical(void)
{
    const cine_geometrie_t geo = {100.0f, 0.0f, 100.0f, 100.0f, 50.0f, {0.0f, 0.0f, 0.0f}};
    const float q[N] = {DEG(90.0f), DEG(90.0f), 0.0f, 0.0f, DEG(30.0f)};
    cine_pose_t p;
    cine_directe(&geo, q, &p);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, p.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, p.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 350.0f, p.z);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, DEG(90.0f), p.tangage);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, DEG(30.0f), p.roulis);
}

static void test_directe_base_a_gauche(void)
{
    /* q1 = +90° : le bras pointe vers +y (la gauche). */
    const cine_geometrie_t geo = {100.0f, 0.0f, 100.0f, 100.0f, 50.0f, {0.0f, 0.0f, 0.0f}};
    const float q[N] = {DEG(90.0f), 0.0f, 0.0f, 0.0f, 0.0f};
    cine_pose_t p;
    cine_directe(&geo, q, &p);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, p.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 250.0f, p.y);
}

static void test_directe_avec_decalages(void)
{
    /* q = 0 avec décalages : chaque segment garde son angle fixe. */
    const float q[N] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    cine_pose_t p;
    cine_directe(&geo_test, q, &p);
    const float r = 20.0f + 120.0f * cosf(0.10f) + 110.0f * cosf(-0.05f) + 60.0f * cosf(0.02f);
    const float z = 100.0f + 120.0f * sinf(0.10f) + 110.0f * sinf(-0.05f) + 60.0f * sinf(0.02f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, r, p.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, z, p.z);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.02f, p.tangage);
}

/*
 * Poses de référence calculées en 3D sur le modèle URDF so101_new_calib (toutes les
 * transformations du fichier, script Python indépendant de ce code). Angles en 0,1°.
 */
typedef struct
{
    float q[4];
    float x, y, z;
} reference_t;

static const reference_t references[] = {
    {{0.0f, 760.32f, -738.25f, -50.48f}, 352.526f, -0.009f, 226.470f},     /* zéro du modèle URDF */
    {{0.0f, 588.44f, -738.25f, -50.48f}, 370.608f, -0.009f, 126.367f},
    {{-229.18f, 1046.8f, -1139.32f, 293.29f}, 261.560f, -110.596f, 261.838f},
    {{687.55f, 244.66f, -107.99f, -508.85f}, 142.819f, 367.329f, 100.113f},
};

#define NB_REFERENCES (sizeof references / sizeof references[0])

static void angles_reference(const reference_t *ref, float q[N])
{
    for (unsigned i = 0U; i < 4U; i++)
    {
        q[i] = DEG(ref->q[i] / 10.0f);
    }
    q[4] = 0.0f;
}

static void test_directe_conforme_au_modele_urdf(void)
{
    for (unsigned k = 0U; k < NB_REFERENCES; k++)
    {
        float q[N];
        cine_pose_t p;
        angles_reference(&references[k], q);
        cine_directe(so101, q, &p);
        TEST_ASSERT_FLOAT_WITHIN(0.05f, references[k].x, p.x);
        TEST_ASSERT_FLOAT_WITHIN(0.05f, references[k].y, p.y);
        TEST_ASSERT_FLOAT_WITHIN(0.05f, references[k].z, p.z);
    }
}

/* --- Cinématique inverse ------------------------------------------------------------- */

static void test_inverse_retrouve_le_modele_urdf(void)
{
    for (unsigned k = 0U; k < NB_REFERENCES; k++)
    {
        float attendu[N];
        float q[N];
        cine_pose_t p;
        angles_reference(&references[k], attendu);
        cine_directe(so101, attendu, &p);
        TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(so101, &p, 0.0f, q));
        for (unsigned i = 0U; i < N; i++)
        {
            TEST_ASSERT_FLOAT_WITHIN(TOL_ANGLE, 0.0f, ecart_angle(q[i], attendu[i]));
        }
    }
}

/*
 * IK(FK(q)) sur une grille d'angles « coude en haut » : écart < 0,01° (doc 08 § 6).
 * Seules les poses devant la base comptent : outil derrière (bras replié par-dessus),
 * la base tournée de 180° donne une autre solution, aussi juste.
 */
static void verifier_aller_retour(const cine_geometrie_t *geo)
{
    unsigned nb = 0U;
    for (int a1 = -150; a1 <= 150; a1 += 50)
    {
        for (int a2 = -30; a2 <= 150; a2 += 15)
        {
            for (int a3 = -165; a3 <= -15; a3 += 15)
            {
                for (int a4 = -120; a4 <= 120; a4 += 30)
                {
                    const float q[N] = {DEG((float)a1), DEG((float)a2),
                                        DEG((float)a3) - (geo->decalage[1] - geo->decalage[0]), DEG((float)a4),
                                        DEG((float)(a1 + a4))};
                    float r[N];
                    cine_pose_t p;
                    cine_pose_t p2;
                    cine_directe(geo, q, &p);
                    if ((p.x * cosf(q[0])) + (p.y * sinf(q[0])) < 5.0f)
                    {
                        continue; /* outil derrière ou sur l'axe de la base */
                    }
                    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(geo, &p, 0.0f, r));
                    for (unsigned i = 0U; i < N; i++)
                    {
                        TEST_ASSERT_FLOAT_WITHIN(TOL_ANGLE, 0.0f, ecart_angle(r[i], q[i]));
                    }
                    cine_directe(geo, r, &p2); /* et la pose est bien retrouvée */
                    TEST_ASSERT_FLOAT_WITHIN(0.01f, p.x, p2.x);
                    TEST_ASSERT_FLOAT_WITHIN(0.01f, p.y, p2.y);
                    TEST_ASSERT_FLOAT_WITHIN(0.01f, p.z, p2.z);
                    nb++;
                }
            }
        }
    }
    TEST_ASSERT_TRUE(nb > 5000U); /* sur 9009 combinaisons */
}

static void test_aller_retour_so101(void)
{
    verifier_aller_retour(so101);
}

static void test_aller_retour_avec_decalages(void)
{
    verifier_aller_retour(&geo_test);
}

static void test_inverse_bras_tendu(void)
{
    /* Coude exactement tendu : cas limite de l'acos, accepté. */
    const float q[N] = {DEG(20.0f), DEG(10.0f), 0.0f, DEG(-10.0f), 0.0f};
    float r[N];
    cine_pose_t p;
    cine_directe(so101, q, &p);
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(so101, &p, 0.0f, r));
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_FLOAT_WITHIN(DEG(0.1f), 0.0f, ecart_angle(r[i], q[i]));
    }
}

static void test_inverse_a_un_cheveu_de_la_portee(void)
{
    /* Bras tendu, outil horizontal : portée 250 mm. Le calcul en float peut dépasser
     * de quelques ulp : 0,1 µm de trop est accepté (bras tendu), 10 µm est refusé. */
    const cine_geometrie_t geo = {100.0f, 0.0f, 100.0f, 100.0f, 50.0f, {0.0f, 0.0f, 0.0f}};
    const cine_pose_t juste = {250.0001f, 0.0f, 100.0f, 0.0f, 0.0f};
    const cine_pose_t trop = {250.01f, 0.0f, 100.0f, 0.0f, 0.0f};
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(&geo, &juste, 0.0f, q));
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, q[i]); /* angles valides, bras tendu */
    }
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(&geo, &trop, 0.0f, q));
}

static void test_inverse_coude_en_haut(void)
{
    /* Le coude reste au-dessus de la droite épaule → poignet : q3 < 0. */
    const float q[N] = {0.0f, DEG(20.0f), DEG(-60.0f), DEG(10.0f), 0.0f};
    float r[N];
    cine_pose_t p;
    cine_directe(so101, q, &p);
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(so101, &p, 0.0f, r));
    TEST_ASSERT_TRUE(r[2] < 0.0f);
}

static void test_inverse_trop_loin(void)
{
    const cine_pose_t p = {600.0f, 0.0f, 120.0f, 0.0f, 0.0f};
    float q[N] = {9.0f, 9.0f, 9.0f, 9.0f, 9.0f};
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(so101, &p, 0.0f, q));
    TEST_ASSERT_EQUAL_FLOAT(9.0f, q[0]); /* rien n'est écrit */
}

static void test_inverse_trop_pres(void)
{
    /* Poignet sur l'axe de l'épaule : |L1 − L2| = 19 mm > 0, inaccessible. */
    const cine_pose_t p = {CINE_GEOMETRIE_SO101.r0 + CINE_GEOMETRIE_SO101.l3, 0.0f, CINE_GEOMETRIE_SO101.h0, 0.0f,
                           0.0f};
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(so101, &p, 0.0f, q));
}

static void test_inverse_pose_non_finie(void)
{
    const cine_pose_t p = {INFINITY, 0.0f, 100.0f, 0.0f, 0.0f};
    const cine_pose_t p2 = {200.0f, 0.0f, 100.0f, NAN, 0.0f};
    const cine_pose_t p3 = {250.0f, 0.0f, 150.0f, 0.0f, NAN}; /* le roulis n'entre pas dans le cosinus */
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(so101, &p, 0.0f, q));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(so101, &p2, 0.0f, q));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(so101, &p3, 0.0f, q));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse(so101, &p3, NAN, q));
}

static void test_inverse_sur_l_axe_de_la_base_garde_q1(void)
{
    /* Outil à la verticale de la base : q1 est indéterminé, on garde l'actuel. */
    const cine_geometrie_t geo = {100.0f, 0.0f, 100.0f, 100.0f, 50.0f, {0.0f, 0.0f, 0.0f}};
    const cine_pose_t p = {0.0f, 0.0f, 250.0f, DEG(90.0f), 0.0f};
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(&geo, &p, DEG(37.0f), q));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, DEG(37.0f), q[0]);
    cine_pose_t p2;
    cine_directe(&geo, q, &p2);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, p2.x);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, p2.y);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 250.0f, p2.z);
}

static void test_inverse_angles_ramenes_dans_un_tour(void)
{
    const cine_pose_t p = {250.0f, 0.0f, 150.0f, DEG(-30.0f), DEG(190.0f)};
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(so101, &p, 0.0f, q));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, DEG(-170.0f), q[4]);
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_TRUE(q[i] <= PI_F + 1e-6f);
        TEST_ASSERT_TRUE(q[i] >= -PI_F - 1e-6f);
    }
}

/* --- Butées et conversions ----------------------------------------------------------- */

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1200, 100, 950, 1500}};

static void test_inverse_butees_accepte(void)
{
    const cine_pose_t p = {250.0f, 50.0f, 150.0f, DEG(-30.0f), DEG(45.0f)};
    int16_t angles[N];
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &butees, &p, 0, angles));
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(so101, &p, 0.0f, q));
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_EQUAL_INT16(cine_dixiemes(q[i]), angles[i]);
    }
    TEST_ASSERT_EQUAL_INT16(450, angles[4]);
}

static void test_inverse_butees_refuse_hors_butees(void)
{
    /* Atteignable, mais derrière le bras : base à 150°, au-delà de ±110°. */
    const cine_pose_t p = {-200.0f, 115.0f, 150.0f, 0.0f, 0.0f};
    int16_t angles[N] = {7, 7, 7, 7, 7};
    float q[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse(so101, &p, 0.0f, q));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse_butees(so101, &butees, &p, 0, angles));
    TEST_ASSERT_EQUAL_INT16(7, angles[0]); /* rien n'est écrit */
}

static void test_inverse_butees_refuse_hors_atteinte(void)
{
    const cine_pose_t p = {600.0f, 0.0f, 120.0f, 0.0f, 0.0f};
    int16_t angles[N];
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, cine_inverse_butees(so101, &butees, &p, 0, angles));
}

static void test_inverse_butees_garde_q1_actuel(void)
{
    const cine_geometrie_t geo = {100.0f, 0.0f, 100.0f, 100.0f, 50.0f, {0.0f, 0.0f, 0.0f}};
    const cine_pose_t p = {0.0f, 0.0f, 250.0f, DEG(90.0f), 0.0f};
    /* Cette pose demande 150° à l'épaule : butées larges. */
    const butees_t larges = {{-1800, -1800, -1800, -1800, -1800}, {1799, 1799, 1799, 1799, 1799}};
    int16_t angles[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(&geo, &larges, &p, -250, angles));
    TEST_ASSERT_EQUAL_INT16(-250, angles[0]);
}

static void test_conversions(void)
{
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, PI_F / 2.0f, cine_rad(900));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -PI_F, cine_rad(-1800));
    TEST_ASSERT_EQUAL_INT16(900, cine_dixiemes(PI_F / 2.0f));
    TEST_ASSERT_EQUAL_INT16(-1800, cine_dixiemes(-PI_F));
    TEST_ASSERT_EQUAL_INT16(1, cine_dixiemes(DEG(0.06f)));   /* arrondi au plus proche */
    TEST_ASSERT_EQUAL_INT16(-1, cine_dixiemes(DEG(-0.06f))); /* symétrique */
    TEST_ASSERT_EQUAL_INT16(0, cine_dixiemes(DEG(0.04f)));
    TEST_ASSERT_EQUAL_INT16(32767, cine_dixiemes(1000.0f));  /* borné */
    TEST_ASSERT_EQUAL_INT16(-32767, cine_dixiemes(-1000.0f));
    TEST_ASSERT_EQUAL_INT16(0, cine_dixiemes(NAN));
    for (int16_t a = -1800; a <= 1799; a++) /* aller-retour exact sur toute la course */
    {
        TEST_ASSERT_EQUAL_INT16(a, cine_dixiemes(cine_rad(a)));
    }
}

static void test_pointeurs_nuls(void)
{
    const float q0[N] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    const cine_pose_t p = {250.0f, 0.0f, 150.0f, 0.0f, 0.0f};
    float q[N];
    int16_t angles[N];
    cine_pose_t sortie;
    cine_directe(NULL, q0, &sortie);
    cine_directe(so101, NULL, &sortie);
    cine_directe(so101, q0, NULL);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, cine_inverse(NULL, &p, 0.0f, q));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, cine_inverse(so101, NULL, 0.0f, q));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, cine_inverse(so101, &p, 0.0f, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, cine_inverse_butees(so101, NULL, &p, 0, angles));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, cine_inverse_butees(so101, &butees, &p, 0, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_directe_bras_tendu);
    RUN_TEST(test_directe_base_tournee_et_bras_vertical);
    RUN_TEST(test_directe_base_a_gauche);
    RUN_TEST(test_directe_avec_decalages);
    RUN_TEST(test_directe_conforme_au_modele_urdf);
    RUN_TEST(test_inverse_retrouve_le_modele_urdf);
    RUN_TEST(test_aller_retour_so101);
    RUN_TEST(test_aller_retour_avec_decalages);
    RUN_TEST(test_inverse_bras_tendu);
    RUN_TEST(test_inverse_a_un_cheveu_de_la_portee);
    RUN_TEST(test_inverse_coude_en_haut);
    RUN_TEST(test_inverse_trop_loin);
    RUN_TEST(test_inverse_trop_pres);
    RUN_TEST(test_inverse_pose_non_finie);
    RUN_TEST(test_inverse_sur_l_axe_de_la_base_garde_q1);
    RUN_TEST(test_inverse_angles_ramenes_dans_un_tour);
    RUN_TEST(test_inverse_butees_accepte);
    RUN_TEST(test_inverse_butees_refuse_hors_butees);
    RUN_TEST(test_inverse_butees_refuse_hors_atteinte);
    RUN_TEST(test_inverse_butees_garde_q1_actuel);
    RUN_TEST(test_conversions);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
