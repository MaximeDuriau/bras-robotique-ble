/**
 * @file cobs.c
 * @brief Encodage et décodage COBS.
 *
 * Format : le bloc est découpé aux octets 0x00. Chaque morceau est précédé
 * d'un octet de code égal à 1 + sa longueur. Un code 0xFF signale un morceau
 * de 254 octets non nuls qui n'est pas suivi d'un 0x00.
 *
 * Exemple : 11 22 00 33  ->  03 11 22 02 33
 *
 * En cas d'erreur, dst peut contenir un résultat partiel : ne pas l'utiliser.
 */
#include "cobs.h"

#define COBS_CODE_MAX ((uint8_t)0xFFU)

cobs_status_t cobs_encode(const uint8_t *src, size_t src_len,
                          uint8_t *dst, size_t dst_size, size_t *out_len)
{
    size_t code_idx = 0U; /* position de l'octet de code du morceau en cours */
    size_t write = 1U;    /* prochaine position libre dans dst */
    uint8_t code = 1U;    /* 1 + nombre d'octets non nuls du morceau en cours */

    if (out_len == NULL)
    {
        return COBS_ERR_NULL;
    }
    *out_len = 0U;

    if ((dst == NULL) || ((src == NULL) && (src_len != 0U)))
    {
        return COBS_ERR_NULL;
    }
    if (dst_size == 0U)
    {
        return COBS_ERR_DST_TOO_SMALL;
    }

    /* Invariant : code_idx < dst_size. */
    for (size_t read = 0U; read < src_len; read++)
    {
        if (src[read] == 0U)
        {
            /* Fin du morceau : on écrit son code et on en ouvre un nouveau. */
            dst[code_idx] = code;
            if (write >= dst_size)
            {
                return COBS_ERR_DST_TOO_SMALL;
            }
            code_idx = write;
            write++;
            code = 1U;
        }
        else
        {
            if (write >= dst_size)
            {
                return COBS_ERR_DST_TOO_SMALL;
            }
            dst[write] = src[read];
            write++;
            code++;

            /* Morceau plein (254 octets) : on le ferme, sauf en fin de bloc,
               où le code de fin suffit. */
            if ((code == COBS_CODE_MAX) && ((read + 1U) < src_len))
            {
                dst[code_idx] = code;
                if (write >= dst_size)
                {
                    return COBS_ERR_DST_TOO_SMALL;
                }
                code_idx = write;
                write++;
                code = 1U;
            }
        }
    }

    dst[code_idx] = code;
    *out_len = write;
    return COBS_OK;
}

cobs_status_t cobs_decode(const uint8_t *src, size_t src_len,
                          uint8_t *dst, size_t dst_size, size_t *out_len)
{
    size_t read = 0U;
    size_t write = 0U;

    if (out_len == NULL)
    {
        return COBS_ERR_NULL;
    }
    *out_len = 0U;

    if ((dst == NULL) || ((src == NULL) && (src_len != 0U)))
    {
        return COBS_ERR_NULL;
    }
    if (src_len == 0U)
    {
        return COBS_ERR_MALFORMED; /* un bloc vide s'encode en 01, jamais en rien */
    }

    while (read < src_len)
    {
        const uint8_t code = src[read];
        read++;

        if (code == 0U)
        {
            return COBS_ERR_MALFORMED;
        }

        /* Recopie des (code - 1) octets non nuls du morceau. */
        for (uint8_t i = 1U; i < code; i++)
        {
            if (read >= src_len)
            {
                return COBS_ERR_MALFORMED; /* morceau tronqué */
            }
            if (src[read] == 0U)
            {
                return COBS_ERR_MALFORMED; /* 0x00 interdit dans un bloc encodé */
            }
            if (write >= dst_size)
            {
                return COBS_ERR_DST_TOO_SMALL;
            }
            dst[write] = src[read];
            write++;
            read++;
        }

        /* Un morceau de code < 0xFF était suivi d'un 0x00, sauf le dernier. */
        if ((code != COBS_CODE_MAX) && (read < src_len))
        {
            if (write >= dst_size)
            {
                return COBS_ERR_DST_TOO_SMALL;
            }
            dst[write] = 0U;
            write++;
        }
    }

    *out_len = write;
    return COBS_OK;
}
