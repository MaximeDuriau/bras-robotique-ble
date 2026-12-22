/**
 * @file supervision.h
 * @brief Logique du cycle de supervision de 20 ms (doc 02 § 4.2, § 5 et § 6), sans matériel.
 *
 * La tâche FreeRTOS `supervision` rassemble les mesures (écarts de la tâche commande,
 * diagnostics des servos, tension de l'alimentation lue par l'ADC), appelle sup_cycle(),
 * puis rafraîchit le watchdog matériel si sup_cycle() le permet. Dans l'ordre :
 *
 *  1. détection des défauts (defauts_evaluer), couple actif d'après la machine à états ;
 *  2. machine à états : défauts présents et homme mort (me_superviser) ;
 *  3. liaison avec la WB09KE muette depuis 300 ms (disp_surveiller). Ce contrôle est ici
 *     et non dans la tâche liaison : il doit marcher même si cette tâche est bloquée ;
 *  4. watchdog : rafraîchi seulement si chaque tâche surveillée a signalé « je suis vivante »
 *     depuis le dernier rafraîchissement. Une tâche bloquée empêche donc le rafraîchissement,
 *     et le watchdog matériel redémarre la carte (ES-09). Le délai du watchdog doit dépasser
 *     largement la plus longue période surveillée (liaison, 50 ms).
 *
 * Température : la plus haute des 6 servos, pince comprise. Charge : articulations 1 à 5
 * seulement (la pince serre exprès, doc 02 § 6).
 */
#ifndef SUPERVISION_H
#define SUPERVISION_H

#include <stdbool.h>
#include <stdint.h>

#include "dispatcher.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SUP_PERIODE_MS        20U
#define SUP_NB_SERVOS         6U /**< 5 articulations + pince (servo 6) */
#define SUP_NB_ARTICULATIONS  5U

/** Tâches qui signalent « je suis vivante » (bits du groupe d'événements). */
#define SUP_TACHE_COMMANDE    ((uint8_t)(1U << 0))
#define SUP_TACHE_LIAISON     ((uint8_t)(1U << 1))
#define SUP_TACHE_MESURES     ((uint8_t)(1U << 2))
#define SUP_TACHES_SURVEILLEES ((uint8_t)(SUP_TACHE_COMMANDE | SUP_TACHE_LIAISON | SUP_TACHE_MESURES))

/** Mesures rassemblées pour un cycle. */
typedef struct
{
    uint16_t ecart[SUP_NB_ARTICULATIONS]; /**< cmd_sortie_t.ecart, 0,1° */
    uint8_t charge[SUP_NB_SERVOS];        /**< %, dernier diagnostic de chaque servo */
    uint8_t temperature[SUP_NB_SERVOS];   /**< °C, dernier diagnostic de chaque servo */
    uint16_t tension_mv;                  /**< Alimentation des servos, ADC (tâche mesures) */
    uint8_t servos_muets;                 /**< servo_bus_mute_mask() */
    uint8_t servos_en_erreur;             /**< servo_bus_servo_error_mask() */
} sup_mesures_t;

typedef struct
{
    uint8_t vivantes; /**< Tâches qui se sont signalées depuis le dernier rafraîchissement */
} supervision_t;

/** @brief Aucune tâche signalée. */
void sup_init(supervision_t *sup);

/** @brief « Je suis vivante » d'une tâche (bits SUP_TACHE_*). */
void sup_signaler_vivante(supervision_t *sup, uint8_t taches);

/**
 * @brief Un cycle de 20 ms.
 * @return true s'il faut rafraîchir le watchdog matériel. false aussi si un pointeur est nul.
 */
bool sup_cycle(supervision_t *sup, controleur_t *c, const sup_mesures_t *mesures, uint32_t maintenant_ms);

#ifdef __cplusplus
}
#endif

#endif /* SUPERVISION_H */
