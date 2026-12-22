/**
 * @file test_trame.c
 * @brief Tests de firmware/common/trame (doc 03 § 2 et § 9).
 */
#include <stddef.h>
#include <string.h>

#include "cobs.h"
#include "crc16.h"
#include "trame.h"
#include "unity.h"

static trame_rx_t rx;

void setUp(void)
{
    trame_rx_init(&rx);
}

void tearDown(void) {}

/* Exemple complet de la doc 03 § 8 : SET_GRIPPER(150), SEQ = 7. */
static const uint8_t exemple[] = {0x05, 0x11, 0x07, 0x02, 0x96, 0x03, 0x07, 0x32, 0x00};

static paquet_t paquet_exemple(void)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    p.type = 0x11U;
    p.seq = 7U;
    p.len = 2U;
    p.payload[0] = 0x96U;
    p.payload[1] = 0x00U;
    return p;
}

/* Envoie des octets au récepteur ; renvoie le nombre de trames valides reçues. */
static unsigned recevoir(const uint8_t *octets, size_t n, paquet_t *dernier)
{
    unsigned recus = 0U;
    for (size_t i = 0U; i < n; i++)
    {
        if (trame_rx_octet(&rx, octets[i], dernier))
        {
            recus++;
        }
    }
    return recus;
}

/* Encode à la main un paquet brut (CRC compris) : COBS + délimiteur. */
static size_t ligne_brute(const uint8_t *brut, size_t n, uint8_t *dst)
{
    size_t m = 0U;
    TEST_ASSERT_EQUAL(COBS_OK, cobs_encode(brut, n, dst, 64U, &m));
    dst[m] = 0x00U;
    return m + 1U;
}

/* --- Émission --------------------------------------------------------------------------- */

static void test_encodage_exemple_de_la_doc(void)
{
    const paquet_t p = paquet_exemple();
    uint8_t ligne[TRAME_LIGNE_MAX];
    TEST_ASSERT_EQUAL_size_t(sizeof exemple, trame_encoder(&p, ligne, sizeof ligne));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(exemple, ligne, sizeof exemple);
}

static void test_encodage_tailles_extremes(void)
{
    paquet_t p;
    uint8_t ligne[TRAME_LIGNE_MAX];
    memset(&p, 0, sizeof p);
    p.type = 0x15U; /* STOP, sans payload */
    p.seq = 1U;
    TEST_ASSERT_EQUAL_size_t(7U, trame_encoder(&p, ligne, sizeof ligne)); /* 5 + COBS + 0x00 */
    TEST_ASSERT_EQUAL_HEX8(0x00, ligne[6]);

    p.len = 32U;
    memset(p.payload, 0xA5, sizeof p.payload);
    TEST_ASSERT_EQUAL_size_t(TRAME_LIGNE_MAX, trame_encoder(&p, ligne, sizeof ligne)); /* 39 octets */
    for (size_t i = 0U; i < TRAME_LIGNE_MAX - 1U; i++)
    {
        TEST_ASSERT_NOT_EQUAL(0x00, ligne[i]); /* seul le délimiteur vaut 0 */
    }
    TEST_ASSERT_EQUAL_HEX8(0x00, ligne[TRAME_LIGNE_MAX - 1U]);
}

static void test_encodage_refuse(void)
{
    paquet_t p = paquet_exemple();
    uint8_t ligne[TRAME_LIGNE_MAX];
    TEST_ASSERT_EQUAL_size_t(0U, trame_encoder(&p, ligne, 0U));                         /* tampon vide */
    TEST_ASSERT_EQUAL_size_t(0U, trame_encoder(&p, ligne, sizeof exemple - 1U));        /* tampon trop petit */
    TEST_ASSERT_EQUAL_size_t(sizeof exemple, trame_encoder(&p, ligne, sizeof exemple)); /* juste assez */
    p.len = 33U;
    uint8_t grand[64];
    TEST_ASSERT_EQUAL_size_t(0U, trame_encoder(&p, grand, sizeof grand)); /* refusé même avec la place */
    TEST_ASSERT_EQUAL_size_t(0U, trame_encoder(NULL, ligne, sizeof ligne));
    p.len = 2U;
    TEST_ASSERT_EQUAL_size_t(0U, trame_encoder(&p, NULL, sizeof ligne));
}

/* --- Réception -------------------------------------------------------------------------- */

static void test_reception_exemple_de_la_doc(void)
{
    paquet_t p;
    for (size_t i = 0U; i + 1U < sizeof exemple; i++)
    {
        TEST_ASSERT_FALSE(trame_rx_octet(&rx, exemple[i], &p)); /* rien avant le délimiteur */
    }
    TEST_ASSERT_TRUE(trame_rx_octet(&rx, 0x00, &p));
    TEST_ASSERT_EQUAL_HEX8(0x11, p.type);
    TEST_ASSERT_EQUAL_UINT8(7U, p.seq);
    TEST_ASSERT_EQUAL_UINT8(2U, p.len);
    TEST_ASSERT_EQUAL_HEX8(0x96, p.payload[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, p.payload[1]);
    TEST_ASSERT_EQUAL_UINT32(1U, rx.trames_ok);
}

static void test_aller_retour_toutes_longueurs(void)
{
    for (uint8_t len = 0U; len <= TRAME_PAYLOAD_MAX; len++)
    {
        paquet_t p;
        paquet_t recu;
        uint8_t ligne[TRAME_LIGNE_MAX];
        memset(&p, 0, sizeof p);
        p.type = 0x81U;
        p.seq = (uint8_t)(200U + len);
        p.len = len;
        for (uint8_t i = 0U; i < len; i++)
        {
            p.payload[i] = (uint8_t)(i * 37U); /* des 0x00 au milieu */
        }
        const size_t n = trame_encoder(&p, ligne, sizeof ligne);
        TEST_ASSERT_TRUE(n > 0U);
        memset(&recu, 0xEE, sizeof recu);
        TEST_ASSERT_EQUAL_UINT(1U, recevoir(ligne, n, &recu));
        TEST_ASSERT_EQUAL_HEX8(p.type, recu.type);
        TEST_ASSERT_EQUAL_UINT8(p.seq, recu.seq);
        TEST_ASSERT_EQUAL_UINT8(len, recu.len);
        if (len > 0U)
        {
            TEST_ASSERT_EQUAL_HEX8_ARRAY(p.payload, recu.payload, len);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(33U, rx.trames_ok);
    TEST_ASSERT_EQUAL_UINT32(0U, rx.erreurs_crc + rx.erreurs_cobs + rx.debordements);
}

static void test_trames_a_la_suite(void)
{
    paquet_t p;
    uint8_t flux[3U * sizeof exemple];
    for (size_t k = 0U; k < 3U; k++)
    {
        memcpy(&flux[k * sizeof exemple], exemple, sizeof exemple);
    }
    TEST_ASSERT_EQUAL_UINT(3U, recevoir(flux, sizeof flux, &p));
}

static void test_un_bit_faux_quelque_part(void)
{
    paquet_t p;
    for (size_t i = 0U; i + 1U < sizeof exemple; i++)
    {
        uint8_t abime[sizeof exemple];
        memcpy(abime, exemple, sizeof abime);
        /* Un bit inversé n'importe où (sans créer de 0x00) : la trame est jetée. */
        abime[i] ^= (abime[i] == 0x01U) ? 0x02U : 0x01U;
        trame_rx_init(&rx);
        TEST_ASSERT_EQUAL_UINT(0U, recevoir(abime, sizeof abime, &p));
        TEST_ASSERT_EQUAL_UINT32(0U, rx.trames_ok);
        TEST_ASSERT_EQUAL_UINT32(1U, rx.erreurs_crc + rx.erreurs_cobs);
    }
}

static void test_crc_octets_inverses(void)
{
    /* CRC écrit poids fort d'abord : refusé (doc 03 § 2.1). */
    const uint8_t brut[] = {0x11, 0x07, 0x02, 0x96, 0x00, 0x32, 0x07};
    uint8_t ligne[64];
    paquet_t p;
    const size_t n = ligne_brute(brut, sizeof brut, ligne);
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(ligne, n, &p));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.erreurs_crc);
}

static void test_len_incoherent(void)
{
    /* LEN annonce 3 octets, il n'y en a que 2 ; le CRC est juste sur ce qui est là. */
    uint8_t brut[7] = {0x11, 0x07, 0x03, 0x96, 0x00, 0, 0};
    const uint16_t crc = crc16_compute(brut, 5U);
    brut[5] = (uint8_t)(crc & 0xFFU);
    brut[6] = (uint8_t)(crc >> 8);
    uint8_t ligne[64];
    paquet_t p;
    const size_t n = ligne_brute(brut, sizeof brut, ligne);
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(ligne, n, &p));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.erreurs_crc);

    /* LEN annonce 1 octet, il y en a 2 : refusé aussi. */
    uint8_t brut2[7] = {0x11, 0x07, 0x01, 0x96, 0x00, 0, 0};
    const uint16_t crc2 = crc16_compute(brut2, 5U);
    brut2[5] = (uint8_t)(crc2 & 0xFFU);
    brut2[6] = (uint8_t)(crc2 >> 8);
    const size_t n2 = ligne_brute(brut2, sizeof brut2, ligne);
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(ligne, n2, &p));
    TEST_ASSERT_EQUAL_UINT32(2U, rx.erreurs_crc);
}

static void test_trame_trop_courte(void)
{
    const uint8_t brut[] = {0x15, 0x01, 0x00, 0xAB}; /* 4 octets : il manque un octet de CRC */
    uint8_t ligne[64];
    paquet_t p;
    const size_t n = ligne_brute(brut, sizeof brut, ligne);
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(ligne, n, &p));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.erreurs_crc);
}

static void test_cobs_invalide(void)
{
    /* Le premier code annonce 5 octets, il n'y en a que 2 avant le délimiteur. */
    const uint8_t mauvais[] = {0x05, 0x11, 0x07, 0x00};
    paquet_t p;
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(mauvais, sizeof mauvais, &p));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.erreurs_cobs);
    /* Le récepteur repart proprement sur la trame suivante. */
    TEST_ASSERT_EQUAL_UINT(1U, recevoir(exemple, sizeof exemple, &p));
}

static void test_debordement_puis_resynchronisation(void)
{
    paquet_t p;
    uint8_t bruit[3U * TRAME_RX_MAX];
    memset(bruit, 0x42, sizeof bruit);
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(bruit, sizeof bruit, &p));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.debordements); /* compté une seule fois */
    /* Les octets jusqu'au 0x00 sont jetés, puis la trame suivante passe. */
    const uint8_t fin[] = {0x00};
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(fin, sizeof fin, &p));
    TEST_ASSERT_EQUAL_UINT32(0U, rx.erreurs_crc + rx.erreurs_cobs);
    TEST_ASSERT_EQUAL_UINT(1U, recevoir(exemple, sizeof exemple, &p));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.debordements);
}

static void test_38_octets_acceptes_39_refuses(void)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    p.len = 32U;
    p.type = 0x81U;
    memset(p.payload, 0x77, sizeof p.payload);
    uint8_t ligne[TRAME_LIGNE_MAX + 1U];
    const size_t n = trame_encoder(&p, ligne, sizeof ligne);
    TEST_ASSERT_EQUAL_size_t(39U, n);
    paquet_t recu;
    TEST_ASSERT_EQUAL_UINT(1U, recevoir(ligne, n, &recu)); /* 38 octets + 0x00 : accepté */

    /* Un octet de plus avant le délimiteur : débordement. */
    ligne[n - 1U] = 0x77U;
    ligne[n] = 0x00U;
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(ligne, n + 1U, &recu));
    TEST_ASSERT_EQUAL_UINT32(1U, rx.debordements);
}

static void test_delimiteurs_seuls_ignores(void)
{
    const uint8_t zeros[] = {0x00, 0x00, 0x00};
    paquet_t p;
    TEST_ASSERT_EQUAL_UINT(0U, recevoir(zeros, sizeof zeros, &p));
    TEST_ASSERT_EQUAL_UINT32(0U, rx.trames_ok + rx.erreurs_crc + rx.erreurs_cobs + rx.debordements);
}

static void test_pointeurs_nuls(void)
{
    paquet_t p;
    TEST_ASSERT_FALSE(trame_rx_octet(NULL, 0x00, &p));
    for (size_t i = 0U; i + 1U < sizeof exemple; i++)
    {
        (void)trame_rx_octet(&rx, exemple[i], &p);
    }
    TEST_ASSERT_FALSE(trame_rx_octet(&rx, 0x00, NULL)); /* trame valide, mais nulle part où la copier */
    TEST_ASSERT_EQUAL_size_t(0U, rx.n);                 /* et le récepteur repart à zéro */
    trame_rx_init(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_encodage_exemple_de_la_doc);
    RUN_TEST(test_encodage_tailles_extremes);
    RUN_TEST(test_encodage_refuse);
    RUN_TEST(test_reception_exemple_de_la_doc);
    RUN_TEST(test_aller_retour_toutes_longueurs);
    RUN_TEST(test_trames_a_la_suite);
    RUN_TEST(test_un_bit_faux_quelque_part);
    RUN_TEST(test_crc_octets_inverses);
    RUN_TEST(test_len_incoherent);
    RUN_TEST(test_trame_trop_courte);
    RUN_TEST(test_cobs_invalide);
    RUN_TEST(test_debordement_puis_resynchronisation);
    RUN_TEST(test_38_octets_acceptes_39_refuses);
    RUN_TEST(test_delimiteurs_seuls_ignores);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
