/**
 * @file servo_bus.h
 * @brief Transactions sur le bus des servos Feetech (doc 07 § 7).
 *
 * Ce module enchaîne émission, écho éventuel et réception des réponses, avec un
 * délai maximal, et tient des compteurs d'erreurs par servo. Il ne touche jamais
 * au matériel : il passe par l'interface servo_bus_io_t, fournie par
 * app/bus_sci.c sur la carte et par un faux bus dans les tests sur PC.
 *
 * Servos du bras : ID 1 à 6. Le bit (id - 1) d'un masque désigne le servo id,
 * comme le champ servos_ok de la télémétrie (doc 03).
 *
 * Seuls les servos déclarés présents sont interrogés par les instructions SYNC
 * et peuvent être déclarés muets (doc 06, phase 1 : banc des ID 2 et 3).
 */
#ifndef SERVO_BUS_H
#define SERVO_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "feetech_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Nombre de servos du bras (ID 1 à 6). */
#define SERVO_BUS_NB_SERVOS 6U

/** Masque des 6 servos. */
#define SERVO_BUS_ALL_MASK 0x3FU

/** Taille maximale d'une donnée lue ou écrite par servo (le diagnostic en lit 11). */
#define SERVO_BUS_MAX_DATA 16U

/** Échecs consécutifs d'un même servo qui le rendent muet (défaut SERVO_MUET, doc 02). */
#define SERVO_BUS_MUTE_THRESHOLD 3U

/** Plus longue trame émise : SYNC_WRITE de 6 servos avec SERVO_BUS_MAX_DATA octets chacun. */
#define SERVO_BUS_FRAME_MAX FEETECH_FRAME_LEN(2U + (SERVO_BUS_NB_SERVOS * (SERVO_BUS_MAX_DATA + 1U)))

/** Bit d'un servo dans un masque. */
#define SERVO_BUS_BIT(id) ((uint8_t)(1U << ((id) - 1U)))

/**
 * Accès au matériel. Les trois fonctions sont obligatoires.
 */
typedef struct
{
    /** Émet len octets et ne rend la main qu'une fois le dernier bit parti (TEND).
     *  Rend false si l'émission a échoué. */
    bool (*send)(void *ctx, const uint8_t *data, size_t len);

    /** Attend len octets pendant au plus timeout_us microsecondes.
     *  Rend le nombre d'octets reçus : moins que len si le délai est dépassé. */
    size_t (*receive)(void *ctx, uint8_t *buf, size_t len, uint32_t timeout_us);

    /** Jette les octets déjà reçus et pas encore lus. */
    void (*flush)(void *ctx);

    /** Contexte passé tel quel aux trois fonctions. */
    void *ctx;
} servo_bus_io_t;

/** Configuration. */
typedef struct
{
    servo_bus_io_t io;
    uint32_t timeout_us;  /**< Délai maximal d'attente d'une réponse (ou de l'écho). */
    bool echo;            /**< true si la RA4E2 reçoit ses propres octets (half-duplex, doc 07 § 1.1). */
    uint8_t present_mask; /**< Servos montés : bit (id - 1). */
} servo_bus_config_t;

/** Résultat d'une transaction. */
typedef enum
{
    SERVO_BUS_OK = 0,
    SERVO_BUS_ERR_ARG,     /**< Argument invalide : ID hors 1..6, longueur, pointeur nul. */
    SERVO_BUS_ERR_TX,      /**< L'émission a échoué. */
    SERVO_BUS_ERR_ECHO,    /**< Écho absent ou différent de ce qui a été émis (collision sur la ligne). */
    SERVO_BUS_ERR_TIMEOUT, /**< Aucun octet de réponse avant le délai maximal. */
    SERVO_BUS_ERR_FRAME,   /**< Réponse commencée mais fausse : incomplète, en-tête, longueur, somme, ID. */
    SERVO_BUS_ERR_SERVO,   /**< Réponse valide, données remplies, mais octet d'erreur du servo non nul. */
    SERVO_BUS_ERR_MISSING  /**< SYNC_READ : au moins un servo présent n'a pas répondu correctement. */
} servo_bus_status_t;

/** Compteurs d'un servo. */
typedef struct
{
    uint32_t responses;           /**< Réponses valides. */
    uint32_t timeouts;            /**< Délais dépassés (et échecs d'émission ou d'écho). */
    uint32_t frame_errors;        /**< Réponses invalides. */
    uint8_t consecutive_failures; /**< Échecs depuis la dernière réponse valide (sature à 255). */
    uint8_t last_error;           /**< Octet d'erreur de la dernière réponse valide. */
} servo_bus_stats_t;

/** État du bus. Ne pas modifier les champs directement. */
typedef struct
{
    servo_bus_config_t cfg;
    servo_bus_stats_t stats[SERVO_BUS_NB_SERVOS];
    uint32_t tx_errors; /**< Échecs d'émission et d'écho, tous servos confondus. */
    uint8_t tx[SERVO_BUS_FRAME_MAX];
    uint8_t rx[SERVO_BUS_FRAME_MAX];
} servo_bus_t;

/**
 * @brief Initialise le bus et remet les compteurs à zéro.
 * @return SERVO_BUS_ERR_ARG si une fonction d'accès manque ou si present_mask
 *         désigne un servo hors 1..6.
 */
servo_bus_status_t servo_bus_init(servo_bus_t *bus, const servo_bus_config_t *cfg);

/** @brief PING d'un servo (présent ou non). */
servo_bus_status_t servo_bus_ping(servo_bus_t *bus, uint8_t id);

/** @brief Lit len octets (1 à SERVO_BUS_MAX_DATA) à partir de l'adresse addr. */
servo_bus_status_t servo_bus_read(servo_bus_t *bus, uint8_t id, uint8_t addr, uint8_t len, uint8_t *out);

/** @brief Écrit len octets (1 à SERVO_BUS_MAX_DATA) à partir de l'adresse addr, et attend l'acquittement. */
servo_bus_status_t servo_bus_write(servo_bus_t *bus, uint8_t id, uint8_t addr, const uint8_t *data, uint8_t len);

/**
 * @brief SYNC_WRITE aux servos présents, sans réponse.
 * @param data SERVO_BUS_NB_SERVOS blocs de len octets : le bloc du servo id commence à data[(id - 1) × len].
 *             Les blocs des servos absents sont ignorés.
 */
servo_bus_status_t servo_bus_sync_write(servo_bus_t *bus, uint8_t addr, uint8_t len, const uint8_t *data);

/**
 * @brief SYNC_READ des servos présents.
 *
 * Les servos répondent chacun à leur tour. Si un servo se tait, la réponse du
 * suivant est quand même acceptée : le servo muet est compté en échec.
 *
 * @param out     Même disposition que data dans servo_bus_sync_write. Seuls les
 *                blocs des servos de *ok_mask sont écrits.
 * @param ok_mask Reçoit les servos qui ont répondu avec une trame valide.
 * @return SERVO_BUS_OK, SERVO_BUS_ERR_SERVO (tous ont répondu, au moins un octet
 *         d'erreur non nul), SERVO_BUS_ERR_MISSING, SERVO_BUS_ERR_ARG,
 *         SERVO_BUS_ERR_TX ou SERVO_BUS_ERR_ECHO.
 */
servo_bus_status_t servo_bus_sync_read(servo_bus_t *bus, uint8_t addr, uint8_t len, uint8_t *out, uint8_t *ok_mask);

/**
 * @brief PING des ID 1 à 6, au démarrage (doc 07 § 5.2).
 * @param found_mask Reçoit les servos qui ont répondu (servos_detectes, doc 03).
 * @return SERVO_BUS_OK si tous les servos présents ont répondu, SERVO_BUS_ERR_MISSING sinon.
 */
servo_bus_status_t servo_bus_detect(servo_bus_t *bus, uint8_t *found_mask);

/** Taille des trames de servo_bus_loopback. */
#define SERVO_BUS_LOOPBACK_LEN 64U

/**
 * @brief Cherche si la ligne renvoie l'écho, et règle cfg.echo en conséquence.
 *
 * Émet un PING vers l'ID 1. L'écho et la réponse d'un servo ne peuvent pas être confondus :
 * l'octet INSTR (1) prend la place de l'octet ERREUR. Compteurs des servos inchangés.
 *
 * @return SERVO_BUS_OK, SERVO_BUS_ERR_ARG ou SERVO_BUS_ERR_TX (cfg.echo n'est alors pas modifié).
 */
servo_bus_status_t servo_bus_detect_echo(servo_bus_t *bus);

/**
 * @brief Essai du port sans servo : émission et réception reliées par un fil.
 *
 * Chaque trame de SERVO_BUS_LOOPBACK_LEN octets doit revenir identique. Ne pas appeler avec des
 * servos branchés : les octets ne forment pas des instructions valides.
 *
 * @return Nombre de trames revenues intactes.
 */
uint32_t servo_bus_loopback(servo_bus_t *bus, uint32_t n_frames);

/** @brief Compteurs d'un servo, ou NULL si id est hors 1..6. */
const servo_bus_stats_t *servo_bus_stats(const servo_bus_t *bus, uint8_t id);

/** @brief Servos présents qui ont échoué SERVO_BUS_MUTE_THRESHOLD fois de suite (défaut SERVO_MUET). */
uint8_t servo_bus_mute_mask(const servo_bus_t *bus);

/** @brief Servos présents dont la dernière réponse portait un octet d'erreur (défaut ERREUR_SERVO). */
uint8_t servo_bus_servo_error_mask(const servo_bus_t *bus);

/** @brief Acquittement : remet à zéro les échecs consécutifs et les octets d'erreur mémorisés. */
void servo_bus_reset_faults(servo_bus_t *bus);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_BUS_H */
