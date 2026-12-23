/**
 * @file tension.h
 * @brief Tension de l'alimentation des servos : conversion, filtre et recoupement (ES-10, doc 05 § 5).
 *
 * Un diviseur 10 k / 3,3 k ramène la tension sur l'entrée A0. Calcul en entiers :
 * mV = brut × 3300 / 4095 × 13,3 / 3,3 = brut × 13300 / 4095.
 *
 * Filtre : médiane des 3 dernières mesures. Une valeur aberrante isolée est ignorée ; une vraie
 * coupure est vue à la 2e mesure, soit 40 ms au plus à 20 ms de période.
 *
 * Recoupement : ARRET_URGENCE coupe le couple. Un fil débranché sur A0 ferait donc tomber le bras.
 * Un servo qui répond est forcément alimenté : dans ce cas, une tension « absente » devient une
 * sous-tension, c'est-à-dire un arrêt contrôlé qui tient la position.
 */
#ifndef TENSION_H
#define TENSION_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TENSION_BRUT_MAX     4095U  /**< 12 bits */
#define TENSION_PLEINE_MV    13300U /**< Tension des servos pour TENSION_BRUT_MAX */
#define TENSION_MAX_MV       8000U  /**< Au-dessus, l'alimentation est mal réglée (7,4 V attendus) */
#define TENSION_NB           3U     /**< Mesures de la médiane */
#define TENSION_ECHECS_MAX   3U     /**< Échecs de suite de l'ADC avant de déclarer la tension absente */

typedef struct
{
    uint16_t mv[TENSION_NB]; /**< Dernières mesures, en mV */
    uint8_t place;           /**< Où écrire la suivante */
    uint8_t n;               /**< Mesures présentes */
    uint8_t echecs;          /**< Échecs de suite */
    uint32_t echecs_total;
} tension_t;

/** @brief Mesure brute (0 à 4095) vers la tension des servos, en mV. Bornée à TENSION_PLEINE_MV. */
uint16_t tension_convertir(uint16_t brut);

void tension_init(tension_t *t);

/** @brief Ajoute une mesure brute. */
void tension_ajouter(tension_t *t, uint16_t brut);

/** @brief L'ADC n'a pas rendu de mesure. */
void tension_echec(tension_t *t);

/** @brief Tension filtrée, en mV. 0 sans aucune mesure, ou après TENSION_ECHECS_MAX échecs de suite. */
uint16_t tension_filtree(const tension_t *t);

/**
 * @brief Recoupe la mesure avec les servos.
 * @param mesuree   tension_filtree().
 * @param servos_mv Plus basse tension donnée par les servos qui répondent, 0 si inconnue.
 * @param repondent Au moins un servo vient de répondre.
 * @return Tension pour defauts_evaluer() : la plus basse des deux, mais jamais « absente » si un servo répond.
 */
uint16_t tension_recouper(uint16_t mesuree, uint16_t servos_mv, bool repondent);

#ifdef __cplusplus
}
#endif

#endif /* TENSION_H */
