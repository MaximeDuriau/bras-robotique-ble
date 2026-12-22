/**
 * @file test_crc16.c
 * @brief Tests unitaires de firmware/common/crc16 (vecteurs : doc 03 § 9).
 */
#include <string.h>

#include "crc16.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void test_valeur_de_controle_123456789(void)
{
    const char *texte = "123456789";

    TEST_ASSERT_EQUAL_HEX16(0x29B1U, crc16_compute((const uint8_t *)texte, strlen(texte)));
}

static void test_vecteur_set_gripper_150(void)
{
    /* TYPE=SET_GRIPPER, SEQ=7, LEN=2, PAYLOAD=150 en i16 little-endian */
    const uint8_t paquet[] = {0x11U, 0x07U, 0x02U, 0x96U, 0x00U};

    TEST_ASSERT_EQUAL_HEX16(0x3207U, crc16_compute(paquet, sizeof paquet));
}

static void test_bloc_vide_donne_la_valeur_initiale(void)
{
    const uint8_t octet = 0x42U;

    TEST_ASSERT_EQUAL_HEX16(CRC16_INIT, crc16_compute(&octet, 0U));
    TEST_ASSERT_EQUAL_HEX16(CRC16_INIT, crc16_compute(NULL, 0U));
}

static void test_pointeur_nul_laisse_le_crc_inchange(void)
{
    TEST_ASSERT_EQUAL_HEX16(0x1234U, crc16_update(0x1234U, NULL, 10U));
}

static void test_calcul_en_plusieurs_morceaux(void)
{
    const uint8_t paquet[] = {0x11U, 0x07U, 0x02U, 0x96U, 0x00U};
    uint16_t crc = CRC16_INIT;

    crc = crc16_update(crc, &paquet[0], 3U); /* en-tête */
    crc = crc16_update(crc, &paquet[3], 2U); /* payload */

    TEST_ASSERT_EQUAL_HEX16(crc16_compute(paquet, sizeof paquet), crc);
}

static void test_detecte_chaque_bit_inverse(void)
{
    uint8_t paquet[] = {0x11U, 0x07U, 0x02U, 0x96U, 0x00U};
    const uint16_t reference = crc16_compute(paquet, sizeof paquet);

    for (size_t octet = 0U; octet < sizeof paquet; octet++)
    {
        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            const uint8_t masque = (uint8_t)(1U << bit);

            paquet[octet] ^= masque;
            TEST_ASSERT_NOT_EQUAL(reference, crc16_compute(paquet, sizeof paquet));
            paquet[octet] ^= masque;
        }
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_valeur_de_controle_123456789);
    RUN_TEST(test_vecteur_set_gripper_150);
    RUN_TEST(test_bloc_vide_donne_la_valeur_initiale);
    RUN_TEST(test_pointeur_nul_laisse_le_crc_inchange);
    RUN_TEST(test_calcul_en_plusieurs_morceaux);
    RUN_TEST(test_detecte_chaque_bit_inverse);
    return UNITY_END();
}
