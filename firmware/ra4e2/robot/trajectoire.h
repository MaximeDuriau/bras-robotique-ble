/**
 * @file trajectoire.h
 * @brief Mouvement articulaire synchronisé et arrêt contrôlé (doc 08 § 4.1 et § 4.3).
 *
 * Profil quintique s(τ) = 10τ³ − 15τ⁴ + 6τ⁵ : vitesse et accélération nulles au
 * départ et à l'arrivée. Les 5 articulations partagent la même durée et arrivent
 * ensemble. Angles en 0,1° comme sur les liaisons ; calcul interne en float.
 *
 * Arrêt contrôlé : on ralentit le temps de la trajectoire (facteur k de 1 à 0),
 * le bras suit le même chemin de plus en plus lentement. À chaque cycle, k baisse
 * autant que possible sans qu'aucune articulation ne dépasse a_max.
 *
 * Ce module ne vérifie pas les butées (EF-04) : c'est à l'appelant de le faire
 * sur la cible avant traj_preparer().
 */
#ifndef TRAJECTOIRE_H
#define TRAJECTOIRE_H

#include <stdbool.h>
#include <stdint.h>

#include "statut.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRAJ_NB_ARTICULATIONS 5U
#define TRAJ_PERIODE_MS       10U /**< Cycle de commande (doc 02 § 4.3). */

/** Vitesse et accélération max (champs de params, doc 03 § 5.3). */
typedef struct
{
    uint16_t v_max; /**< v_max_articulaire, 0,1°/s */
    uint16_t a_max; /**< a_max_articulaire, °/s² */
} traj_limites_t;

typedef struct
{
    float depart[TRAJ_NB_ARTICULATIONS]; /**< 0,1° */
    float delta[TRAJ_NB_ARTICULATIONS];  /**< arrivée − départ, 0,1° */
    float duree_ms;
    float t_ms;    /**< Temps de trajectoire écoulé (pas de 10 ms : exact en float jusqu'à 4 h) */
    float k;       /**< Vitesse d'écoulement du temps : 1 en marche, 0 à l'arrêt */
    float a_max;   /**< 0,1°/s² */
    bool en_arret; /**< Arrêt contrôlé en cours */
    bool fini;
} traj_t;

/** @brief Profil quintique s(τ), τ borné à [0, 1]. */
float traj_profil(float tau);

/** @brief Dérivée ds/dτ du profil (maximum 1,875 à τ = 0,5). */
float traj_profil_derivee(float tau);

/**
 * @brief Durée la plus courte qui respecte v_max et a_max (doc 08 § 4.1), arrondie au ms supérieur.
 * @return STATUT_HORS_LIMITES si une limite est nulle. 0 ms si rien ne bouge.
 */
statut_t traj_duree_min(const int16_t depart[TRAJ_NB_ARTICULATIONS], const int16_t arrivee[TRAJ_NB_ARTICULATIONS],
                        const traj_limites_t *limites, uint32_t *duree_ms);

/**
 * @brief Prépare un mouvement de `depart` à `arrivee`.
 * @param duree_ms 0 = la plus courte possible.
 * @return STATUT_HORS_LIMITES si la durée est trop courte ou une limite nulle.
 */
statut_t traj_preparer(traj_t *traj, const int16_t depart[TRAJ_NB_ARTICULATIONS],
                       const int16_t arrivee[TRAJ_NB_ARTICULATIONS], uint16_t duree_ms,
                       const traj_limites_t *limites);

/**
 * @brief Avance d'un cycle (10 ms) et donne les consignes.
 * @return true quand le mouvement est fini (arrivée atteinte, ou arrêt contrôlé terminé).
 */
bool traj_avancer(traj_t *traj, int16_t consigne[TRAJ_NB_ARTICULATIONS]);

/** @brief Commence l'arrêt contrôlé (STOP, perte de liaison, défaut à arrêt contrôlé). */
void traj_arreter(traj_t *traj);

/** @brief Vitesses actuelles des articulations, 0,1°/s. */
void traj_vitesses(const traj_t *traj, float vitesse[TRAJ_NB_ARTICULATIONS]);

#ifdef __cplusplus
}
#endif

#endif /* TRAJECTOIRE_H */
