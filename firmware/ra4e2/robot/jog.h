/**
 * @file jog.h
 * @brief Pilotage manuel (jog) : un axe à la fois, en vitesse (doc 08 § 4.4).
 *
 * - **Articulaire** (repère 0, axes 1 à 5) : la vitesse demandée (0,1°/s) est intégrée sur
 *   l'articulation, avec une rampe à a_max. À l'approche d'une butée, la vitesse est limitée à
 *   √(2·a_max·distance) : le bras s'y arrête en douceur, sans jamais la dépasser.
 * - **Cartésien** (repère 1 : x, y, z en mm/s ; tangage, roulis en 0,1°/s) : la pose actuelle
 *   (cinématique directe) avance sur l'axe, puis la cinématique inverse donne les angles.
 *   Rampe : même durée de mise en vitesse qu'en articulaire (v_max_cartesienne / a_cart =
 *   v_max_articulaire / a_max). À chaque pas :
 *   1. si une articulation devait tourner plus vite que v_max_articulaire (près d'une
 *      singularité), la vitesse de l'outil est réduite d'autant, sans freiner plus fort que la rampe ;
 *   2. le point d'arrêt (distance de freinage devant l'outil) doit être accessible et dans
 *      les butées ; sinon on freine ;
 *   3. un pas inaccessible, hors butées ou trop grand (plus de 1,25 × v_max_articulaire × 10 ms :
 *      bras pas coude en haut) n'est pas fait et la vitesse tombe à 0.
 * - **Changement d'axe** : l'axe en cours ralentit jusqu'à l'arrêt, puis le nouvel axe démarre.
 * - **Arrêt** (STOP, ou homme mort ES-04 : l'appelant, qui a l'horloge, le demande après 200 ms
 *   sans JOG) : décélération jusqu'à l'arrêt, puis le jog est fini.
 */
#ifndef JOG_H
#define JOG_H

#include <stdbool.h>
#include <stdint.h>

#include "butees.h"
#include "cinematique.h"
#include "ligne.h"
#include "statut.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JOG_NB_ARTICULATIONS 5U
#define JOG_PERIODE_MS       10U
#define JOG_REPERE_ARTICULAIRE 0U
#define JOG_REPERE_CARTESIEN   1U
#define JOG_MARGE_SAUT       1.25f /**< Pas cartésien refusé au-delà de 1,25 × v_max_articulaire × 10 ms. */

typedef struct
{
    const cine_geometrie_t *geo;
    const butees_t *butees;
    bool actif;
    /* Dernier ordre reçu. */
    uint8_t repere;
    uint8_t axe;
    int16_t vitesse; /**< mm/s ou 0,1°/s */
    /* Axe en mouvement : il ne change qu'à vitesse nulle. */
    uint8_t repere_actif;
    uint8_t axe_actif;
    float v;                        /**< Vitesse actuelle sur l'axe actif, mm/s ou 0,1°/s */
    float q[JOG_NB_ARTICULATIONS];  /**< Consignes, 0,1°, non arrondies */
    cine_pose_t pose;               /**< Pose de consigne en cartésien (pas de dérive par FK à chaque cycle) */
} jog_t;

/** @brief Aucun jog en cours. */
void jog_init(jog_t *jog);

/**
 * @brief Entrée en MANUEL : le jog part de la consigne tenue, à vitesse nulle.
 * @return STATUT_ERREUR_INTERNE sur pointeur nul.
 */
statut_t jog_demarrer(jog_t *jog, const cine_geometrie_t *geo, const butees_t *butees,
                      const int16_t consigne[JOG_NB_ARTICULATIONS]);

/**
 * @brief Nouvel ordre (renouvelé à chaque JOG reçu).
 * @return STATUT_HORS_LIMITES si le repère ou l'axe n'existe pas ; STATUT_REFUSE_ETAT sans jog démarré.
 */
statut_t jog_ordre(jog_t *jog, uint8_t repere, uint8_t axe, int16_t vitesse);

/**
 * @brief Un cycle de 10 ms.
 * @param arret true en ARRET_CONTROLE : décélération jusqu'à l'arrêt.
 * @param consigne Écrite si le jog est actif.
 * @return true quand le jog est fini : arrêt demandé et vitesse nulle (le jog devient inactif),
 *         ou aucun jog actif.
 */
bool jog_avancer(jog_t *jog, const ligne_limites_t *limites, bool arret, int16_t consigne[JOG_NB_ARTICULATIONS]);

#ifdef __cplusplus
}
#endif

#endif /* JOG_H */
