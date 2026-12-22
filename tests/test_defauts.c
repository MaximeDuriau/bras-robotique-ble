/**
 * @file test_defauts.c
 * @brief Tests de firmware/ra4e2/safety/defauts (doc 02 § 6).
 */
#include <string.h>

#include "defauts.h"
#include "unity.h"

static defauts_t d;
static defauts_mesures_t m;
static const defauts_seuils_t seuils = {100U, 80U, 55U}; /* 10,0°, 80 %, 55 °C */

void setUp(void)
{
    defauts_init(&d, &seuils);
    memset(&m, 0, sizeof m);
    m.couple_actif = true;
    for (unsigned i = 0U; i < DEFAUTS_NB_ARTICULATIONS; i++)
    {
        m.charge[i] = 10U;
    }
    m.temperature_max = 30U;
    m.tension_mv = 7400U;
}

void tearDown(void) {}

static uint16_t evaluer(uint32_t t)
{
    return defauts_evaluer(&d, &m, t);
}

/* --- Collision et surcharge : filtres de durée ---------------------------------- */

static void test_aucun_defaut_en_fonctionnement_normal(void)
{
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(0U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(1000U));
}

static void test_collision_apres_100_ms_de_depassement(void)
{
    m.ecart[2] = 150U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(1000U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(1050U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(1099U));
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_COLLISION, evaluer(1100U));

    m.ecart[2] = 50U; /* consigne = position mesurée : l'écart retombe */
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(1110U));
}

static void test_ecart_egal_au_seuil_tolere(void)
{
    m.ecart[0] = 100U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(0U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(500U));
}

static void test_depassement_interrompu_repart_de_zero(void)
{
    m.ecart[1] = 150U;
    (void)evaluer(1000U);
    (void)evaluer(1090U);
    m.ecart[1] = 0U;
    (void)evaluer(1095U);
    m.ecart[1] = 150U;
    (void)evaluer(1100U);
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(1190U));
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_COLLISION, evaluer(1200U));
}

static void test_duree_comptee_par_articulation(void)
{
    /* Deux articulations qui dépassent l'une après l'autre, 60 ms chacune : pas de collision. */
    m.ecart[0] = 150U;
    (void)evaluer(0U);
    (void)evaluer(50U);
    m.ecart[0] = 0U;
    m.ecart[1] = 150U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(60U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(120U));
}

static void test_pas_de_collision_couple_coupe(void)
{
    m.couple_actif = false; /* bras relâché, guidé à la main : l'écart ne veut rien dire */
    m.ecart[3] = 900U;
    m.charge[3] = 100U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(0U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(5000U));

    /* Le couple revient : le chronomètre repart de zéro. */
    m.couple_actif = true;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(5010U));
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_COLLISION, evaluer(5110U));
}

static void test_surcharge_apres_200_ms(void)
{
    m.charge[4] = 90U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(0U));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(199U));
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHARGE, evaluer(200U));
    m.charge[4] = 80U; /* égal au seuil : toléré */
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(210U));
}

static void test_horloge_qui_repasse_par_zero(void)
{
    const uint32_t avant = 0xFFFFFFC0U; /* 64 ms avant le passage à 0 */

    m.ecart[0] = 150U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(avant));
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(avant + 99U));
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_COLLISION, evaluer(avant + 100U));
}

static void test_nouveaux_seuils_pris_en_compte(void)
{
    const defauts_seuils_t plus_large = {200U, 80U, 55U};

    m.ecart[0] = 150U;
    (void)evaluer(0U);
    defauts_regler(&d, &plus_large);
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(200U));
}

/* --- Température et tension : hystérésis --------------------------------------- */

static void test_surchauffe_avec_hysteresis(void)
{
    m.temperature_max = 55U; /* égal au seuil : toléré */
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(0U));
    m.temperature_max = 56U;
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHAUFFE, evaluer(10U));
    m.temperature_max = 51U; /* refroidi, mais pas assez */
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHAUFFE, evaluer(20U));
    m.temperature_max = 50U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(30U));
    m.temperature_max = 54U; /* sous le seuil : pas de retour du défaut */
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(40U));
}

static void test_sous_tension_avec_hysteresis(void)
{
    m.tension_mv = 6000U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(0U));
    m.tension_mv = 5900U;
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SOUS_TENSION, evaluer(10U));
    m.tension_mv = 6199U;
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SOUS_TENSION, evaluer(20U));
    m.tension_mv = 6200U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(30U));
}

static void test_alimentation_coupee_donne_l_arret_d_urgence(void)
{
    m.tension_mv = 300U;
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_ARRET_URGENCE, evaluer(0U)); /* et pas SOUS_TENSION */
    m.tension_mv = 2200U; /* remontée en cours */
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SOUS_TENSION, evaluer(10U));
    m.tension_mv = 7400U;
    TEST_ASSERT_EQUAL_HEX16(0U, evaluer(20U));
}

/* --- Servos ------------------------------------------------------------------------ */

static void test_servos_muets_ou_en_erreur(void)
{
    m.servos_muets = 0x04U;
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SERVO_MUET, evaluer(0U));
    m.servos_muets = 0U;
    m.servos_en_erreur = 0x20U; /* la pince compte aussi */
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_ERREUR_SERVO, evaluer(10U));
}

static void test_plusieurs_causes_a_la_fois(void)
{
    m.temperature_max = 60U;
    m.servos_muets = 0x01U;
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHAUFFE | DEFAUT_SERVO_MUET, evaluer(0U));
}

/* --- Réactions -------------------------------------------------------------------- */

static void test_reactions(void)
{
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_AUCUNE, defauts_reaction(0U));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_AUCUNE, defauts_reaction(DEFAUT_LIAISON_PERDUE | DEFAUT_RESET_WATCHDOG));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_CONTROLE, defauts_reaction(DEFAUT_SURCHAUFFE));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_CONTROLE, defauts_reaction(DEFAUT_SOUS_TENSION));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_COLLISION));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_SURCHARGE));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_SERVO_MUET));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_ERREUR_SERVO));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_ARRET_URGENCE));
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_SURINTENSITE));
    /* La plus forte l'emporte. */
    TEST_ASSERT_EQUAL(DEFAUTS_REACTION_ARRET_IMMEDIAT, defauts_reaction(DEFAUT_SURCHAUFFE | DEFAUT_SERVO_MUET));
}

/* --- Arguments invalides ------------------------------------------------------------ */

static void test_sans_seuils_tout_est_en_defaut(void)
{
    defauts_init(&d, NULL); /* oubli de configuration : sûr par défaut */
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHAUFFE, evaluer(0U));
}

static void test_pointeurs_nuls(void)
{
    defauts_init(NULL, &seuils);
    defauts_regler(NULL, &seuils);
    defauts_regler(&d, NULL); /* seuils inchangés */
    TEST_ASSERT_EQUAL_UINT16(100U, d.seuils.seuil_ecart);
    TEST_ASSERT_EQUAL_HEX16(0U, defauts_evaluer(NULL, &m, 0U));
    TEST_ASSERT_EQUAL_HEX16(0U, defauts_evaluer(&d, NULL, 0U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sans_seuils_tout_est_en_defaut);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_aucun_defaut_en_fonctionnement_normal);
    RUN_TEST(test_collision_apres_100_ms_de_depassement);
    RUN_TEST(test_ecart_egal_au_seuil_tolere);
    RUN_TEST(test_depassement_interrompu_repart_de_zero);
    RUN_TEST(test_duree_comptee_par_articulation);
    RUN_TEST(test_pas_de_collision_couple_coupe);
    RUN_TEST(test_surcharge_apres_200_ms);
    RUN_TEST(test_horloge_qui_repasse_par_zero);
    RUN_TEST(test_nouveaux_seuils_pris_en_compte);
    RUN_TEST(test_surchauffe_avec_hysteresis);
    RUN_TEST(test_sous_tension_avec_hysteresis);
    RUN_TEST(test_alimentation_coupee_donne_l_arret_d_urgence);
    RUN_TEST(test_servos_muets_ou_en_erreur);
    RUN_TEST(test_plusieurs_causes_a_la_fois);
    RUN_TEST(test_reactions);
    return UNITY_END();
}
