/**
 * @file cause_reset.h
 * @brief Cause du dernier redémarrage, d'après les registres RSTSR0, 1 et 2 (ES-09).
 *
 * Codes du champ `cause_reset` de INFO (doc 03 § 5.3). Sans matériel : app/watchdog.c lit les
 * registres, puis les efface. Sans cet effacement, une cause resterait visible aux
 * redémarrages suivants.
 */
#ifndef CAUSE_RESET_H
#define CAUSE_RESET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAUSE_ALIMENTATION 0U   /**< Mise sous tension */
#define CAUSE_WATCHDOG     1U   /**< WDT ou IWDT */
#define CAUSE_LOGICIEL     2U   /**< Demandé par le programme, ou par le débogueur */
#define CAUSE_BROCHE       3U   /**< Bouton reset */
#define CAUSE_INCONNUE     255U /**< Baisse de tension, erreur mémoire… */

/**
 * @brief Cause la plus parlante. La mise sous tension passe avant tout : les autres bits n'ont alors pas de sens.
 * @param rstsr2 Bit CWSF : mis à 1 par notre programme, il ne retombe qu'à la mise sous tension.
 */
uint8_t cause_reset(uint8_t rstsr0, uint16_t rstsr1, uint8_t rstsr2);

#ifdef __cplusplus
}
#endif

#endif /* CAUSE_RESET_H */
