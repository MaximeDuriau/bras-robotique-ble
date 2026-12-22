/**
 * @file feetech_frame.c
 * @brief Construction et analyse des trames du bus série Feetech (doc 07 § 3).
 */
#include "feetech_frame.h"

#include <stdbool.h>
#include <string.h>

#define OCTET_ENTETE 0xFFU

/* Position des champs dans une trame. */
#define POS_ID     2U
#define POS_LEN    3U
#define POS_INSTR  4U /* INSTR dans une instruction, ERREUR dans une réponse */
#define POS_PARAMS 5U

/* LEN compte INSTR/ERREUR et CHK en plus des paramètres. */
#define LEN_MIN 2U

/* ------------------------------------------------------------------------- */
/* Outils internes                                                           */
/* ------------------------------------------------------------------------- */

/* Remet *out_len à 0 et vérifie les pointeurs de sortie. */
static bool sortie_valide(const uint8_t *dst, size_t *out_len)
{
    if (out_len == NULL)
    {
        return false;
    }
    *out_len = 0U;
    return dst != NULL;
}

/* Vérifie l'ID et la taille, puis écrit FF FF ID LEN INSTR. */
static feetech_status_t ecrire_entete(uint8_t id, uint8_t instr, size_t n_params,
                                      uint8_t *dst, size_t dst_size)
{
    if ((id == OCTET_ENTETE) || (n_params > FEETECH_MAX_PARAMS))
    {
        return FEETECH_ERR_ARG;
    }
    if (dst_size < FEETECH_FRAME_LEN(n_params))
    {
        return FEETECH_ERR_DST_TOO_SMALL;
    }

    dst[0] = OCTET_ENTETE;
    dst[1] = OCTET_ENTETE;
    dst[POS_ID] = id;
    dst[POS_LEN] = (uint8_t)(n_params + LEN_MIN);
    dst[POS_INSTR] = instr;
    return FEETECH_OK;
}

/* Ajoute la somme de contrôle après les paramètres et donne la longueur finale. */
static void ecrire_checksum(uint8_t *dst, size_t n_params, size_t *out_len)
{
    const size_t pos_chk = POS_PARAMS + n_params;

    dst[pos_chk] = feetech_checksum(&dst[POS_ID], pos_chk - POS_ID);
    *out_len = pos_chk + 1U;
}

/* Vérifie la liste d'ID d'une instruction SYNC : aucun ID de diffusion ni 0xFF. */
static bool ids_valides(const uint8_t *ids, size_t n_servos)
{
    for (size_t i = 0U; i < n_servos; i++)
    {
        if (ids[i] > FEETECH_ID_MAX)
        {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* API                                                                       */
/* ------------------------------------------------------------------------- */

uint8_t feetech_checksum(const uint8_t *data, size_t len)
{
    uint8_t somme = 0U;

    if (data != NULL)
    {
        for (size_t i = 0U; i < len; i++)
        {
            somme = (uint8_t)(somme + data[i]);
        }
    }
    return (uint8_t)~somme;
}

feetech_status_t feetech_build(uint8_t id, uint8_t instr, const uint8_t *params, size_t n_params,
                               uint8_t *dst, size_t dst_size, size_t *out_len)
{
    if (!sortie_valide(dst, out_len) || ((params == NULL) && (n_params > 0U)))
    {
        return FEETECH_ERR_NULL;
    }

    const feetech_status_t statut = ecrire_entete(id, instr, n_params, dst, dst_size);
    if (statut != FEETECH_OK)
    {
        return statut;
    }

    if (n_params > 0U)
    {
        memcpy(&dst[POS_PARAMS], params, n_params);
    }
    ecrire_checksum(dst, n_params, out_len);
    return FEETECH_OK;
}

feetech_status_t feetech_build_ping(uint8_t id, uint8_t *dst, size_t dst_size, size_t *out_len)
{
    return feetech_build(id, (uint8_t)FEETECH_INST_PING, NULL, 0U, dst, dst_size, out_len);
}

feetech_status_t feetech_build_read(uint8_t id, uint8_t addr, uint8_t len,
                                    uint8_t *dst, size_t dst_size, size_t *out_len)
{
    if (!sortie_valide(dst, out_len))
    {
        return FEETECH_ERR_NULL;
    }
    if (len == 0U)
    {
        return FEETECH_ERR_ARG;
    }

    const uint8_t params[2] = {addr, len};
    return feetech_build(id, (uint8_t)FEETECH_INST_READ, params, sizeof params, dst, dst_size, out_len);
}

feetech_status_t feetech_build_write(uint8_t id, uint8_t addr, const uint8_t *data, size_t data_len,
                                     uint8_t *dst, size_t dst_size, size_t *out_len)
{
    if (!sortie_valide(dst, out_len) || (data == NULL))
    {
        return FEETECH_ERR_NULL;
    }
    if ((data_len == 0U) || (data_len >= FEETECH_MAX_PARAMS))
    {
        return FEETECH_ERR_ARG;
    }

    const size_t n_params = 1U + data_len; /* adresse + données */
    const feetech_status_t statut = ecrire_entete(id, (uint8_t)FEETECH_INST_WRITE, n_params, dst, dst_size);
    if (statut != FEETECH_OK)
    {
        return statut;
    }

    dst[POS_PARAMS] = addr;
    memcpy(&dst[POS_PARAMS + 1U], data, data_len);
    ecrire_checksum(dst, n_params, out_len);
    return FEETECH_OK;
}

feetech_status_t feetech_build_sync_write(uint8_t addr, uint8_t data_len,
                                          const uint8_t *ids, const uint8_t *data, size_t n_servos,
                                          uint8_t *dst, size_t dst_size, size_t *out_len)
{
    if (!sortie_valide(dst, out_len) || (ids == NULL) || (data == NULL))
    {
        return FEETECH_ERR_NULL;
    }
    /* n_servos est borné avant le produit, pour qu'il ne puisse pas déborder. */
    if ((data_len == 0U) || (n_servos == 0U) || (n_servos > FEETECH_MAX_PARAMS))
    {
        return FEETECH_ERR_ARG;
    }

    const size_t taille = data_len;
    const size_t n_params = 2U + (n_servos * (taille + 1U)); /* adresse, L, puis ID + données */
    if ((n_params > FEETECH_MAX_PARAMS) || !ids_valides(ids, n_servos))
    {
        return FEETECH_ERR_ARG;
    }

    const feetech_status_t statut =
        ecrire_entete((uint8_t)FEETECH_ID_BROADCAST, (uint8_t)FEETECH_INST_SYNC_WRITE, n_params, dst, dst_size);
    if (statut != FEETECH_OK)
    {
        return statut;
    }

    size_t pos = POS_PARAMS;
    dst[pos++] = addr;
    dst[pos++] = data_len;
    for (size_t i = 0U; i < n_servos; i++)
    {
        dst[pos++] = ids[i];
        memcpy(&dst[pos], &data[i * taille], taille);
        pos += taille;
    }
    ecrire_checksum(dst, n_params, out_len);
    return FEETECH_OK;
}

feetech_status_t feetech_build_sync_read(uint8_t addr, uint8_t data_len, const uint8_t *ids, size_t n_servos,
                                         uint8_t *dst, size_t dst_size, size_t *out_len)
{
    if (!sortie_valide(dst, out_len) || (ids == NULL))
    {
        return FEETECH_ERR_NULL;
    }
    /* n_servos est comparé avant l'addition, pour qu'elle ne puisse pas déborder. */
    if ((data_len == 0U) || (n_servos == 0U) || (n_servos > FEETECH_MAX_PARAMS - 2U))
    {
        return FEETECH_ERR_ARG;
    }
    if (!ids_valides(ids, n_servos))
    {
        return FEETECH_ERR_ARG;
    }

    const size_t n_params = 2U + n_servos; /* adresse, L, puis les ID */
    const feetech_status_t statut =
        ecrire_entete((uint8_t)FEETECH_ID_BROADCAST, (uint8_t)FEETECH_INST_SYNC_READ, n_params, dst, dst_size);
    if (statut != FEETECH_OK)
    {
        return statut;
    }

    dst[POS_PARAMS] = addr;
    dst[POS_PARAMS + 1U] = data_len;
    memcpy(&dst[POS_PARAMS + 2U], ids, n_servos);
    ecrire_checksum(dst, n_params, out_len);
    return FEETECH_OK;
}

feetech_status_t feetech_parse_response(const uint8_t *src, size_t src_len,
                                        feetech_response_t *out, size_t *consumed)
{
    if (consumed == NULL)
    {
        return FEETECH_ERR_NULL;
    }
    *consumed = 0U;
    if ((out == NULL) || ((src == NULL) && (src_len > 0U)))
    {
        return FEETECH_ERR_NULL;
    }

    /* Chaque octet est vérifié dès qu'il est là : un en-tête faux est signalé
     * tout de suite, sans attendre le reste de la trame. */
    for (size_t i = 0U; i < 2U; i++)
    {
        if (src_len <= i)
        {
            return FEETECH_ERR_INCOMPLETE;
        }
        if (src[i] != OCTET_ENTETE)
        {
            return FEETECH_ERR_HEADER;
        }
    }
    if (src_len <= POS_ID)
    {
        return FEETECH_ERR_INCOMPLETE;
    }
    if (src[POS_ID] == OCTET_ENTETE)
    {
        return FEETECH_ERR_HEADER;
    }
    if (src_len <= POS_LEN)
    {
        return FEETECH_ERR_INCOMPLETE;
    }
    if (src[POS_LEN] < LEN_MIN)
    {
        return FEETECH_ERR_LENGTH;
    }

    const size_t n_params = (size_t)src[POS_LEN] - LEN_MIN;
    const size_t total = FEETECH_FRAME_LEN(n_params);
    if (src_len < total)
    {
        return FEETECH_ERR_INCOMPLETE;
    }
    if (feetech_checksum(&src[POS_ID], total - 3U) != src[total - 1U])
    {
        return FEETECH_ERR_CHECKSUM;
    }

    out->id = src[POS_ID];
    out->error = src[POS_INSTR];
    out->params = (n_params > 0U) ? &src[POS_PARAMS] : NULL;
    out->n_params = n_params;
    *consumed = total;
    return FEETECH_OK;
}

uint16_t feetech_get_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8U));
}

void feetech_put_u16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)(value >> 8U);
}

int16_t feetech_sign_magnitude(uint16_t raw)
{
    const int16_t module = (int16_t)(raw & 0x7FFFU);

    return ((raw & 0x8000U) != 0U) ? (int16_t)(-module) : module;
}
