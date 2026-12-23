/**
 * @file app.h
 * @brief Tâches FreeRTOS de la RA4E2 (doc 02 § 4.2), avec le faux bras de demo/ ou les vrais servos.
 *
 * Seul dossier qui dépend de FreeRTOS et de FSP. Il faut dans FSP :
 * allocation statique, « Use Mutexes » activé, 5 priorités ou plus, tick à 1000 Hz.
 */
#ifndef APP_H
#define APP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APP_NB_TACHES 5U

/**
 * Mesures à lire dans la console (`stats`) ou le débogueur (vue Expressions : g_app_stats). Durées en µs,
 * mesurées avec l'horloge de FreeRTOS (SysTick), préemptions et attente du verrou comprises.
 */
typedef struct
{
    /* Cinématique inverse, mesurée au démarrage sans interruption (EP-05 : < 200 µs) */
    uint32_t ik_max_us;
    uint32_t ik_echecs; /**< Doit rester à 0 */

    /* Cycle de commande (EP-01 : 10 000 µs ; EP-02 : gigue < 100 µs) */
    uint32_t cycles;
    uint32_t periode_min_us;
    uint32_t periode_max_us;
    uint32_t reveil_max_us;    /**< De l'interruption du GPT au départ de la tâche commande */
    uint32_t cycles_sautes;    /**< Doit rester à 0 */
    uint32_t commande_max_us;
    uint32_t bus_max_us;    /**< Échanges avec les servos (EP-03 : < 3 000) ; 0 avec le faux bras */
    uint32_t verrou_max_us; /**< Plus longue attente du verrou par la tâche commande */

    /* Autres tâches */
    uint32_t supervision_max_us;
    uint32_t liaison_max_us;        /**< Calcul hors verrou compris */
    uint32_t liaison_verrou_max_us; /**< Plus longue durée où la liaison garde le verrou */

    /* Data flash (EF-14) */
    uint32_t memoire_max_us; /**< Sauvegarde la plus longue, attentes comprises (< 100 000) */

    /* Watchdog matériel : rafraîchissements */
    uint32_t cause_reset; /**< CAUSE_* du dernier redémarrage */
    uint32_t watchdog_nb;
    uint32_t watchdog_ecart_max_ms; /**< Attendu : 60 ms au plus ; redémarrage à WATCHDOG_DELAI_MS */

    /* Démonstration */
    uint32_t tours;
    uint32_t refus;      /**< Doit rester à 0 */
    uint32_t collisions; /**< Une par tour */
    uint32_t etat;       /**< etat_t */
    uint32_t defauts;

    /* Pile jamais utilisée, en mots : commande, supervision, mesures, liaison, console */
    uint32_t pile_libre[APP_NB_TACHES];
} app_stats_t;

extern volatile app_stats_t g_app_stats;

/** @brief Mesure la cinématique inverse, puis crée les tâches. À appeler une fois, depuis une tâche. */
void app_demarrer(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
