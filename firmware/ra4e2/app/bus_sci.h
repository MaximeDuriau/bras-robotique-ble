/**
 * @file bus_sci.h
 * @brief Port série du bus des servos : SCI9, 1 Mbit/s, 8N1 (doc 07 § 1).
 *
 * D11 (P109) émet, D12 (P110) reçoit. Pilote r_sci_uart de FSP, réglé dans configuration.xml.
 * Fournit à servo_bus ses trois fonctions d'accès : émettre, recevoir, vider.
 *
 * Une seule tâche à la fois se sert du bus : `commande` avec le vrai bras, sinon la console.
 * Elle dort pendant l'échange et l'interruption la réveille (notification de tâche).
 */
#ifndef BUS_SCI_H
#define BUS_SCI_H

#include <stdbool.h>
#include <stdint.h>

#include "servo_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Délai conseillé pour une réponse. Au moins un tick (1 ms), sinon l'attente ne dort jamais. */
#define BUS_SCI_DELAI_US 1000U

/** Durée d'un octet sur la ligne : 10 bits à 1 Mbit/s. */
#define BUS_SCI_OCTET_US 10U

/** @brief Ouvre le port, une fois. @return false si le pilote refuse de s'ouvrir. */
bool bus_sci_ouvrir(void);

/** @brief Les trois fonctions d'accès, pour servo_bus_init(). */
servo_bus_io_t bus_sci_io(void);

/** @brief Erreurs vues par le port : trame série fausse, débordement, tampon plein. */
uint32_t bus_sci_erreurs(void);

#ifdef __cplusplus
}
#endif

#endif /* BUS_SCI_H */
