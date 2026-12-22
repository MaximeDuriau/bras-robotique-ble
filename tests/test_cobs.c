/**
 * @file test_cobs.c
 * @brief Tests unitaires de firmware/common/cobs (vecteurs : doc 03 § 9).
 */
#include <string.h>

#include "cobs.h"
#include "crc16.h"
#include "unity.h"

#define GRAND_BLOC 600U

static uint8_t source[GRAND_BLOC];
static uint8_t encode[COBS_MAX_ENCODED_LEN(GRAND_BLOC)];
static uint8_t decode[GRAND_BLOC];

void setUp(void)
{
    memset(source, 0, sizeof source);
    memset(encode, 0xAA, sizeof encode);
    memset(decode, 0xAA, sizeof decode);
}

void tearDown(void) {}

/* Encode src et compare au résultat attendu, puis vérifie le décodage inverse. */
static void verifier_vecteur(const uint8_t *src, size_t src_len,
                             const uint8_t *attendu, size_t attendu_len)
{
    size_t len = 0U;

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(src, src_len, encode, sizeof encode, &len));
    TEST_ASSERT_EQUAL_size_t(attendu_len, len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, encode, attendu_len);

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_decode(encode, len, decode, sizeof decode, &len));
    TEST_ASSERT_EQUAL_size_t(src_len, len);
    if (src_len > 0U)
    {
        TEST_ASSERT_EQUAL_HEX8_ARRAY(src, decode, src_len);
    }
}

/* Aller-retour : pas de 0x00 dans l'encodé, taille bornée, données retrouvées. */
static void verifier_aller_retour(const uint8_t *src, size_t src_len)
{
    size_t enc_len = 0U;
    size_t dec_len = 0U;

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(src, src_len, encode, sizeof encode, &enc_len));
    TEST_ASSERT_TRUE(enc_len <= COBS_MAX_ENCODED_LEN(src_len));
    TEST_ASSERT_NULL(memchr(encode, 0, enc_len));

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_decode(encode, enc_len, decode, sizeof decode, &dec_len));
    TEST_ASSERT_EQUAL_size_t(src_len, dec_len);
    if (src_len > 0U)
    {
        TEST_ASSERT_EQUAL_HEX8_ARRAY(src, decode, src_len);
    }
}

/* ---- Vecteurs de la doc 03 § 9 ------------------------------------------ */

static void test_vecteur_wikipedia(void)
{
    const uint8_t src[] = {0x11U, 0x22U, 0x00U, 0x33U};
    const uint8_t attendu[] = {0x03U, 0x11U, 0x22U, 0x02U, 0x33U};

    verifier_vecteur(src, sizeof src, attendu, sizeof attendu);
}

static void test_vecteur_paquet_set_gripper(void)
{
    const uint8_t src[] = {0x11U, 0x07U, 0x02U, 0x96U, 0x00U, 0x07U, 0x32U};
    const uint8_t attendu[] = {0x05U, 0x11U, 0x07U, 0x02U, 0x96U, 0x03U, 0x07U, 0x32U};

    verifier_vecteur(src, sizeof src, attendu, sizeof attendu);
}

static void test_trame_complete_set_gripper_150_seq_7(void)
{
    /* Construction comme le fera la couche trame : TYPE SEQ LEN PAYLOAD CRC(LE),
       puis COBS et délimiteur 0x00. */
    const uint8_t attendu[] = {0x05U, 0x11U, 0x07U, 0x02U, 0x96U, 0x03U, 0x07U, 0x32U, 0x00U};
    uint8_t paquet[7] = {0x11U, 0x07U, 0x02U, 0x96U, 0x00U, 0U, 0U};
    uint8_t ligne[COBS_MAX_ENCODED_LEN(sizeof paquet) + 1U];
    size_t len = 0U;

    const uint16_t crc = crc16_compute(paquet, 5U);
    paquet[5] = (uint8_t)(crc & 0xFFU);
    paquet[6] = (uint8_t)(crc >> 8U);

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(paquet, sizeof paquet, ligne, sizeof ligne - 1U, &len));
    ligne[len] = 0x00U;
    len++;

    TEST_ASSERT_EQUAL_size_t(sizeof attendu, len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, ligne, sizeof attendu);
}

/* ---- Cas limites ---------------------------------------------------------- */

static void test_bloc_vide(void)
{
    const uint8_t attendu[] = {0x01U};

    verifier_vecteur(NULL, 0U, attendu, sizeof attendu);
}

static void test_un_seul_zero(void)
{
    const uint8_t src[] = {0x00U};
    const uint8_t attendu[] = {0x01U, 0x01U};

    verifier_vecteur(src, sizeof src, attendu, sizeof attendu);
}

static void test_deux_zeros(void)
{
    const uint8_t src[] = {0x00U, 0x00U};
    const uint8_t attendu[] = {0x01U, 0x01U, 0x01U};

    verifier_vecteur(src, sizeof src, attendu, sizeof attendu);
}

static void test_254_octets_non_nuls(void)
{
    size_t len = 0U;

    for (size_t i = 0U; i < 254U; i++)
    {
        source[i] = (uint8_t)((i % 255U) + 1U);
    }

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(source, 254U, encode, sizeof encode, &len));
    TEST_ASSERT_EQUAL_size_t(255U, len); /* un seul octet de surcoût, pas de 0x01 final */
    TEST_ASSERT_EQUAL_HEX8(0xFFU, encode[0]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(source, &encode[1], 254U);
    verifier_aller_retour(source, 254U);
}

static void test_255_octets_non_nuls(void)
{
    size_t len = 0U;

    for (size_t i = 0U; i < 255U; i++)
    {
        source[i] = (uint8_t)((i % 255U) + 1U);
    }

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(source, 255U, encode, sizeof encode, &len));
    TEST_ASSERT_EQUAL_size_t(257U, len);
    TEST_ASSERT_EQUAL_HEX8(0xFFU, encode[0]);
    TEST_ASSERT_EQUAL_HEX8(0x02U, encode[255]);
    TEST_ASSERT_EQUAL_HEX8(source[254], encode[256]);
    verifier_aller_retour(source, 255U);
}

static void test_254_non_nuls_puis_un_zero(void)
{
    for (size_t i = 0U; i < 254U; i++)
    {
        source[i] = 0x55U;
    }
    source[254] = 0x00U;

    verifier_aller_retour(source, 255U);
}

static void test_aller_retour_toutes_longueurs(void)
{
    /* Motif contenant des 0x00 à intervalles variés, longueurs de 0 à 600. */
    for (size_t i = 0U; i < GRAND_BLOC; i++)
    {
        source[i] = (uint8_t)((i * 7U) % 256U);
    }

    for (size_t len = 0U; len <= GRAND_BLOC; len++)
    {
        verifier_aller_retour(source, len);
    }
}

static void test_paquet_maximal_tient_dans_38_octets(void)
{
    /* Paquet brut maximal : 3 + 32 + 2 = 37 octets -> 38 encodés + délimiteur = 39 (doc 03). */
    size_t len = 0U;

    for (size_t i = 0U; i < 37U; i++)
    {
        source[i] = (uint8_t)(i + 1U);
    }

    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(source, 37U, encode, 38U, &len));
    TEST_ASSERT_EQUAL_size_t(38U, len);
}

/* ---- Erreurs -------------------------------------------------------------- */

static void test_encode_pointeurs_nuls(void)
{
    const uint8_t src[] = {0x01U};
    size_t len = 99U;

    TEST_ASSERT_EQUAL_INT(COBS_ERR_NULL, cobs_encode(src, 1U, encode, sizeof encode, NULL));
    TEST_ASSERT_EQUAL_INT(COBS_ERR_NULL, cobs_encode(src, 1U, NULL, 10U, &len));
    TEST_ASSERT_EQUAL_size_t(0U, len);
    TEST_ASSERT_EQUAL_INT(COBS_ERR_NULL, cobs_encode(NULL, 1U, encode, sizeof encode, &len));
}

static void test_encode_destination_trop_petite(void)
{
    const uint8_t src[] = {0x11U, 0x22U, 0x00U, 0x33U}; /* 5 octets une fois encodé */
    size_t len = 99U;

    TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL, cobs_encode(src, sizeof src, encode, 0U, &len));
    for (size_t taille = 1U; taille < 5U; taille++)
    {
        TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL,
                              cobs_encode(src, sizeof src, encode, taille, &len));
        TEST_ASSERT_EQUAL_size_t(0U, len);
    }
    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(src, sizeof src, encode, 5U, &len));
}

static void test_encode_destination_trop_petite_bloc_plein(void)
{
    /* 255 octets non nuls : 257 octets encodés, dont un code au milieu. */
    size_t len = 0U;

    memset(source, 0x77, 255U);
    TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL, cobs_encode(source, 255U, encode, 255U, &len));
    TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL, cobs_encode(source, 255U, encode, 256U, &len));
    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_encode(source, 255U, encode, 257U, &len));
}

static void test_decode_pointeurs_nuls(void)
{
    const uint8_t src[] = {0x01U};
    size_t len = 99U;

    TEST_ASSERT_EQUAL_INT(COBS_ERR_NULL, cobs_decode(src, 1U, decode, sizeof decode, NULL));
    TEST_ASSERT_EQUAL_INT(COBS_ERR_NULL, cobs_decode(src, 1U, NULL, 10U, &len));
    TEST_ASSERT_EQUAL_size_t(0U, len);
    TEST_ASSERT_EQUAL_INT(COBS_ERR_NULL, cobs_decode(NULL, 1U, decode, sizeof decode, &len));
}

static void test_decode_entree_vide(void)
{
    size_t len = 99U;

    TEST_ASSERT_EQUAL_INT(COBS_ERR_MALFORMED, cobs_decode(NULL, 0U, decode, sizeof decode, &len));
    TEST_ASSERT_EQUAL_size_t(0U, len);
}

static void test_decode_zero_dans_les_donnees(void)
{
    const uint8_t code_nul[] = {0x00U, 0x11U};
    const uint8_t donnee_nulle[] = {0x03U, 0x11U, 0x00U};
    size_t len = 0U;

    TEST_ASSERT_EQUAL_INT(COBS_ERR_MALFORMED,
                          cobs_decode(code_nul, sizeof code_nul, decode, sizeof decode, &len));
    TEST_ASSERT_EQUAL_INT(COBS_ERR_MALFORMED,
                          cobs_decode(donnee_nulle, sizeof donnee_nulle, decode, sizeof decode, &len));
}

static void test_decode_morceau_tronque(void)
{
    const uint8_t src[] = {0x05U, 0x11U, 0x22U}; /* annonce 4 octets, n'en contient que 2 */
    size_t len = 99U;

    TEST_ASSERT_EQUAL_INT(COBS_ERR_MALFORMED, cobs_decode(src, sizeof src, decode, sizeof decode, &len));
    TEST_ASSERT_EQUAL_size_t(0U, len);
}

static void test_decode_destination_trop_petite(void)
{
    const uint8_t src[] = {0x03U, 0x11U, 0x22U, 0x02U, 0x33U}; /* 4 octets une fois décodé */
    size_t len = 99U;

    /* Trop petit pour les données, puis pour le 0x00 implicite. */
    TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL, cobs_decode(src, sizeof src, decode, 1U, &len));
    TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL, cobs_decode(src, sizeof src, decode, 2U, &len));
    TEST_ASSERT_EQUAL_INT(COBS_ERR_DST_TOO_SMALL, cobs_decode(src, sizeof src, decode, 3U, &len));
    TEST_ASSERT_EQUAL_size_t(0U, len);
    TEST_ASSERT_EQUAL_INT(COBS_OK, cobs_decode(src, sizeof src, decode, 4U, &len));
    TEST_ASSERT_EQUAL_size_t(4U, len);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_vecteur_wikipedia);
    RUN_TEST(test_vecteur_paquet_set_gripper);
    RUN_TEST(test_trame_complete_set_gripper_150_seq_7);
    RUN_TEST(test_bloc_vide);
    RUN_TEST(test_un_seul_zero);
    RUN_TEST(test_deux_zeros);
    RUN_TEST(test_254_octets_non_nuls);
    RUN_TEST(test_255_octets_non_nuls);
    RUN_TEST(test_254_non_nuls_puis_un_zero);
    RUN_TEST(test_aller_retour_toutes_longueurs);
    RUN_TEST(test_paquet_maximal_tient_dans_38_octets);
    RUN_TEST(test_encode_pointeurs_nuls);
    RUN_TEST(test_encode_destination_trop_petite);
    RUN_TEST(test_encode_destination_trop_petite_bloc_plein);
    RUN_TEST(test_decode_pointeurs_nuls);
    RUN_TEST(test_decode_entree_vide);
    RUN_TEST(test_decode_zero_dans_les_donnees);
    RUN_TEST(test_decode_morceau_tronque);
    RUN_TEST(test_decode_destination_trop_petite);
    return UNITY_END();
}
