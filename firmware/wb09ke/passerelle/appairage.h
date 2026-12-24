/**
 * @file appairage.h
 * @brief Qui a le droit de s'appairer, et quand (ESB-01, ESB-02), sans la pile Bluetooth.
 *
 * Un nouvel appareil n'est accepté que pendant une fenêtre ouverte à la main sur la carte. Il doit
 * alors taper un code tiré au hasard, affiché sur le port série USB. Un appareil déjà appairé se
 * reconnecte sans rien demander. Un client qui reste sans liaison sécurisée est déconnecté : une
 * seule connexion à la fois, il occuperait la place.
 */
#ifndef APPAIRAGE_H
#define APPAIRAGE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APR_FENETRE_MS 30000U /**< Durée de la fenêtre (ESB-02) */
#define APR_SURSIS_MS  10000U /**< Délai laissé à un client pour sécuriser la liaison */
#define APR_CODE_MAX   999999U
#define APR_FILE_MAX   8U

typedef enum
{
    APR_RIEN,
    APR_OUVERTE,  /**< Fenêtre ouverte */
    APR_EXPIREE,  /**< Fenêtre refermée sans nouvel appareil */
    APR_REFUSEE,  /**< Demande arrivée hors de la fenêtre */
    APR_CODE,     /**< Code à afficher : voir code */
    APR_REUSSIE,
    APR_ECHOUEE,  /**< Mauvais code, abandon… La fenêtre reste ouverte jusqu'à son terme */
    APR_CLE_PERDUE, /**< Le client se croit appairé, mais la carte l'a oublié */
    APR_EXPULSE   /**< Client déconnecté : pas de liaison sécurisée */
} apr_nouvelle_t;

typedef struct
{
    bool fenetre;  /**< Un nouvel appareil peut s'appairer */
    bool en_cours; /**< Un appairage a été accepté et n'est pas fini */
    bool securise; /**< Liaison chiffrée et authentifiée avec le client actuel */
    uint32_t code; /**< Valable pendant en_cours, après APR_CODE */

    /* Interne */
    bool connecte;
    bool expulse;
    uint32_t t_fenetre;
    uint32_t t_sursis;
    uint8_t file[APR_FILE_MAX];
    uint8_t n_file;
} appairage_t;

void apr_init(appairage_t *a);

/** @brief Ouvre la fenêtre, ou la prolonge si elle est déjà ouverte. */
void apr_ouvrir(appairage_t *a, uint32_t maintenant_ms);

/** @brief Referme la fenêtre sans rien annoncer. L'appairage en cours continue. */
void apr_fermer(appairage_t *a, uint32_t maintenant_ms);

void apr_connexion(appairage_t *a, bool connecte, uint32_t maintenant_ms);

/** @brief Un appareil demande à s'appairer, même s'il l'est déjà. @return true pour accepter. */
bool apr_demande(appairage_t *a, uint32_t maintenant_ms);

/**
 * @brief Fait un code à 6 chiffres d'un nombre tiré au hasard.
 * @return false si ce tirage favoriserait certains codes, ou si aucun appairage n'est en cours.
 */
bool apr_tirer(appairage_t *a, uint32_t alea);

/** @brief Fin de l'appairage annoncée par la pile. */
void apr_fin(appairage_t *a, bool reussi, uint32_t maintenant_ms);

/** @brief Le client a voulu chiffrer avec une clé que la carte n'a plus. */
void apr_cle_perdue(appairage_t *a);

/** @brief La liaison est chiffrée et authentifiée. */
void apr_securiser(appairage_t *a);

/**
 * @brief À appeler à chaque tour : referme la fenêtre à temps.
 * @return true une fois par connexion, quand il faut déconnecter le client.
 */
bool apr_cycle(appairage_t *a, uint32_t maintenant_ms);

/** @brief Prochaine nouvelle à afficher, APR_RIEN s'il n'y en a plus. */
apr_nouvelle_t apr_nouvelle(appairage_t *a);

#ifdef __cplusplus
}
#endif

#endif /* APPAIRAGE_H */
