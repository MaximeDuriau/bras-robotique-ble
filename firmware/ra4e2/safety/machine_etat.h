/**
 * @file machine_etat.h
 * @brief Machine à états du bras (doc 02 § 5) et règles d'état des commandes (doc 03 § 5.4).
 *
 * Ce module décide seulement **dans quel état** est le bras et **si une commande
 * est permise** dans cet état. Il ne vérifie pas les valeurs (butées, atteignabilité :
 * c'est robot/) et ne pilote rien : l'appelant compare l'état avant et après pour
 * savoir quoi faire (activer le couple, lancer la décélération…).
 *
 * Règles ajoutées à la doc 02 (notées au § 5) :
 *  - homme mort du jog : MANUEL → ARRET_CONTROLE (décélération), puis MAINTIEN ;
 *  - en MANUEL, un jog d'une autre source est refusé ;
 *  - un défaut à « arrêt contrôlé » pendant un mouvement passe d'abord par
 *    ARRET_CONTROLE, puis DEFAUT quand le bras est arrêté.
 */
#ifndef MACHINE_ETAT_H
#define MACHINE_ETAT_H

#include <stdbool.h>
#include <stdint.h>

#include "statut.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Délai de l'homme mort en pilotage manuel (ES-04). */
#define ME_DELAI_JOG_MS 200U

/** États (codes de la télémétrie, doc 02 § 5). */
typedef enum
{
    ETAT_INIT = 0,
    ETAT_RELACHE = 1,
    ETAT_MAINTIEN = 2,
    ETAT_MOUVEMENT = 3,
    ETAT_MANUEL = 4,
    ETAT_ARRET_CONTROLE = 5,
    ETAT_DEFAUT = 6
} etat_t;

/** Source du mouvement en cours (champ source de la télémétrie). */
typedef enum
{
    SOURCE_AUCUNE = 0,
    SOURCE_CONSOLE = 1,
    SOURCE_LIAISON = 2
} source_t;

/** Commandes qui ne changent pas l'état, mais n'y sont pas toutes permises. */
typedef enum
{
    ME_CMD_PINCE,        /**< SET_GRIPPER : couple actif (MAINTIEN, MOUVEMENT, MANUEL) */
    ME_CMD_SEQ_AJOUTER,  /**< SEQUENCE vider ou ajouter : RELACHE ou MAINTIEN */
    ME_CMD_SAUVER        /**< SAVE_PARAMS, SEQUENCE sauvegarder : RELACHE ou MAINTIEN */
} me_commande_t;

typedef struct
{
    etat_t etat;
    source_t source;
    bool couple;              /**< Couple actif sur les servos */
    bool defaut_en_attente;   /**< Arrêt contrôlé en cours, DEFAUT à l'arrêt */
    uint16_t defauts;         /**< Défauts et événements mémorisés jusqu'à l'acquittement */
    uint32_t dernier_jog_ms;
} machine_t;

/** @brief État INIT, couple coupé, aucun défaut. */
void me_init(machine_t *m);

/**
 * @brief Fin du démarrage (servos détectés, alimentation lue).
 * @param causes Défauts constatés au démarrage (servo manquant → SERVO_MUET, alimentation absente → ARRET_URGENCE).
 * @return STATUT_REFUSE_ETAT hors de INIT.
 */
statut_t me_fin_init(machine_t *m, uint16_t causes);

/** @brief SET_MODE : 1 = RELACHE, 2 = MAINTIEN (doc 03 § 5.4). */
statut_t me_set_mode(machine_t *m, uint8_t mode, bool alimentation_presente);

/** @brief MOVE_JOINTS, MOVE_POSE, HOME ou rejeu de séquence : MAINTIEN → MOUVEMENT. */
statut_t me_demarrer_mouvement(machine_t *m, source_t source);

/** @brief Ordre de jog (à renouveler en moins de ME_DELAI_JOG_MS). */
statut_t me_jog(machine_t *m, source_t source, uint32_t maintenant_ms);

/** @brief STOP : arrêt contrôlé d'un mouvement ou d'un jog ; sans effet ailleurs. */
statut_t me_stop(machine_t *m);

/**
 * @brief Perte d'une source (liaison UART muette, client BLE déconnecté, doc 03 § 7).
 *
 * L'événement est mémorisé ; le bras s'arrête seulement si c'est la source du
 * mouvement en cours (ES-02, ES-03).
 *
 * @param evenement DEFAUT_LIAISON_PERDUE ou DEFAUT_CLIENT_BLE_PERDU.
 */
void me_perte_source(machine_t *m, source_t perdue, uint16_t evenement);

/** @brief La trajectoire est finie, ou la décélération a atteint la vitesse nulle. */
void me_arret_atteint(machine_t *m);

/**
 * @brief Appel périodique (tâche supervision) : défauts et homme mort.
 * @param causes Résultat de defauts_evaluer().
 */
void me_superviser(machine_t *m, uint16_t causes, uint32_t maintenant_ms);

/**
 * @brief ACK_FAULT : sort de DEFAUT si plus aucune cause n'est présente (ES-07).
 *
 * Hors de DEFAUT, efface seulement les événements mémorisés (pertes de liaison,
 * reset watchdog) et rend STATUT_OK.
 */
statut_t me_acquitter(machine_t *m, uint16_t causes);

/** @brief Mémorise des bits signalés hors détection (ex. DEFAUT_RESET_WATCHDOG au démarrage). */
void me_signaler(machine_t *m, uint16_t bits);

/** @brief Une commande qui ne change pas l'état est-elle permise ? */
statut_t me_autoriser(const machine_t *m, me_commande_t commande);

/** @brief true si le couple des servos doit être actif. */
bool me_couple_actif(const machine_t *m);

#ifdef __cplusplus
}
#endif

#endif /* MACHINE_ETAT_H */
