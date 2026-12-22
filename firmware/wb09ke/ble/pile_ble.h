/**
 * @file pile_ble.h
 * @brief Service « Robot Arm » sur la pile Bluetooth de ST (doc 04).
 *
 * Tout se passe dans la boucle principale : la pile appelle nos fonctions depuis
 * pile_ble_cycle(), jamais depuis une interruption. Pas de sécurité pour l'instant (doc 04 § 5).
 */
#ifndef PILE_BLE_H
#define PILE_BLE_H

#include <stdbool.h>
#include <stdint.h>

#include "service.h"

#define PILE_BLE_NOM "ArmCtrl"

typedef struct
{
    uint32_t changements; /**< Augmente à chaque nouvelle à afficher */
    bool connecte;
    uint16_t intervalle;  /**< × 1,25 ms */
    uint16_t coupure;     /**< × 10 ms : silence au bout duquel la connexion est déclarée perdue */
    bool refuse;          /**< Le client a refusé nos paramètres de connexion */
    uint8_t raison;       /**< Code de la dernière déconnexion */
    uint8_t erreur;       /**< Code de la dernière erreur de la pile, 0 = aucune */
    uint8_t etape;        /**< Où l'erreur s'est produite (pile_ble.c) */
} ble_etat_t;

/** @return false si la pile n'a pas démarré : ne pas appeler pile_ble_cycle(). */
bool pile_ble_demarrer(service_t *service);

/** @brief À appeler à chaque tour, le plus souvent possible. */
void pile_ble_cycle(uint32_t maintenant_ms);

const ble_etat_t *pile_ble_etat(void);

#endif /* PILE_BLE_H */
