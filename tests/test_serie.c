/**
 * @file test_serie.c
 * @brief Tests de firmware/common/serie.c : le test joue la ligne et les interruptions.
 */
#include <string.h>

#include "messages.h"
#include "serie.h"
#include "unity.h"

static serie_t s;

void setUp(void)
{
    ser_init(&s, SER_RA4E2);
}
void tearDown(void) {}

static paquet_t paquet(uint8_t type, uint8_t seq, uint8_t len)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    p.type = type;
    p.seq = seq;
    p.len = len;
    for (uint8_t i = 0U; i < len; i++)
    {
        p.payload[i] = (uint8_t)(seq + i);
    }
    return p;
}

/* La ligne : `p` arrive octet par octet. Rend le nombre de réveils demandés. */
static unsigned arriver(const paquet_t *p)
{
    uint8_t ligne[TRAME_LIGNE_MAX];
    const size_t n = trame_encoder(p, ligne, sizeof ligne);
    unsigned reveils = 0U;
    for (size_t i = 0U; i < n; i++)
    {
        if (ser_octet_recu(&s, ligne[i]))
        {
            TEST_ASSERT_EQUAL(n - 1U, i); /* seulement au dernier octet */
            reveils++;
        }
    }
    return reveils;
}

/* Le port série : envoie tout ce qui attend. Rend le nombre d'octets, copiés dans `dst`. */
static size_t vider_emission(uint8_t *dst, size_t taille)
{
    const uint8_t *bloc;
    size_t n;
    size_t total = 0U;
    while ((n = ser_bloc(&s, &bloc)) > 0U)
    {
        TEST_ASSERT_TRUE(total + n <= taille);
        memcpy(&dst[total], bloc, n);
        ser_bloc_envoye(&s, n);
        total += n;
    }
    return total;
}

static void verifier(const paquet_t *attendu, const paquet_t *recu)
{
    TEST_ASSERT_EQUAL_HEX8(attendu->type, recu->type);
    TEST_ASSERT_EQUAL_UINT8(attendu->seq, recu->seq);
    TEST_ASSERT_EQUAL_UINT8(attendu->len, recu->len);
    if (attendu->len > 0U)
    {
        TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu->payload, recu->payload, attendu->len);
    }
}

static void test_reception(void)
{
    paquet_t r;
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
    TEST_ASSERT_FALSE(s.autre_vue);
    const paquet_t a = paquet(MSG_HEARTBEAT, 1U, 1U);
    const paquet_t b = paquet(MSG_STOP, 2U, 0U);
    TEST_ASSERT_EQUAL(1U, arriver(&a));
    TEST_ASSERT_EQUAL(1U, arriver(&b));
    TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
    verifier(&a, &r);
    TEST_ASSERT_TRUE(s.autre_vue);
    TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
    verifier(&b, &r);
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
    TEST_ASSERT_EQUAL_UINT32(2U, s.rx.trames_ok);
}

/* 1 000 trames de toutes les tailles : le tampon fait le tour à toutes les positions. */
static void test_longue_duree(void)
{
    paquet_t r;
    uint8_t ligne[SER_TAILLE];
    uint8_t attendu[TRAME_LIGNE_MAX];
    for (uint32_t i = 0U; i < 1000U; i++)
    {
        const paquet_t p = paquet((uint8_t)(i % 0x80U), (uint8_t)i, (uint8_t)(i % (TRAME_PAYLOAD_MAX + 1U)));
        TEST_ASSERT_EQUAL(1U, arriver(&p));
        TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
        verifier(&p, &r);

        TEST_ASSERT_TRUE(ser_emettre(&s, &p));
        const size_t n = trame_encoder(&p, attendu, sizeof attendu);
        TEST_ASSERT_EQUAL(n, vider_emission(ligne, sizeof ligne));
        TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, ligne, n);
    }
    TEST_ASSERT_EQUAL_UINT32(1000U, s.rx.trames_ok);
    TEST_ASSERT_EQUAL_UINT32(1000U, s.envoyees);
    TEST_ASSERT_EQUAL_UINT32(0U, s.jetees + s.perdus + s.echos + s.rx.erreurs_crc + s.rx.erreurs_cobs);
}

/* Un fil entre TX et RX : nos messages reviennent. Ils sont comptés, jamais traités. */
static void test_echos_ignores(void)
{
    paquet_t r;
    const paquet_t ack = paquet(MSG_ACK, 5U, 1U);
    const paquet_t stop = paquet(MSG_STOP, 6U, 0U);
    (void)arriver(&ack);
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
    TEST_ASSERT_EQUAL_UINT32(1U, s.echos);
    TEST_ASSERT_FALSE(s.autre_vue);
    /* Une commande derrière un écho est rendue au même appel. */
    (void)arriver(&ack);
    (void)arriver(&stop);
    TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
    verifier(&stop, &r);
    TEST_ASSERT_EQUAL_UINT32(2U, s.echos);
    TEST_ASSERT_EQUAL_UINT32(3U, s.rx.trames_ok);
}

static void test_limite_des_types(void)
{
    paquet_t r;
    const paquet_t dernier = paquet(0x7FU, 1U, 0U);
    const paquet_t premier = paquet(0x80U, 1U, 0U);
    (void)arriver(&dernier);
    TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
    (void)arriver(&premier);
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
}

/* Côté WB09KE : tout est inversé. */
static void test_cote_wb09ke(void)
{
    paquet_t r;
    ser_init(&s, SER_WB09KE);
    const paquet_t commande = paquet(0x7FU, 1U, 0U);
    const paquet_t reponse = paquet(0x80U, 2U, 1U);
    (void)arriver(&commande);
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
    TEST_ASSERT_EQUAL_UINT32(1U, s.echos);
    TEST_ASSERT_FALSE(s.autre_vue);
    (void)arriver(&reponse);
    TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
    verifier(&reponse, &r);
    TEST_ASSERT_TRUE(s.autre_vue);
}

/* La tâche ne lit pas : les octets en trop sont comptés, puis tout repart à la trame suivante. */
static void test_reception_pleine(void)
{
    for (uint32_t i = 0U; i < (SER_TAILLE - 1U); i++)
    {
        TEST_ASSERT_FALSE(ser_octet_recu(&s, 0x55U));
    }
    TEST_ASSERT_EQUAL_UINT32(0U, s.perdus);
    TEST_ASSERT_TRUE(ser_octet_recu(&s, 0x55U)); /* perdu : la tâche doit venir vider */
    TEST_ASSERT_EQUAL_UINT32(1U, s.perdus);
    paquet_t r;
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
    TEST_ASSERT_EQUAL_UINT32(1U, s.rx.debordements);
    (void)ser_octet_recu(&s, 0U);
    const paquet_t p = paquet(MSG_STOP, 9U, 0U);
    (void)arriver(&p);
    TEST_ASSERT_TRUE(ser_recevoir(&s, &r));
    verifier(&p, &r);
}

/* Trame entière ou rien : une moitié de trame gâcherait aussi la suivante. */
static void test_emission_pleine(void)
{
    const paquet_t grande = paquet(MSG_TELEMETRY_JOINTS, 1U, 20U); /* 27 octets sur la ligne */
    unsigned n = 0U;
    while (ser_emettre(&s, &grande))
    {
        n++;
    }
    TEST_ASSERT_EQUAL(9U, n); /* 243 octets sur 255 */
    TEST_ASSERT_EQUAL_UINT32(9U, s.envoyees);
    TEST_ASSERT_EQUAL_UINT32(1U, s.jetees);
    const paquet_t trop = paquet(MSG_ACK, 2U, 6U); /* 13 octets pour 12 places */
    TEST_ASSERT_FALSE(ser_emettre(&s, &trop));
    const paquet_t petite = paquet(MSG_ACK, 2U, 5U); /* 12 octets : le tampon est plein à ras bord */
    TEST_ASSERT_TRUE(ser_emettre(&s, &petite));
    const paquet_t rien = paquet(MSG_ACK, 3U, 0U);
    TEST_ASSERT_FALSE(ser_emettre(&s, &rien));

    uint8_t ligne[SER_TAILLE];
    TEST_ASSERT_EQUAL(SER_TAILLE - 1U, vider_emission(ligne, sizeof ligne));
    unsigned trames = 0U;
    trame_rx_t rx;
    trame_rx_init(&rx);
    paquet_t r;
    for (size_t i = 0U; i < (SER_TAILLE - 1U); i++)
    {
        if (trame_rx_octet(&rx, ligne[i], &r))
        {
            trames++;
        }
    }
    TEST_ASSERT_EQUAL(10U, trames);
    TEST_ASSERT_TRUE(ser_emettre(&s, &rien));
}

/* Le bloc en cours d'envoi ne change pas quand la tâche ajoute une trame. */
static void test_ajout_pendant_un_envoi(void)
{
    const paquet_t a = paquet(MSG_ACK, 1U, 1U);
    TEST_ASSERT_TRUE(ser_emettre(&s, &a));
    const uint8_t *bloc;
    const size_t n = ser_bloc(&s, &bloc);
    uint8_t copie[TRAME_LIGNE_MAX];
    memcpy(copie, bloc, n);
    TEST_ASSERT_TRUE(ser_emettre(&s, &a));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(copie, bloc, n);
    ser_bloc_envoye(&s, n);
    const uint8_t *suite;
    TEST_ASSERT_EQUAL(n, ser_bloc(&s, &suite)); /* seulement la deuxième */
    TEST_ASSERT_EQUAL_HEX8_ARRAY(copie, suite, n);
}

static void test_trame_abimee(void)
{
    paquet_t r;
    const paquet_t p = paquet(MSG_STOP, 4U, 0U);
    uint8_t ligne[TRAME_LIGNE_MAX];
    const size_t n = trame_encoder(&p, ligne, sizeof ligne);
    ligne[1] ^= 0x01U;
    for (size_t i = 0U; i < n; i++)
    {
        (void)ser_octet_recu(&s, ligne[i]);
    }
    ser_erreur(&s);
    TEST_ASSERT_FALSE(ser_recevoir(&s, &r));
    TEST_ASSERT_EQUAL_UINT32(1U, s.rx.erreurs_crc);
    TEST_ASSERT_EQUAL_UINT32(1U, s.erreurs);
    TEST_ASSERT_FALSE(s.autre_vue);
}

static void test_arguments_invalides(void)
{
    paquet_t r = paquet(MSG_ACK, 0U, 0U);
    const uint8_t *bloc;
    ser_init(NULL, SER_RA4E2);
    ser_erreur(NULL);
    ser_bloc_envoye(NULL, 1U);
    TEST_ASSERT_FALSE(ser_octet_recu(NULL, 0U));
    TEST_ASSERT_EQUAL(0U, ser_bloc(NULL, &bloc));
    TEST_ASSERT_EQUAL(0U, ser_bloc(&s, NULL));
    TEST_ASSERT_FALSE(ser_recevoir(NULL, &r));
    TEST_ASSERT_FALSE(ser_recevoir(&s, NULL));
    TEST_ASSERT_FALSE(ser_emettre(NULL, &r));
    TEST_ASSERT_FALSE(ser_emettre(&s, NULL));
    r.len = TRAME_PAYLOAD_MAX + 1U;
    TEST_ASSERT_FALSE(ser_emettre(&s, &r));
    TEST_ASSERT_EQUAL_UINT32(2U, s.jetees);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_reception);
    RUN_TEST(test_longue_duree);
    RUN_TEST(test_echos_ignores);
    RUN_TEST(test_limite_des_types);
    RUN_TEST(test_cote_wb09ke);
    RUN_TEST(test_reception_pleine);
    RUN_TEST(test_emission_pleine);
    RUN_TEST(test_ajout_pendant_un_envoi);
    RUN_TEST(test_trame_abimee);
    RUN_TEST(test_arguments_invalides);
    return UNITY_END();
}
