/**
 * @file passerelle.h
 * @brief Côté WB09KE de la liaison avec la RA4E2 (doc 03 § 4 et § 7).
 *
 * Sans matériel : l'appelant donne l'heure et les paquets reçus, et envoie ceux que
 * pas_prochain() rend. Aucun appel depuis une interruption.
 *
 * - HEARTBEAT toutes les 100 ms, même si la RA4E2 ne répond pas.
 * - Une seule commande en cours. Sans ACK après 50 ms : réémise, 3 essais au plus.
 * - RA4E2 injoignable : les commandes sont refusées et celles en attente annulées. Un vieux
 *   mouvement ne part donc jamais au retour de la liaison.
 * - STOP passe devant tout et annule ce qui attendait.
 *
 * Synchronisation : après un redémarrage de la WB09KE, son SEQ peut tomber sur celui de la
 * dernière commande exécutée par la RA4E2, qui la prendrait pour une réémission et répondrait OK
 * sans rien faire. La première commande après chaque (re)connexion est donc un GET_INFO : c'est
 * elle qui serait ignorée, sans danger.
 *
 * Les commandes n'utilisent jamais le SEQ 0 : un INFO de SEQ 0 est donc toujours celui que la
 * RA4E2 envoie à son démarrage, jamais une réponse à GET_INFO.
 */
#ifndef PASSERELLE_H
#define PASSERELLE_H

#include <stdbool.h>
#include <stdint.h>

#include "messages.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PAS_FILE         4U   /**< Commandes en attente, sans compter celle en cours */
#define PAS_HEARTBEAT_MS 100U
#define PAS_ACK_MS       50U
#define PAS_ESSAIS       3U
#define PAS_MUET_MS      300U /**< Sans TELEMETRY_JOINTS : RA4E2 injoignable */
#define PAS_RESULTATS    8U

/** Caractéristique BLE « Statut passerelle » (doc 04 § 3). */
typedef enum
{
    PAS_OK = 0,
    PAS_INJOIGNABLE = 1,
    PAS_REDEMARRE = 2,   /**< INFO spontané reçu, paramètres pas encore relus */
    PAS_SANS_REPONSE = 3 /**< Dernière commande abandonnée après 3 essais */
} pas_statut_t;

typedef enum
{
    PAS_ACQUITTEE,  /**< `statut` est celui de l'ACK : la RA4E2 a pu refuser */
    PAS_ABANDONNEE, /**< Aucun ACK après 3 essais : peut-être exécutée */
    PAS_ANNULEE     /**< STOP, ou liaison perdue. Exécutée ou non si elle était déjà partie */
} pas_issue_t;

typedef struct
{
    uint8_t type;
    pas_issue_t issue;
    statut_t statut;
} pas_resultat_t;

/** Tout est en lecture seule pour l'appelant. */
typedef struct
{
    uint8_t flags; /**< Bits du HEARTBEAT : bit 0 client BLE connecté, bit 1 appairé */

    /* Dernières valeurs reçues */
    bool joignable;
    msg_telemetrie_articulaire_t articulaire;
    msg_telemetrie_pose_t pose;
    msg_params_t params;
    msg_info_t info;
    bool pose_connue, params_connus, info_connue;

    /* Compteurs (doc 03 § 7) */
    uint32_t reemissions;
    uint32_t timeouts;
    uint32_t trames_perdues; /**< Trous dans les SEQ de la télémétrie */
    uint32_t inattendus;     /**< ACK d'aucune commande en cours, ou message illisible */
    uint32_t redemarrages;   /**< De la RA4E2, vus depuis le démarrage */

    /* Interne */
    bool heartbeat_envoye;
    uint32_t t_heartbeat;
    uint8_t seq_libre; /* HEARTBEAT et JOG */

    msg_commande_t file[PAS_FILE];
    uint8_t n_file;
    msg_commande_t en_cours;
    bool occupe;
    bool interne; /* en_cours vient de la passerelle : pas de résultat à rendre */
    uint8_t essais;
    uint32_t t_envoi;
    uint8_t seq;

    msg_jog_t jog;
    bool jog_du;

    bool a_synchroniser;
    bool params_a_lire;
    bool deja_joignable; /* au moins une télémétrie reçue */
    bool redemarre;
    bool sans_reponse;

    uint32_t t_telemetrie;
    bool seq_tele_connu;
    uint8_t seq_tele;

    pas_resultat_t resultats[PAS_RESULTATS];
    uint8_t n_resultats;
} passerelle_t;

void pas_init(passerelle_t *p);

/**
 * @brief Demande l'envoi d'une commande acquittée. Son champ `seq` est ignoré.
 * @return false si elle n'est pas acquittable, si la RA4E2 est injoignable ou si la file est pleine.
 */
bool pas_commander(passerelle_t *p, const msg_commande_t *cmd);

/** @brief JOG : part au prochain envoi, sans file ni ACK. Remplace un JOG pas encore parti. */
bool pas_jog(passerelle_t *p, const msg_jog_t *jog);

/**
 * @brief Un client Bluetooth vient de se connecter, ou de partir (bit 0 du HEARTBEAT).
 *
 * Tout ce qui attendait est annulé, y compris la commande en cours : réémise après le départ du
 * client, elle ferait bouger le bras sans personne aux commandes. Un HEARTBEAT part aussitôt, puis
 * INFO et PARAMS sont relus.
 */
void pas_client(passerelle_t *p, bool connecte);

/** @brief Traite un paquet reçu de la RA4E2. */
void pas_recu(passerelle_t *p, const paquet_t *paquet, uint32_t maintenant_ms);

/**
 * @brief Prochain paquet à envoyer. À appeler à chaque tour, jusqu'à obtenir false.
 *
 * C'est aussi ici que passent les délais : liaison muette, ACK en retard.
 */
bool pas_prochain(passerelle_t *p, uint32_t maintenant_ms, paquet_t *paquet);

/** @brief Résultat suivant d'une commande de l'appelant. Au-delà de 8 non lus, les plus vieux sont perdus. */
bool pas_resultat(passerelle_t *p, pas_resultat_t *resultat);

pas_statut_t pas_statut(const passerelle_t *p);

#ifdef __cplusplus
}
#endif

#endif /* PASSERELLE_H */
