/**
 * @file stockage.h
 * @brief Paramètres et séquences gardés après extinction (EF-14), dans les 4 Ko de data flash.
 *
 * Sans matériel : la mémoire est donnée par quatre fonctions (app/flash_donnees.c sur la carte).
 *
 * Cinq fiches indépendantes : les paramètres et chacune des 4 séquences. En sauvegarder une ne
 * touche jamais aux autres. Chaque fiche a deux copies : on écrit toujours sur la plus ancienne.
 * Une coupure ou une panne pendant l'écriture laisse donc la sauvegarde précédente intacte.
 *
 * Une copie : en-tête de 12 octets (« BR », version, type, numéro d'écriture sur 32 bits, longueur
 * sur 16 bits, 2 octets à 0), données, CRC-16 du tout. Petit-boutiste. À la lecture, la copie valide
 * au plus grand numéro gagne. Aucune copie valide : valeurs par défaut, ou séquence vide.
 *
 * Changer le contenu ou l'ordre des données demande d'augmenter STO_VERSION : les anciennes
 * sauvegardes sont alors ignorées.
 */
#ifndef STOCKAGE_H
#define STOCKAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "butees.h"
#include "dispatcher.h"
#include "messages.h"
#include "sequence.h"

#ifdef __cplusplus
extern "C" {
#endif

#define STO_VERSION        1U
#define STO_BLOC           64U   /**< Plus petite zone effaçable */
#define STO_NB_BLOCS       64U   /**< 4 Ko */
#define STO_BLOCS_SEQUENCE 7U    /**< 12 + 32 × 12 + 2 = 398 octets */
#define STO_NB_FICHES      (1U + SEQ_NB_SEQUENCES) /**< 0 : paramètres ; 1 + n : séquence n */

/** Accès à la mémoire. Adresses de 0 à 4095. */
typedef struct
{
    void *ctx;
    bool (*effacer)(void *ctx, uint32_t bloc);
    /** `adresse` et `n` multiples de 4, zone effacée avant. */
    bool (*ecrire)(void *ctx, uint32_t adresse, const uint8_t *octets, uint32_t n);
    void (*lire)(void *ctx, uint32_t adresse, uint8_t *octets, uint32_t n);
    /** Appelée après chaque opération longue : laisse tourner les autres tâches. Peut être NULL. */
    void (*pause)(void *ctx);
} sto_memoire_t;

typedef enum
{
    STO_VIDE,   /**< Aucune copie valide : jamais sauvegardée, ou effacée */
    STO_GARDEE, /**< Présente et utilisable */
    STO_REFUSEE /**< Présente, mais hors des limites de ce programme : ignorée */
} sto_etat_t;

typedef struct
{
    sto_etat_t etat;
    uint32_t numero; /**< De la dernière écriture ; 0 : aucune */
    uint8_t points;  /**< Séquence seulement */
} sto_fiche_t;

typedef struct
{
    sto_memoire_t memoire;
    sto_fiche_t fiches[STO_NB_FICHES]; /**< Pour l'affichage. À jour après une lecture ou une écriture */
    _Alignas(4) uint8_t image[STO_BLOCS_SEQUENCE * STO_BLOC];
} sto_t;

void sto_init(sto_t *sto, const sto_memoire_t *memoire);

/** @brief `params` ne change que si le résultat est STO_GARDEE. */
sto_etat_t sto_lire_params(sto_t *sto, msg_params_t *params);

/**
 * @brief Relit la séquence `numero` dans la banque.
 *
 * Chaque point est revérifié : au premier point hors des butées, toute la séquence est laissée vide.
 */
sto_etat_t sto_lire_sequence(sto_t *sto, uint8_t numero, const butees_t *butees, seq_banque_t *banque);

/** @brief Écrit, puis relit pour vérifier. @return false : la sauvegarde précédente est toujours là. */
bool sto_ecrire_params(sto_t *sto, const msg_params_t *params);

/** @brief Comme sto_ecrire_params(). Une séquence vide se sauvegarde aussi : elle le reste au démarrage. */
bool sto_ecrire_sequence(sto_t *sto, uint8_t numero, const sequence_t *sequence);

/** @brief Efface tout : valeurs par défaut au prochain démarrage. */
bool sto_effacer(sto_t *sto);

/**
 * @brief Entre disp_calculer() et la fin d'une commande, hors du verrou : si elle demande une
 *        sauvegarde acceptée, l'écrit et met le résultat dans `prep`. Sinon, ne fait rien.
 */
void sto_executer(sto_t *sto, disp_preparation_t *prep);

#ifdef __cplusplus
}
#endif

#endif /* STOCKAGE_H */
