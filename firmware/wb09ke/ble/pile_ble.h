/**
 * @file pile_ble.h
 * @brief Service « Robot Arm » sur la pile Bluetooth de ST (doc 04).
 *
 * Tout se passe dans la boucle principale : la pile appelle nos fonctions depuis
 * pile_ble_cycle(), jamais depuis une interruption. Seul un appareil appairé peut écrire (doc 04 § 5).
 */
#ifndef PILE_BLE_H
#define PILE_BLE_H

#include <stdbool.h>
#include <stdint.h>

#include "appairage.h"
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

/** @return true si la pile n'a rien à faire avant la prochaine interruption. */
bool pile_ble_peut_dormir(void);

/** @brief Autorise un nouvel appareil à s'appairer pendant APR_FENETRE_MS. */
void pile_ble_ouvrir_appairage(void);

/** @brief Efface tous les appareils autorisés et déconnecte le client. @return false si la pile refuse. */
bool pile_ble_oublier(void);

/** @brief Pour l'affichage : fenêtre, code et nouvelles. */
appairage_t *pile_ble_appairage(void);

#endif /* PILE_BLE_H */
