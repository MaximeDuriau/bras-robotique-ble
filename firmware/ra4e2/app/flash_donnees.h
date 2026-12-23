/**
 * @file flash_donnees.h
 * @brief Accès aux 4 Ko de data flash de la RA4E2, pour taches/stockage.h (sto_memoire_t).
 *
 * Pilote r_flash_hp de FSP, réglé dans configuration.xml, sans interruption ni opération en
 * arrière-plan : chaque appel attend la fin, avec un délai maximal dans le pilote. Le programme
 * continue de se lire pendant ce temps : les tâches plus prioritaires et les interruptions tournent.
 *
 * Une seule tâche à la fois. Aucune lecture de la data flash pendant un effacement ou une écriture.
 */
#ifndef FLASH_DONNEES_H
#define FLASH_DONNEES_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Une fois, au démarrage. @return false si le pilote refuse. */
bool flash_donnees_ouvrir(void);

/** @brief Efface un bloc de 64 octets (0 à 63) : quelques ms. */
bool flash_donnees_effacer(void *ctx, uint32_t bloc);

/** @brief Écrit `n` octets (multiple de 4) à `adresse` (0 à 4095, multiple de 4) : environ 0,2 ms par 4 octets. */
bool flash_donnees_ecrire(void *ctx, uint32_t adresse, const uint8_t *octets, uint32_t n);

void flash_donnees_lire(void *ctx, uint32_t adresse, uint8_t *octets, uint32_t n);

#ifdef __cplusplus
}
#endif

#endif /* FLASH_DONNEES_H */
