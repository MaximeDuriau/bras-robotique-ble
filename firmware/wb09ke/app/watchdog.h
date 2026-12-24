/**
 * @file watchdog.h
 * @brief Watchdog matériel de la WB09KE (ES-09) : la carte redémarre si la boucle principale se bloque.
 *
 * Délai d'une seconde environ. Le bras n'attend pas ce délai : sans signe de vie, la RA4E2 l'arrête
 * déjà en 300 ms (ES-02). Le watchdog sert à retrouver la liaison et le Bluetooth sans intervention.
 */
#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Lit la cause du dernier redémarrage, puis l'efface. Une seule fois, au départ. @return RED_… */
uint8_t watchdog_cause(void);

/** @brief Démarre le watchdog. Impossible à arrêter ensuite. @return false s'il ne répond pas. */
bool watchdog_demarrer(void);

/** @brief À appeler à chaque tour de boucle. */
void watchdog_rafraichir(void);

#endif /* WATCHDOG_H */
