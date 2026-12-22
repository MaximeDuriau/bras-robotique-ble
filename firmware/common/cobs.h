/**
 * @file cobs.h
 * @brief Encodage et décodage COBS (Consistent Overhead Byte Stuffing).
 *
 * Le COBS supprime tous les octets 0x00 d'un bloc, pour un surcoût d'un octet
 * par tranche de 254 octets (doc 03 § 2.2). L'octet 0x00 peut alors servir de
 * délimiteur de trame : ces fonctions ne l'ajoutent pas et ne l'attendent pas,
 * c'est à la couche trame de le gérer.
 *
 * Les tampons source et destination ne doivent pas se chevaucher.
 */
#ifndef COBS_H
#define COBS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Taille maximale d'un bloc de n octets une fois encodé (délimiteur non compris). */
#define COBS_MAX_ENCODED_LEN(n) ((n) + ((n) / 254U) + 1U)

/** Résultat d'un encodage ou d'un décodage. */
typedef enum
{
    COBS_OK = 0,            /**< Succès. */
    COBS_ERR_NULL,          /**< Pointeur obligatoire à NULL. */
    COBS_ERR_DST_TOO_SMALL, /**< Le tampon de destination est trop petit. */
    COBS_ERR_MALFORMED      /**< Décodage : entrée vide, tronquée ou contenant 0x00. */
} cobs_status_t;

/**
 * @brief Encode un bloc en COBS.
 *
 * @param src      Données à encoder. Peut valoir NULL seulement si src_len vaut 0.
 * @param src_len  Nombre d'octets à encoder (0 accepté : résultat 0x01).
 * @param dst      Tampon de sortie. COBS_MAX_ENCODED_LEN(src_len) octets suffisent toujours.
 * @param dst_size Taille de dst.
 * @param out_len  Reçoit le nombre d'octets écrits dans dst (0 en cas d'erreur).
 * @return COBS_OK, COBS_ERR_NULL ou COBS_ERR_DST_TOO_SMALL.
 */
cobs_status_t cobs_encode(const uint8_t *src, size_t src_len,
                          uint8_t *dst, size_t dst_size, size_t *out_len);

/**
 * @brief Décode un bloc COBS (sans le délimiteur 0x00 final).
 *
 * @param src      Données encodées. Peut valoir NULL seulement si src_len vaut 0.
 * @param src_len  Nombre d'octets encodés.
 * @param dst      Tampon de sortie. src_len - 1 octets suffisent toujours.
 * @param dst_size Taille de dst.
 * @param out_len  Reçoit le nombre d'octets décodés (0 en cas d'erreur).
 * @return COBS_OK, COBS_ERR_NULL, COBS_ERR_DST_TOO_SMALL ou COBS_ERR_MALFORMED.
 */
cobs_status_t cobs_decode(const uint8_t *src, size_t src_len,
                          uint8_t *dst, size_t dst_size, size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* COBS_H */
