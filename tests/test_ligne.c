/**
 * @file test_ligne.c
 * @brief Tests de firmware/ra4e2/robot/ligne (doc 08 § 4.2 et § 6).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "ligne.h"
#include "unity.h"

#define N         LIGNE_NB_ARTICULATIONS
#define PI_F      3.14159265f
#define DEG(x)    ((x) * PI_F / 180.0f)
#define MAX_CYCLE 20000U
#define DV_MAX    20.0f /* a_max × 10 ms = 200 °/s² × 0,01 s, en 0,1°/s */

static const cine_geometrie_t *const so101 = &CINE_GEOMETRIE_SO101;
static const ligne_limites_t limites = {600U, 200U, 80U}; /* 60 °/s, 200 °/s², 80 mm/s */
static const butees_t larges = {{-1800, -1800, -1800, -1800, -1800}, {1799, 1799, 1799, 1799, 1799}};
static butees_t butees;

/* Bras replié, outil horizontal (position de repos de la page web) : x 297, z 109 mm. */
static const int16_t repos[N] = {0, 700, -1300, 600, 0};
static const cine_pose_t cible = {250.0f, 80.0f, 180.0f, DEG(-30.0f), DEG(20.0f)};

static ligne_t ligne;

void setUp(void)
{
    const butees_t b = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
    butees = b;
    memset(&ligne, 0, sizeof ligne);
}

void tearDown(void) {}

static void position(const float q_dixiemes[N], float p[3])
{
    float q[N];
    cine_pose_t pose;
    for (unsigned i = 0U; i < N; i++)
    {
        q[i] = DEG(q_dixiemes[i] / 10.0f);
    }
    cine_directe(so101, q, &pose);
    p[0] = pose.x;
    p[1] = pose.y;
    p[2] = pose.z;
}

static void position_repos(float p[3])
{
    float qd[N];
    for (unsigned i = 0U; i < N; i++)
    {
        qd[i] = (float)repos[i];
    }
    position(qd, p);
}

static float distance(const float a[3], const float b[3])
{
    const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    return sqrtf((d[0] * d[0]) + (d[1] * d[1]) + (d[2] * d[2]));
}

/* Distance du point p à la droite (a, b). */
static float distance_droite(const float p[3], const float a[3], const float b[3])
{
    const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float w[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    const float c[3] = {(u[1] * w[2]) - (u[2] * w[1]), (u[2] * w[0]) - (u[0] * w[2]), (u[0] * w[1]) - (u[1] * w[0])};
    return sqrtf((c[0] * c[0]) + (c[1] * c[1]) + (c[2] * c[2])) / distance(a, b);
}

static unsigned jusqu_a_la_fin(int16_t consigne[N])
{
    unsigned n = 1U;
    while (!ligne_avancer(&ligne, consigne))
    {
        n++;
        TEST_ASSERT_TRUE(n < MAX_CYCLE);
    }
    return n;
}

/* --- Trajet suivi ----------------------------------------------------------------------- */

static void test_suit_la_droite_et_arrive(void)
{
    float depart[3];
    const float arrivee[3] = {cible.x, cible.y, cible.z};
    int16_t consigne[N];
    position_repos(depart);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 297.0f, depart[0]); /* même repère que la page web */
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 109.0f, depart[2]);

    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    float pire = 0.0f;
    unsigned n = 0U;
    bool fini = false;
    while (!fini)
    {
        fini = ligne_avancer(&ligne, consigne);
        float p[3];
        position(ligne.q, p);
        pire = fmaxf(pire, distance_droite(p, depart, arrivee));
        /* L'outil ne dépasse jamais l'arrivée. */
        TEST_ASSERT_TRUE(distance(depart, p) <= distance(depart, arrivee) + 0.01f);
        for (unsigned i = 0U; i < N; i++) /* consigne = angle arrondi au plus proche */
        {
            TEST_ASSERT_TRUE(fabsf((float)consigne[i] - ligne.q[i]) <= 0.5f);
        }
        n++;
        TEST_ASSERT_TRUE(n < MAX_CYCLE);
    }
    TEST_ASSERT_TRUE(pire < 0.1f); /* doc 08 § 6 */
    TEST_ASSERT_FALSE(ligne.interrompue);

    int16_t attendu[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &butees, &cible, 0, attendu));
    TEST_ASSERT_EQUAL_INT16_ARRAY(attendu, consigne, N);
    TEST_ASSERT_EQUAL_FLOAT(ligne.duree_ms, ligne.t_ms);

    /* Après l'arrivée, la consigne ne bouge plus. */
    int16_t encore[N];
    TEST_ASSERT_TRUE(ligne_avancer(&ligne, encore));
    TEST_ASSERT_EQUAL_INT16_ARRAY(consigne, encore, N);
}

static void test_premier_cycle_part_du_depart(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    TEST_ASSERT_FALSE(ligne_avancer(&ligne, consigne));
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_INT_WITHIN(1, repos[i], consigne[i]); /* le profil démarre en douceur */
    }
}

static void test_orientation_suit_le_profil(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 4000U, &limites));
    for (unsigned c = 1U; c <= 400U; c++)
    {
        (void)ligne_avancer(&ligne, consigne);
        const float s = traj_profil((10.0f * (float)c) / 4000.0f);
        const float tangage = DEG((ligne.q[1] + ligne.q[2] + ligne.q[3]) / 10.0f);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, ligne.depart.tangage + (ligne.delta.tangage * s), tangage);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, ligne.depart.roulis + (ligne.delta.roulis * s), DEG(ligne.q[4] / 10.0f));
    }
}

/* --- Durée ------------------------------------------------------------------------------ */

static void test_duree_minimale_respecte_les_vitesses(void)
{
    int16_t consigne[N];
    float precedente[3];
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    TEST_ASSERT_TRUE(ligne.duree_ms > 0.0f);
    position(ligne.q, precedente);
    float v_cart = 0.0f;
    float v_art = 0.0f;
    bool fini = false;
    while (!fini)
    {
        fini = ligne_avancer(&ligne, consigne);
        float p[3];
        position(ligne.q, p);
        v_cart = fmaxf(v_cart, distance(precedente, p) / 0.01f);
        for (unsigned i = 0U; i < N; i++)
        {
            v_art = fmaxf(v_art, fabsf(ligne.v[i]));
        }
        memcpy(precedente, p, sizeof p);
    }
    TEST_ASSERT_TRUE(v_cart <= 80.0f * 1.01f);
    TEST_ASSERT_TRUE(v_art <= 600.0f * 1.05f);
    /* Et la durée n'est pas gaspillée : une des deux vitesses est presque atteinte. */
    TEST_ASSERT_TRUE((v_cart > 80.0f * 0.95f) || (v_art > 600.0f * 0.9f));
    TEST_ASSERT_FALSE(ligne.interrompue);
}

static void test_duree_limitee_par_la_vitesse_cartesienne(void)
{
    /* Articulations très rapides : c'est la vitesse de l'outil qui fixe la durée. */
    const ligne_limites_t rapides = {3600U, 2000U, 80U};
    float depart[3];
    position_repos(depart);
    const float arrivee[3] = {cible.x, cible.y, cible.z};
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &rapides));
    TEST_ASSERT_FLOAT_WITHIN(1.0f, ceilf(1875.0f * distance(depart, arrivee) / 80.0f), ligne.duree_ms);
}

static void test_duree_limitee_par_l_acceleration(void)
{
    /* Accélération faible : la durée vient de a_max, comme pour un trajet articulaire. */
    const ligne_limites_t lentes = {3600U, 10U, 300U};
    const traj_limites_t articulaires = {3600U, 10U};
    int16_t arrivee[N];
    uint32_t attendu = 0U;
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &butees, &cible, 0, arrivee));
    TEST_ASSERT_EQUAL(STATUT_OK, traj_duree_min(repos, arrivee, &articulaires, &attendu));
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &lentes));
    TEST_ASSERT_EQUAL_FLOAT((float)attendu, ligne.duree_ms);
}

static void test_arrivee_a_la_verticale_de_la_base(void)
{
    /* Droite radiale vers l'axe de la base : la base garde son angle (30°) jusqu'au bout. */
    const cine_pose_t a = {25.98f, 15.0f, 300.0f, DEG(90.0f), 0.0f};
    const cine_pose_t axe = {0.0f, 0.0f, 300.0f, DEG(90.0f), 0.0f};
    int16_t depart[N];
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &larges, &a, 0, depart));
    TEST_ASSERT_EQUAL_INT16(300, depart[0]);
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &larges, depart, &axe, 0U, &limites));
    (void)jusqu_a_la_fin(consigne);
    TEST_ASSERT_FALSE(ligne.interrompue);
    TEST_ASSERT_EQUAL_INT16(300, consigne[0]);
}

static void test_duree_imposee(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 6000U, &limites));
    TEST_ASSERT_EQUAL_UINT(600U, jusqu_a_la_fin(consigne));
}

static void test_duree_trop_courte(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, ligne_preparer(&ligne, so101, &butees, repos, &cible, 300U, &limites));
}

static void test_limites_nulles(void)
{
    const ligne_limites_t sans_v = {0U, 200U, 80U};
    const ligne_limites_t sans_a = {600U, 0U, 80U};
    const ligne_limites_t sans_vc = {600U, 200U, 0U};
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &sans_v));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &sans_a));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &sans_vc));
}

static void test_sans_mouvement(void)
{
    float q[N];
    cine_pose_t ici;
    int16_t consigne[N];
    for (unsigned i = 0U; i < N; i++)
    {
        q[i] = cine_rad(repos[i]);
    }
    cine_directe(so101, q, &ici);
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &ici, 0U, &limites));
    TEST_ASSERT_TRUE(ligne_avancer(&ligne, consigne));
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_INT_WITHIN(1, repos[i], consigne[i]);
    }
}

/* --- Trajets refusés -------------------------------------------------------------------- */

static void test_cible_hors_atteinte(void)
{
    const cine_pose_t loin = {600.0f, 0.0f, 120.0f, 0.0f, 0.0f};
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, ligne_preparer(&ligne, so101, &butees, repos, &loin, 0U, &limites));
}

static void test_cible_hors_butees(void)
{
    const cine_pose_t derriere = {-200.0f, 115.0f, 150.0f, 0.0f, 0.0f};
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, ligne_preparer(&ligne, so101, &butees, repos, &derriere, 0U, &limites));
}

static void test_trajet_traverse_une_zone_inaccessible(void)
{
    /* Avant-bras court : le poignet ne peut pas approcher l'épaule à moins de 100 mm.
     * Les deux bouts sont accessibles, le milieu de la droite ne l'est pas. */
    const cine_geometrie_t geo = {100.0f, 0.0f, 150.0f, 50.0f, 50.0f, {0.0f, 0.0f, 0.0f}};
    const cine_pose_t haut = {110.0f, 0.0f, 190.0f, 0.0f, 0.0f};
    const cine_pose_t bas = {110.0f, 0.0f, 10.0f, 0.0f, 0.0f};
    int16_t depart[N];
    int16_t arrivee[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(&geo, &larges, &haut, 0, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(&geo, &larges, &bas, 0, arrivee));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, ligne_preparer(&ligne, &geo, &larges, depart, &bas, 0U, &limites));
}

static void test_trajet_hors_butees_au_milieu(void)
{
    /* De droite à gauche devant le bras : au milieu, l'outil est plus près de la base
     * et l'épaule doit se lever davantage qu'aux deux bouts. */
    const cine_pose_t droite = {300.0f, -150.0f, 100.0f, 0.0f, 0.0f};
    const cine_pose_t gauche = {300.0f, 150.0f, 100.0f, 0.0f, 0.0f};
    const cine_pose_t centre = {300.0f, 0.0f, 100.0f, 0.0f, 0.0f};
    int16_t depart[N];
    int16_t bout[N];
    int16_t milieu[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &butees, &droite, 0, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &butees, &gauche, 0, bout));
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &butees, &centre, 0, milieu));
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, depart, &gauche, 0U, &limites));

    TEST_ASSERT_TRUE(milieu[1] > bout[1] + 20);
    butees.max[1] = (int16_t)(bout[1] + 10); /* les bouts passent, le milieu non */
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, ligne_preparer(&ligne, so101, &butees, depart, &gauche, 0U, &limites));
}

static void test_depart_coude_en_bas(void)
{
    /* Le bras est coude en bas : la cinématique inverse (coude en haut) ne retrouve
     * pas ses angles, le premier cycle ferait un saut. */
    const int16_t coude_bas[N] = {0, 200, 600, -600, 0};
    float q[N];
    cine_pose_t ici; /* on vise la pose actuelle : seul le départ peut poser problème */
    for (unsigned i = 0U; i < N; i++)
    {
        q[i] = cine_rad(coude_bas[i]);
    }
    cine_directe(so101, q, &ici);
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, ligne_preparer(&ligne, so101, &larges, coude_bas, &ici, 0U, &limites));
}

static void test_trajet_par_l_axe_de_la_base(void)
{
    /* La droite passe à la verticale de la base : q1 y tourne d'un demi-tour d'un coup. */
    const cine_pose_t a = {30.0f, -100.0f, 300.0f, DEG(90.0f), 0.0f};
    const cine_pose_t b = {-30.0f, 100.0f, 300.0f, DEG(90.0f), 0.0f};
    int16_t depart[N];
    int16_t arrivee[N];
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &larges, &a, 0, depart));
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(so101, &larges, &b, 0, arrivee));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, ligne_preparer(&ligne, so101, &larges, depart, &b, 0U, &limites));
}

/* --- Arrêts ----------------------------------------------------------------------------- */

static void test_arret_controle_reste_sur_la_droite(void)
{
    int16_t consigne[N];
    float depart[3];
    const float arrivee[3] = {cible.x, cible.y, cible.z};
    position_repos(depart);
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    const unsigned moitie = (unsigned)(ligne.duree_ms / 20.0f);
    for (unsigned c = 0U; c < moitie; c++)
    {
        TEST_ASSERT_FALSE(ligne_avancer(&ligne, consigne));
    }
    ligne_arreter(&ligne);

    float v[N];
    memcpy(v, ligne.v, sizeof v);
    unsigned n = 0U;
    bool fini = false;
    while (!fini)
    {
        fini = ligne_avancer(&ligne, consigne);
        float p[3];
        position(ligne.q, p);
        TEST_ASSERT_TRUE(distance_droite(p, depart, arrivee) < 0.1f);
        for (unsigned i = 0U; i < N; i++)
        {
            TEST_ASSERT_TRUE(fabsf(ligne.v[i] - v[i]) <= DV_MAX);
        }
        memcpy(v, ligne.v, sizeof v);
        n++;
        TEST_ASSERT_TRUE(n < 100U); /* 60 °/s ÷ 200 °/s² = 0,3 s, avec de la marge */
    }
    TEST_ASSERT_TRUE(ligne.t_ms < ligne.duree_ms); /* arrêté avant l'arrivée */
    TEST_ASSERT_FALSE(ligne.interrompue);
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_TRUE(fabsf(ligne.v[i]) <= DV_MAX); /* dernier pas, presque à l'arrêt */
    }
    int16_t encore[N];
    TEST_ASSERT_TRUE(ligne_avancer(&ligne, encore));
    TEST_ASSERT_EQUAL_INT16_ARRAY(consigne, encore, N);
}

static void test_arret_apres_la_fin_sans_effet(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    (void)jusqu_a_la_fin(consigne);
    ligne_arreter(&ligne);
    TEST_ASSERT_FALSE(ligne.en_arret);
}

/* Freinage articulaire : chaque vitesse décroît de a_max × 10 ms au plus, sans changer de signe. */
static unsigned verifier_freinage(int16_t consigne[N])
{
    float v[N];
    memcpy(v, ligne.v, sizeof v);
    unsigned n = 0U;
    bool fini = ligne.fini;
    while (!fini)
    {
        fini = ligne_avancer(&ligne, consigne);
        TEST_ASSERT_TRUE(ligne.interrompue);
        TEST_ASSERT_TRUE(butees_respectees(&butees, consigne));
        for (unsigned i = 0U; i < N; i++)
        {
            TEST_ASSERT_TRUE(fabsf(ligne.v[i]) <= fabsf(v[i])); /* ne fait que ralentir */
            TEST_ASSERT_TRUE((ligne.v[i] * v[i]) >= 0.0f);     /* sans repartir en arrière */
            if (ligne.v[i] != 0.0f)
            {
                TEST_ASSERT_FLOAT_WITHIN(DV_MAX * 1.001f, v[i], ligne.v[i]);
            }
        }
        memcpy(v, ligne.v, sizeof v);
        n++;
        TEST_ASSERT_TRUE(n < 100U);
    }
    return n;
}

static void avancer_jusqu_au_milieu(int16_t consigne[N])
{
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    const unsigned moitie = (unsigned)(ligne.duree_ms / 20.0f);
    for (unsigned c = 0U; c < moitie; c++)
    {
        TEST_ASSERT_FALSE(ligne_avancer(&ligne, consigne));
    }
}

static void test_vitesse_excessive_interrompt(void)
{
    int16_t consigne[N];
    avancer_jusqu_au_milieu(consigne);
    float v[N];
    float q[N];
    memcpy(v, ligne.v, sizeof v);
    memcpy(q, ligne.q, sizeof q);
    float v_plus = 0.0f;
    for (unsigned i = 0U; i < N; i++)
    {
        v_plus = fmaxf(v_plus, fabsf(v[i]));
    }
    TEST_ASSERT_TRUE(v_plus > 100.0f); /* le bras bouge vraiment */

    ligne.v_max = 10.0f; /* simule une articulation qui s'emballe */
    TEST_ASSERT_FALSE(ligne_avancer(&ligne, consigne));
    TEST_ASSERT_TRUE(ligne.interrompue);
    /* Le premier cycle de freinage part des vitesses d'avant, pas du point refusé. */
    for (unsigned i = 0U; i < N; i++)
    {
        TEST_ASSERT_FLOAT_WITHIN(DV_MAX * 1.001f, v[i], ligne.v[i]);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, q[i] + (ligne.v[i] * 0.01f), ligne.q[i]);
    }
    const unsigned n = verifier_freinage(consigne);
    TEST_ASSERT_TRUE((float)n <= (v_plus / DV_MAX) + 1.0f); /* arrêté en v / a_max */
}

static void test_pose_inaccessible_en_route_interrompt(void)
{
    int16_t consigne[N];
    avancer_jusqu_au_milieu(consigne);
    /* Une butée se resserre juste devant l'articulation la plus rapide (simulation). */
    unsigned j = 0U;
    for (unsigned i = 1U; i < N; i++)
    {
        if (fabsf(ligne.v[i]) > fabsf(ligne.v[j]))
        {
            j = i;
        }
    }
    if (ligne.v[j] > 0.0f)
    {
        butees.max[j] = (int16_t)(consigne[j] + 1);
    }
    else
    {
        butees.min[j] = (int16_t)(consigne[j] - 1);
    }
    TEST_ASSERT_FALSE(ligne_avancer(&ligne, consigne));
    TEST_ASSERT_TRUE(ligne.interrompue);
    TEST_ASSERT_TRUE(butees_respectees(&butees, consigne));
    (void)verifier_freinage(consigne);
    TEST_ASSERT_TRUE(ligne.fini);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, ligne.v[j]); /* bloquée sur la butée */
}

/* --- Pointeurs nuls --------------------------------------------------------------------- */

static void test_pointeurs_nuls(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, ligne_preparer(NULL, so101, &butees, repos, &cible, 0U, &limites));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, ligne_preparer(&ligne, NULL, &butees, repos, &cible, 0U, &limites));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, ligne_preparer(&ligne, so101, NULL, repos, &cible, 0U, &limites));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, ligne_preparer(&ligne, so101, &butees, NULL, &cible, 0U, &limites));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, ligne_preparer(&ligne, so101, &butees, repos, NULL, 0U, &limites));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, NULL));
    TEST_ASSERT_TRUE(ligne_avancer(NULL, consigne));
    TEST_ASSERT_EQUAL(STATUT_OK, ligne_preparer(&ligne, so101, &butees, repos, &cible, 0U, &limites));
    TEST_ASSERT_TRUE(ligne_avancer(&ligne, NULL));
    ligne_arreter(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_suit_la_droite_et_arrive);
    RUN_TEST(test_premier_cycle_part_du_depart);
    RUN_TEST(test_orientation_suit_le_profil);
    RUN_TEST(test_duree_minimale_respecte_les_vitesses);
    RUN_TEST(test_duree_limitee_par_la_vitesse_cartesienne);
    RUN_TEST(test_duree_limitee_par_l_acceleration);
    RUN_TEST(test_arrivee_a_la_verticale_de_la_base);
    RUN_TEST(test_duree_imposee);
    RUN_TEST(test_duree_trop_courte);
    RUN_TEST(test_limites_nulles);
    RUN_TEST(test_sans_mouvement);
    RUN_TEST(test_cible_hors_atteinte);
    RUN_TEST(test_cible_hors_butees);
    RUN_TEST(test_trajet_traverse_une_zone_inaccessible);
    RUN_TEST(test_trajet_hors_butees_au_milieu);
    RUN_TEST(test_depart_coude_en_bas);
    RUN_TEST(test_trajet_par_l_axe_de_la_base);
    RUN_TEST(test_arret_controle_reste_sur_la_droite);
    RUN_TEST(test_arret_apres_la_fin_sans_effet);
    RUN_TEST(test_vitesse_excessive_interrompt);
    RUN_TEST(test_pose_inaccessible_en_route_interrompt);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
