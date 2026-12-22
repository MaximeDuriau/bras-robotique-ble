/**
 * @file trame.h
 * @brief Couche trame de la liaison WB09KE ⇄ RA4E2 (doc 03 § 2).
 *
 * Paquet brut : TYPE, SEQ, LEN, PAYLOAD (0 à 32 octets), CRC-16 (poids faible d'abord).
 * Sur la ligne : COBS(paquet) suivi du délimiteur 0x00.
 *
 * Réception (§ 2.5) : les octets s'accumulent jusqu'au 0x00. Au-delà de 38 octets,
 * tout est jeté jusqu'au délimiteur suivant. Une trame mal encodée, de longueur
 * incohérente ou au CRC faux est jetée sans réponse : on ne peut pas se fier à son SEQ.
 */
#ifndef TRAME_H
#define TRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cobs.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRAME_PAYLOAD_MAX 32U
#define TRAME_ENTETE      3U                                     /**< TYPE, SEQ, LEN */
#define TRAME_PAQUET_MAX  (TRAME_ENTETE + TRAME_PAYLOAD_MAX + 2U) /**< 37 octets */
#define TRAME_RX_MAX      COBS_MAX_ENCODED_LEN(TRAME_PAQUET_MAX)  /**< 38 octets avant le délimiteur */
#define TRAME_LIGNE_MAX   (TRAME_RX_MAX + 1U)                     /**< 39 octets avec le délimiteur */

typedef struct
{
    uint8_t type;
    uint8_t seq;
    uint8_t len;
    uint8_t payload[TRAME_PAYLOAD_MAX];
} paquet_t;

/**
 * @brief Construit la trame à envoyer sur la ligne, délimiteur compris.
 * @return Nombre d'octets écrits ; 0 si len > 32, pointeur nul ou tampon trop petit
 *         (TRAME_LIGNE_MAX octets suffisent toujours).
 */
size_t trame_encoder(const paquet_t *paquet, uint8_t *dst, size_t taille);

/** Récepteur et compteurs de diagnostic (doc 03 § 7). */
typedef struct
{
    uint8_t tampon[TRAME_RX_MAX];
    size_t n;
    bool en_debordement; /**< octets jetés jusqu'au prochain 0x00 */
    uint32_t trames_ok;
    uint32_t erreurs_crc; /**< CRC faux ou longueur incohérente */
    uint32_t erreurs_cobs;
    uint32_t debordements;
} trame_rx_t;

void trame_rx_init(trame_rx_t *rx);

/**
 * @brief Traite un octet reçu.
 * @return true si une trame valide vient d'être reçue ; elle est copiée dans `paquet`.
 */
bool trame_rx_octet(trame_rx_t *rx, uint8_t octet, paquet_t *paquet);

#ifdef __cplusplus
}
#endif

#endif /* TRAME_H */
