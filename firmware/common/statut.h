/**
 * @file statut.h
 * @brief Codes de statut renvoyés à chaque commande (doc 03 § 6).
 *
 * Partagés par la RA4E2 (validation des commandes) et la WB09KE (ACK relayés en BLE).
 */
#ifndef STATUT_H
#define STATUT_H

typedef enum
{
    STATUT_OK = 0x00,                /**< Commande exécutée (ou mouvement démarré). */
    STATUT_TYPE_INCONNU = 0x01,      /**< Type de message non reconnu. */
    STATUT_LONGUEUR_INVALIDE = 0x02, /**< LEN ne correspond pas au type. */
    STATUT_HORS_LIMITES = 0x03,      /**< Valeur hors des bornes autorisées. */
    STATUT_REFUSE_ETAT = 0x04,       /**< Commande interdite dans l'état courant. */
    STATUT_ERREUR_INTERNE = 0x05,    /**< Échec interne (ex. écriture en data flash). */
    STATUT_HORS_ATTEINTE = 0x06      /**< Pose impossible à atteindre. */
} statut_t;

#endif /* STATUT_H */
