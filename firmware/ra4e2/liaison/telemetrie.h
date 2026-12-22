/**
 * @file telemetrie.h
 * @brief Messages spontanés de la RA4E2 vers la WB09KE (doc 03 § 4, § 5.2 et § 5.3).
 *
 * - INFO une fois au démarrage (la WB09KE y voit un redémarrage, doc 03 § 7) ;
 * - TELEMETRY_JOINTS toutes les 50 ms (20 Hz) ;
 * - TELEMETRY_POSE toutes les 200 ms (5 Hz), pose calculée par cinématique directe des angles mesurés.
 *
 * Ces messages ne sont pas acquittés : ils ont leur propre compteur de SEQ, qui sert seulement
 * à compter les trames perdues. Appeler tele_cycle() à chaque cycle de la tâche liaison.
 */
#ifndef TELEMETRIE_H
#define TELEMETRIE_H

#include <stdbool.h>
#include <stdint.h>

#include "dispatcher.h"
#include "messages.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TELE_PERIODE_ARTICULAIRE_MS 50U
#define TELE_PERIODE_POSE_MS        200U
#define TELE_NB_SERVOS              6U   /**< 5 articulations + pince (servo 6) */
#define TELE_AUCUN_POINT            255U /**< point_courant : aucune séquence en cours */
#define TELE_MESSAGES_MAX           3U   /**< INFO, TELEMETRY_JOINTS et TELEMETRY_POSE au même cycle */

/** Mesures du dernier cycle de lecture des servos. */
typedef struct
{
    int16_t angles[PLAN_NB_ARTICULATIONS]; /**< 0,1° */
    int16_t pince;                         /**< 0,1 % d'ouverture */
    uint16_t tension_mv;                   /**< Alimentation des servos */
    uint16_t courant_ma;                   /**< Somme des courants rapportés */
    uint8_t temperature[TELE_NB_SERVOS];   /**< °C, servos 1 à 6 */
    uint8_t charge[TELE_NB_SERVOS];        /**< %, servos 1 à 6 */
    uint8_t servos_ok;                     /**< Bit i : le servo i + 1 répond */
} tele_mesures_t;

typedef struct
{
    paquet_t paquets[TELE_MESSAGES_MAX];
    uint8_t n;
} tele_sortie_t;

/** Cadence et compteur de SEQ des messages non acquittés. */
typedef struct
{
    bool demarre; /**< INFO déjà envoyé */
    uint8_t seq;
    uint32_t derniere_articulaire_ms;
    uint32_t derniere_pose_ms;
} tele_t;

void tele_init(tele_t *t);

/**
 * @brief Un cycle : ajoute à `sortie` les messages dus à `maintenant_ms`.
 *
 * Au premier appel : INFO, puis les deux télémétries. Ensuite, chaque télémétrie part dès
 * que sa période est écoulée depuis la précédente (une seule, même après un retard).
 */
void tele_cycle(tele_t *t, const controleur_t *c, const tele_mesures_t *m, uint32_t maintenant_ms,
                tele_sortie_t *sortie);

/** @brief TELEMETRY_JOINTS (exposé pour les tests et la console). */
void tele_articulaire(const controleur_t *c, const tele_mesures_t *m, uint32_t maintenant_ms,
                      msg_telemetrie_articulaire_t *tele);

/** @brief TELEMETRY_POSE : x, y, z arrondis au mm et bornés à ±32767 ; servo le plus chargé parmi ceux qui répondent. */
void tele_pose(const controleur_t *c, const tele_mesures_t *m, uint32_t maintenant_ms, msg_telemetrie_pose_t *tele);

#ifdef __cplusplus
}
#endif

#endif /* TELEMETRIE_H */
