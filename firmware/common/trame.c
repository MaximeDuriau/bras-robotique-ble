/**
 * @file trame.c
 * @brief Couche trame : COBS + CRC-16 + délimiteur 0x00 (doc 03 § 2).
 */
#include "trame.h"

#include <string.h>

#include "crc16.h"

/* Paquet brut : en-tête + payload + 2 octets de CRC (poids faible d'abord). */
static size_t assembler(const paquet_t *paquet, uint8_t brut[TRAME_PAQUET_MAX])
{
    const size_t n = TRAME_ENTETE + (size_t)paquet->len;
    brut[0] = paquet->type;
    brut[1] = paquet->seq;
    brut[2] = paquet->len;
    memcpy(&brut[TRAME_ENTETE], paquet->payload, paquet->len);
    const uint16_t crc = crc16_compute(brut, n);
    brut[n] = (uint8_t)(crc & 0xFFU);
    brut[n + 1U] = (uint8_t)(crc >> 8);
    return n + 2U;
}

size_t trame_encoder(const paquet_t *paquet, uint8_t *dst, size_t taille)
{
    if ((paquet == NULL) || (dst == NULL) || (paquet->len > TRAME_PAYLOAD_MAX) || (taille == 0U))
    {
        return 0U;
    }
    uint8_t brut[TRAME_PAQUET_MAX];
    const size_t n = assembler(paquet, brut);
    size_t encode = 0U;
    /* Une place est gardée pour le délimiteur. */
    if (cobs_encode(brut, n, dst, taille - 1U, &encode) != COBS_OK)
    {
        return 0U;
    }
    dst[encode] = 0x00U;
    return encode + 1U;
}

void trame_rx_init(trame_rx_t *rx)
{
    if (rx != NULL)
    {
        memset(rx, 0, sizeof *rx);
    }
}

/* Trame complète reçue (sans le délimiteur) : décodage et vérifications (doc 03 § 2.5). */
static bool traiter(trame_rx_t *rx, paquet_t *paquet)
{
    uint8_t brut[TRAME_RX_MAX];
    size_t n = 0U;
    if (cobs_decode(rx->tampon, rx->n, brut, sizeof brut, &n) != COBS_OK)
    {
        rx->erreurs_cobs++;
        return false;
    }
    /* La longueur doit valoir LEN + 5 avant même de regarder le CRC. */
    if ((n < TRAME_ENTETE + 2U) || (n != (size_t)brut[2] + TRAME_ENTETE + 2U))
    {
        rx->erreurs_crc++;
        return false;
    }
    const uint16_t recu = (uint16_t)((uint16_t)brut[n - 2U] | (uint16_t)((uint16_t)brut[n - 1U] << 8));
    if (crc16_compute(brut, n - 2U) != recu)
    {
        rx->erreurs_crc++;
        return false;
    }
    if (paquet == NULL)
    {
        return false;
    }
    paquet->type = brut[0];
    paquet->seq = brut[1];
    paquet->len = brut[2];
    memcpy(paquet->payload, &brut[TRAME_ENTETE], brut[2]);
    rx->trames_ok++;
    return true;
}

bool trame_rx_octet(trame_rx_t *rx, uint8_t octet, paquet_t *paquet)
{
    if (rx == NULL)
    {
        return false;
    }
    if (octet != 0x00U)
    {
        if (rx->en_debordement)
        {
            return false;
        }
        if (rx->n >= TRAME_RX_MAX)
        {
            /* Trop long : tout est jeté jusqu'au prochain délimiteur. */
            rx->en_debordement = true;
            rx->debordements++;
            rx->n = 0U;
            return false;
        }
        rx->tampon[rx->n] = octet;
        rx->n++;
        return false;
    }

    /* Délimiteur. */
    bool ok = false;
    if (!rx->en_debordement && (rx->n > 0U))
    {
        ok = traiter(rx, paquet);
    }
    rx->n = 0U;
    rx->en_debordement = false;
    return ok;
}
