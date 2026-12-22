/**
 * @file test_jog.c
 * @brief Tests de firmware/ra4e2/robot/jog (doc 08 § 4.4).
 */
#include <math.h>
#include <string.h>

#include "jog.h"
#include "unity.h"

#define N JOG_NB_ARTICULATIONS

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const int16_t repos[N] = {0, 700, -1300, 600, 0};
static const ligne_limites_t limites = {600U, 200U, 80U}; /* 60°/s, 200°/s², 80 mm/s */

#define DV_ART  20.0f                              /* a_max × 10 ms, en 0,1°/s */
#define DV_CART (80.0f * 2000.0f / 600.0f * 0.01f) /* a_cart × 10 ms, en mm/s */

static jog_t j;
static int16_t consigne[N];

void setUp(void)
{
    jog_init(&j);
    memcpy(consigne, repos, sizeof repos);
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, &butees, repos));
}

void tearDown(void) {}

static bool cycle(bool arret)
{
    return jog_avancer(&j, &limites, arret, consigne);
}

static cine_pose_t pose_de(const float q[N])
{
    float rad[N];
    for (size_t i = 0U; i < N; i++)
    {
        rad[i] = q[i] * 3.14159265f / 1800.0f;
    }
    cine_pose_t p;
    cine_directe(&CINE_GEOMETRIE_SO101, rad, &p);
    return p;
}

/* --- Articulaire ------------------------------------------------------------------------ */

static void test_immobile_sans_ordre(void)
{
    for (unsigned i = 0U; i < 10U; i++)
    {
        TEST_ASSERT_FALSE(cycle(false));
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, consigne, N);
}

static void test_rampe_articulaire(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, 600));
    float v_avant = 0.0f;
    for (unsigned k = 1U; k <= 40U; k++)
    {
        TEST_ASSERT_FALSE(cycle(false));
        TEST_ASSERT_TRUE(fabsf(j.v - v_avant) <= DV_ART + 1e-3f); /* accélération ≤ a_max */
        v_avant = j.v;
    }
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 600.0f, j.v);
    /* ∫v : 20 + 40 + … + 600 (30 cycles), puis 10 cycles à 600 → 153 dixièmes. */
    TEST_ASSERT_INT_WITHIN(1, 153, consigne[0]);
    for (size_t i = 1U; i < N; i++)
    {
        TEST_ASSERT_EQUAL_INT16(repos[i], consigne[i]);
    }
}

static void test_vitesse_bornee(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 2U, -30000));
    for (unsigned k = 0U; k < 60U; k++)
    {
        (void)cycle(false);
    }
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, -600.0f, j.v);
}

/* Avance jusqu'à l'arrêt sur une butée ; vérifie l'accélération et la butée à chaque cycle. */
static void jusqu_a_la_butee(size_t i, int16_t borne, bool vers_le_haut)
{
    const int16_t depart_q = consigne[i];
    float v_avant = 0.0f;
    unsigned arrivee = 0U;
    unsigned immobile = 0U;
    for (unsigned k = 1U; k <= 500U; k++)
    {
        (void)cycle(false);
        if ((arrivee == 0U) && (consigne[i] == borne))
        {
            arrivee = k;
        }
        if ((immobile == 0U) && (k > 1U) && (j.v == 0.0f))
        {
            immobile = k;
        }
        TEST_ASSERT_TRUE(fabsf(j.v - v_avant) <= DV_ART + 0.5f);
        v_avant = j.v;
        if (vers_le_haut)
        {
            TEST_ASSERT_TRUE(j.q[i] <= (float)borne);
        }
        else
        {
            TEST_ASSERT_TRUE(j.q[i] >= (float)borne);
        }
    }
    TEST_ASSERT_EQUAL_INT16(borne, consigne[i]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, j.v);
    /* Sans reptation : 30 cycles d'accélération, 30 de freinage (180 dixièmes en tout), le reste à 600. */
    const unsigned ideal = 60U + (unsigned)ceilf((fabsf((float)borne - (float)depart_q) - 180.0f) / 6.0f);
    TEST_ASSERT_TRUE(arrivee <= ideal);
    TEST_ASSERT_TRUE(immobile <= ideal + 1U); /* vitesse exactement nulle : pas d'approche sans fin */
}

static void test_arret_en_douceur_sur_la_butee_max(void)
{
    const int16_t depart[N] = {700, 700, -1300, 600, 0};
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, &butees, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, 600));
    jusqu_a_la_butee(0U, 1100, true);
}

static void test_arret_en_douceur_sur_la_butee_min(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 2U, -600));
    jusqu_a_la_butee(1U, -900, false);
}

static void test_depart_contre_la_butee(void)
{
    /* Sur la butée, puis un peu au-delà (consigne prise sur une mesure). */
    static const int16_t bases[2] = {1100, 1103};
    for (size_t b = 0U; b < 2U; b++)
    {
        const int16_t depart[N] = {bases[b], 700, -1300, 600, 0};
        TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, &butees, depart));
        TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, 600));
        for (unsigned k = 0U; k < 10U; k++)
        {
            (void)cycle(false);
            TEST_ASSERT_EQUAL_INT16(bases[b], consigne[0]);
        }
        TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, -600)); /* on peut repartir dans l'autre sens */
        for (unsigned k = 0U; k < 10U; k++)
        {
            (void)cycle(false);
        }
        TEST_ASSERT_TRUE(consigne[0] < bases[b]);
    }
}

static void test_arret_controle(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, 600));
    for (unsigned k = 0U; k < 30U; k++)
    {
        (void)cycle(false);
    }
    float v_avant = j.v;
    unsigned n = 0U;
    while (!cycle(true))
    {
        TEST_ASSERT_TRUE(fabsf(j.v - v_avant) <= DV_ART + 1e-3f);
        v_avant = j.v;
        n++;
        TEST_ASSERT_TRUE(n < 100U);
    }
    TEST_ASSERT_TRUE(n >= 28U); /* 600 → 0 à 20 par cycle : pas d'arrêt brutal */
    TEST_ASSERT_FALSE(j.actif);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, j.v);
    const int16_t fige = consigne[0];
    TEST_ASSERT_TRUE(cycle(true)); /* inactif : fini, consigne intacte */
    TEST_ASSERT_EQUAL_INT16(fige, consigne[0]);
}

static void test_vitesse_nulle_reste_actif(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 3U, 300));
    for (unsigned k = 0U; k < 20U; k++)
    {
        (void)cycle(false);
    }
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 3U, 0));
    for (unsigned k = 0U; k < 20U; k++)
    {
        TEST_ASSERT_FALSE(cycle(false)); /* immobile, mais toujours en MANUEL */
    }
    TEST_ASSERT_EQUAL_FLOAT(0.0f, j.v);
    TEST_ASSERT_TRUE(j.actif);
}

static void test_changement_d_axe(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, 600));
    for (unsigned k = 0U; k < 30U; k++)
    {
        (void)cycle(false);
    }
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 5U, 600));
    unsigned k = 0U;
    while (j.axe_actif == 1U)
    {
        (void)cycle(false);
        TEST_ASSERT_EQUAL_INT16(repos[4], consigne[4]); /* le poignet attend l'arrêt de la base */
        k++;
        TEST_ASSERT_TRUE(k < 100U);
    }
    TEST_ASSERT_TRUE(k >= 29U);
    for (unsigned n = 0U; n < 10U; n++)
    {
        (void)cycle(false);
    }
    TEST_ASSERT_TRUE(consigne[4] > repos[4]);
}

static void test_changement_de_repere(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 1U, 600));
    for (unsigned k = 0U; k < 30U; k++)
    {
        (void)cycle(false);
    }
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 0U, 80)); /* même numéro d'axe, autre repère */
    unsigned k = 0U;
    while (j.repere_actif == JOG_REPERE_ARTICULAIRE)
    {
        (void)cycle(false);
        k++;
        TEST_ASSERT_TRUE(k < 100U);
    }
    TEST_ASSERT_TRUE(k >= 29U); /* la base a d'abord fini de freiner */
    const cine_pose_t p0 = pose_de(j.q);
    for (unsigned n = 0U; n < 20U; n++)
    {
        (void)cycle(false);
    }
    const cine_pose_t p = pose_de(j.q);
    TEST_ASSERT_TRUE(p.x > p0.x + 2.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p0.y, p.y);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p0.z, p.z);
}

/* --- Cartésien -------------------------------------------------------------------------- */

static void test_cartesien_x_en_ligne_droite(void)
{
    const cine_pose_t p0 = pose_de(j.q);
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 0U, 80));
    float x_avant = p0.x;
    float v_avant = 0.0f;
    for (unsigned k = 0U; k < 60U; k++)
    {
        TEST_ASSERT_FALSE(cycle(false));
        const cine_pose_t p = pose_de(j.q);
        const float v = (p.x - x_avant) / 0.01f;
        TEST_ASSERT_TRUE(fabsf(v - v_avant) <= DV_CART + 0.1f);
        x_avant = p.x;
        v_avant = v;
        TEST_ASSERT_FLOAT_WITHIN(0.05f, p0.y, p.y);
        TEST_ASSERT_FLOAT_WITHIN(0.05f, p0.z, p.z);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, p0.tangage, p.tangage);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, p0.roulis, p.roulis);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 80.0f, v_avant);
    /* 30 cycles de rampe (≈ 12,4 mm), puis 30 cycles à 80 mm/s (24 mm). */
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 36.4f, x_avant - p0.x);
}

static void test_cartesien_bord_de_l_espace_atteignable(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 0U, 80));
    cine_pose_t p = pose_de(j.q);
    float x_avant = p.x;
    float v_avant = 0.0f;
    for (unsigned k = 0U; k < 1500U; k++)
    {
        (void)cycle(false);
        p = pose_de(j.q);
        const float v = (p.x - x_avant) / 0.01f;
        TEST_ASSERT_TRUE(v >= -1e-3f);                           /* jamais de recul */
        TEST_ASSERT_TRUE(fabsf(v - v_avant) <= DV_CART * 1.05f); /* ni d'arrêt brutal au bord */
        x_avant = p.x;
        v_avant = v;
        TEST_ASSERT_TRUE(butees_respectees(&butees, consigne));
    }
    TEST_ASSERT_TRUE(fabsf(j.v) <= DV_CART + 1e-3f); /* arrêté au bord (au plus un pas de rampe) */
    TEST_ASSERT_TRUE(p.x > 300.0f);                  /* et il est bien allé loin */
}

static void test_cartesien_roulis(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 4U, 300));
    for (unsigned k = 0U; k < 20U; k++)
    {
        (void)cycle(false);
    }
    TEST_ASSERT_TRUE(consigne[4] > 0);
    for (size_t i = 0U; i < 4U; i++)
    {
        TEST_ASSERT_INT_WITHIN(1, repos[i], consigne[i]);
    }
}

static void test_cartesien_refuse_coude_en_bas(void)
{
    const int16_t coude_en_bas[N] = {0, 300, 90, 0, 0};
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, &butees, coude_en_bas));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 2U, 50));
    for (unsigned k = 0U; k < 20U; k++)
    {
        (void)cycle(false);
        TEST_ASSERT_EQUAL_INT16_ARRAY(coude_en_bas, consigne, N); /* pas de bascule de coude */
    }
    TEST_ASSERT_EQUAL_FLOAT(0.0f, j.v);
}

static void test_cartesien_y_et_tangage(void)
{
    const cine_pose_t p0 = pose_de(j.q);
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 1U, -50));
    for (unsigned k = 0U; k < 40U; k++)
    {
        (void)cycle(false);
    }
    cine_pose_t p = pose_de(j.q);
    TEST_ASSERT_TRUE(p.y < p0.y - 10.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p0.x, p.x);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p0.z, p.z);

    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 1U, 0));
    for (unsigned k = 0U; k < 40U; k++)
    {
        (void)cycle(false);
    }
    const cine_pose_t p1 = pose_de(j.q);
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 3U, 200)); /* l'outil se relève sur place */
    for (unsigned k = 0U; k < 60U; k++)
    {
        (void)cycle(false);
    }
    p = pose_de(j.q);
    /* 20 + 40 + … + 200 (10 cycles) puis 50 cycles à 200 : 111 dixièmes de degré. */
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 111.0f * 3.14159265f / 1800.0f, p.tangage - p1.tangage);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p1.x, p.x);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p1.y, p.y);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, p1.z, p.z);
}

static void test_cartesien_contre_une_butee(void)
{
    /* Poignet en butée : relever l'outil sur place demanderait de la dépasser. */
    const int16_t depart[N] = {0, 700, -1300, 950, 0};
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, &butees, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 3U, 200));
    for (unsigned k = 0U; k < 20U; k++)
    {
        TEST_ASSERT_FALSE(cycle(false));
        TEST_ASSERT_EQUAL_INT16_ARRAY(depart, consigne, N);
    }
}

static void test_cartesien_freine_avant_une_butee(void)
{
    /* Roulis à pleine vitesse vers sa butée (150°) : c'est le point d'arrêt qui fait freiner. */
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 4U, 600));
    float v_avant = 0.0f;
    for (unsigned k = 0U; k < 400U; k++)
    {
        (void)cycle(false);
        TEST_ASSERT_TRUE(fabsf(j.v - v_avant) <= DV_ART + 1e-3f);
        v_avant = j.v;
        TEST_ASSERT_TRUE(consigne[4] <= 1500);
    }
    TEST_ASSERT_EQUAL_FLOAT(0.0f, j.v);
    TEST_ASSERT_TRUE(consigne[4] >= 1499); /* arrêté contre la butée */
}

static void test_cartesien_sur_l_axe_de_la_base(void)
{
    /* Outil à la verticale de la base : la base garde son angle (30°) pendant la descente. */
    static const cine_geometrie_t geo = {0.0f, 0.0f, 100.0f, 90.0f, 0.0f, {0.0f, 0.0f, 0.0f}};
    static const butees_t larges = {{-1800, -1800, -1800, -1800, -1800}, {1799, 1799, 1799, 1799, 1799}};
    const cine_pose_t p_depart = {0.0f, 0.0f, 120.0f, 0.0f, 0.0f};
    int16_t depart[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(&geo, &larges, &p_depart, 300, depart));
    TEST_ASSERT_EQUAL_INT16(300, depart[0]);
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &geo, &larges, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 2U, -50));
    for (unsigned k = 0U; k < 30U; k++)
    {
        (void)cycle(false);
        TEST_ASSERT_EQUAL_INT16(300, consigne[0]);
    }
    TEST_ASSERT_TRUE(j.pose.z < 110.0f);
}

static void test_cartesien_ne_saute_pas_un_trou(void)
{
    /*
     * Bras de 100 + 90 mm : le poignet ne peut pas approcher l'épaule à moins de 10 mm.
     * Une descente verticale à 9,9 mm de l'épaule traverse ce trou sur 2,8 mm
     * (|z| < 1,41), moins que la distance de freinage à pleine vitesse : le point d'arrêt
     * pourrait tomber au-delà. Le bras ne saute pas par-dessus : il ralentit (le coude
     * se replie de plus en plus vite) et s'arrête juste avant, sans arrêt brutal.
     */
    static const cine_geometrie_t geo = {0.0f, 0.0f, 100.0f, 90.0f, 0.0f, {0.0f, 0.0f, 0.0f}};
    static const butees_t larges = {{-1800, -1800, -1800, -1800, -1800}, {1799, 1799, 1799, 1799, 1799}};
    static const ligne_limites_t rapides = {3600U, 2000U, 300U};
    const cine_pose_t p_depart = {9.9f, 0.0f, 40.0f, 0.0f, 0.0f};
    int16_t depart[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(&geo, &larges, &p_depart, 0, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_demarrer(&j, &geo, &larges, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 2U, -300));
    const float dv = 2000.0f * 10.0f * 0.01f * 300.0f / 3600.0f;
    for (unsigned k = 0U; k < 300U; k++)
    {
        const float v_avant = j.v;
        (void)jog_avancer(&j, &rapides, false, consigne);
        TEST_ASSERT_TRUE(fabsf(j.v - v_avant) <= dv + 1e-3f);
        TEST_ASSERT_TRUE(j.pose.z > 1.41f); /* jamais dans le trou ni au-delà */
    }
    TEST_ASSERT_EQUAL_FLOAT(0.0f, j.v);
    TEST_ASSERT_TRUE(j.pose.z < 2.0f); /* arrêté au bord */
}

/* --- Ordres et pointeurs nuls ----------------------------------------------------------- */

static void test_ordres_invalides(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_ordre(&j, 2U, 1U, 10));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_ordre(&j, 0U, 0U, 10));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_ordre(&j, 0U, 6U, 10));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_ordre(&j, 1U, 5U, 10));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 0U, 5U, 10));
    TEST_ASSERT_EQUAL(STATUT_OK, jog_ordre(&j, 1U, 4U, 10));
    TEST_ASSERT_EQUAL_INT16(10, j.vitesse);
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, jog_ordre(&j, 1U, 5U, 99));
    TEST_ASSERT_EQUAL_INT16(10, j.vitesse); /* un ordre refusé ne remplace pas le précédent */

    jog_t inactif;
    jog_init(&inactif);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, jog_ordre(&inactif, 0U, 1U, 10));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, jog_ordre(NULL, 0U, 1U, 10));
}

static void test_pointeurs_nuls(void)
{
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, jog_demarrer(NULL, &CINE_GEOMETRIE_SO101, &butees, repos));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, jog_demarrer(&j, NULL, &butees, repos));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, NULL, repos));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, jog_demarrer(&j, &CINE_GEOMETRIE_SO101, &butees, NULL));
    TEST_ASSERT_TRUE(jog_avancer(NULL, &limites, false, consigne));
    TEST_ASSERT_TRUE(jog_avancer(&j, NULL, false, consigne));
    TEST_ASSERT_TRUE(jog_avancer(&j, &limites, false, NULL));
    jog_init(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_immobile_sans_ordre);
    RUN_TEST(test_rampe_articulaire);
    RUN_TEST(test_vitesse_bornee);
    RUN_TEST(test_arret_en_douceur_sur_la_butee_max);
    RUN_TEST(test_arret_en_douceur_sur_la_butee_min);
    RUN_TEST(test_depart_contre_la_butee);
    RUN_TEST(test_arret_controle);
    RUN_TEST(test_vitesse_nulle_reste_actif);
    RUN_TEST(test_changement_d_axe);
    RUN_TEST(test_changement_de_repere);
    RUN_TEST(test_cartesien_x_en_ligne_droite);
    RUN_TEST(test_cartesien_bord_de_l_espace_atteignable);
    RUN_TEST(test_cartesien_roulis);
    RUN_TEST(test_cartesien_refuse_coude_en_bas);
    RUN_TEST(test_cartesien_y_et_tangage);
    RUN_TEST(test_cartesien_contre_une_butee);
    RUN_TEST(test_cartesien_freine_avant_une_butee);
    RUN_TEST(test_cartesien_sur_l_axe_de_la_base);
    RUN_TEST(test_cartesien_ne_saute_pas_un_trou);
    RUN_TEST(test_ordres_invalides);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
