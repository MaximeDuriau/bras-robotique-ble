/**
 * @file activite.h
 * @brief Part du temps où le processeur est éveillé. Sans matériel.
 *
 * Le programme compte les cycles passés à dormir ; cette part dit si la mise en sommeil sert à
 * quelque chose, sans appareil de mesure.
 */
#ifndef ACTIVITE_H
#define ACTIVITE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint64_t dormi;   /**< Cycles passés à dormir depuis t_debut */
    uint32_t t_debut; /**< ms */
} activite_t;

void act_init(activite_t *a, uint32_t maintenant_ms);

/**
 * @brief Cycles écoulés entre deux lectures d'un compteur qui descend de `periode - 1` à 0.
 * @note Le compteur ne doit pas avoir fait plus d'un tour.
 */
uint32_t act_ecoules(uint32_t avant, uint32_t apres, uint32_t periode);

/** @brief Ajoute un sommeil. */
void act_dormi(activite_t *a, uint32_t cycles);

/** @brief Part éveillée depuis le dernier appel, en millièmes (0 à 1000), puis repart de zéro. */
uint16_t act_eveille(activite_t *a, uint32_t maintenant_ms, uint32_t cycles_par_ms);

#ifdef __cplusplus
}
#endif

#endif /* ACTIVITE_H */
