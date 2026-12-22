/**
 * @file planification.h
 * @brief Commandes de mouvement : validation, préparation et exécution (doc 02 § 4.2, doc 03 § 5.4).
 *
 * Relie la machine à états, les butées, la cinématique et les deux trajets
 * (articulaire : trajectoire.h, ligne droite : ligne.h). Commandes traitées :
 * MOVE_JOINTS, MOVE_POSE (types 0 et 1) et HOME.
 *
 * Ordre des vérifications d'une commande :
 *   1. valeurs seules (angles dans les butées, type)       → STATUT_HORS_LIMITES ;
 *   2. état, sur une copie de la machine à états            → STATUT_REFUSE_ETAT ;
 *   3. faisabilité depuis la position actuelle (durée,
 *      atteinte, trajet complet)                            → STATUT_HORS_LIMITES / STATUT_HORS_ATTEINTE.
 * La machine à états (MAINTIEN → MOUVEMENT) et le mouvement ne sont modifiés que si
 * tout est accepté : un refus ne laisse jamais la machine en MOUVEMENT sans trajectoire,
 * et un ordre reçu pendant un mouvement ne touche pas la trajectoire en cours.
 */
#ifndef PLANIFICATION_H
#define PLANIFICATION_H

#include <stdbool.h>
#include <stdint.h>

#include "butees.h"
#include "cinematique.h"
#include "ligne.h"
#include "machine_etat.h"
#include "statut.h"
#include "trajectoire.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PLAN_NB_ARTICULATIONS 5U

/** Type de MOVE_POSE (doc 03 § 5.3, structure cible_pose). */
#define PLAN_POSE_ARTICULAIRE 0U
#define PLAN_POSE_LIGNE       1U

typedef struct
{
    const cine_geometrie_t *geo;
    const butees_t *butees;
    ligne_limites_t limites;              /**< v_max_articulaire, a_max_articulaire, v_max_cartesienne (params) */
    int16_t repos[PLAN_NB_ARTICULATIONS]; /**< Position de HOME, 0,1° */
} plan_config_t;

/** Pose dans les unités de la liaison (cible_pose, doc 03 § 5.3). */
typedef struct
{
    int16_t x, y, z; /**< mm */
    int16_t tangage; /**< 0,1° */
    int16_t roulis;  /**< 0,1° */
} plan_pose_t;

typedef enum
{
    MVT_ARTICULAIRE,
    MVT_LIGNE
} mvt_type_t;

/** Mouvement préparé, exécuté par la tâche commande. */
typedef struct
{
    bool actif;
    mvt_type_t type;
    traj_t traj;
    ligne_t ligne;
} mouvement_t;

/** @brief Aucun mouvement en cours. */
void mvt_init(mouvement_t *mvt);

/**
 * @brief MOVE_JOINTS.
 * @param actuels Angles actuels, 0,1°.
 * @param duree_ms 0 = la plus courte possible.
 */
statut_t plan_articulaire(machine_t *m, const plan_config_t *config, source_t source,
                          const int16_t actuels[PLAN_NB_ARTICULATIONS], const int16_t cible[PLAN_NB_ARTICULATIONS],
                          uint16_t duree_ms, mouvement_t *mvt);

/** @brief MOVE_POSE : type 0 = trajet articulaire jusqu'à la pose, 1 = ligne droite. */
statut_t plan_pose(machine_t *m, const plan_config_t *config, source_t source,
                   const int16_t actuels[PLAN_NB_ARTICULATIONS], const plan_pose_t *pose, uint16_t duree_ms,
                   uint8_t type, mouvement_t *mvt);

/** @brief HOME : trajet articulaire vers config->repos, en durée minimale. */
statut_t plan_home(machine_t *m, const plan_config_t *config, source_t source,
                   const int16_t actuels[PLAN_NB_ARTICULATIONS], mouvement_t *mvt);

/**
 * @brief Un cycle de 10 ms (tâche commande).
 * @param arret true en ARRET_CONTROLE : le mouvement ralentit jusqu'à l'arrêt.
 * @param consigne Écrite seulement si un mouvement est actif.
 * @return true quand il n'y a plus de mouvement : l'appelant signale alors me_arret_atteint().
 */
bool mvt_avancer(mouvement_t *mvt, bool arret, int16_t consigne[PLAN_NB_ARTICULATIONS]);

/** @brief true si la dernière ligne droite a été abandonnée en route (singularité, pose inaccessible). */
bool mvt_interrompu(const mouvement_t *mvt);

#ifdef __cplusplus
}
#endif

#endif /* PLANIFICATION_H */
