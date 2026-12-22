/**
 * @file crc16.h
 * @brief CRC-16/CCITT-FALSE (aussi appelé CRC-16/IBM-3740).
 *
 * Paramètres (doc 03 § 2.3) : polynôme 0x1021, valeur initiale 0xFFFF,
 * pas de réflexion, pas de XOR final. Valeur de contrôle sur "123456789" : 0x29B1.
 *
 * Code indépendant du matériel : utilisé par les deux firmwares et testé sur PC.
 */
#ifndef CRC16_H
#define CRC16_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Valeur initiale du registre CRC. */
#define CRC16_INIT ((uint16_t)0xFFFFU)

/**
 * @brief Continue un calcul de CRC sur un nouveau bloc de données.
 *
 * Permet de calculer le CRC d'un message en plusieurs morceaux :
 * @code
 *   uint16_t crc = CRC16_INIT;
 *   crc = crc16_update(crc, entete, 3U);
 *   crc = crc16_update(crc, payload, len);
 * @endcode
 *
 * @param crc  Valeur courante du registre (CRC16_INIT au départ).
 * @param data Données à ajouter. Peut valoir NULL seulement si len vaut 0.
 * @param len  Nombre d'octets.
 * @return Nouvelle valeur du registre. Si data vaut NULL, crc est renvoyé inchangé.
 */
uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t len);

/**
 * @brief Calcule le CRC d'un bloc complet (équivaut à crc16_update(CRC16_INIT, ...)).
 */
uint16_t crc16_compute(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* CRC16_H */
