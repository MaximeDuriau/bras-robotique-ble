/**
 * @file cinematique.h
 * @brief Cinématique directe et inverse du SO-ARM101 (doc 08 § 2 et § 3).
 *
 * Modèle plan : la base (q1) fait pivoter un plan vertical dans lequel tournent
 * l'épaule (q2), le coude (q3) et la flexion du poignet (q4) ; q5 tourne l'outil
 * sur son axe. Chaque segment est la droite qui relie deux axes :
 *   segment 1 = épaule → coude, segment 2 = coude → poignet, segment 3 = poignet → outil.
 * Son angle avec l'horizontale (positif vers le haut) vaut :
 *   θ1 = q2 + d1,  θ2 = q2 + q3 + d2,  θ3 = q2 + q3 + q4 + d3   (d = décalages fixes).
 * Le tangage de l'outil est θ3.
 *
 * Unités : mm et radians, en float (jamais en double). Repère : origine au pied
 * de l'axe de la base, x vers l'avant, y vers la gauche, z vers le haut.
 */
#ifndef CINEMATIQUE_H
#define CINEMATIQUE_H

#include <stdint.h>

#include "butees.h"
#include "statut.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CINE_NB_ARTICULATIONS 5U

typedef struct
{
    float h0;          /**< Hauteur de l'axe de l'épaule au-dessus de la table */
    float r0;          /**< Distance horizontale de l'axe de la base à l'axe de l'épaule */
    float l1;          /**< Épaule → coude */
    float l2;          /**< Coude → poignet */
    float l3;          /**< Poignet → pointe de l'outil */
    float decalage[3]; /**< d1, d2, d3 (rad) : 0 si le calibrage aligne les segments */
} cine_geometrie_t;

/**
 * Dimensions du SO-ARM101, tirées du modèle URDF so101_new_calib du dépôt SO-ARM100
 * (pointe de l'outil = gripper_frame_link). À vérifier au pied à coulisse (PO-7).
 */
extern const cine_geometrie_t CINE_GEOMETRIE_SO101;

typedef struct
{
    float x, y, z;  /**< mm */
    float tangage;  /**< rad : inclinaison de l'outil par rapport à l'horizontale */
    float roulis;   /**< rad : rotation de l'outil sur son axe */
} cine_pose_t;

/** @brief Pose de l'outil pour des angles q1 à q5 (rad). */
void cine_directe(const cine_geometrie_t *geo, const float q[CINE_NB_ARTICULATIONS], cine_pose_t *pose);

/**
 * @brief Angles qui amènent l'outil à `pose`, solution « coude en haut » (doc 08 § 3).
 * @param q1_actuel Base gardée telle quelle si la pose est sur l'axe de la base (singularité).
 * @param q Angles en rad, ramenés dans [−π, π].
 * @return STATUT_HORS_ATTEINTE si la pose est trop loin ou trop près ; q n'est alors pas écrit.
 */
statut_t cine_inverse(const cine_geometrie_t *geo, const cine_pose_t *pose, float q1_actuel,
                      float q[CINE_NB_ARTICULATIONS]);

/**
 * @brief Cinématique inverse, conversion en 0,1° et contrôle des butées (étape 9 de la doc 08 § 3).
 * @param q1_actuel Base actuelle, en 0,1°.
 * @return STATUT_HORS_ATTEINTE si la pose est inaccessible ou hors butées.
 */
statut_t cine_inverse_butees(const cine_geometrie_t *geo, const butees_t *butees, const cine_pose_t *pose,
                             int16_t q1_actuel, int16_t angles[CINE_NB_ARTICULATIONS]);

/** @brief 0,1° → rad. */
float cine_rad(int16_t dixiemes);

/** @brief rad → 0,1°, arrondi au plus proche, borné à ±32767 ; 0 si la valeur n'est pas finie. */
int16_t cine_dixiemes(float rad);

#ifdef __cplusplus
}
#endif

#endif /* CINEMATIQUE_H */
