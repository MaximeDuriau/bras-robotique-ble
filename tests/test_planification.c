/**
 * @file test_planification.c
 * @brief Tests de firmware/ra4e2/robot/planification (doc 02 § 4, doc 03 § 5.4).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "defauts.h"
#include "planification.h"
#include "unity.h"

#define N         PLAN_NB_ARTICULATIONS
#define PI_F      3.14159265f
#define DEG(x)    ((x) * PI_F / 180.0f)
#define MAX_CYCLE 20000U

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static plan_config_t config;
static machine_t m;
static mouvement_t mvt;

/* Bras au repos : replié, outil horizontal (x 297, z 109 mm). */
static const int16_t repos[N] = {0, 700, -1300, 600, 0};
static const int16_t cible_art[N] = {300, 500, -900, 200, 450};
static const plan_pose_t cible_pose = {250, 80, 180, -300, 200}; /* mm et 0,1° */

static void mettre_en_maintien(void)
{
    me_init(&m);
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

void setUp(void)
{
    const plan_config_t c = {&CINE_GEOMETRIE_SO101, &butees, {600U, 200U, 80U}, {0, 700, -1300, 600, 0}};
    config = c;
    mvt_init(&mvt);
    mettre_en_maintien();
}

void tearDown(void) {}

/* Exécute le mouvement comme la tâche commande, jusqu'au retour en MAINTIEN. */
static unsigned executer(int16_t consigne[N])
{
    unsigned n = 1U;
    while (!mvt_avancer(&mvt, m.etat == ETAT_ARRET_CONTROLE, consigne))
    {
        n++;
        TEST_ASSERT_TRUE(n < MAX_CYCLE);
    }
    me_arret_atteint(&m);
    return n;
}

static cine_pose_t en_float(const plan_pose_t *p)
{
    const cine_pose_t f = {(float)p->x, (float)p->y, (float)p->z, cine_rad(p->tangage), cine_rad(p->roulis)};
    return f;
}

/* --- MOVE_JOINTS ------------------------------------------------------------------------ */

static void test_articulaire_accepte_et_arrive(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, m.source);
    TEST_ASSERT_TRUE(mvt.actif);
    TEST_ASSERT_EQUAL(MVT_ARTICULAIRE, mvt.type);

    (void)executer(consigne);
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible_art, consigne, N);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_FALSE(mvt.actif);
}

static void test_articulaire_duree_imposee(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&m, &config, SOURCE_CONSOLE, repos, cible_art, 5000U, &mvt));
    TEST_ASSERT_EQUAL(SOURCE_CONSOLE, m.source);
    TEST_ASSERT_EQUAL_UINT(500U, executer(consigne));
}

static void test_articulaire_hors_butees(void)
{
    for (unsigned i = 0U; i < N; i++)
    {
        int16_t cible[N];
        memcpy(cible, cible_art, sizeof cible);
        cible[i] = (int16_t)(butees.max[i] + 1);
        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible, 0U, &mvt));
        cible[i] = (int16_t)(butees.min[i] - 1);
        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible, 0U, &mvt));
        cible[i] = butees.max[i]; /* les bornes elles-mêmes sont permises */
        TEST_ASSERT_NOT_EQUAL(STATUT_HORS_LIMITES,
                              plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible, 60000U, &mvt));
        mvt_init(&mvt);
        mettre_en_maintien();
    }
    int16_t cible[N];
    memcpy(cible, cible_art, sizeof cible);
    cible[2] = 200;
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible, 0U, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat); /* rien n'a bougé */
    TEST_ASSERT_FALSE(mvt.actif);
}

static void test_articulaire_duree_trop_courte(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 100U, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_FALSE(mvt.actif);
}

static void test_articulaire_refuse_hors_maintien(void)
{
    me_init(&m);
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U)); /* RELACHE */
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);
    TEST_ASSERT_FALSE(mvt.actif);
}

static void test_valeurs_verifiees_avant_l_etat(void)
{
    /* doc 03 § 5.4 : une valeur hors bornes est signalée comme telle, quel que soit l'état. */
    int16_t cible[N];
    memcpy(cible, cible_art, sizeof cible);
    cible[0] = 1200;
    me_init(&m);
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, 2U, &mvt));
}

static void test_ordre_pendant_un_mouvement_sans_effet(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    for (unsigned c = 0U; c < 50U; c++)
    {
        (void)mvt_avancer(&mvt, false, consigne);
    }
    const mouvement_t avant = mvt;
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, plan_articulaire(&m, &config, SOURCE_CONSOLE, consigne, repos, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, plan_home(&m, &config, SOURCE_CONSOLE, consigne, &mvt));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT,
                      plan_pose(&m, &config, SOURCE_CONSOLE, consigne, &cible_pose, 0U, PLAN_POSE_LIGNE, &mvt));
    TEST_ASSERT_EQUAL_MEMORY(&avant, &mvt, sizeof mvt); /* trajectoire en cours intacte */
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, m.source);
}

static void test_source_invalide(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_articulaire(&m, &config, (source_t)7, repos, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_FALSE(mvt.actif);
}

/* --- MOVE_POSE -------------------------------------------------------------------------- */

static void test_pose_articulaire(void)
{
    int16_t consigne[N];
    int16_t attendu[N];
    const cine_pose_t p = en_float(&cible_pose);
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(config.geo, &butees, &p, repos[0], attendu));
    TEST_ASSERT_EQUAL(STATUT_OK,
                      plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, PLAN_POSE_ARTICULAIRE, &mvt));
    TEST_ASSERT_EQUAL(MVT_ARTICULAIRE, mvt.type);
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    (void)executer(consigne);
    TEST_ASSERT_EQUAL_INT16_ARRAY(attendu, consigne, N);
}

static void test_pose_ligne(void)
{
    int16_t consigne[N];
    int16_t attendu[N];
    const cine_pose_t p = en_float(&cible_pose);
    TEST_ASSERT_EQUAL(STATUT_OK, cine_inverse_butees(config.geo, &butees, &p, repos[0], attendu));
    TEST_ASSERT_EQUAL(STATUT_OK, plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, PLAN_POSE_LIGNE, &mvt));
    TEST_ASSERT_EQUAL(MVT_LIGNE, mvt.type);
    (void)executer(consigne);
    TEST_ASSERT_EQUAL_INT16_ARRAY(attendu, consigne, N);
    TEST_ASSERT_FALSE(mvt_interrompu(&mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_pose_type_inconnu(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, 2U, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_pose_hors_atteinte(void)
{
    const plan_pose_t loin = {600, 0, 120, 0, 0};
    const mouvement_t avant = mvt;
    for (uint8_t type = 0U; type <= 1U; type++)
    {
        TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, plan_pose(&m, &config, SOURCE_LIAISON, repos, &loin, 0U, type, &mvt));
    }
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat); /* pas de MOUVEMENT sans trajectoire */
    TEST_ASSERT_EQUAL_MEMORY(&avant, &mvt, sizeof mvt); /* mouvement intact */
}

static void test_pose_hors_atteinte_refusee_d_abord_par_l_etat(void)
{
    const plan_pose_t loin = {600, 0, 120, 0, 0};
    me_init(&m);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, plan_pose(&m, &config, SOURCE_LIAISON, repos, &loin, 0U, 1U, &mvt));
}

static void test_pose_duree_trop_courte(void)
{
    for (uint8_t type = 0U; type <= 1U; type++)
    {
        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES,
                          plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 50U, type, &mvt));
    }
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_pose_unites(void)
{
    /* La pose est convertie depuis les unités de la liaison : mm et 0,1°. */
    int16_t consigne[N];
    float q[N];
    cine_pose_t atteinte;
    TEST_ASSERT_EQUAL(STATUT_OK,
                      plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, PLAN_POSE_ARTICULAIRE, &mvt));
    (void)executer(consigne);
    for (unsigned i = 0U; i < N; i++)
    {
        q[i] = cine_rad(consigne[i]);
    }
    cine_directe(config.geo, q, &atteinte);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 250.0f, atteinte.x);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 80.0f, atteinte.y);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 180.0f, atteinte.z);
    TEST_ASSERT_FLOAT_WITHIN(DEG(0.2f), DEG(-30.0f), atteinte.tangage);
    TEST_ASSERT_FLOAT_WITHIN(DEG(0.2f), DEG(20.0f), atteinte.roulis);
}

static void test_pose_garde_la_base_sur_l_axe(void)
{
    /* Outil à la verticale de la base : la base garde son angle actuel (30°). */
    const butees_t larges = {{-1800, -1800, -1800, -1800, -1800}, {1799, 1799, 1799, 1799, 1799}};
    const plan_pose_t axe = {0, 0, 300, 900, 0};
    const int16_t actuels[N] = {300, 700, -1300, 600, 0};
    int16_t consigne[N];
    config.butees = &larges;
    TEST_ASSERT_EQUAL(STATUT_OK,
                      plan_pose(&m, &config, SOURCE_LIAISON, actuels, &axe, 0U, PLAN_POSE_ARTICULAIRE, &mvt));
    (void)executer(consigne);
    TEST_ASSERT_EQUAL_INT16(300, consigne[0]);
}

/* --- HOME ------------------------------------------------------------------------------- */

static void test_home(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, plan_home(&m, &config, SOURCE_LIAISON, cible_art, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    (void)executer(consigne);
    TEST_ASSERT_EQUAL_INT16_ARRAY(repos, consigne, N);
}

static void test_home_refuse_hors_maintien(void)
{
    me_init(&m);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, plan_home(&m, &config, SOURCE_LIAISON, cible_art, &mvt));
}

/* --- Arrêts ----------------------------------------------------------------------------- */

static void verifier_stop(mvt_type_t type)
{
    int16_t consigne[N];
    const statut_t s = (type == MVT_LIGNE)
                           ? plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, PLAN_POSE_LIGNE, &mvt)
                           : plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 0U, &mvt);
    TEST_ASSERT_EQUAL(STATUT_OK, s);
    for (unsigned c = 0U; c < 60U; c++)
    {
        TEST_ASSERT_FALSE(mvt_avancer(&mvt, m.etat == ETAT_ARRET_CONTROLE, consigne));
    }
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    const unsigned n = executer(consigne);
    TEST_ASSERT_TRUE(n < 60U); /* 60 °/s ÷ 200 °/s² = 0,3 s */
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_FALSE(mvt.actif);
    if (type == MVT_LIGNE)
    {
        TEST_ASSERT_TRUE(mvt.ligne.t_ms < mvt.ligne.duree_ms); /* arrêté avant la cible */
    }
    else
    {
        TEST_ASSERT_TRUE(mvt.traj.t_ms < mvt.traj.duree_ms);
    }
}

static void test_stop_articulaire(void)
{
    verifier_stop(MVT_ARTICULAIRE);
}

static void test_stop_ligne(void)
{
    verifier_stop(MVT_LIGNE);
}

static void test_perte_de_la_source_arrete(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    for (unsigned c = 0U; c < 60U; c++)
    {
        (void)mvt_avancer(&mvt, m.etat == ETAT_ARRET_CONTROLE, consigne);
    }
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    (void)executer(consigne);
    TEST_ASSERT_TRUE(mvt.traj.t_ms < mvt.traj.duree_ms);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_ligne_interrompue_signalee(void)
{
    int16_t consigne[N];
    TEST_ASSERT_EQUAL(STATUT_OK, plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, PLAN_POSE_LIGNE, &mvt));
    for (unsigned c = 0U; c < 60U; c++)
    {
        (void)mvt_avancer(&mvt, false, consigne);
    }
    mvt.ligne.v_max = 1.0f; /* simule une articulation qui s'emballe */
    (void)executer(consigne);
    TEST_ASSERT_TRUE(mvt_interrompu(&mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);

    /* Le mouvement suivant efface l'indication. */
    TEST_ASSERT_EQUAL(STATUT_OK, plan_home(&m, &config, SOURCE_LIAISON, consigne, &mvt));
    TEST_ASSERT_FALSE(mvt_interrompu(&mvt));
}

static void test_sans_mouvement(void)
{
    int16_t consigne[N] = {1, 2, 3, 4, 5};
    TEST_ASSERT_TRUE(mvt_avancer(&mvt, false, consigne));
    TEST_ASSERT_EQUAL_INT16(1, consigne[0]); /* rien n'est écrit */
    TEST_ASSERT_FALSE(mvt_interrompu(&mvt));
}

/* --- Pointeurs nuls --------------------------------------------------------------------- */

static void test_pointeurs_nuls(void)
{
    int16_t consigne[N];
    plan_config_t sans_geo = config;
    plan_config_t sans_butees = config;
    sans_geo.geo = NULL;
    sans_butees.butees = NULL;
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      plan_articulaire(NULL, &config, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_articulaire(&m, NULL, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      plan_articulaire(&m, &sans_butees, SOURCE_LIAISON, repos, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_articulaire(&m, &config, SOURCE_LIAISON, NULL, cible_art, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_articulaire(&m, &config, SOURCE_LIAISON, repos, NULL, 0U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      plan_articulaire(&m, &config, SOURCE_LIAISON, repos, cible_art, 0U, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_pose(&m, &sans_geo, SOURCE_LIAISON, repos, &cible_pose, 0U, 1U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_pose(&m, &config, SOURCE_LIAISON, repos, NULL, 0U, 1U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_pose(NULL, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, 1U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_pose(&m, &config, SOURCE_LIAISON, NULL, &cible_pose, 0U, 1U, &mvt));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_pose(&m, &config, SOURCE_LIAISON, repos, &cible_pose, 0U, 1U, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, plan_home(&m, NULL, SOURCE_LIAISON, repos, &mvt));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_TRUE(mvt_avancer(NULL, false, consigne));
    TEST_ASSERT_TRUE(mvt_avancer(&mvt, false, NULL));
    TEST_ASSERT_FALSE(mvt_interrompu(NULL));
    mvt_init(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_articulaire_accepte_et_arrive);
    RUN_TEST(test_articulaire_duree_imposee);
    RUN_TEST(test_articulaire_hors_butees);
    RUN_TEST(test_articulaire_duree_trop_courte);
    RUN_TEST(test_articulaire_refuse_hors_maintien);
    RUN_TEST(test_valeurs_verifiees_avant_l_etat);
    RUN_TEST(test_ordre_pendant_un_mouvement_sans_effet);
    RUN_TEST(test_source_invalide);
    RUN_TEST(test_pose_articulaire);
    RUN_TEST(test_pose_ligne);
    RUN_TEST(test_pose_type_inconnu);
    RUN_TEST(test_pose_hors_atteinte);
    RUN_TEST(test_pose_hors_atteinte_refusee_d_abord_par_l_etat);
    RUN_TEST(test_pose_duree_trop_courte);
    RUN_TEST(test_pose_unites);
    RUN_TEST(test_pose_garde_la_base_sur_l_axe);
    RUN_TEST(test_home);
    RUN_TEST(test_home_refuse_hors_maintien);
    RUN_TEST(test_stop_articulaire);
    RUN_TEST(test_stop_ligne);
    RUN_TEST(test_perte_de_la_source_arrete);
    RUN_TEST(test_ligne_interrompue_signalee);
    RUN_TEST(test_sans_mouvement);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
