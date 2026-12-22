/**
 * @file messages.h
 * @brief Messages de la liaison WB09KE ⇄ RA4E2 (doc 03 § 4 et § 5).
 *
 * Passage entre le payload d'un paquet (octets, little-endian) et des structures C,
 * dans les deux sens : la WB09KE encode les commandes et décode les réponses, la
 * RA4E2 fait l'inverse. Jamais de copie directe d'une struct (doc 03 § 2.4).
 *
 * Le décodage vérifie le type et la longueur (TYPE_INCONNU, LONGUEUR_INVALIDE). Les
 * valeurs elles-mêmes sont vérifiées par celui qui exécute la commande (doc 03 § 5.4),
 * sauf les bornes de params, vérifiées par msg_params_valides().
 */
#ifndef MESSAGES_H
#define MESSAGES_H

#include <stdbool.h>
#include <stdint.h>

#include "statut.h"
#include "trame.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Types (doc 03 § 5.1 et § 5.2). */
#define MSG_HEARTBEAT   0x01U
#define MSG_SET_MODE    0x10U
#define MSG_SET_GRIPPER 0x11U
#define MSG_MOVE_JOINTS 0x12U
#define MSG_MOVE_POSE   0x13U
#define MSG_JOG         0x14U
#define MSG_STOP        0x15U
#define MSG_HOME        0x16U
#define MSG_ACK_FAULT   0x17U
#define MSG_SEQUENCE    0x18U
#define MSG_SET_PARAMS  0x19U
#define MSG_SAVE_PARAMS 0x1AU
#define MSG_GET_PARAMS  0x1BU
#define MSG_GET_INFO    0x1CU

#define MSG_ACK              0x80U
#define MSG_TELEMETRY_JOINTS 0x81U
#define MSG_TELEMETRY_POSE   0x82U
#define MSG_PARAMS           0x83U
#define MSG_INFO             0x84U

#define MSG_NB_ARTICULATIONS 5U

typedef struct
{
    int16_t angles[MSG_NB_ARTICULATIONS]; /**< 0,1° */
    uint16_t duree;                       /**< ms, 0 = la plus courte possible */
} msg_cible_articulaire_t;

typedef struct
{
    int16_t x, y, z; /**< mm */
    int16_t tangage; /**< 0,1° */
    int16_t roulis;  /**< 0,1° */
    uint16_t duree;  /**< ms */
    uint8_t type;    /**< 0 = articulaire, 1 = ligne droite */
} msg_cible_pose_t;

typedef struct
{
    uint8_t repere;
    uint8_t axe;
    int16_t vitesse;
} msg_jog_t;

typedef struct
{
    uint8_t action;
    uint8_t numero;
} msg_sequence_t;

typedef struct
{
    uint16_t v_max_articulaire; /**< 0,1°/s */
    uint16_t a_max_articulaire; /**< °/s² */
    uint16_t v_max_cartesienne; /**< mm/s */
    uint16_t seuil_ecart;       /**< 0,1° */
    uint8_t seuil_charge;       /**< % */
    uint8_t seuil_temperature;  /**< °C */
    uint8_t couple_max_pince;   /**< % */
    uint8_t reserve;            /**< 0 */
} msg_params_t;

/** Commande WB09KE → RA4E2. Seul le champ de l'union qui correspond au type est utilisé. */
typedef struct
{
    uint8_t type;
    uint8_t seq;
    union
    {
        uint8_t flags;     /**< HEARTBEAT : bit 0 client connecté, bit 1 appairé */
        uint8_t mode;      /**< SET_MODE */
        int16_t ouverture; /**< SET_GRIPPER, 0,1 % */
        msg_cible_articulaire_t articulaire;
        msg_cible_pose_t pose;
        msg_jog_t jog;
        msg_sequence_t sequence;
        msg_params_t params;
    } u;
} msg_commande_t;

typedef struct
{
    uint16_t horodatage;
    int16_t angles[MSG_NB_ARTICULATIONS];
    int16_t pince;
    uint8_t etat;
    uint16_t defauts;
    uint8_t dernier_statut;
    uint8_t point_courant;
    uint8_t source;
} msg_telemetrie_articulaire_t;

typedef struct
{
    uint16_t horodatage;
    int16_t x, y, z;
    int16_t tangage, roulis;
    uint16_t tension; /**< mV */
    uint16_t courant; /**< mA */
    uint8_t temperature_max;
    uint8_t charge_max;
    uint8_t servo_charge_max;
    uint8_t servos_ok;
} msg_telemetrie_pose_t;

typedef struct
{
    uint8_t version_majeure;
    uint8_t version_mineure;
    uint8_t version_correctif;
    uint8_t cause_reset;
    uint8_t servos_detectes;
    uint8_t sequences_non_vides;
    uint16_t tension_servos; /**< mV */
} msg_info_t;

/** Réponse RA4E2 → WB09KE. */
typedef struct
{
    uint8_t type;
    uint8_t seq;
    union
    {
        uint8_t statut; /**< ACK */
        msg_telemetrie_articulaire_t articulaire;
        msg_telemetrie_pose_t pose;
        msg_params_t params;
        msg_info_t info;
    } u;
} msg_reponse_t;

/** @brief Commande vers paquet (côté WB09KE). @return STATUT_TYPE_INCONNU si le type n'est pas une commande. */
statut_t msg_encoder_commande(const msg_commande_t *cmd, paquet_t *paquet);

/** @brief Paquet reçu vers commande (côté RA4E2). @return TYPE_INCONNU, LONGUEUR_INVALIDE ou OK. */
statut_t msg_decoder_commande(const paquet_t *paquet, msg_commande_t *cmd);

/** @brief Réponse vers paquet (côté RA4E2). */
statut_t msg_encoder_reponse(const msg_reponse_t *rep, paquet_t *paquet);

/** @brief Paquet reçu vers réponse (côté WB09KE). */
statut_t msg_decoder_reponse(const paquet_t *paquet, msg_reponse_t *rep);

/** @brief true si la commande attend un ACK (toutes sauf HEARTBEAT et JOG, doc 03 § 4). */
bool msg_acquittee(uint8_t type);

/** @brief Bornes de params (doc 03 § 5.3). @return STATUT_HORS_LIMITES si un champ en sort. */
statut_t msg_params_valides(const msg_params_t *params);

/**
 * Anti-doublon (doc 03 § 4) : une commande acquittée qui revient avec le SEQ de la
 * dernière exécutée est une réémission (ACK perdu). On renvoie le même ACK sans la
 * réexécuter. HEARTBEAT et JOG ont leur propre compteur de SEQ : ils ne comptent pas.
 */
typedef struct
{
    bool valide;
    uint8_t seq;
    statut_t statut;
} msg_derniere_t;

/** @brief Aucune commande exécutée (démarrage) : la première est toujours exécutée. */
void msg_derniere_init(msg_derniere_t *derniere);

/**
 * @brief La commande est-elle une réémission de la dernière exécutée ?
 * @param statut Reçoit le statut à renvoyer dans l'ACK si c'est le cas.
 */
bool msg_est_reemission(const msg_derniere_t *derniere, const paquet_t *paquet, statut_t *statut);

/** @brief Retient une commande acquittée qui vient d'être exécutée, et son statut. */
void msg_retenir(msg_derniere_t *derniere, const paquet_t *paquet, statut_t statut);

#ifdef __cplusplus
}
#endif

#endif /* MESSAGES_H */
