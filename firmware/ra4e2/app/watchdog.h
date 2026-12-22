/**
 * @file watchdog.h
 * @brief Watchdog matériel WDT de la RA4E2 (ES-09), et cause du dernier redémarrage.
 *
 * Sans rafraîchissement pendant WATCHDOG_DELAI_MS, la carte redémarre. Une fois lancé, il ne
 * peut plus être arrêté ni réglé. La supervision décide quand le rafraîchir (sup_cycle).
 *
 * Il compte aussi quand la sonde est branchée, car la console passe par elle.
 */
#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 16 384 × 512 périodes de PCLKB (50 MHz) = 167,8 ms. Rythme normal : 60 ms au plus. */
#define WATCHDOG_DELAI_MS 167U

/** @brief Lit la cause du dernier redémarrage (CAUSE_*) et l'efface. À appeler une seule fois, au démarrage. */
uint8_t watchdog_cause_reset(void);

/** @brief Règle et lance le watchdog. Premier rafraîchissement attendu dans WATCHDOG_DELAI_MS. */
void watchdog_demarrer(void);

/** @brief Repart pour WATCHDOG_DELAI_MS. */
void watchdog_rafraichir(void);

#ifdef __cplusplus
}
#endif

#endif /* WATCHDOG_H */
