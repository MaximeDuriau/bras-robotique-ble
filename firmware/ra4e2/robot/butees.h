/**
 * @file butees.h
 * @brief Butées logicielles des articulations 1 à 5 (EF-04, ES-11).
 *
 * Une cible hors butées est **refusée**, jamais tronquée. Les butées sont relevées
 * au calibrage, 5° à l'intérieur des butées mécaniques (doc 08 § 5).
 */
#ifndef BUTEES_H
#define BUTEES_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BUTEES_NB_ARTICULATIONS 5U
#define BUTEES_ANGLE_MIN        (-1800) /**< −180,0° : position 0 du servo (doc 07 § 5.3) */
#define BUTEES_ANGLE_MAX        1799    /**< +179,9° : position 4095 */

typedef struct
{
    int16_t min[BUTEES_NB_ARTICULATIONS]; /**< 0,1° */
    int16_t max[BUTEES_NB_ARTICULATIONS]; /**< 0,1° */
} butees_t;

/** @brief Butées cohérentes : −180,0° ≤ min < max ≤ +179,9° pour chaque articulation. */
bool butees_valides(const butees_t *butees);

/**
 * @brief Tous les angles sont-ils dans leurs butées (bornes comprises) ?
 * @return false aussi si les butées elles-mêmes ne sont pas valides.
 */
bool butees_respectees(const butees_t *butees, const int16_t angles[BUTEES_NB_ARTICULATIONS]);

#ifdef __cplusplus
}
#endif

#endif /* BUTEES_H */
