/**
 * @file dispatcher.h
 * @brief Traitement des commandes reçues de la WB09KE (doc 03 § 4, § 5.4 et § 7).
 *
 * Pour chaque paquet valide reçu (sortie de trame_rx_octet()) :
 *   1. réémission d'une commande déjà exécutée (même SEQ) → même ACK, sans la réexécuter ;
 *   2. décodage → TYPE_INCONNU ou LONGUEUR_INVALIDE ;
 *   3. validation et exécution (machine à états, planification, paramètres) ;
 *   4. réponses : ACK (sauf HEARTBEAT et JOG), puis PARAMS ou INFO après GET_PARAMS / GET_INFO.
 *
 * MOVE_JOINTS, MOVE_POSE et HOME demandent un calcul long (2,5 ms pour une ligne droite).
 * Pour ne pas retarder la tâche commande, la tâche liaison travaille en trois temps :
 *   1. disp_photographier(), sous verrou : copie de l'état, de la consigne et des limites ;
 *   2. disp_calculer(), SANS verrou : préparation du mouvement sur la copie ;
 *   3. disp_installer(), sous verrou : tout le reste, et le mouvement ne démarre que si l'état
 *      le permet toujours et si rien n'a changé depuis la photo (sinon REFUSE_ETAT).
 * disp_traiter() enchaîne les trois, quand personne d'autre n'utilise le contrôleur.
 *
 * Toutes les commandes reçues ici ont la source LIAISON. Les mouvements partent de la
 * consigne courante (`consigne`), que la tâche commande fait avancer avec mvt_avancer().
 *
 * SAVE_PARAMS et SEQUENCE sauvegarder suivent les mêmes trois temps : la photo copie ce qu'il faut
 * écrire, sto_executer() (taches/stockage.h) l'écrit SANS verrou après disp_calculer(), et l'ACK
 * donne le vrai résultat. Sans cet appel, la réponse est ERREUR_INTERNE.
 * JOG : à l'entrée en MANUEL, le jog (`jog`) part de la consigne tenue ; chaque JOG accepté
 * lui donne le nouvel ordre. La tâche commande le fait avancer avec jog_avancer().
 * SEQUENCE : vider et ajouter en RELACHE ou MAINTIEN (le point ajouté est la position mesurée
 * en RELACHE, la consigne tenue en MAINTIEN) ; le rejeu (`lecteur`) avance avec seq_avancer().
 * Un seul mouvement à la fois : en démarrer un (MOVE_*, HOME, rejeu, entrée en jog) annule
 * les autres, même s'ils n'ont pas été terminés (défaut qui coupe le couple).
 */
#ifndef DISPATCHER_H
#define DISPATCHER_H

#include <stdbool.h>
#include <stdint.h>

#include "defauts.h"
#include "jog.h"
#include "machine_etat.h"
#include "messages.h"
#include "planification.h"
#include "sequence.h"
#include "statut.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DISP_DELAI_LIAISON_MS 300U /**< Sans trame valide : liaison perdue (doc 03 § 7). */
#define DISP_REPONSES_MAX     2U   /**< ACK, puis PARAMS ou INFO. */
#define DISP_PINCE_MAX        1000 /**< 0,1 % : pince grande ouverte. */
/** Actions de SEQUENCE (doc 03 § 5.3). */
#define DISP_SEQ_VIDER        1U
#define DISP_SEQ_AJOUTER      2U
#define DISP_SEQ_REJOUER      3U
#define DISP_SEQ_BOUCLE       4U
#define DISP_SEQ_SAUVER       5U

/** Configuration fixée au démarrage. */
typedef struct
{
    const cine_geometrie_t *geo;
    const butees_t *butees;
    int16_t repos[PLAN_NB_ARTICULATIONS]; /**< HOME, 0,1° */
    msg_params_t params;                  /**< Paramètres de départ (bornes de la doc 03 § 5.3). */
    msg_info_t info;                      /**< Réponse à GET_INFO. */
} disp_config_t;

/** Mesures du cycle en cours, utiles à certaines commandes. */
typedef struct
{
    int16_t angles[PLAN_NB_ARTICULATIONS]; /**< 0,1° : SET_MODE MAINTIEN y fixe la consigne (ES-08). */
    int16_t pince;                         /**< 0,1 % */
    bool alimentation_presente;
} disp_mesures_t;

/** Réponses à envoyer, dans l'ordre. */
typedef struct
{
    paquet_t paquets[DISP_REPONSES_MAX];
    uint8_t n;
} disp_reponses_t;

/** Tout l'état piloté par la liaison. Partagé avec les tâches commande et supervision (doc 02 § 4.4). */
typedef struct
{
    machine_t machine;
    mouvement_t mvt;
    defauts_t defauts;
    plan_config_t config;
    msg_params_t params;
    msg_info_t info;
    msg_derniere_t derniere;
    statut_t dernier_statut;                 /**< Télémétrie : statut de la dernière commande, JOG compris. */
    int16_t consigne[PLAN_NB_ARTICULATIONS]; /**< 0,1° */
    int16_t pince;                           /**< Consigne de la pince, 0,1 % */
    jog_t jog;                               /**< Pilotage manuel : dernier ordre accepté et consignes. */
    seq_banque_t sequences;                  /**< Séquences enregistrées (EF-10). */
    seq_lecteur_t lecteur;                   /**< Rejeu en cours. */
    uint32_t derniere_trame_ms;
    bool liaison_active;  /**< Une trame valide reçue il y a moins de DISP_DELAI_LIAISON_MS. */
    bool client_connecte; /**< Bit 0 du dernier HEARTBEAT. */
} controleur_t;

/** Mouvement préparé hors verrou. */
typedef struct
{
    bool utile;              /**< Mouvement ou sauvegarde à préparer (ni réémission, ni autre commande) */
    msg_commande_t commande;
    source_t source;         /**< Qui la demande */
    machine_t machine;       /**< Photo */
    plan_config_t config;    /**< Photo */
    int16_t consigne[PLAN_NB_ARTICULATIONS]; /**< Photo */
    statut_t statut;         /**< Résultat du calcul */
    mouvement_t mvt;         /**< Valable si statut == OK */
    bool a_ecrire;           /**< Sauvegarde acceptée : `params` ou `sequence` à écrire */
    msg_params_t params;     /**< Photo, pour SAVE_PARAMS */
    sequence_t sequence;     /**< Photo, pour SEQUENCE sauvegarder */
} disp_preparation_t;

/**
 * @brief État de départ : machine en INIT (l'appelant appelle ensuite me_fin_init()), aucun mouvement.
 * @return STATUT_HORS_LIMITES si les paramètres sortent de leurs bornes ou si les butées sont invalides.
 */
statut_t disp_init(controleur_t *c, const disp_config_t *config);

/** @brief À appeler au démarrage, après avoir rempli `c->sequences` : INFO les annonce. */
void disp_sequences_relues(controleur_t *c);

/**
 * @brief Traite un paquet valide reçu de la WB09KE.
 * @param reponses Reçoit les paquets à encoder avec trame_encoder() et à envoyer.
 */
void disp_traiter(controleur_t *c, const paquet_t *recu, const disp_mesures_t *mesures, uint32_t maintenant_ms,
                  disp_reponses_t *reponses);

/** @brief 1er temps, sous verrou : copie ce qu'il faut pour préparer `recu`. Court. */
void disp_photographier(const controleur_t *c, const paquet_t *recu, disp_preparation_t *prep);

/** @brief 2e temps, sans verrou : prépare le mouvement. Ne fait rien si `prep->utile` est faux. */
void disp_calculer(disp_preparation_t *prep);

/**
 * @brief 3e temps, sous verrou : comme disp_traiter(), avec le mouvement déjà préparé. Court.
 * @param prep Préparation du même paquet, sinon un mouvement rend ERREUR_INTERNE.
 */
void disp_installer(controleur_t *c, const paquet_t *recu, const disp_mesures_t *mesures, uint32_t maintenant_ms,
                    const disp_preparation_t *prep, disp_reponses_t *reponses);

/*
 * Les mêmes temps pour une commande déjà décodée, venue d'ailleurs que de la liaison (la console).
 * Rien ne change côté liaison : ni surveillance, ni anti-doublon, ni dernier_statut.
 */

/** @brief 1er temps, sous verrou. Puis disp_calculer(). */
void disp_preparer(const controleur_t *c, const msg_commande_t *cmd, source_t source, disp_preparation_t *prep);

/**
 * @brief 3e temps, sous verrou : mêmes contrôles que pour la liaison.
 * @return Statut de la commande ; TYPE_INCONNU pour HEARTBEAT, qui n'a de sens que sur la liaison.
 */
statut_t disp_executer(controleur_t *c, const msg_commande_t *cmd, source_t source, const disp_mesures_t *mesures,
                       uint32_t maintenant_ms, const disp_preparation_t *prep);

/**
 * @brief Appel périodique : liaison muette depuis DISP_DELAI_LIAISON_MS → événement LIAISON_PERDUE,
 *        et arrêt contrôlé si le bras bouge sur ordre de la liaison (ES-02). Signalé une fois par perte.
 */
void disp_surveiller(controleur_t *c, uint32_t maintenant_ms);

#ifdef __cplusplus
}
#endif

#endif /* DISPATCHER_H */
