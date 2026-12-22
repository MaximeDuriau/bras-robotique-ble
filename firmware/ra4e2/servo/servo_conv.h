/**
 * @file servo_conv.h
 * @brief Conversions entre les unités du projet et les pas des servos (doc 07 § 5.3).
 *
 * Unités du projet : angles en 0,1°, ouverture de la pince en 0,1 % (0 = fermée,
 * 1000 = ouverte). Servo : position de 0 à 4095 pas pour 360°.
 *
 * Le calibrage (doc 08 § 5) règle le décalage interne de chaque servo pour que la
 * pose de référence soit à 2048 pas : il ne reste ici que le sens de montage.
 *
 * Calculs en entiers, arrondis au plus proche, symétriques autour de zéro.
 * Une valeur hors plage n'est jamais tronquée en silence : la fonction rend false.
 */
#ifndef SERVO_CONV_H
#define SERVO_CONV_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Position de la pose de référence. */
#define SERVO_CONV_PAS_MILIEU 2048

/** Plus grande position d'un servo. */
#define SERVO_CONV_PAS_MAX 4095

/** Ouverture maximale de la pince, en 0,1 %. */
#define SERVO_CONV_PINCE_MAX 1000

/** Sens de montage d'un servo, relevé au calibrage. */
typedef enum
{
    SERVO_SENS_DIRECT = 1,  /**< Le servo tourne dans le sens positif de l'articulation (doc 08). */
    SERVO_SENS_INVERSE = -1 /**< Le servo est monté à l'envers. */
} servo_sens_t;

/** Calibrage de la pince : positions des deux extrémités, dans n'importe quel ordre. */
typedef struct
{
    uint16_t pas_fermee;
    uint16_t pas_ouverte;
} servo_conv_pince_t;

/**
 * @brief Angle articulaire (0,1°) → position du servo.
 * @return false si sens est invalide, si pas vaut NULL, ou si la position sort de 0..4095
 *         (par exemple +180,0° en sens direct, qui donnerait 4096).
 */
bool servo_conv_angle_vers_pas(int16_t angle, servo_sens_t sens, uint16_t *pas);

/**
 * @brief Position du servo → angle articulaire (0,1°).
 * @return false si sens est invalide, si angle vaut NULL, ou si pas dépasse 4095.
 */
bool servo_conv_pas_vers_angle(uint16_t pas, servo_sens_t sens, int16_t *angle);

/** @brief true si les deux positions sont dans 0..4095 et différentes. */
bool servo_conv_pince_valide(const servo_conv_pince_t *cal);

/**
 * @brief Ouverture de la pince (0 à 1000) → position du servo.
 * @return false si le calibrage est invalide, si ouverture sort de 0..1000 ou si pas vaut NULL.
 */
bool servo_conv_pince_vers_pas(int16_t ouverture, const servo_conv_pince_t *cal, uint16_t *pas);

/**
 * @brief Position du servo → ouverture de la pince, bornée à 0..1000.
 *
 * Un servo un peu au-delà d'une extrémité (jeu, calibrage approximatif) donne 0 ou 1000.
 *
 * @return false si le calibrage est invalide, si pas dépasse 4095 ou si ouverture vaut NULL.
 */
bool servo_conv_pas_vers_pince(uint16_t pas, const servo_conv_pince_t *cal, int16_t *ouverture);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_CONV_H */
