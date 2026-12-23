/**
 * @file test_servo_bus.c
 * @brief Tests de firmware/ra4e2/servo/servo_bus avec le faux bus (doc 07 § 7).
 *
 * Configuration par défaut : le banc de la phase 1, servos 2 et 3 présents.
 */
#include <string.h>

#include "fake_bus.h"
#include "feetech_frame.h"
#include "servo_bus.h"
#include "sts3215_registres.h"
#include "unity.h"

#define DELAI_US 500U
#define BANC     ((uint8_t)(SERVO_BUS_BIT(2U) | SERVO_BUS_BIT(3U)))

static fake_bus_t fake;
static servo_bus_t bus;

static void ouvrir(bool echo, uint8_t presents)
{
    fake_bus_init(&fake, echo);
    const servo_bus_config_t cfg = {fake_bus_io(&fake), DELAI_US, echo, presents};
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_init(&bus, &cfg));
}

void setUp(void)
{
    ouvrir(false, BANC);
}

void tearDown(void) {}

/* Réponse « position » d'un servo. */
static void repondre_position(unsigned nieme_emission, uint8_t id, uint8_t erreur, uint16_t position)
{
    uint8_t donnees[2];

    feetech_put_u16(donnees, position);
    fake_bus_reply_frame_on(&fake, nieme_emission, id, erreur, donnees, sizeof donnees);
}

/* --- Initialisation ------------------------------------------------------------ */

static void test_init_refuse_une_configuration_invalide(void)
{
    servo_bus_config_t cfg = {fake_bus_io(&fake), DELAI_US, false, BANC};

    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_init(NULL, &cfg));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_init(&bus, NULL));

    cfg.present_mask = 0x40U; /* servo 7 : n'existe pas */
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_init(&bus, &cfg));

    cfg.present_mask = BANC;
    cfg.io.send = NULL;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_init(&bus, &cfg));
    cfg.io = fake_bus_io(&fake);
    cfg.io.receive = NULL;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_init(&bus, &cfg));
    cfg.io = fake_bus_io(&fake);
    cfg.io.flush = NULL;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_init(&bus, &cfg));
}

/* --- Transactions qui réussissent ---------------------------------------------- */

static void test_ping(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x02, 0x02, 0x01, 0xFA};

    fake_bus_reply_frame(&fake, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_ping(&bus, 2U));

    TEST_ASSERT_EQUAL_size_t(sizeof attendu, fake.last_frame_len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, fake.last_frame, sizeof attendu);
    TEST_ASSERT_EQUAL_UINT32(DELAI_US, fake.last_timeout_us);
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->responses);
}

static void test_lecture_de_position(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x03, 0x04, 0x02, 0x38, 0x02, 0xBC};
    uint8_t lu[2] = {0};

    repondre_position(1U, 3U, 0U, 2048U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_read(&bus, 3U, STS_REG_PRESENT_POSITION, 2U, lu));

    TEST_ASSERT_EQUAL_UINT16(2048U, feetech_get_u16(lu));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, fake.last_frame, sizeof attendu);
}

static void test_ecriture_avec_acquittement(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x02, 0x04, 0x03, 0x28, 0x01, 0xCD};
    const uint8_t un = 1U;

    fake_bus_reply_frame(&fake, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_write(&bus, 2U, STS_REG_TORQUE_ENABLE, &un, 1U));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, fake.last_frame, sizeof attendu);
}

static void test_sync_write_ne_vise_que_les_servos_presents(void)
{
    uint8_t consignes[SERVO_BUS_NB_SERVOS * 2U];

    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        feetech_put_u16(&consignes[(id - 1U) * 2U], (uint16_t)(1000U + id));
    }

    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_sync_write(&bus, STS_REG_GOAL_POSITION, 2U, consignes));

    /* FF FF FE LEN 83 2A 02 | 02 lo hi | 03 lo hi | CHK : seuls les servos 2 et 3. */
    TEST_ASSERT_EQUAL_size_t(14U, fake.last_frame_len);
    TEST_ASSERT_EQUAL_HEX8(0x02U, fake.last_frame[7]);
    TEST_ASSERT_EQUAL_UINT16(1002U, feetech_get_u16(&fake.last_frame[8]));
    TEST_ASSERT_EQUAL_HEX8(0x03U, fake.last_frame[10]);
    TEST_ASSERT_EQUAL_UINT16(1003U, feetech_get_u16(&fake.last_frame[11]));
    TEST_ASSERT_EQUAL_UINT(0U, fake.receives); /* aucune réponse attendue */
}

static void test_sync_read_des_deux_servos_du_banc(void)
{
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0U;

    repondre_position(1U, 2U, 0U, 1024U);
    repondre_position(1U, 3U, 0U, 3000U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));

    TEST_ASSERT_EQUAL_HEX8(BANC, ok);
    TEST_ASSERT_EQUAL_UINT16(1024U, feetech_get_u16(&positions[2]));
    TEST_ASSERT_EQUAL_UINT16(3000U, feetech_get_u16(&positions[4]));
    /* Requête : FF FF FE 06 82 38 02 02 03 CHK */
    TEST_ASSERT_EQUAL_size_t(10U, fake.last_frame_len);
    TEST_ASSERT_EQUAL_HEX8(0x02U, fake.last_frame[7]);
    TEST_ASSERT_EQUAL_HEX8(0x03U, fake.last_frame[8]);
}

static void test_detection_au_demarrage(void)
{
    uint8_t trouves = 0U;

    /* Les PING partent dans l'ordre 1 à 6 : le 2 répond au 2e, le 3 au 3e. */
    fake_bus_reply_frame_on(&fake, 2U, 2U, 0U, NULL, 0U);
    fake_bus_reply_frame_on(&fake, 3U, 3U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_detect(&bus, &trouves));

    TEST_ASSERT_EQUAL_HEX8(BANC, trouves);
    TEST_ASSERT_EQUAL_UINT(6U, fake.sends);
    /* Les absents n'ont pas répondu, mais ne sont pas en défaut. */
    TEST_ASSERT_EQUAL_HEX8(0U, servo_bus_mute_mask(&bus));
}

static void test_detection_signale_un_servo_present_manquant(void)
{
    uint8_t trouves = 0xFFU;

    fake_bus_reply_frame_on(&fake, 2U, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_MISSING, servo_bus_detect(&bus, &trouves));
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(2U), trouves);
}

/* --- Servos muets -------------------------------------------------------------- */

static void test_trois_silences_rendent_un_servo_muet(void)
{
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TIMEOUT, servo_bus_ping(&bus, 2U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TIMEOUT, servo_bus_ping(&bus, 2U));
    TEST_ASSERT_EQUAL_HEX8(0U, servo_bus_mute_mask(&bus));

    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TIMEOUT, servo_bus_ping(&bus, 2U));
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(2U), servo_bus_mute_mask(&bus));
    TEST_ASSERT_EQUAL_UINT32(3U, servo_bus_stats(&bus, 2U)->timeouts);
}

static void test_une_reponse_remet_le_compteur_a_zero(void)
{
    (void)servo_bus_ping(&bus, 2U);
    (void)servo_bus_ping(&bus, 2U);
    fake_bus_reply_frame(&fake, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_ping(&bus, 2U));
    (void)servo_bus_ping(&bus, 2U);

    /* 2 silences, une réponse, 1 silence : jamais 3 de suite. */
    TEST_ASSERT_EQUAL_UINT8(1U, servo_bus_stats(&bus, 2U)->consecutive_failures);
    TEST_ASSERT_EQUAL_HEX8(0U, servo_bus_mute_mask(&bus));
}

static void test_un_servo_absent_n_est_jamais_muet(void)
{
    for (unsigned i = 0U; i < 5U; i++)
    {
        TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TIMEOUT, servo_bus_ping(&bus, 5U));
    }
    TEST_ASSERT_EQUAL_UINT8(5U, servo_bus_stats(&bus, 5U)->consecutive_failures);
    TEST_ASSERT_EQUAL_HEX8(0U, servo_bus_mute_mask(&bus));
}

static void test_acquittement_efface_les_defauts(void)
{
    for (unsigned i = 0U; i < 3U; i++)
    {
        (void)servo_bus_ping(&bus, 3U);
    }
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(3U), servo_bus_mute_mask(&bus));

    servo_bus_reset_faults(&bus);
    TEST_ASSERT_EQUAL_HEX8(0U, servo_bus_mute_mask(&bus));
    TEST_ASSERT_EQUAL_UINT32(3U, servo_bus_stats(&bus, 3U)->timeouts); /* l'historique reste */
}

static void test_compteur_d_echecs_sature(void)
{
    for (unsigned i = 0U; i < 300U; i++)
    {
        (void)servo_bus_ping(&bus, 2U);
    }
    TEST_ASSERT_EQUAL_UINT8(255U, servo_bus_stats(&bus, 2U)->consecutive_failures);
}

static void test_sync_read_avec_un_servo_muet_au_milieu(void)
{
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0U;

    ouvrir(false, (uint8_t)(SERVO_BUS_BIT(1U) | SERVO_BUS_BIT(2U) | SERVO_BUS_BIT(3U)));
    repondre_position(1U, 1U, 0U, 100U);
    repondre_position(1U, 3U, 0U, 300U); /* le 2 se tait, le 3 répond quand même */

    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_MISSING,
                      servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(1U) | SERVO_BUS_BIT(3U), ok);
    TEST_ASSERT_EQUAL_UINT16(100U, feetech_get_u16(&positions[0]));
    TEST_ASSERT_EQUAL_UINT16(300U, feetech_get_u16(&positions[4]));
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->timeouts);
    TEST_ASSERT_EQUAL_UINT8(0U, servo_bus_stats(&bus, 3U)->consecutive_failures);
}

static void test_sync_read_avec_le_dernier_servo_muet(void)
{
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0U;

    repondre_position(1U, 2U, 0U, 1024U);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_MISSING,
                      servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(2U), ok);
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 3U)->timeouts);
}

/* --- Réponses fausses ----------------------------------------------------------- */

static void test_somme_de_controle_fausse(void)
{
    const uint8_t fausse[] = {0xFF, 0xFF, 0x02, 0x02, 0x00, 0xFA, 0xAA, 0xBB}; /* CHK attendu : FB */

    fake_bus_reply(&fake, fausse, sizeof fausse);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_ping(&bus, 2U));
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->frame_errors);
    TEST_ASSERT_EQUAL_UINT8(1U, servo_bus_stats(&bus, 2U)->consecutive_failures);
}

static void test_reponse_d_un_autre_servo(void)
{
    fake_bus_reply_frame(&fake, 3U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_ping(&bus, 2U));
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->frame_errors);
}

static void test_longueur_inattendue(void)
{
    const uint8_t un_octet = 0x12U;
    uint8_t lu[2];

    fake_bus_reply_frame(&fake, 2U, 0U, &un_octet, 1U); /* 1 octet au lieu de 2 */
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_read(&bus, 2U, STS_REG_PRESENT_POSITION, 2U, lu));
    TEST_ASSERT_EQUAL_size_t(0U, fake_bus_unread(&fake)); /* le reste est jeté */
}

static void test_longueur_trop_courte_dans_l_en_tete(void)
{
    const uint8_t trame[] = {0xFF, 0xFF, 0x02, 0x01, 0x00, 0xFC};

    fake_bus_reply(&fake, trame, sizeof trame);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_ping(&bus, 2U));
}

static void test_reponses_tronquees(void)
{
    const uint8_t debut_seul[] = {0xFF, 0xFF, 0x02};
    const uint8_t sans_fin[] = {0xFF, 0xFF, 0x02, 0x04, 0x00, 0x00};
    uint8_t lu[2];

    fake_bus_reply(&fake, debut_seul, sizeof debut_seul);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_ping(&bus, 2U));

    fake_bus_reply(&fake, sans_fin, sizeof sans_fin);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_read(&bus, 2U, STS_REG_PRESENT_POSITION, 2U, lu));
    TEST_ASSERT_EQUAL_UINT32(2U, servo_bus_stats(&bus, 2U)->frame_errors);
}

static void test_en_tete_faux(void)
{
    const uint8_t trame[] = {0x00, 0xFF, 0x02, 0x02, 0x00, 0xFB};

    fake_bus_reply(&fake, trame, sizeof trame);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_FRAME, servo_bus_ping(&bus, 2U));
}

static void test_octets_parasites_jetes_avant_la_transaction(void)
{
    const uint8_t parasites[] = {0xAA, 0xFF, 0x13};

    fake_bus_inject(&fake, parasites, sizeof parasites);
    fake_bus_reply_frame(&fake, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_ping(&bus, 2U));
}

static void test_octet_d_erreur_du_servo(void)
{
    uint8_t lu[2] = {0};

    repondre_position(1U, 2U, 0x20U, 2100U);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_SERVO, servo_bus_read(&bus, 2U, STS_REG_PRESENT_POSITION, 2U, lu));

    /* La réponse est valide : les données sont là et le servo n'est pas muet. */
    TEST_ASSERT_EQUAL_UINT16(2100U, feetech_get_u16(lu));
    TEST_ASSERT_EQUAL_HEX8(0x20U, servo_bus_stats(&bus, 2U)->last_error);
    TEST_ASSERT_EQUAL_UINT8(0U, servo_bus_stats(&bus, 2U)->consecutive_failures);
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(2U), servo_bus_servo_error_mask(&bus));

    servo_bus_reset_faults(&bus);
    TEST_ASSERT_EQUAL_HEX8(0U, servo_bus_servo_error_mask(&bus));
}

static void test_sync_read_avec_une_trame_fausse_au_milieu(void)
{
    const uint8_t fausse[] = {0xFF, 0xFF, 0x02, 0x04, 0x00, 0x00, 0x04, 0x00}; /* CHK attendu : F5 */
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0U;

    ouvrir(false, (uint8_t)(SERVO_BUS_BIT(1U) | SERVO_BUS_BIT(2U) | SERVO_BUS_BIT(3U)));
    repondre_position(1U, 1U, 0U, 100U);
    fake_bus_reply(&fake, fausse, sizeof fausse);
    repondre_position(1U, 3U, 0U, 300U);

    /* La trame fausse a la bonne longueur : on reste calé et le servo 3 est lu. */
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_MISSING,
                      servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(1U) | SERVO_BUS_BIT(3U), ok);
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->frame_errors);
    TEST_ASSERT_EQUAL_UINT16(300U, feetech_get_u16(&positions[4]));
}

static void test_sync_read_avec_un_id_inattendu(void)
{
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0U;

    repondre_position(1U, 5U, 0U, 500U); /* le 5 n'a pas été interrogé */
    repondre_position(1U, 3U, 0U, 300U);

    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_MISSING,
                      servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(3U), ok);
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->frame_errors);
    TEST_ASSERT_EQUAL_UINT16(0U, feetech_get_u16(&positions[8])); /* rien écrit pour le 5 */
}

static void test_sync_read_avec_une_trame_illisible(void)
{
    const uint8_t illisible[] = {0x00, 0x11, 0x22};
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0xFFU;

    fake_bus_reply(&fake, illisible, sizeof illisible);
    repondre_position(1U, 3U, 0U, 300U);

    /* Plus moyen de se recaler : tout est jeté, les deux servos sont en échec. */
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_MISSING,
                      servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(0U, ok);
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 2U)->frame_errors);
    TEST_ASSERT_EQUAL_UINT32(1U, servo_bus_stats(&bus, 3U)->timeouts);
}

static void test_sync_read_avec_un_octet_d_erreur(void)
{
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0U;

    repondre_position(1U, 2U, 0U, 1024U);
    repondre_position(1U, 3U, 0x04U, 3000U);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_SERVO, servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(BANC, ok);
    TEST_ASSERT_EQUAL_HEX8(SERVO_BUS_BIT(3U), servo_bus_servo_error_mask(&bus));
}

/* --- Écho du half-duplex et émission ---------------------------------------------- */

static void test_echo_ignore(void)
{
    uint8_t consignes[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t lu[2] = {0};
    uint8_t ok = 0U;

    ouvrir(true, BANC);

    fake_bus_reply_frame(&fake, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_ping(&bus, 2U));

    repondre_position(1U, 3U, 0U, 2048U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_read(&bus, 3U, STS_REG_PRESENT_POSITION, 2U, lu));
    TEST_ASSERT_EQUAL_UINT16(2048U, feetech_get_u16(lu));

    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_sync_write(&bus, STS_REG_GOAL_POSITION, 2U, consignes));
    TEST_ASSERT_EQUAL_size_t(0U, fake_bus_unread(&fake)); /* l'écho a été lu */

    repondre_position(1U, 2U, 0U, 1024U);
    repondre_position(1U, 3U, 0U, 3000U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_UINT16(3000U, feetech_get_u16(&positions[4]));
}

static void test_echo_corrompu(void)
{
    ouvrir(true, BANC);
    fake.corrupt_echo = true;

    fake_bus_reply_frame(&fake, 2U, 0U, NULL, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ECHO, servo_bus_ping(&bus, 2U));
    TEST_ASSERT_EQUAL_UINT32(1U, bus.tx_errors);
    TEST_ASSERT_EQUAL_UINT8(1U, servo_bus_stats(&bus, 2U)->consecutive_failures);
}

static void test_echo_absent(void)
{
    ouvrir(true, BANC);
    fake.echo = false; /* la carte d'adaptation ne renvoie pas l'écho */

    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ECHO, servo_bus_ping(&bus, 2U));
}

static void test_emission_qui_echoue(void)
{
    uint8_t consignes[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t positions[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0xFFU;

    fake.fail_next_send = true;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TX, servo_bus_ping(&bus, 2U));

    fake.fail_next_send = true;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TX, servo_bus_sync_write(&bus, STS_REG_GOAL_POSITION, 2U, consignes));

    fake.fail_next_send = true;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TX, servo_bus_sync_read(&bus, STS_REG_PRESENT_POSITION, 2U, positions, &ok));
    TEST_ASSERT_EQUAL_HEX8(0U, ok);

    /* Le SYNC_WRITE n'attend pas de réponse : seuls le PING et le SYNC_READ comptent des échecs. */
    TEST_ASSERT_EQUAL_UINT32(3U, bus.tx_errors);
    TEST_ASSERT_EQUAL_UINT8(2U, servo_bus_stats(&bus, 2U)->consecutive_failures);
    TEST_ASSERT_EQUAL_UINT8(1U, servo_bus_stats(&bus, 3U)->consecutive_failures);
}

/* --- Arguments -------------------------------------------------------------------- */

static void test_arguments_invalides(void)
{
    uint8_t donnees[SERVO_BUS_NB_SERVOS * (SERVO_BUS_MAX_DATA + 1U)] = {0};
    uint8_t ok = 0U;

    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_ping(&bus, 0U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_ping(&bus, 7U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_ping(NULL, 2U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_read(&bus, 2U, 56U, 0U, donnees));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_read(&bus, 2U, 56U, SERVO_BUS_MAX_DATA + 1U, donnees));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_read(&bus, 2U, 56U, 2U, NULL));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_write(&bus, 2U, 40U, NULL, 1U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_write(&bus, 2U, 40U, donnees, 0U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_write(&bus, 9U, 40U, donnees, 1U));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_write(&bus, 42U, 2U, NULL));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_write(&bus, 42U, 0U, donnees));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_write(NULL, 42U, 2U, donnees));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_write(&bus, 42U, SERVO_BUS_MAX_DATA + 1U, donnees));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_read(&bus, 56U, 2U, NULL, &ok));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_read(&bus, 56U, 2U, donnees, NULL));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_sync_read(&bus, 56U, 0U, donnees, &ok));
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_detect(&bus, NULL));
    TEST_ASSERT_NULL(servo_bus_stats(&bus, 0U));
    TEST_ASSERT_NULL(servo_bus_stats(&bus, 7U));
    TEST_ASSERT_NULL(servo_bus_stats(NULL, 2U));

    TEST_ASSERT_EQUAL_UINT(0U, fake.sends); /* rien n'est parti sur la ligne */
}

static void test_aucun_servo_present(void)
{
    uint8_t donnees[SERVO_BUS_NB_SERVOS * 2U] = {0};
    uint8_t ok = 0xFFU;

    ouvrir(false, 0U);
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_sync_write(&bus, 42U, 2U, donnees));
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_sync_read(&bus, 56U, 2U, donnees, &ok));
    TEST_ASSERT_EQUAL_HEX8(0U, ok);
    TEST_ASSERT_EQUAL_UINT(0U, fake.sends); /* une trame SYNC vide n'a pas de sens */
}

/* --- Écho et essai du port ------------------------------------------------------ */

static void test_detection_de_l_echo(void)
{
    ouvrir(true, BANC);
    bus.cfg.echo = false;
    fake_bus_reply_frame(&fake, 1U, 0U, NULL, 0U); /* le servo 1 répond après l'écho */
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_detect_echo(&bus));
    TEST_ASSERT_TRUE(bus.cfg.echo);
    TEST_ASSERT_EQUAL(0U, fake_bus_unread(&fake)); /* sa réponse ne traîne pas */

    ouvrir(false, BANC);
    bus.cfg.echo = true;
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_detect_echo(&bus)); /* ligne muette */
    TEST_ASSERT_FALSE(bus.cfg.echo);

    bus.cfg.echo = true;
    fake_bus_reply_frame(&fake, 1U, 0U, NULL, 0U); /* une réponse n'est pas un écho */
    TEST_ASSERT_EQUAL(SERVO_BUS_OK, servo_bus_detect_echo(&bus));
    TEST_ASSERT_FALSE(bus.cfg.echo);

    bus.cfg.echo = true;
    fake.fail_next_send = true;
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_TX, servo_bus_detect_echo(&bus));
    TEST_ASSERT_TRUE(bus.cfg.echo);
    TEST_ASSERT_EQUAL(1U, bus.tx_errors);
    TEST_ASSERT_EQUAL(SERVO_BUS_ERR_ARG, servo_bus_detect_echo(NULL));
}

static void test_boucle(void)
{
    ouvrir(true, 0U);
    TEST_ASSERT_EQUAL(10U, servo_bus_loopback(&bus, 10U));
    TEST_ASSERT_EQUAL(SERVO_BUS_LOOPBACK_LEN, fake.last_frame_len);
    fake.fail_next_send = true;
    TEST_ASSERT_EQUAL(9U, servo_bus_loopback(&bus, 10U));
    fake.corrupt_echo = true;
    TEST_ASSERT_EQUAL(0U, servo_bus_loopback(&bus, 10U));
    ouvrir(false, 0U); /* fil débranché */
    TEST_ASSERT_EQUAL(0U, servo_bus_loopback(&bus, 10U));
    TEST_ASSERT_EQUAL(0U, servo_bus_loopback(NULL, 10U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_refuse_une_configuration_invalide);
    RUN_TEST(test_ping);
    RUN_TEST(test_lecture_de_position);
    RUN_TEST(test_ecriture_avec_acquittement);
    RUN_TEST(test_sync_write_ne_vise_que_les_servos_presents);
    RUN_TEST(test_sync_read_des_deux_servos_du_banc);
    RUN_TEST(test_detection_au_demarrage);
    RUN_TEST(test_detection_signale_un_servo_present_manquant);
    RUN_TEST(test_trois_silences_rendent_un_servo_muet);
    RUN_TEST(test_une_reponse_remet_le_compteur_a_zero);
    RUN_TEST(test_un_servo_absent_n_est_jamais_muet);
    RUN_TEST(test_acquittement_efface_les_defauts);
    RUN_TEST(test_compteur_d_echecs_sature);
    RUN_TEST(test_sync_read_avec_un_servo_muet_au_milieu);
    RUN_TEST(test_sync_read_avec_le_dernier_servo_muet);
    RUN_TEST(test_somme_de_controle_fausse);
    RUN_TEST(test_reponse_d_un_autre_servo);
    RUN_TEST(test_longueur_inattendue);
    RUN_TEST(test_longueur_trop_courte_dans_l_en_tete);
    RUN_TEST(test_reponses_tronquees);
    RUN_TEST(test_en_tete_faux);
    RUN_TEST(test_octets_parasites_jetes_avant_la_transaction);
    RUN_TEST(test_octet_d_erreur_du_servo);
    RUN_TEST(test_sync_read_avec_une_trame_fausse_au_milieu);
    RUN_TEST(test_sync_read_avec_un_id_inattendu);
    RUN_TEST(test_sync_read_avec_une_trame_illisible);
    RUN_TEST(test_sync_read_avec_un_octet_d_erreur);
    RUN_TEST(test_echo_ignore);
    RUN_TEST(test_echo_corrompu);
    RUN_TEST(test_echo_absent);
    RUN_TEST(test_emission_qui_echoue);
    RUN_TEST(test_arguments_invalides);
    RUN_TEST(test_aucun_servo_present);
    RUN_TEST(test_detection_de_l_echo);
    RUN_TEST(test_boucle);
    return UNITY_END();
}
