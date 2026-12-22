/**
 * @file feetech_frame.h
 * @brief Construction et analyse des trames du bus série Feetech (doc 07 § 3).
 *
 * Instruction (RA4E2 → servo) :  FF FF  ID  LEN  INSTR   PARAM_1 … PARAM_N  CHK
 * Réponse     (servo → RA4E2) :  FF FF  ID  LEN  ERREUR  PARAM_1 … PARAM_N  CHK
 *
 *   LEN = N + 2
 *   CHK = ~(ID + LEN + INSTR/ERREUR + PARAM_1 + … + PARAM_N) & 0xFF
 *
 * Ce module ne fait que des calculs sur des tampons : aucun accès au matériel,
 * aucune allocation, testé sur PC. Les transactions (délais, réémissions,
 * écho du half-duplex) sont gérées au-dessus, par servo_bus.
 *
 * Toutes les fonctions de construction écrivent la trame complète dans dst et
 * mettent *out_len à sa longueur, ou à 0 en cas d'erreur.
 */
#ifndef FEETECH_FRAME_H
#define FEETECH_FRAME_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** ID de diffusion : tous les servos exécutent, aucun ne répond. */
#define FEETECH_ID_BROADCAST 0xFEU

/** Plus grand ID d'un servo réel (0 à 253). */
#define FEETECH_ID_MAX 0xFDU

/** Nombre maximal de paramètres : LEN = N + 2 doit tenir sur un octet. */
#define FEETECH_MAX_PARAMS 253U

/** Longueur totale d'une trame à n paramètres (en-tête, ID, LEN, INSTR/ERREUR et CHK compris). */
#define FEETECH_FRAME_LEN(n) ((n) + 6U)

/** Codes d'instruction (doc 07 § 2). */
typedef enum
{
    FEETECH_INST_PING = 0x01,
    FEETECH_INST_READ = 0x02,
    FEETECH_INST_WRITE = 0x03,
    FEETECH_INST_REG_WRITE = 0x04,
    FEETECH_INST_ACTION = 0x05,
    FEETECH_INST_SYNC_READ = 0x82,
    FEETECH_INST_SYNC_WRITE = 0x83
} feetech_instr_t;

/** Résultat d'une construction ou d'une analyse. */
typedef enum
{
    FEETECH_OK = 0,
    FEETECH_ERR_NULL,          /**< Pointeur obligatoire à NULL. */
    FEETECH_ERR_ARG,           /**< Argument invalide : ID, longueur, nombre de servos. */
    FEETECH_ERR_DST_TOO_SMALL, /**< Tampon de destination trop petit. */
    FEETECH_ERR_INCOMPLETE,    /**< Analyse : il manque des octets, réessayer quand ils arrivent. */
    FEETECH_ERR_HEADER,        /**< Analyse : pas d'en-tête FF FF, ou ID 0xFF interdit. */
    FEETECH_ERR_LENGTH,        /**< Analyse : champ LEN inférieur à 2. */
    FEETECH_ERR_CHECKSUM       /**< Analyse : somme de contrôle fausse. */
} feetech_status_t;

/** Réponse d'un servo, décodée. Les paramètres pointent dans le tampon analysé. */
typedef struct
{
    uint8_t id;             /**< ID du servo qui répond. */
    uint8_t error;          /**< Octet d'erreur du servo : 0 si tout va bien. */
    const uint8_t *params;  /**< Premier paramètre (valide tant que le tampon source existe). */
    size_t n_params;        /**< Nombre de paramètres (0 pour la réponse à un PING). */
} feetech_response_t;

/**
 * @brief Somme de contrôle Feetech : complément de la somme des octets, sur 8 bits.
 * @param data Octets à partir de l'ID, jusqu'au dernier paramètre. NULL accepté si len vaut 0.
 */
uint8_t feetech_checksum(const uint8_t *data, size_t len);

/** @brief Trame générique : ID, instruction et paramètres bruts. */
feetech_status_t feetech_build(uint8_t id, uint8_t instr, const uint8_t *params, size_t n_params,
                               uint8_t *dst, size_t dst_size, size_t *out_len);

/** @brief PING : le servo répond par une trame sans paramètre (6 octets). */
feetech_status_t feetech_build_ping(uint8_t id, uint8_t *dst, size_t dst_size, size_t *out_len);

/** @brief READ de @p len octets (len ≥ 1) à partir de l'adresse @p addr. */
feetech_status_t feetech_build_read(uint8_t id, uint8_t addr, uint8_t len,
                                    uint8_t *dst, size_t dst_size, size_t *out_len);

/** @brief WRITE de @p data_len octets (≥ 1) à partir de l'adresse @p addr. */
feetech_status_t feetech_build_write(uint8_t id, uint8_t addr, const uint8_t *data, size_t data_len,
                                     uint8_t *dst, size_t dst_size, size_t *out_len);

/**
 * @brief SYNC_WRITE : écrit @p data_len octets à l'adresse @p addr de chaque servo, en une trame.
 *
 * @param ids   n_servos ID, chacun entre 0 et FEETECH_ID_MAX.
 * @param data  n_servos blocs de data_len octets, à la suite, dans l'ordre de ids.
 */
feetech_status_t feetech_build_sync_write(uint8_t addr, uint8_t data_len,
                                          const uint8_t *ids, const uint8_t *data, size_t n_servos,
                                          uint8_t *dst, size_t dst_size, size_t *out_len);

/**
 * @brief SYNC_READ : demande @p data_len octets à l'adresse @p addr de chaque servo.
 *        Les servos répondent ensuite chacun par une trame de réponse, dans l'ordre de ids.
 */
feetech_status_t feetech_build_sync_read(uint8_t addr, uint8_t data_len, const uint8_t *ids, size_t n_servos,
                                         uint8_t *dst, size_t dst_size, size_t *out_len);

/**
 * @brief Analyse une réponse qui commence au premier octet de @p src.
 *
 * Plusieurs réponses à la suite (SYNC_READ) s'analysent en avançant de *consumed octets.
 *
 * @param consumed Reçoit la longueur de la trame analysée (0 en cas d'erreur).
 * @return FEETECH_OK, FEETECH_ERR_NULL, FEETECH_ERR_INCOMPLETE, FEETECH_ERR_HEADER,
 *         FEETECH_ERR_LENGTH ou FEETECH_ERR_CHECKSUM. Vérifier l'ID et le nombre
 *         de paramètres attendus reste à la charge de l'appelant.
 */
feetech_status_t feetech_parse_response(const uint8_t *src, size_t src_len,
                                        feetech_response_t *out, size_t *consumed);

/** @brief Lit un entier de 16 bits little-endian. */
uint16_t feetech_get_u16(const uint8_t *p);

/** @brief Écrit un entier de 16 bits en little-endian. */
void feetech_put_u16(uint8_t *p, uint16_t value);

/**
 * @brief Décode une grandeur signée codée par bit de signe (bit 15) et non en complément à deux.
 *        Exemple : 0x8064 → -100. Format à confirmer registre par registre (doc 07 § 3).
 */
int16_t feetech_sign_magnitude(uint16_t raw);

#ifdef __cplusplus
}
#endif

#endif /* FEETECH_FRAME_H */
