/**
 * @file test_feetech_frame.c
 * @brief Tests unitaires de firmware/ra4e2/servo/feetech_frame (vecteurs : doc 07 § 8).
 */
#include <string.h>

#include "feetech_frame.h"
#include "sts3215_registres.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* Construit une trame dans un grand tampon et vérifie qu'elle vaut exactement attendu.
 * L'appel testé utilise les noms dst, dst_size et out_len définis ici. */
#define VERIFIER_TRAME(attendu, appel)                                    \
    do                                                                    \
    {                                                                     \
        uint8_t trame_[64];                                               \
        size_t longueur_ = 99U;                                           \
        uint8_t *const dst = trame_;                                      \
        const size_t dst_size = sizeof trame_;                            \
        size_t *const out_len = &longueur_;                               \
        TEST_ASSERT_EQUAL(FEETECH_OK, (appel));                           \
        TEST_ASSERT_EQUAL_size_t(sizeof(attendu), longueur_);             \
        TEST_ASSERT_EQUAL_HEX8_ARRAY((attendu), trame_, sizeof(attendu)); \
    } while (0)

/* --- Somme de contrôle ------------------------------------------------------ */

static void test_checksum_du_ping(void)
{
    const uint8_t corps[] = {0x01U, 0x02U, 0x01U}; /* ID, LEN, INSTR */

    TEST_ASSERT_EQUAL_HEX8(0xFBU, feetech_checksum(corps, sizeof corps));
}

static void test_checksum_deborde_sur_8_bits(void)
{
    const uint8_t corps[] = {0xFFU, 0xFFU, 0x03U}; /* somme 0x201 → 0x01 → 0xFE */

    TEST_ASSERT_EQUAL_HEX8(0xFEU, feetech_checksum(corps, sizeof corps));
    TEST_ASSERT_EQUAL_HEX8(0xFFU, feetech_checksum(NULL, 0U));
}

/* --- Vecteurs de la doc 07 § 8 ------------------------------------------------ */

static void test_vecteur_ping_id_1(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x01, 0x02, 0x01, 0xFB};

    VERIFIER_TRAME(attendu, feetech_build_ping(1U, dst, dst_size, out_len));
}

static void test_vecteur_read_position_id_1(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x01, 0x04, 0x02, 0x38, 0x02, 0xBE};

    VERIFIER_TRAME(attendu, feetech_build_read(1U, STS_REG_PRESENT_POSITION, 2U, dst, dst_size, out_len));
}

static void test_vecteur_write_couple_actif_id_1(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x01, 0x04, 0x03, 0x28, 0x01, 0xCE};
    const uint8_t un = 1U;

    VERIFIER_TRAME(attendu, feetech_build_write(1U, STS_REG_TORQUE_ENABLE, &un, 1U, dst, dst_size, out_len));
}

static void test_vecteur_write_consigne_2048_id_1(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0x01, 0x05, 0x03, 0x2A, 0x00, 0x08, 0xC4};
    uint8_t consigne[2];

    feetech_put_u16(consigne, STS_POSITION_MILIEU);
    VERIFIER_TRAME(attendu, feetech_build_write(1U, STS_REG_GOAL_POSITION, consigne, 2U, dst, dst_size, out_len));
}

static void test_vecteur_sync_write_deux_consignes(void)
{
    const uint8_t attendu[] = {0xFF, 0xFF, 0xFE, 0x0A, 0x83, 0x2A, 0x02, 0x01, 0x00, 0x08, 0x02, 0x00, 0x04, 0x39};
    const uint8_t ids[] = {1U, 2U};
    uint8_t consignes[4];

    feetech_put_u16(&consignes[0], 2048U);
    feetech_put_u16(&consignes[2], 1024U);
    VERIFIER_TRAME(attendu, feetech_build_sync_write(STS_REG_GOAL_POSITION, 2U, ids, consignes, 2U,
                                                     dst, dst_size, out_len));
}

static void test_vecteur_sync_read_six_positions(void)
{
    /* Requête de 14 octets du budget temporel (doc 07 § 6). */
    const uint8_t attendu[] = {0xFF, 0xFF, 0xFE, 0x0A, 0x82, 0x38, 0x02,
                               0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x26};
    const uint8_t ids[] = {1U, 2U, 3U, 4U, 5U, 6U};

    VERIFIER_TRAME(attendu, feetech_build_sync_read(STS_REG_PRESENT_POSITION, 2U, ids, 6U, dst, dst_size, out_len));
}

static void test_sync_write_six_servos_fait_26_octets(void)
{
    const uint8_t ids[] = {1U, 2U, 3U, 4U, 5U, 6U};
    uint8_t consignes[12] = {0};
    uint8_t trame[32];
    size_t longueur = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_build_sync_write(STS_REG_GOAL_POSITION, 2U, ids, consignes, 6U,
                                                           trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(26U, longueur); /* budget temporel, doc 07 § 6 */
    TEST_ASSERT_EQUAL_HEX8(feetech_checksum(&trame[2], longueur - 3U), trame[longueur - 1U]);
}

/* --- Erreurs de construction ---------------------------------------------------- */

static void test_tampon_trop_petit(void)
{
    uint8_t trame[5];
    size_t longueur = 99U;

    TEST_ASSERT_EQUAL(FEETECH_ERR_DST_TOO_SMALL, feetech_build_ping(1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(0U, longueur);
}

static void test_tampon_juste_assez_grand(void)
{
    uint8_t trame[6];
    size_t longueur = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_build_ping(1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(6U, longueur);
}

static void test_pointeurs_nuls(void)
{
    uint8_t trame[16];
    size_t longueur = 99U;
    const uint8_t ids[] = {1U};

    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_ping(1U, NULL, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(0U, longueur);
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_ping(1U, trame, sizeof trame, NULL));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build(1U, FEETECH_INST_WRITE, NULL, 2U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_write(1U, 40U, NULL, 1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_sync_write(42U, 2U, ids, NULL, 1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_sync_write(42U, 2U, NULL, trame, 1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_sync_read(56U, 2U, NULL, 1U, trame, sizeof trame, &longueur));
}

static void test_arguments_invalides(void)
{
    uint8_t trame[320];
    uint8_t donnees[320] = {0};
    uint8_t ids[256];
    size_t longueur = 99U;

    for (size_t i = 0U; i < sizeof ids; i++)
    {
        ids[i] = (uint8_t)(i % 200U);
    }

    /* ID 0xFF : réservé à l'en-tête. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_ping(0xFFU, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(0U, longueur);
    /* Trop de paramètres : LEN ne tiendrait plus sur un octet. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build(1U, FEETECH_INST_WRITE, donnees, 254U, trame, sizeof trame, &longueur));
    /* Lire ou écrire 0 octet n'a pas de sens. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_read(1U, 56U, 0U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_write(1U, 40U, donnees, 0U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_write(42U, 0U, ids, donnees, 1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_write(42U, 2U, ids, donnees, 0U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_read(56U, 0U, ids, 1U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_read(56U, 2U, ids, 0U, trame, sizeof trame, &longueur));
    /* Trop de servos : 2 + 100 × 3 = 302 paramètres, puis 2 + 252 = 254. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_write(42U, 2U, ids, donnees, 100U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_read(56U, 2U, ids, 252U, trame, sizeof trame, &longueur));
}

static void test_chaque_fonction_verifie_sa_sortie(void)
{
    const uint8_t ids[] = {1U, 2U};
    uint8_t donnees[260] = {0};
    uint8_t petit[8];
    size_t longueur = 99U;

    /* Tampon trop petit : la trame n'est pas écrite à moitié. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_DST_TOO_SMALL, feetech_build_write(1U, 42U, donnees, 4U, petit, sizeof petit, &longueur));
    TEST_ASSERT_EQUAL_size_t(0U, longueur);
    TEST_ASSERT_EQUAL(FEETECH_ERR_DST_TOO_SMALL, feetech_build_read(1U, 56U, 2U, petit, 7U, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_DST_TOO_SMALL,
                      feetech_build_sync_write(42U, 2U, ids, donnees, 2U, petit, sizeof petit, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_DST_TOO_SMALL, feetech_build_sync_read(56U, 2U, ids, 2U, petit, sizeof petit, &longueur));

    /* Pointeur de sortie nul. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_read(1U, 56U, 2U, NULL, 16U, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_build_sync_write(42U, 2U, ids, donnees, 2U, NULL, 16U, &longueur));

    /* ID 0xFF refusé aussi par WRITE ; 253 octets de données + l'adresse dépassent la limite. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_write(0xFFU, 40U, donnees, 1U, petit, sizeof petit, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_write(1U, 0U, donnees, 253U, petit, sizeof petit, &longueur));
}

static void test_id_de_diffusion_interdit_dans_une_liste(void)
{
    const uint8_t ids[] = {1U, FEETECH_ID_BROADCAST};
    uint8_t donnees[4] = {0};
    uint8_t trame[32];
    size_t longueur = 99U;

    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_write(42U, 2U, ids, donnees, 2U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL(FEETECH_ERR_ARG, feetech_build_sync_read(56U, 2U, ids, 2U, trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(0U, longueur);
}

static void test_limite_haute_des_parametres(void)
{
    uint8_t trame[FEETECH_FRAME_LEN(FEETECH_MAX_PARAMS)];
    uint8_t donnees[FEETECH_MAX_PARAMS] = {0};
    size_t longueur = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_build(1U, FEETECH_INST_WRITE, donnees, FEETECH_MAX_PARAMS,
                                                trame, sizeof trame, &longueur));
    TEST_ASSERT_EQUAL_size_t(259U, longueur);
    TEST_ASSERT_EQUAL_HEX8(0xFFU, trame[3]); /* LEN = 253 + 2 */
}

/* --- Analyse des réponses ----------------------------------------------------------- */

/* Réponse à la lecture de position : ID 1, pas d'erreur, position 2048. */
static const uint8_t reponse_position[] = {0xFF, 0xFF, 0x01, 0x04, 0x00, 0x00, 0x08, 0xF2};

static void test_reponse_position(void)
{
    feetech_response_t reponse;
    size_t lus = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_parse_response(reponse_position, sizeof reponse_position, &reponse, &lus));
    TEST_ASSERT_EQUAL_size_t(8U, lus);
    TEST_ASSERT_EQUAL_HEX8(0x01U, reponse.id);
    TEST_ASSERT_EQUAL_HEX8(0x00U, reponse.error);
    TEST_ASSERT_EQUAL_size_t(2U, reponse.n_params);
    TEST_ASSERT_EQUAL_UINT16(2048U, feetech_get_u16(reponse.params));
}

static void test_reponse_au_ping_sans_parametre(void)
{
    const uint8_t trame[] = {0xFF, 0xFF, 0x03, 0x02, 0x00, 0xFA};
    feetech_response_t reponse;
    size_t lus = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_parse_response(trame, sizeof trame, &reponse, &lus));
    TEST_ASSERT_EQUAL_HEX8(0x03U, reponse.id);
    TEST_ASSERT_EQUAL_size_t(0U, reponse.n_params);
    TEST_ASSERT_EQUAL_size_t(6U, lus);
}

static void test_octet_erreur_du_servo_transmis(void)
{
    const uint8_t trame[] = {0xFF, 0xFF, 0x02, 0x02, 0x20, 0xDB}; /* 0x20 : surcharge (à confirmer) */
    feetech_response_t reponse;
    size_t lus = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_parse_response(trame, sizeof trame, &reponse, &lus));
    TEST_ASSERT_EQUAL_HEX8(0x20U, reponse.error);
}

static void test_reponse_incomplete_quelle_que_soit_la_coupure(void)
{
    feetech_response_t reponse;

    for (size_t n = 0U; n < sizeof reponse_position; n++)
    {
        size_t lus = 99U;

        TEST_ASSERT_EQUAL_MESSAGE(FEETECH_ERR_INCOMPLETE,
                                  feetech_parse_response(reponse_position, n, &reponse, &lus), "coupure");
        TEST_ASSERT_EQUAL_size_t(0U, lus);
    }
}

static void test_mauvais_en_tete(void)
{
    const uint8_t premier[] = {0x00, 0xFF, 0x01, 0x02, 0x00, 0xFC};
    const uint8_t second[] = {0xFF, 0x00, 0x01, 0x02, 0x00, 0xFC};
    const uint8_t id_ff[] = {0xFF, 0xFF, 0xFF, 0x02, 0x00, 0xFE};
    feetech_response_t reponse;
    size_t lus = 99U;

    /* L'erreur est signalée dès le premier octet faux, sans attendre la suite. */
    TEST_ASSERT_EQUAL(FEETECH_ERR_HEADER, feetech_parse_response(premier, 1U, &reponse, &lus));
    TEST_ASSERT_EQUAL(FEETECH_ERR_HEADER, feetech_parse_response(second, 2U, &reponse, &lus));
    TEST_ASSERT_EQUAL(FEETECH_ERR_HEADER, feetech_parse_response(id_ff, sizeof id_ff, &reponse, &lus));
    TEST_ASSERT_EQUAL_size_t(0U, lus);
}

static void test_longueur_trop_courte(void)
{
    const uint8_t trame[] = {0xFF, 0xFF, 0x01, 0x01, 0x00, 0xFD};
    feetech_response_t reponse;
    size_t lus = 99U;

    TEST_ASSERT_EQUAL(FEETECH_ERR_LENGTH, feetech_parse_response(trame, sizeof trame, &reponse, &lus));
    TEST_ASSERT_EQUAL_size_t(0U, lus);
}

static void test_checksum_faux_detecte_sur_chaque_bit(void)
{
    uint8_t trame[sizeof reponse_position];
    feetech_response_t reponse;

    /* On inverse chaque bit des octets ERREUR, paramètres et CHK (pas LEN, qui change la taille). */
    for (size_t octet = 4U; octet < sizeof trame; octet++)
    {
        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            size_t lus = 99U;

            memcpy(trame, reponse_position, sizeof trame);
            trame[octet] ^= (uint8_t)(1U << bit);
            TEST_ASSERT_EQUAL(FEETECH_ERR_CHECKSUM, feetech_parse_response(trame, sizeof trame, &reponse, &lus));
            TEST_ASSERT_EQUAL_size_t(0U, lus);
        }
    }
}

static void test_reponses_successives_du_sync_read(void)
{
    /* Deux réponses à la suite (ID 1 : 2048, ID 2 : 1024), plus le premier octet de la suivante. */
    const uint8_t flux[] = {0xFF, 0xFF, 0x01, 0x04, 0x00, 0x00, 0x08, 0xF2,
                            0xFF, 0xFF, 0x02, 0x04, 0x00, 0x00, 0x04, 0xF5,
                            0xFF};
    feetech_response_t reponse;
    size_t position = 0U;
    size_t lus = 0U;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_parse_response(flux, sizeof flux, &reponse, &lus));
    TEST_ASSERT_EQUAL_UINT16(2048U, feetech_get_u16(reponse.params));
    position += lus;

    TEST_ASSERT_EQUAL(FEETECH_OK, feetech_parse_response(&flux[position], sizeof flux - position, &reponse, &lus));
    TEST_ASSERT_EQUAL_HEX8(0x02U, reponse.id);
    TEST_ASSERT_EQUAL_UINT16(1024U, feetech_get_u16(reponse.params));
    position += lus;

    TEST_ASSERT_EQUAL(FEETECH_ERR_INCOMPLETE,
                      feetech_parse_response(&flux[position], sizeof flux - position, &reponse, &lus));
}

static void test_analyse_pointeurs_nuls(void)
{
    feetech_response_t reponse;
    size_t lus = 99U;

    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_parse_response(NULL, 6U, &reponse, &lus));
    TEST_ASSERT_EQUAL_size_t(0U, lus);
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_parse_response(reponse_position, 8U, NULL, &lus));
    TEST_ASSERT_EQUAL(FEETECH_ERR_NULL, feetech_parse_response(reponse_position, 8U, &reponse, NULL));
    TEST_ASSERT_EQUAL(FEETECH_ERR_INCOMPLETE, feetech_parse_response(NULL, 0U, &reponse, &lus));
}

/* --- Conversions ------------------------------------------------------------------- */

static void test_entiers_16_bits_little_endian(void)
{
    uint8_t octets[2];

    feetech_put_u16(octets, 0x1234U);
    TEST_ASSERT_EQUAL_HEX8(0x34U, octets[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12U, octets[1]);
    TEST_ASSERT_EQUAL_HEX16(0x1234U, feetech_get_u16(octets));

    feetech_put_u16(octets, 0xFFFFU);
    TEST_ASSERT_EQUAL_HEX16(0xFFFFU, feetech_get_u16(octets));
}

static void test_signe_par_bit_15(void)
{
    TEST_ASSERT_EQUAL_INT16(100, feetech_sign_magnitude(0x0064U));
    TEST_ASSERT_EQUAL_INT16(-100, feetech_sign_magnitude(0x8064U));
    TEST_ASSERT_EQUAL_INT16(0, feetech_sign_magnitude(0x8000U));
    TEST_ASSERT_EQUAL_INT16(32767, feetech_sign_magnitude(0x7FFFU));
    TEST_ASSERT_EQUAL_INT16(-32767, feetech_sign_magnitude(0xFFFFU));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_checksum_du_ping);
    RUN_TEST(test_checksum_deborde_sur_8_bits);
    RUN_TEST(test_vecteur_ping_id_1);
    RUN_TEST(test_vecteur_read_position_id_1);
    RUN_TEST(test_vecteur_write_couple_actif_id_1);
    RUN_TEST(test_vecteur_write_consigne_2048_id_1);
    RUN_TEST(test_vecteur_sync_write_deux_consignes);
    RUN_TEST(test_vecteur_sync_read_six_positions);
    RUN_TEST(test_sync_write_six_servos_fait_26_octets);
    RUN_TEST(test_tampon_trop_petit);
    RUN_TEST(test_tampon_juste_assez_grand);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_arguments_invalides);
    RUN_TEST(test_chaque_fonction_verifie_sa_sortie);
    RUN_TEST(test_id_de_diffusion_interdit_dans_une_liste);
    RUN_TEST(test_limite_haute_des_parametres);
    RUN_TEST(test_reponse_position);
    RUN_TEST(test_reponse_au_ping_sans_parametre);
    RUN_TEST(test_octet_erreur_du_servo_transmis);
    RUN_TEST(test_reponse_incomplete_quelle_que_soit_la_coupure);
    RUN_TEST(test_mauvais_en_tete);
    RUN_TEST(test_longueur_trop_courte);
    RUN_TEST(test_checksum_faux_detecte_sur_chaque_bit);
    RUN_TEST(test_reponses_successives_du_sync_read);
    RUN_TEST(test_analyse_pointeurs_nuls);
    RUN_TEST(test_entiers_16_bits_little_endian);
    RUN_TEST(test_signe_par_bit_15);
    return UNITY_END();
}
