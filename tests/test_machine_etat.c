/**
 * @file test_machine_etat.c
 * @brief Tests de firmware/ra4e2/safety/machine_etat (doc 02 § 5, doc 03 § 5.4).
 */
#include "defauts.h"
#include "machine_etat.h"
#include "unity.h"

static machine_t m;

void setUp(void)
{
    me_init(&m);
}

void tearDown(void) {}

/* Amène la machine en MAINTIEN, couple actif. */
static void aller_en_maintien(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void aller_en_mouvement(source_t source)
{
    aller_en_maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, me_demarrer_mouvement(&m, source));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
}

/* --- Démarrage ------------------------------------------------------------------- */

static void test_etat_initial(void)
{
    TEST_ASSERT_EQUAL(ETAT_INIT, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_AUCUNE, m.source);
    TEST_ASSERT_FALSE(me_couple_actif(&m));
    TEST_ASSERT_EQUAL_HEX16(0U, m.defauts);
}

static void test_demarrage_normal_vers_relache(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&m));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_fin_init(&m, 0U)); /* une seule fois */
}

static void test_demarrage_avec_servo_manquant_vers_defaut(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, DEFAUT_SERVO_MUET));
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&m)); /* jamais de couple activé tout seul */
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SERVO_MUET, m.defauts);
}

static void test_demarrage_un_evenement_n_est_pas_une_cause(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, DEFAUT_LIAISON_PERDUE));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);
}

static void test_supervision_ignoree_pendant_init(void)
{
    me_superviser(&m, DEFAUT_SURCHAUFFE, 0U);
    TEST_ASSERT_EQUAL(ETAT_INIT, m.etat);
}

/* --- SET_MODE ------------------------------------------------------------------- */

static void test_set_mode_valeur_hors_limites(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, me_set_mode(&m, 0U, true));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, me_set_mode(&m, 3U, true));
    TEST_ASSERT_EQUAL(ETAT_INIT, m.etat);
}

static void test_set_mode_maintien_puis_relache(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_set_mode(&m, 2U, false)); /* alimentation absente */
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);

    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_TRUE(me_couple_actif(&m));

    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 1U, true));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&m));
}

static void test_set_mode_refuse_hors_relache_et_maintien(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_set_mode(&m, 1U, true)); /* INIT */

    aller_en_mouvement(SOURCE_CONSOLE);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_set_mode(&m, 1U, true)); /* STOP d'abord */
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);

    me_superviser(&m, DEFAUT_SERVO_MUET, 0U);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_set_mode(&m, 1U, true)); /* DEFAUT */
}

/* --- Mouvements --------------------------------------------------------------------- */

static void test_mouvement_depuis_maintien_seulement(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_demarrer_mouvement(&m, SOURCE_LIAISON)); /* RELACHE */

    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, me_demarrer_mouvement(&m, SOURCE_AUCUNE));
    TEST_ASSERT_EQUAL(STATUT_OK, me_demarrer_mouvement(&m, SOURCE_LIAISON));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, m.source);

    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_demarrer_mouvement(&m, SOURCE_LIAISON)); /* déjà en cours */
}

static void test_fin_de_trajectoire_vers_maintien(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_AUCUNE, m.source);
    TEST_ASSERT_TRUE(me_couple_actif(&m));
}

static void test_arret_atteint_sans_effet_a_l_arret(void)
{
    aller_en_maintien();
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_stop_decelere_puis_maintien(void)
{
    aller_en_mouvement(SOURCE_LIAISON);
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m)); /* deuxième STOP : sans effet */
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_stop_sans_effet_a_l_arret(void)
{
    aller_en_maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

/* --- Pilotage manuel à homme mort (ES-04) ---------------------------------------- */

static void test_jog_entre_et_reste_en_manuel(void)
{
    aller_en_maintien();
    TEST_ASSERT_EQUAL(STATUT_OK, me_jog(&m, SOURCE_LIAISON, 1000U));
    TEST_ASSERT_EQUAL(ETAT_MANUEL, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, m.source);

    me_superviser(&m, 0U, 1150U);
    TEST_ASSERT_EQUAL(STATUT_OK, me_jog(&m, SOURCE_LIAISON, 1150U)); /* renouvelé */
    me_superviser(&m, 0U, 1349U);
    TEST_ASSERT_EQUAL(ETAT_MANUEL, m.etat);
}

static void test_homme_mort_200_ms(void)
{
    aller_en_maintien();
    (void)me_jog(&m, SOURCE_CONSOLE, 1000U);
    me_superviser(&m, 0U, 1199U);
    TEST_ASSERT_EQUAL(ETAT_MANUEL, m.etat);
    me_superviser(&m, 0U, 1200U);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_homme_mort_horloge_qui_repasse_par_zero(void)
{
    aller_en_maintien();
    (void)me_jog(&m, SOURCE_CONSOLE, 0xFFFFFF00U);
    me_superviser(&m, 0U, 0xFFFFFF00U + 199U);
    TEST_ASSERT_EQUAL(ETAT_MANUEL, m.etat);
    me_superviser(&m, 0U, 0xFFFFFF00U + 200U);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
}

static void test_jog_refuse_hors_maintien_et_manuel(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_jog(&m, SOURCE_LIAISON, 0U)); /* RELACHE */

    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_OK, me_demarrer_mouvement(&m, SOURCE_LIAISON));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_jog(&m, SOURCE_LIAISON, 0U)); /* MOUVEMENT */
}

static void test_jog_d_une_autre_source_refuse(void)
{
    aller_en_maintien();
    (void)me_jog(&m, SOURCE_LIAISON, 0U);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_jog(&m, SOURCE_CONSOLE, 50U));
    TEST_ASSERT_EQUAL(SOURCE_LIAISON, m.source);
    /* Le jog refusé ne prolonge pas l'homme mort de la source active. */
    me_superviser(&m, 0U, 200U);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
}

static void test_jog_source_aucune_hors_limites(void)
{
    aller_en_maintien();
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, me_jog(&m, SOURCE_AUCUNE, 0U));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

/* --- Pertes de liaison (ES-02, ES-03) -------------------------------------------- */

static void test_perte_de_la_source_active_arrete_le_bras(void)
{
    aller_en_mouvement(SOURCE_LIAISON);
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_LIAISON_PERDUE, m.defauts);
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat); /* pas de DEFAUT */
}

static void test_perte_du_client_ble_en_manuel(void)
{
    aller_en_maintien();
    (void)me_jog(&m, SOURCE_LIAISON, 0U);
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_CLIENT_BLE_PERDU);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_CLIENT_BLE_PERDU, m.defauts);
}

static void test_perte_d_une_autre_source_sans_effet(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_LIAISON_PERDUE, m.defauts); /* signalée quand même */
}

static void test_perte_a_l_arret_seulement_signalee(void)
{
    aller_en_maintien();
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_LIAISON_PERDUE, m.defauts);
}

static void test_perte_ne_memorise_que_les_evenements(void)
{
    aller_en_maintien();
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_COLLISION);
    TEST_ASSERT_EQUAL_HEX16(0U, m.defauts);
}

/* --- Défauts --------------------------------------------------------------------------- */

static void test_defaut_immediat_pendant_un_mouvement(void)
{
    aller_en_mouvement(SOURCE_LIAISON);
    me_superviser(&m, DEFAUT_COLLISION, 0U);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
    TEST_ASSERT_TRUE(me_couple_actif(&m)); /* le bras tient sa position */
    TEST_ASSERT_EQUAL(SOURCE_AUCUNE, m.source);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_COLLISION, m.defauts);
}

static void test_defaut_controle_pendant_un_mouvement(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_superviser(&m, DEFAUT_SURCHAUFFE, 0U);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat); /* décélère d'abord */
    me_superviser(&m, DEFAUT_SURCHAUFFE, 20U);
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, m.etat);
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
}

static void test_defaut_controle_la_cause_disparait_pendant_la_deceleration(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_superviser(&m, DEFAUT_SOUS_TENSION, 0U);
    me_superviser(&m, 0U, 20U);
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat); /* le défaut a eu lieu : il faut l'acquitter */
}

static void test_defaut_immediat_pendant_une_deceleration(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_superviser(&m, DEFAUT_SURCHAUFFE, 0U);
    me_superviser(&m, DEFAUT_SURCHAUFFE | DEFAUT_SERVO_MUET, 20U);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
}

static void test_defaut_controle_a_l_arret_va_directement_en_defaut(void)
{
    aller_en_maintien();
    me_superviser(&m, DEFAUT_SURCHAUFFE, 0U);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
    TEST_ASSERT_TRUE(me_couple_actif(&m));
}

static void test_defaut_en_relache_garde_le_couple_coupe(void)
{
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    me_superviser(&m, DEFAUT_ERREUR_SERVO, 0U);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&m));
}

static void test_arret_d_urgence_coupe_le_couple(void)
{
    aller_en_mouvement(SOURCE_LIAISON);
    me_superviser(&m, DEFAUT_ARRET_URGENCE, 0U);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&m)); /* coupé matériellement : les servos redémarrent sans couple */
}

static void test_evenement_dans_les_causes_ignore(void)
{
    aller_en_maintien();
    me_superviser(&m, DEFAUT_LIAISON_PERDUE, 0U);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_le_bras_ne_repart_jamais_seul(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_superviser(&m, DEFAUT_SERVO_MUET, 0U);
    me_superviser(&m, 0U, 20U);
    me_superviser(&m, 0U, 10000U);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SERVO_MUET, m.defauts); /* mémorisé jusqu'à l'acquittement */
}

static void test_defauts_cumules(void)
{
    aller_en_maintien();
    me_superviser(&m, DEFAUT_SURCHARGE, 0U);
    me_superviser(&m, DEFAUT_SURCHAUFFE, 20U);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHARGE | DEFAUT_SURCHAUFFE, m.defauts);
}

/* --- Acquittement (ES-07) ------------------------------------------------------------ */

static void test_acquittement_refuse_tant_que_la_cause_est_la(void)
{
    aller_en_maintien();
    me_superviser(&m, DEFAUT_SURCHAUFFE, 0U);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_acquitter(&m, DEFAUT_SURCHAUFFE));
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
}

static void test_acquittement_vers_maintien_si_couple(void)
{
    aller_en_mouvement(SOURCE_LIAISON);
    me_superviser(&m, DEFAUT_COLLISION, 0U);
    TEST_ASSERT_EQUAL(STATUT_OK, me_acquitter(&m, 0U));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_TRUE(me_couple_actif(&m));
    TEST_ASSERT_EQUAL_HEX16(0U, m.defauts);
}

static void test_acquittement_vers_relache_apres_arret_d_urgence(void)
{
    aller_en_maintien();
    me_superviser(&m, DEFAUT_ARRET_URGENCE, 0U);
    TEST_ASSERT_EQUAL(STATUT_OK, me_acquitter(&m, 0U));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);
    TEST_ASSERT_FALSE(me_couple_actif(&m));
}

static void test_acquittement_ignore_les_evenements_presents(void)
{
    aller_en_maintien();
    me_superviser(&m, DEFAUT_SERVO_MUET, 0U);
    TEST_ASSERT_EQUAL(STATUT_OK, me_acquitter(&m, DEFAUT_LIAISON_PERDUE));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

static void test_acquittement_hors_defaut_efface_les_evenements(void)
{
    me_signaler(&m, DEFAUT_RESET_WATCHDOG);
    aller_en_maintien();
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_RESET_WATCHDOG | DEFAUT_LIAISON_PERDUE, m.defauts);
    TEST_ASSERT_EQUAL(STATUT_OK, me_acquitter(&m, 0U));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_EQUAL_HEX16(0U, m.defauts);
}

static void test_acquittement_pendant_une_deceleration_garde_le_defaut(void)
{
    aller_en_mouvement(SOURCE_CONSOLE);
    me_superviser(&m, DEFAUT_SURCHAUFFE, 0U);
    me_perte_source(&m, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    TEST_ASSERT_EQUAL(STATUT_OK, me_acquitter(&m, 0U));
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_SURCHAUFFE, m.defauts); /* l'événement part, la cause reste */
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_DEFAUT, m.etat);
}

/* --- Commandes sans changement d'état (doc 03 § 5.4) ------------------------------- */

static void test_pince_seulement_couple_actif(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_PINCE)); /* INIT */
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_PINCE)); /* RELACHE */
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_PINCE));
    TEST_ASSERT_EQUAL(STATUT_OK, me_demarrer_mouvement(&m, SOURCE_CONSOLE));
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_PINCE));
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_PINCE)); /* ARRET_CONTROLE */
    me_arret_atteint(&m);
    (void)me_jog(&m, SOURCE_CONSOLE, 0U);
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_PINCE)); /* MANUEL */
    me_superviser(&m, DEFAUT_COLLISION, 10U);
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_PINCE)); /* DEFAUT */
}

static void test_sequence_et_sauvegarde_a_l_arret(void)
{
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_SEQ_AJOUTER)); /* INIT */
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_SEQ_AJOUTER)); /* apprentissage, bras relâché */
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_SAUVER));
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_SEQ_AJOUTER));
    TEST_ASSERT_EQUAL(STATUT_OK, me_autoriser(&m, ME_CMD_SAUVER));
    TEST_ASSERT_EQUAL(STATUT_OK, me_demarrer_mouvement(&m, SOURCE_CONSOLE));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_SEQ_AJOUTER));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, ME_CMD_SAUVER));
}

/* --- Arguments invalides ------------------------------------------------------------ */

static void test_commande_inconnue_refusee(void)
{
    aller_en_maintien();
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, me_autoriser(&m, (me_commande_t)99));
}

static void test_pointeurs_nuls(void)
{
    me_init(NULL);
    me_perte_source(NULL, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE);
    me_arret_atteint(NULL);
    me_superviser(NULL, DEFAUT_COLLISION, 0U);
    me_signaler(NULL, DEFAUT_RESET_WATCHDOG);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_fin_init(NULL, 0U));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_set_mode(NULL, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_demarrer_mouvement(NULL, SOURCE_CONSOLE));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_jog(NULL, SOURCE_CONSOLE, 0U));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_stop(NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_acquitter(NULL, 0U));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, me_autoriser(NULL, ME_CMD_PINCE));
    TEST_ASSERT_FALSE(me_couple_actif(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_commande_inconnue_refusee);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_etat_initial);
    RUN_TEST(test_demarrage_normal_vers_relache);
    RUN_TEST(test_demarrage_avec_servo_manquant_vers_defaut);
    RUN_TEST(test_demarrage_un_evenement_n_est_pas_une_cause);
    RUN_TEST(test_supervision_ignoree_pendant_init);
    RUN_TEST(test_set_mode_valeur_hors_limites);
    RUN_TEST(test_set_mode_maintien_puis_relache);
    RUN_TEST(test_set_mode_refuse_hors_relache_et_maintien);
    RUN_TEST(test_mouvement_depuis_maintien_seulement);
    RUN_TEST(test_fin_de_trajectoire_vers_maintien);
    RUN_TEST(test_arret_atteint_sans_effet_a_l_arret);
    RUN_TEST(test_stop_decelere_puis_maintien);
    RUN_TEST(test_stop_sans_effet_a_l_arret);
    RUN_TEST(test_jog_entre_et_reste_en_manuel);
    RUN_TEST(test_homme_mort_200_ms);
    RUN_TEST(test_homme_mort_horloge_qui_repasse_par_zero);
    RUN_TEST(test_jog_refuse_hors_maintien_et_manuel);
    RUN_TEST(test_jog_d_une_autre_source_refuse);
    RUN_TEST(test_jog_source_aucune_hors_limites);
    RUN_TEST(test_perte_de_la_source_active_arrete_le_bras);
    RUN_TEST(test_perte_du_client_ble_en_manuel);
    RUN_TEST(test_perte_d_une_autre_source_sans_effet);
    RUN_TEST(test_perte_a_l_arret_seulement_signalee);
    RUN_TEST(test_perte_ne_memorise_que_les_evenements);
    RUN_TEST(test_defaut_immediat_pendant_un_mouvement);
    RUN_TEST(test_defaut_controle_pendant_un_mouvement);
    RUN_TEST(test_defaut_controle_la_cause_disparait_pendant_la_deceleration);
    RUN_TEST(test_defaut_immediat_pendant_une_deceleration);
    RUN_TEST(test_defaut_controle_a_l_arret_va_directement_en_defaut);
    RUN_TEST(test_defaut_en_relache_garde_le_couple_coupe);
    RUN_TEST(test_arret_d_urgence_coupe_le_couple);
    RUN_TEST(test_evenement_dans_les_causes_ignore);
    RUN_TEST(test_le_bras_ne_repart_jamais_seul);
    RUN_TEST(test_defauts_cumules);
    RUN_TEST(test_acquittement_refuse_tant_que_la_cause_est_la);
    RUN_TEST(test_acquittement_vers_maintien_si_couple);
    RUN_TEST(test_acquittement_vers_relache_apres_arret_d_urgence);
    RUN_TEST(test_acquittement_ignore_les_evenements_presents);
    RUN_TEST(test_acquittement_hors_defaut_efface_les_evenements);
    RUN_TEST(test_acquittement_pendant_une_deceleration_garde_le_defaut);
    RUN_TEST(test_pince_seulement_couple_actif);
    RUN_TEST(test_sequence_et_sauvegarde_a_l_arret);
    return UNITY_END();
}
