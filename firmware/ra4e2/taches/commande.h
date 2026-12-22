/**
 * @file commande.h
 * @brief Logique du cycle de commande de 10 ms (doc 02 § 4.2 et § 4.3), sans matériel.
 *
 * La tâche FreeRTOS `commande` lit les positions (SYNC_READ), appelle cmd_cycle(),
 * puis écrit les consignes et le couple (SYNC_WRITE). Ce module relie les briques :
 *
 *  - MOUVEMENT, MANUEL, ARRET_CONTROLE : le seul mouvement actif avance d'un cycle
 *    (rejeu de séquence, mouvement MOVE_* / HOME, ou jog), ralenti en ARRET_CONTROLE.
 *    Quand il est fini, me_arret_atteint() ramène en MAINTIEN (ou en DEFAUT si un défaut
 *    à arrêt contrôlé attendait). Sans mouvement actif, le bras est déjà arrêté.
 *  - Autres états : plus aucun mouvement n'est actif. Couple coupé (INIT, RELACHE,
 *    arrêt d'urgence), la consigne suit la mesure : rien ne saute quand le couple revient.
 *  - Entrée en DEFAUT par un défaut à arrêt immédiat (doc 02 § 6) : consigne = position
 *    mesurée. La pince garde sa consigne, pour ne pas lâcher un objet tenu.
 *  - Couple : 30 % en DEFAUT après une collision ou une surcharge, sinon 100 % ;
 *    la pince est limitée à couple_max_pince (params).
 *
 * L'écart de suivi (pour defauts_evaluer) compare la mesure à la consigne écrite au
 * cycle précédent, celle que les servos essayaient d'atteindre.
 */
#ifndef COMMANDE_H
#define COMMANDE_H

#include <stdbool.h>
#include <stdint.h>

#include "dispatcher.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CMD_NB_ARTICULATIONS 5U
#define CMD_COUPLE_PLEIN     100U /**< % */

/** Positions lues au début du cycle. */
typedef struct
{
    int16_t angles[CMD_NB_ARTICULATIONS]; /**< 0,1° */
    int16_t pince;                        /**< 0,1 % */
} cmd_mesures_t;

/** À écrire sur le bus à la fin du cycle, et à transmettre à la supervision. */
typedef struct
{
    int16_t angles[CMD_NB_ARTICULATIONS]; /**< Consignes, 0,1° */
    int16_t pince;                        /**< Consigne, 0,1 % */
    bool couple;                          /**< Couple actif (me_couple_actif) */
    uint8_t couple_max;                   /**< % pour les articulations 1 à 5 */
    uint8_t couple_max_pince;             /**< % pour la pince */
    uint16_t ecart[CMD_NB_ARTICULATIONS]; /**< |consigne précédente − mesure|, 0,1° */
} cmd_sortie_t;

typedef struct
{
    etat_t etat_precedent; /**< Pour voir l'entrée en DEFAUT */
} commande_t;

/** @brief Premier cycle : état précédent INIT. */
void cmd_init(commande_t *cmd);

/** @brief Un cycle de 10 ms. Sans effet si un pointeur est nul. */
void cmd_cycle(commande_t *cmd, controleur_t *c, const cmd_mesures_t *mesures, cmd_sortie_t *sortie);

#ifdef __cplusplus
}
#endif

#endif /* COMMANDE_H */
