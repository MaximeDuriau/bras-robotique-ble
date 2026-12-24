/**
 * @file redemarrage.h
 * @brief Cause du dernier redémarrage de la WB09KE, d'après les bits du registre RCC_CSR (ES-09). Sans matériel.
 *
 * Mêmes codes que `cause_reset` de INFO (doc 03 § 5.3), plus RED_PLANTAGE.
 */
#ifndef REDEMARRAGE_H
#define REDEMARRAGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bits de RCC_CSR. app/watchdog.c vérifie à la compilation que ce sont ceux de la puce. */
#define RED_BIT_PLANTAGE     0x40000000U
#define RED_BIT_WATCHDOG     0x20000000U
#define RED_BIT_LOGICIEL     0x10000000U
#define RED_BIT_ALIMENTATION 0x08000000U
#define RED_BIT_BROCHE       0x04000000U

#define RED_ALIMENTATION 0U   /**< Mise sous tension, ou baisse de tension */
#define RED_WATCHDOG     1U   /**< Le programme était bloqué */
#define RED_LOGICIEL     2U   /**< Demandé par le programme, ou par la sonde après une programmation */
#define RED_BROCHE       3U   /**< Bouton reset */
#define RED_PLANTAGE     4U   /**< « Lockup » : erreur du processeur pendant le traitement d'une erreur */
#define RED_INCONNUE     255U

/** @brief Cause la plus parlante : plusieurs bits peuvent être à 1 en même temps. */
uint8_t red_cause(uint32_t csr);

/** @brief Nom à afficher, jamais NULL. */
const char *red_nom(uint8_t cause);

#ifdef __cplusplus
}
#endif

#endif /* REDEMARRAGE_H */
