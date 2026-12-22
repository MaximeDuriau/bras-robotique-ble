/**
 * @file defauts.h
 * @brief Détection des défauts à partir des mesures d'un cycle (doc 02 § 6).
 *
 * defauts_evaluer() reçoit les mesures et rend les **causes présentes** : un bit
 * reste à 1 tant que la condition dure, et retombe quand elle disparaît. C'est la
 * machine à états qui mémorise les défauts jusqu'à l'acquittement.
 *
 * Choix (notés dans la doc 02 § 6) :
 *  - la pince est exclue de la collision et de la surcharge : serrer un objet
 *    crée un écart de suivi et une charge, c'est voulu (EF-05) ;
 *  - hystérésis de 5 °C sur la surchauffe et de 200 mV sur la sous-tension ;
 *  - tension sous 2,2 V : alimentation coupée, donc ARRET_URGENCE (et pas SOUS_TENSION).
 */
#ifndef DEFAUTS_H
#define DEFAUTS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bits du champ « defauts » de la télémétrie (doc 02 § 6). */
#define DEFAUT_COLLISION        ((uint16_t)(1U << 0))
#define DEFAUT_SURCHARGE        ((uint16_t)(1U << 1))
#define DEFAUT_SURCHAUFFE       ((uint16_t)(1U << 2))
#define DEFAUT_SOUS_TENSION     ((uint16_t)(1U << 3))
#define DEFAUT_SERVO_MUET       ((uint16_t)(1U << 4))
#define DEFAUT_ERREUR_SERVO     ((uint16_t)(1U << 5))
#define DEFAUT_ARRET_URGENCE    ((uint16_t)(1U << 6))
#define DEFAUT_LIAISON_PERDUE   ((uint16_t)(1U << 7))  /**< Événement, pas une cause de DEFAUT. */
#define DEFAUT_CLIENT_BLE_PERDU ((uint16_t)(1U << 8))  /**< Événement, pas une cause de DEFAUT. */
#define DEFAUT_RESET_WATCHDOG   ((uint16_t)(1U << 9))  /**< Signalé au démarrage, effacé par l'acquittement. */
#define DEFAUT_SURINTENSITE     ((uint16_t)(1U << 10)) /**< Option INA226 (V4) : pas encore détecté ici. */

/** Défauts qui mènent à l'état DEFAUT. */
#define DEFAUTS_CAUSES                                                                                    \
    ((uint16_t)(DEFAUT_COLLISION | DEFAUT_SURCHARGE | DEFAUT_SURCHAUFFE | DEFAUT_SOUS_TENSION |          \
                DEFAUT_SERVO_MUET | DEFAUT_ERREUR_SERVO | DEFAUT_ARRET_URGENCE | DEFAUT_SURINTENSITE))

/** Défauts qui imposent de tenir la position avec un couple réduit (doc 02 § 6). */
#define DEFAUTS_COUPLE_REDUIT ((uint16_t)(DEFAUT_COLLISION | DEFAUT_SURCHARGE))

/** Couple appliqué en DEFAUT après une collision ou une surcharge, en %. */
#define DEFAUTS_COUPLE_REDUIT_POURCENT 30U

#define DEFAUTS_NB_ARTICULATIONS   5U    /**< Articulations 1 à 5 : la pince (servo 6) est exclue. */
#define DEFAUTS_DUREE_COLLISION_MS 100U
#define DEFAUTS_DUREE_SURCHARGE_MS 200U
#define DEFAUTS_TENSION_MIN_MV     6000U /**< Minimum de la fiche des STS3215M. */
#define DEFAUTS_TENSION_AU_MV      2200U /**< En dessous : alimentation coupée (doc 05 § 5). */
#define DEFAUTS_HYST_TENSION_MV    200U
#define DEFAUTS_HYST_TEMPERATURE   5U    /**< °C */

/** Réaction à un ensemble de défauts, de la plus douce à la plus forte. */
typedef enum
{
    DEFAUTS_REACTION_AUCUNE = 0,
    DEFAUTS_REACTION_ARRET_CONTROLE, /**< Décélérer, puis DEFAUT (surchauffe, sous-tension). */
    DEFAUTS_REACTION_ARRET_IMMEDIAT  /**< DEFAUT tout de suite, consigne = position mesurée. */
} defauts_reaction_t;

/** Seuils réglables (structure params, doc 03 § 5.3). */
typedef struct
{
    uint16_t seuil_ecart;      /**< 0,1° */
    uint8_t seuil_charge;      /**< % */
    uint8_t seuil_temperature; /**< °C */
} defauts_seuils_t;

/** Mesures d'un cycle. */
typedef struct
{
    uint16_t ecart[DEFAUTS_NB_ARTICULATIONS]; /**< |consigne − mesure|, 0,1° */
    uint8_t charge[DEFAUTS_NB_ARTICULATIONS]; /**< % */
    bool couple_actif;        /**< Écart et charge ne sont surveillés que couple actif. */
    uint8_t temperature_max;  /**< °C, servo le plus chaud (pince comprise) */
    uint16_t tension_mv;      /**< Alimentation des servos */
    uint8_t servos_muets;     /**< servo_bus_mute_mask() */
    uint8_t servos_en_erreur; /**< servo_bus_servo_error_mask() */
} defauts_mesures_t;

/** État interne de la détection. */
typedef struct
{
    defauts_seuils_t seuils;
    uint32_t debut_ecart[DEFAUTS_NB_ARTICULATIONS];  /**< Début du dépassement en cours */
    uint32_t debut_charge[DEFAUTS_NB_ARTICULATIONS];
    uint16_t depassements; /**< bit i : écart de l'articulation i en dépassement ; bit 8 + i : charge */
    uint16_t causes;       /**< Résultat de la dernière évaluation */
} defauts_t;

/** @brief Initialise la détection (aucune cause présente). */
void defauts_init(defauts_t *d, const defauts_seuils_t *seuils);

/** @brief Change les seuils (SET_PARAMS) sans perdre les dépassements en cours. */
void defauts_regler(defauts_t *d, const defauts_seuils_t *seuils);

/**
 * @brief Évalue les mesures d'un cycle.
 * @param maintenant_ms Horloge en ms ; le passage par 2³² est géré.
 * @return Causes présentes (bits de DEFAUTS_CAUSES).
 */
uint16_t defauts_evaluer(defauts_t *d, const defauts_mesures_t *m, uint32_t maintenant_ms);

/** @brief Réaction la plus forte demandée par un ensemble de défauts. */
defauts_reaction_t defauts_reaction(uint16_t defauts);

#ifdef __cplusplus
}
#endif

#endif /* DEFAUTS_H */
