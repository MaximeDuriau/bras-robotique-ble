/**
 * @file bras_simule.h
 * @brief Faux bras : remplace les servos et l'ADC tant que le matériel n'est pas là.
 *
 * Il se place exactement là où sera le bus servos : il donne les positions au cycle de
 * commande, reçoit les consignes, et fournit les diagnostics à la supervision.
 *
 * Modèle volontairement simple : chaque articulation va vers sa consigne à vitesse limitée.
 * Pas de gravité (couple coupé, le bras ne tombe pas), charge et température constantes.
 * Il sert à vérifier l'enchaînement des tâches et les temps de calcul, pas la mécanique.
 */
#ifndef BRAS_SIMULE_H
#define BRAS_SIMULE_H

#include <stdbool.h>
#include <stdint.h>

#include "commande.h"
#include "supervision.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BRAS_PAS_MAX       12    /**< 0,1° par cycle de 10 ms, soit 120 °/s */
#define BRAS_PAS_PINCE_MAX 20    /**< 0,1 % par cycle */
#define BRAS_CHARGE        20U   /**< % */
#define BRAS_TEMPERATURE   35U   /**< °C */
#define BRAS_TENSION_MV    7400U

typedef struct
{
    int16_t angles[CMD_NB_ARTICULATIONS]; /**< Position réelle, 0,1° */
    int16_t pince;                        /**< 0,1 % */
    bool bloque;                          /**< Un obstacle empêche tout mouvement (essai de COLLISION) */
} bras_simule_t;

/** @brief Configuration du faux bras (butées et repos provisoires, avant le calibrage). */
void bras_config(disp_config_t *config);

/** @brief Bras à la position de repos, pince fermée, libre. */
void bras_init(bras_simule_t *bras);

/** @brief Positions lues au début du cycle (à la place de SYNC_READ). */
void bras_lire(const bras_simule_t *bras, cmd_mesures_t *mesures);

/** @brief Un cycle de 10 ms vers les consignes (à la place de SYNC_WRITE). Couple coupé ou bloqué : immobile. */
void bras_appliquer(bras_simule_t *bras, const cmd_sortie_t *sortie);

/** @brief Charges, températures, tension, servos muets ou en erreur. L'écart n'est pas touché. */
void bras_diagnostic(const bras_simule_t *bras, sup_mesures_t *mesures);

#ifdef __cplusplus
}
#endif

#endif /* BRAS_SIMULE_H */
