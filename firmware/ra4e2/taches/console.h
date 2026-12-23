/**
 * @file console.h
 * @brief Console de test (EF-06) : lignes de texte vers commandes, et textes des réponses.
 *
 * Sans matériel ni FreeRTOS : la tâche console de app.c fournit les caractères et l'heure, et
 * donne les commandes au dispatcher avec SOURCE_CONSOLE. Elles subissent donc les mêmes
 * contrôles que celles du téléphone.
 *
 * Unités de l'utilisateur : degrés, mm, % et secondes, avec une décimale au plus (point ou virgule).
 *
 * Jog : une ligne de texte ne peut pas « rester appuyée ». La console renouvelle donc l'ordre
 * elle-même pendant une durée bornée (CON_JOG_DUREE_MAX_MS), puis envoie STOP.
 */
#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "machine_etat.h"
#include "messages.h"
#include "serie.h"
#include "servo_bus.h"
#include "stockage.h"
#include "tension.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CON_PERIODE_MS          50U /**< Moins que ME_DELAI_JOG_MS : le jog est renouvelé à temps */
#define CON_LIGNE_MAX           80U
#define CON_JOG_DUREE_DEFAUT_MS 1000U
#define CON_JOG_DUREE_MAX_MS    5000U

typedef enum
{
    CON_RIEN,     /**< Ligne vide */
    CON_ERREUR,   /**< `erreur` : quoi corriger */
    CON_COMMANDE, /**< `commande` à donner au dispatcher */
    CON_JOG,      /**< `commande` à renouveler pendant `duree_ms` */
    CON_ETAT,
    CON_STATS,
    CON_LIAISON, /**< Compteurs de la liaison série */
    CON_BUS,        /**< Servos trouvés et compteurs du bus */
    CON_TENSION,    /**< Tension de l'alimentation des servos */
    CON_TENSION_ACTIVE, /**< `actif` : la mesure peut déclencher un défaut avec le faux bras */
    CON_MEMOIRE,    /**< Ce qui est gardé en data flash */
    CON_MEMOIRE_EFFACER, /**< Retour aux valeurs par défaut au prochain démarrage */
    CON_BUS_BOUCLE, /**< Essai du port du bus, D11 relié à D12 */
    CON_AIDE,
    CON_PING,
    CON_DEMO,     /**< `actif` : lancer ou arrêter le scénario */
    CON_BLOQUER,  /**< `actif` : bloquer ou libérer le faux bras */
    CON_GELER     /**< `tache` : à bloquer pour de bon, le watchdog doit redémarrer la carte (ES-09) */
} con_type_t;

/** Tâches que `geler` peut bloquer. Même ordre que dans app.c. */
typedef enum
{
    CON_TACHE_COMMANDE,
    CON_TACHE_SUPERVISION,
    CON_TACHE_MESURES,
    CON_TACHE_LIAISON,
    CON_TACHE_AUCUNE
} con_tache_t;

typedef struct
{
    con_type_t type;
    msg_commande_t commande;
    uint16_t duree_ms;
    bool actif;
    con_tache_t tache;
    const char *erreur;
} con_ordre_t;

typedef struct
{
    /* Ligne en cours de réception. */
    char ligne[CON_LIGNE_MAX + 1U];
    uint8_t n;
    bool trop_longue;
    bool complete;
    /* Jog en cours. */
    bool jog_actif;
    msg_commande_t jog;
    uint32_t jog_debut_ms;
    uint16_t jog_duree_ms;
    /* Dernier état annoncé. */
    etat_t etat;
    uint16_t defauts;
} console_t;

/** Texte construit dans un tampon fixe. Ce qui dépasse est coupé ; toujours terminé par un zéro. */
typedef struct
{
    char *tampon;
    size_t taille;
    size_t n;
} con_texte_t;

void con_init(console_t *con);

/** @brief Ajoute un caractère reçu. @return true si une ligne est complète : appeler con_lire(). */
bool con_caractere(console_t *con, char car);

/** @brief Interprète la ligne complète. */
void con_lire(const console_t *con, con_ordre_t *ordre);

/** @brief Interprète une ligne (majuscules ou minuscules). */
void con_interpreter(const char *ligne, con_ordre_t *ordre);

/** @brief Lance le renouvellement d'un jog ; remplace le précédent. */
void con_jog_demarrer(console_t *con, const con_ordre_t *ordre, uint32_t maintenant_ms);

/** @brief Plus de renouvellement : l'homme mort arrête le bras. */
void con_jog_abandonner(console_t *con);

/**
 * @brief À appeler toutes les CON_PERIODE_MS.
 * @return true si `commande` est à donner au dispatcher : le jog, puis STOP une fois à la fin.
 */
bool con_jog_suivant(console_t *con, uint32_t maintenant_ms, msg_commande_t *commande);

/* --- Textes ------------------------------------------------------------------------------- */

void con_texte_init(con_texte_t *t, char *tampon, size_t taille);
void con_ajouter(con_texte_t *t, const char *texte);
void con_ajouter_entier(con_texte_t *t, int32_t valeur);
/** @brief −125 → « -12.5 ». */
void con_ajouter_dixiemes(con_texte_t *t, int32_t dixiemes);

/** @brief Liste des commandes. */
const char *con_aide(void);

/** @brief « ok », ou la raison du refus et quoi faire. */
void con_ajouter_resultat(con_texte_t *t, statut_t statut, etat_t etat);

/** @brief Réponse à `etat`. */
void con_ajouter_etat(con_texte_t *t, const msg_telemetrie_articulaire_t *art, const msg_telemetrie_pose_t *pose);

/** @brief Réponse à `liaison` : WB09KE vue ou non, compteurs de la doc 03 § 7. */
void con_ajouter_liaison(con_texte_t *t, const serie_t *serie);

/** @brief Réponse à `bus` : écho, servos trouvés (bit id - 1), compteurs de chaque servo présent ou trouvé. */
void con_ajouter_bus(con_texte_t *t, const servo_bus_t *bus, uint8_t trouves, uint32_t erreurs_port);

/** @brief Réponse à `bus boucle` : trames intactes sur `n`, et durée moyenne d'une trame. */
void con_ajouter_boucle(con_texte_t *t, uint32_t intactes, uint32_t n, uint32_t duree_us);

/** @brief Réponse à `tension` : valeur filtrée, ce qu'elle signifie, et si elle est surveillée. */
void con_ajouter_tension(con_texte_t *t, const tension_t *tension, bool surveillee);

/** @brief Réponse à `memoire` : chaque fiche, et la durée de la plus longue écriture (0 : aucune). */
void con_ajouter_memoire(con_texte_t *t, const sto_fiche_t fiches[STO_NB_FICHES], uint32_t duree_max_us);

/** @brief « watchdog », « mise sous tension »… d'après un code CAUSE_*. */
void con_ajouter_cause_reset(con_texte_t *t, uint8_t cause);

/** @brief Annonce un changement d'état ou de défauts depuis le dernier appel. N'écrit rien sinon. */
void con_ajouter_changement(console_t *con, con_texte_t *t, etat_t etat, uint16_t defauts);

#ifdef __cplusplus
}
#endif

#endif /* CONSOLE_H */
