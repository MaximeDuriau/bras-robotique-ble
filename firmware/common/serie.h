/**
 * @file serie.h
 * @brief Liaison série WB09KE ⇄ RA4E2, des deux côtés : tampons, trames et compteurs (doc 03 § 2 et § 7).
 *
 * Sans matériel : le liaison_uart.c de chaque carte relie ces fonctions au port série. Deux tampons
 * circulaires séparent le programme (« tâche ») des interruptions. Chacun a un seul écrivain et un seul lecteur :
 * pas de verrou.
 *
 *   interruption → ser_octet_recu()  → tampon → ser_recevoir() → tâche
 *   tâche → ser_emettre() → tampon → ser_bloc() et ser_bloc_envoye() → interruption
 */
#ifndef SERIE_H
#define SERIE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "trame.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Octets par tampon, dont un toujours libre. 22 ms de ligne à 115 200 bauds. */
#define SER_TAILLE 256U

/** Qui utilise ce code : fixe le sens des messages attendus (doc 03 § 3). */
typedef enum
{
    SER_RA4E2, /**< Reçoit les types 0x00 à 0x7F */
    SER_WB09KE /**< Reçoit les types 0x80 à 0xFF */
} ser_cote_t;

typedef struct
{
    uint8_t octets[SER_TAILLE];
    volatile uint32_t ecriture;
    volatile uint32_t lecture;
} ser_tampon_t;

typedef struct
{
    ser_tampon_t reception;
    ser_tampon_t emission;
    trame_rx_t rx;             /**< Trames reçues et erreurs. Côté tâche. */
    ser_cote_t cote;
    bool autre_vue;            /**< Un message valide de l'autre carte a été reçu depuis le démarrage */
    uint32_t echos;            /**< Nos propres messages, revenus par la ligne : ignorés */
    uint32_t envoyees;         /**< Trames mises dans le tampon */
    uint32_t jetees;           /**< Trames non envoyées : tampon plein */
    volatile uint32_t perdus;  /**< Octets reçus et perdus : tampon plein. Côté interruption. */
    volatile uint32_t erreurs; /**< Erreurs signalées par le port série. Côté interruption. */
} serie_t;

void ser_init(serie_t *s, ser_cote_t cote);

/* --- Côté interruption -------------------------------------------------------------------- */

/** @return true si l'octet termine une trame : il faut réveiller la tâche. */
bool ser_octet_recu(serie_t *s, uint8_t octet);

/** @brief Erreur du port série (parité, trame, octet écrasé). Le CRC rejettera la trame touchée. */
void ser_erreur(serie_t *s);

/**
 * @brief Prochain bloc d'octets contigus à envoyer. Il reste valable jusqu'à ser_bloc_envoye().
 * @return Nombre d'octets ; 0 s'il n'y a rien à envoyer.
 */
size_t ser_bloc(const serie_t *s, const uint8_t **octets);

/** @brief Les `n` premiers octets du bloc sont partis : libère leur place. */
void ser_bloc_envoye(serie_t *s, size_t n);

/* --- Côté tâche --------------------------------------------------------------------------- */

/**
 * @brief Prochain message de l'autre carte. À appeler jusqu'à obtenir false.
 *
 * Les messages de notre propre sens sont ignorés : le dispatcher de la RA4E2 y répondrait par un
 * ACK, et une ligne qui nous renvoie nos octets créerait des ACK sans fin.
 */
bool ser_recevoir(serie_t *s, paquet_t *paquet);

/** @return false si la trame est invalide ou ne tient pas en entier : rien n'est envoyé. */
bool ser_emettre(serie_t *s, const paquet_t *paquet);

#ifdef __cplusplus
}
#endif

#endif /* SERIE_H */
