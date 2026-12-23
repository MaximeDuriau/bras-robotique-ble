/**
 * @file bras_servos.h
 * @brief Le vrai bras : lit et commande les servos à chaque cycle de 10 ms (doc 07 § 5.2 et § 6).
 *
 * Même place que le faux bras (demo/bras_simule.h) : positions pour cmd_cycle(), consignes de sa
 * sortie, diagnostics pour sup_cycle(). Sans matériel : tout passe par servo_bus.
 *
 * Un cycle, par la seule tâche `commande` et hors du verrou (le bus prend environ 2 ms) :
 *   bsv_lire()          SYNC_READ des positions ;
 *   bsv_appliquer()     SYNC_WRITE des consignes et des limites de couple, ou couple coupé ;
 *   bsv_diagnostiquer() READ du diagnostic d'un servo, à tour de rôle.
 *
 * Couple, règles de sécurité :
 *  - coupé, il est réécrit à 0 à chaque cycle : SYNC_WRITE n'est pas acquitté, une trame peut se perdre ;
 *  - il n'est allumé qu'avec un calibrage fait et tous les servos présents déjà lus (bsv_pret()) ;
 *  - ES-08 : chaque servo est allumé par un WRITE acquitté qui contient aussi sa position mesurée
 *    comme consigne, avec BSV_ESSAIS_COUPLE essais ;
 *  - un servo sans couple confirmé, ou devenu muet, reçoit sa propre position pour consigne. S'il
 *    redémarre, il ne saute donc pas. Repasser par RELACHE puis MAINTIEN pour le rallumer.
 *
 * L'EEPROM des servos n'est jamais écrite.
 */
#ifndef BRAS_SERVOS_H
#define BRAS_SERVOS_H

#include <stdbool.h>
#include <stdint.h>

#include "commande.h"
#include "servo_bus.h"
#include "servo_conv.h"
#include "supervision.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSV_ID_PINCE          6U
#define BSV_ESSAIS_COUPLE     3U

typedef struct
{
    servo_bus_io_t io;
    uint32_t delai_us;                       /**< Attente maximale d'une réponse */
    uint8_t presents;                        /**< Servos montés : bit (id - 1) */
    servo_sens_t sens[CMD_NB_ARTICULATIONS]; /**< Calibrage (doc 08 § 5) */
    servo_conv_pince_t pince;                /**< Calibrage */
    bool calibre;                            /**< false : lecture seule, le couple reste coupé */
    int16_t repos[CMD_NB_ARTICULATIONS];     /**< Angles annoncés pour les servos absents, 0,1° */
} bsv_config_t;

/** Ne pas modifier les champs directement. */
typedef struct
{
    bsv_config_t config;
    servo_bus_t bus;
    cmd_mesures_t positions;            /**< Dernières positions valides */
    uint16_t pas[SERVO_BUS_NB_SERVOS];  /**< Les mêmes, en pas */
    uint8_t lus;                        /**< Servos lus au moins une fois */
    bool couple_demande;                /**< Demande du cycle précédent */
    bool couple_permis;                 /**< bsv_pret() au moment de la demande */
    uint8_t couple;                     /**< Servos dont le couple est confirmé */
    uint8_t essais;                     /**< Restants pour allumer le couple */
    uint8_t dernier_diag;               /**< ID du dernier diagnostic, 0 au début */
    uint8_t charge[SERVO_BUS_NB_SERVOS];      /**< % */
    uint8_t temperature[SERVO_BUS_NB_SERVOS]; /**< °C */
    uint16_t tension_mv[SERVO_BUS_NB_SERVOS]; /**< 0 : pas encore lue */
    uint32_t hors_plage;                /**< Positions ou consignes impossibles à convertir */
} bras_servos_t;

/**
 * @brief Coupe le couple, cherche les servos et lit les positions.
 * @param trouves Reçoit les servos qui répondent (servos_detectes, doc 03).
 * @return false si la configuration est invalide ou si un servo présent n'a pas répondu.
 */
bool bsv_demarrer(bras_servos_t *b, const bsv_config_t *config, uint8_t *trouves);

/** @brief Positions du début du cycle. Un servo qui ne répond pas garde sa dernière position. */
void bsv_lire(bras_servos_t *b, cmd_mesures_t *mesures);

/** @brief Consignes, limites et couple de la fin du cycle. */
void bsv_appliquer(bras_servos_t *b, const cmd_sortie_t *sortie);

/** @brief Lit le diagnostic du servo présent suivant. */
void bsv_diagnostiquer(bras_servos_t *b);

/**
 * @brief Derniers diagnostics, servos muets ou en erreur. L'écart n'est pas touché.
 *
 * tension_mv : la plus basse des servos qui répondent, 0 si inconnue. À recouper avec l'ADC (tension_recouper).
 */
void bsv_diagnostic(const bras_servos_t *b, sup_mesures_t *mesures);

/** @brief true si au moins un servo présent a répondu au dernier échange avec lui : il est donc alimenté. */
bool bsv_repondent(const bras_servos_t *b);

/** @brief true si le couple peut être allumé : calibrage fait, servos présents lus et aucun muet. */
bool bsv_pret(const bras_servos_t *b);

#ifdef __cplusplus
}
#endif

#endif /* BRAS_SERVOS_H */
