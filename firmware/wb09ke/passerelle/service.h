/**
 * @file service.h
 * @brief Service Bluetooth « Robot Arm » (doc 04), sans la pile Bluetooth.
 *
 * Fait le lien entre les caractéristiques et la passerelle : les octets écrits par le client sont
 * ceux des messages de la liaison (doc 03 § 5.3), seule la longueur est vérifiée ici. Les bornes
 * et l'état du bras sont vérifiés par la RA4E2.
 *
 * Télémétrie : la valeur la plus récente gagne. Si la radio est en retard, les anciennes sont
 * sautées au lieu de s'accumuler.
 */
#ifndef SERVICE_H
#define SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "passerelle.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SRV_VALEUR_MAX 20U /**< Taille d'une notification avec le MTU par défaut (23) */

/** Version du programme de la WB09KE, dans « Informations ». */
#define SRV_VERSION_MAJEURE   0U
#define SRV_VERSION_MINEURE   6U
#define SRV_VERSION_CORRECTIF 1U

/** « Commande système » n° 5 : le client est toujours là. Reste ici, la RA4E2 ne la reçoit pas. */
#define SRV_CMD_PRESENCE 5U
/** Silence au bout duquel un client qui envoie SRV_CMD_PRESENCE est considéré comme parti. */
#define SRV_SILENCE_MS 2000U

/** Dans l'ordre des UUID : b4850002 pour la première, b485000d pour la dernière. */
typedef enum
{
    SRV_MODE,
    SRV_PINCE,
    SRV_MVT_ARTICULAIRE,
    SRV_MVT_CARTESIEN,
    SRV_JOG,
    SRV_COMMANDE,
    SRV_SEQUENCE,
    SRV_TELE_ARTICULAIRE,
    SRV_TELE_POSE,
    SRV_PARAMETRES,
    SRV_STATUT,
    SRV_INFORMATIONS,
    SRV_NB
} srv_carac_t;

/** Codes d'erreur ATT rendus au client. À partir de 0x80 : propres à ce service (doc 04 § 2.1). */
typedef enum
{
    SRV_OK = 0x00,
    SRV_LECTURE_INTERDITE = 0x02,
    SRV_ECRITURE_INTERDITE = 0x03,
    SRV_LONGUEUR = 0x0D,
    SRV_VALEUR = 0x13,      /**< « Commande système » : numéro inconnu */
    SRV_INJOIGNABLE = 0x80, /**< La RA4E2 ne répond pas : rien n'a été envoyé */
    SRV_OCCUPE = 0x81,      /**< File des commandes pleine : recommencer */
    SRV_PAS_ENCORE = 0x82   /**< Valeur pas encore reçue de la RA4E2 */
} srv_code_t;

typedef struct
{
    passerelle_t *passerelle;
    uint8_t cause_reset; /**< Dernier redémarrage de la WB09KE (redemarrage.h), à donner après srv_init() */
    bool connecte;
    bool present; /**< Connecté, et n'est pas parti : voir srv_abonner() et srv_cycle() */
    bool muet;    /**< Absent parce qu'il ne donne plus signe de vie */
    uint32_t notifiees;
    uint32_t sautees; /**< Télémétries remplacées avant d'avoir pu partir */

    /* Interne */
    bool surveille; /* a envoyé SRV_CMD_PRESENCE depuis sa connexion */
    bool signe;     /* une écriture valide depuis le dernier srv_cycle() */
    uint32_t t_signe;
    bool abonne[SRV_NB];
    bool due[SRV_NB];
    uint8_t valeurs[2][SRV_VALEUR_MAX]; /* télémétrie articulaire, pose */
    uint8_t statut_notifie;
} service_t;

void srv_init(service_t *s, passerelle_t *passerelle);

/**
 * @brief Un client vient de se connecter, ou de partir. Ses abonnements sont oubliés.
 *
 * Au départ, tout ce qu'il avait demandé et qui n'est pas acquitté est annulé.
 */
void srv_connexion(service_t *s, bool connecte);

/**
 * @brief Le client active ou coupe les notifications d'une caractéristique (descripteur CCCD).
 *
 * Se désabonner de la télémétrie articulaire compte comme un départ : quand on ferme la page web,
 * Windows coupe les abonnements tout de suite, mais garde la connexion une dizaine de secondes.
 * Se réabonner ou écrire une commande valide compte comme un retour.
 */
void srv_abonner(service_t *s, srv_carac_t carac, bool actif);

/**
 * @brief Surveille le silence du client, à appeler à chaque tour de boucle.
 *
 * Navigateur tué : Windows peut garder la connexion et les abonnements plus de 10 s. Un client qui a
 * envoyé SRV_CMD_PRESENCE au moins une fois doit donc écrire quelque chose toutes les
 * SRV_SILENCE_MS, sinon il est considéré comme parti. Les autres (nRF Connect) ne sont pas surveillés.
 */
void srv_cycle(service_t *s, uint32_t maintenant_ms);

/** @brief Écriture par le client. SRV_OK : transmis à la RA4E2, qui peut encore refuser. */
srv_code_t srv_ecrire(service_t *s, srv_carac_t carac, const uint8_t *octets, size_t n);

/** @brief Lecture par le client. @param octets SRV_VALEUR_MAX octets. @param n Longueur, 0 en cas d'erreur. */
srv_code_t srv_lire(const service_t *s, srv_carac_t carac, uint8_t *octets, size_t *n);

/** @brief Paquet reçu de la RA4E2, à donner après pas_recu(). */
void srv_recu(service_t *s, const paquet_t *paquet);

/**
 * @brief Prochaine notification à envoyer. Elle reste due jusqu'à srv_notifiee().
 * @param octets SRV_VALEUR_MAX octets.
 */
bool srv_notification(service_t *s, srv_carac_t *carac, uint8_t *octets, size_t *n);

/** @brief La pile Bluetooth a accepté la notification rendue par srv_notification(). */
void srv_notifiee(service_t *s, srv_carac_t carac);

#ifdef __cplusplus
}
#endif

#endif /* SERVICE_H */
