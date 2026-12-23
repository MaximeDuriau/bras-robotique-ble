/**
 * @file cadence.h
 * @brief Réveil de la tâche `commande` toutes les 10 ms par le timer matériel GPT0 (doc 02 § 4.3).
 *
 * Le GPT et le tick de FreeRTOS viennent de la même horloge : ils ne dérivent pas l'un par rapport à
 * l'autre. Le GPT est décalé d'un demi-tick : les autres tâches, réveillées par le tick, ont en
 * général rendu le verrou quand `commande` part.
 *
 * Si le GPT s'arrête, `commande` ne se réveille plus, ne se signale plus, et le watchdog redémarre la carte.
 */
#ifndef CADENCE_H
#define CADENCE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Lance le GPT, qui réveillera la tâche appelante. À appeler une fois. @return false si FSP refuse. */
bool cadence_demarrer(void);

/**
 * @brief Attend le prochain réveil.
 * @return Réveils depuis le dernier appel : 1 normalement, plus si des cycles ont été sautés.
 */
uint32_t cadence_attendre(void);

/** @brief Temps écoulé depuis l'interruption du GPT, en µs, lu sur le timer lui-même. */
uint32_t cadence_retard_us(void);

#ifdef __cplusplus
}
#endif

#endif /* CADENCE_H */
