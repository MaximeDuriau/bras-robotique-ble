/**
 * @file sts3215_registres.h
 * @brief Adresses des registres du servo Feetech STS3215 utilisés par le projet (doc 07 § 4).
 *
 * À CONFIRMER sur un vrai servo : ces adresses viennent de la table publiée par
 * Waveshare, de LeRobot et de pilotes communautaires, pas encore de la
 * documentation officielle Feetech.
 */
#ifndef STS3215_REGISTRES_H
#define STS3215_REGISTRES_H

/* --- EEPROM : écrite seulement pendant la configuration (entre Lock = 0 et Lock = 1) --- */
#define STS_REG_ID                    5U  /**< 1 octet. */
#define STS_REG_BAUD_RATE             6U  /**< 1 octet. */
#define STS_REG_RETURN_DELAY          7U  /**< 1 octet, mis à 0. */
#define STS_REG_MIN_POSITION_LIMIT    9U  /**< 2 octets. */
#define STS_REG_MAX_POSITION_LIMIT   11U  /**< 2 octets. */
#define STS_REG_MAX_TEMPERATURE      13U  /**< 1 octet, °C. */
#define STS_REG_HOMING_OFFSET        31U  /**< 2 octets. */
#define STS_REG_OPERATING_MODE       33U  /**< 1 octet, 0 = position. */

/* --- RAM ------------------------------------------------------------------------------- */
#define STS_REG_TORQUE_ENABLE        40U  /**< 1 octet : 1 = couple actif. */
#define STS_REG_ACCELERATION         41U  /**< 1 octet : 0 = pas de rampe interne. */
#define STS_REG_GOAL_POSITION        42U  /**< 2 octets, 0 à 4095. */
#define STS_REG_GOAL_VELOCITY        46U  /**< 2 octets, 0 = vitesse max. */
#define STS_REG_TORQUE_LIMIT         48U  /**< 2 octets. */
#define STS_REG_LOCK                 55U  /**< 1 octet : 0 autorise l'écriture en EEPROM. */
#define STS_REG_PRESENT_POSITION     56U  /**< 2 octets. */
#define STS_REG_PRESENT_VELOCITY     58U  /**< 2 octets. */
#define STS_REG_PRESENT_LOAD         60U  /**< 2 octets. */
#define STS_REG_PRESENT_VOLTAGE      62U  /**< 1 octet, 0,1 V. */
#define STS_REG_PRESENT_TEMPERATURE  63U  /**< 1 octet, °C. */
#define STS_REG_MOVING               66U  /**< 1 octet. */
#define STS_REG_PRESENT_CURRENT      69U  /**< 2 octets, unité à confirmer. */

/** Le diagnostic tournant lit d'un coup les adresses 60 à 70. */
#define STS_DIAGNOSTIC_ADDR          STS_REG_PRESENT_LOAD
#define STS_DIAGNOSTIC_LEN           11U

/** Position du milieu de course : 4096 pas pour 360°. */
#define STS_POSITION_MILIEU          2048U
#define STS_PAS_PAR_TOUR             4096U

#endif /* STS3215_REGISTRES_H */
