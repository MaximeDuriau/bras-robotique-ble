/**
 * @file ligne.h
 * @brief Mouvement cartésien en ligne droite (doc 08 § 4.2, EF-09).
 *
 * La pose de l'outil suit p(t) = p_départ + (p_arrivée − p_départ)·s(τ), avec le
 * profil quintique de trajectoire.h ; à chaque cycle de 10 ms, la cinématique inverse
 * donne les consignes articulaires.
 *
 * Avant de démarrer, tout le trajet est vérifié : 51 points (départ, arrivée et 49
 * entre les deux) passent par la cinématique inverse et les butées.
 *
 * Pendant le mouvement, si une pose devient inaccessible ou qu'une articulation va
 * trop vite (approche d'une singularité), la droite est abandonnée : chaque
 * articulation freine à a_max dans le prolongement de son mouvement (« interrompue »).
 */
#ifndef LIGNE_H
#define LIGNE_H

#include <stdbool.h>
#include <stdint.h>

#include "butees.h"
#include "cinematique.h"
#include "statut.h"
#include "trajectoire.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LIGNE_NB_ARTICULATIONS 5U
#define LIGNE_NB_INTERVALLES   50U    /**< 51 points vérifiés avant de partir */
#define LIGNE_ECART_DEPART     2.0f   /**< 0,1° : la solution IK du départ doit retrouver les angles actuels */
#define LIGNE_SAUT_MAX         300.0f /**< 0,1° entre deux points vérifiés : au-delà, passage par une singularité */
#define LIGNE_MARGE_VITESSE    1.25f  /**< tolérance sur v_max pendant le mouvement (courbure entre deux points) */

/** Limites (champs de params, doc 03 § 5.3). */
typedef struct
{
    uint16_t v_max_articulaire; /**< 0,1°/s */
    uint16_t a_max_articulaire; /**< °/s² */
    uint16_t v_max_cartesienne; /**< mm/s */
} ligne_limites_t;

typedef struct
{
    const cine_geometrie_t *geo;
    const butees_t *butees;
    cine_pose_t depart;
    cine_pose_t delta; /**< arrivée − départ (mm, rad) */
    float duree_ms;
    float t_ms;
    float k;                         /**< vitesse d'écoulement du temps (arrêt contrôlé) */
    float v_max;                     /**< 0,1°/s */
    float a_max;                     /**< 0,1°/s² */
    float q[LIGNE_NB_ARTICULATIONS]; /**< dernières consignes, 0,1°, non arrondies */
    float v[LIGNE_NB_ARTICULATIONS]; /**< vitesses des articulations, 0,1°/s */
    bool en_arret;                   /**< arrêt contrôlé sur la droite */
    bool interrompue;                /**< droite abandonnée : freinage articulaire */
    bool fini;
} ligne_t;

/**
 * @brief Vérifie le trajet et prépare le mouvement.
 * @param depart   Angles actuels, 0,1°.
 * @param arrivee  Pose visée (mm, rad).
 * @param duree_ms 0 = la plus courte possible.
 * @return STATUT_HORS_ATTEINTE si un point du trajet est inaccessible ou hors butées, si le
 *         bras ne part pas coude en haut, ou si le trajet passe par une singularité ;
 *         STATUT_HORS_LIMITES si la durée est trop courte ou une limite nulle ;
 *         STATUT_ERREUR_INTERNE sur pointeur nul.
 */
statut_t ligne_preparer(ligne_t *ligne, const cine_geometrie_t *geo, const butees_t *butees,
                        const int16_t depart[LIGNE_NB_ARTICULATIONS], const cine_pose_t *arrivee, uint16_t duree_ms,
                        const ligne_limites_t *limites);

/**
 * @brief Avance d'un cycle (10 ms) et donne les consignes, 0,1°.
 * @return true quand le mouvement est fini (arrivée, arrêt contrôlé ou freinage terminé).
 */
bool ligne_avancer(ligne_t *ligne, int16_t consigne[LIGNE_NB_ARTICULATIONS]);

/** @brief Commence l'arrêt contrôlé : le bras ralentit en restant sur la droite. */
void ligne_arreter(ligne_t *ligne);

#ifdef __cplusplus
}
#endif

#endif /* LIGNE_H */
