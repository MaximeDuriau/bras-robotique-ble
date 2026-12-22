/**
 * @file scenario.h
 * @brief Scénario de démonstration : joue le rôle du téléphone, sans WB09KE.
 *
 * Toutes les 50 ms, il rend un vrai paquet du protocole (doc 03) à donner au dispatcher :
 * une commande quand l'étape précédente est finie, sinon un HEARTBEAT. En boucle :
 *
 *  1. SET_MODE maintien (une seule fois, au départ) ;
 *  2. MOVE_JOINTS ;
 *  3. MOVE_POSE en ligne droite (cinématique inverse à chaque cycle) ;
 *  4. HOME ;
 *  5. MOVE_JOINTS bras bloqué : la supervision doit détecter une collision → DEFAUT ;
 *  6. ACK_FAULT, bras libéré → MAINTIEN, puis retour en 2.
 *
 * Un défaut imprévu arrête le scénario dans l'étape en cours : il se voit tout de suite.
 */
#ifndef SCENARIO_H
#define SCENARIO_H

#include <stdbool.h>
#include <stdint.h>

#include "dispatcher.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SCN_PERIODE_MS    50U
#define SCN_PAUSE_CYCLES  10U /**< 500 ms entre deux étapes */

typedef enum
{
    SCN_MAINTIEN,
    SCN_ARTICULAIRE,
    SCN_LIGNE,
    SCN_HOME,
    SCN_COLLISION,
    SCN_ACQUITTER
} scn_etape_t;

typedef struct
{
    scn_etape_t etape;
    bool envoyee;   /**< Commande de l'étape déjà envoyée */
    uint8_t pause;  /**< Cycles écoulés depuis la fin de l'étape précédente */
    uint8_t seq;    /**< Commandes acquittées */
    uint8_t seq_battement; /**< Compteur séparé (doc 03 § 4) : sinon, une commande peut passer pour un doublon */
    uint32_t tours; /**< Tours complets */
    uint32_t refus; /**< ACK avec un statut autre que OK : doit rester à 0 */
} scenario_t;

void scn_init(scenario_t *s);

/** @brief Recommence à la première étape. Les SEQ et les compteurs continuent. */
void scn_relancer(scenario_t *s);

/** @brief Scénario arrêté : seulement un HEARTBEAT, comme un téléphone connecté qui ne demande rien. */
void scn_battement(scenario_t *s, paquet_t *paquet);

/** @brief Un cycle de 50 ms : paquet à donner à disp_traiter(). */
void scn_cycle(scenario_t *s, etat_t etat, paquet_t *paquet);

/** @brief Compte les refus dans les réponses de disp_traiter(). */
void scn_reponses(scenario_t *s, const disp_reponses_t *reponses);

/** @brief true pendant l'étape de collision : le faux bras doit être bloqué. */
bool scn_bras_bloque(const scenario_t *s);

#ifdef __cplusplus
}
#endif

#endif /* SCENARIO_H */
