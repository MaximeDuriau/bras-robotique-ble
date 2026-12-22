/**
 * @file sequence.h
 * @brief Séquences de points : enregistrement et rejeu (EF-10, doc 08 § 4.5, doc 03 § 5.3).
 *
 * Banque : 4 séquences de 32 points au plus. Un point = 5 angles (0,1°) + l'ouverture
 * de la pince (0,1 %), soit 12 octets : la banque tient dans la data flash (EF-14).
 * Un point n'est accepté que dans les butées : le rejeu ne peut donc jamais être refusé
 * pour un point hors limites.
 *
 * Rejeu : depuis la consigne tenue, un trajet articulaire en durée minimale vers chaque
 * point, puis une pause de SEQ_PAUSE_MS pendant laquelle la pince prend l'ouverture du
 * point. En boucle, le dernier point enchaîne sur le premier, jusqu'à l'arrêt.
 * Toute la séquence se joue dans l'état MOUVEMENT : STOP, défaut ou perte de la source
 * passent par l'arrêt contrôlé (ARRET_CONTROLE), que seq_avancer() reçoit par `arret`.
 *
 * Les limites sont relues à chaque trajet : de nouveaux params s'appliquent au point suivant.
 */
#ifndef SEQUENCE_H
#define SEQUENCE_H

#include <stdbool.h>
#include <stdint.h>

#include "butees.h"
#include "machine_etat.h"
#include "statut.h"
#include "trajectoire.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SEQ_NB_ARTICULATIONS 5U
#define SEQ_NB_SEQUENCES     4U
#define SEQ_NB_POINTS        32U
#define SEQ_PINCE_MAX        1000 /**< 0,1 % : pince grande ouverte. */
#define SEQ_PAUSE_MS         200U
#define SEQ_PAUSE_CYCLES     (SEQ_PAUSE_MS / TRAJ_PERIODE_MS)
#define SEQ_AUCUN_POINT      255U /**< point_courant de la télémétrie : aucun rejeu. */

/** Un point : 12 octets. */
typedef struct
{
    int16_t angles[SEQ_NB_ARTICULATIONS]; /**< 0,1° */
    int16_t pince;                        /**< 0,1 % d'ouverture */
} seq_point_t;

typedef struct
{
    seq_point_t points[SEQ_NB_POINTS];
    uint8_t n; /**< Nombre de points enregistrés */
} sequence_t;

typedef struct
{
    sequence_t sequences[SEQ_NB_SEQUENCES];
} seq_banque_t;

typedef enum
{
    SEQ_PHASE_TRAJET, /**< En route vers le point courant */
    SEQ_PHASE_PAUSE   /**< Arrêté sur le point courant, la pince bouge */
} seq_phase_t;

/** Rejeu en cours. */
typedef struct
{
    bool actif;
    bool boucle;
    uint8_t numero; /**< Séquence rejouée */
    uint8_t point;  /**< Point courant (destination du trajet, ou point de la pause) */
    seq_phase_t phase;
    uint8_t pause; /**< Cycles de pause écoulés */
    traj_t traj;
} seq_lecteur_t;

/** @brief Toutes les séquences vides. */
void seq_banque_init(seq_banque_t *banque);

/**
 * @brief Action 1 : vide la séquence `numero`.
 * @return STATUT_HORS_LIMITES si numero ≥ SEQ_NB_SEQUENCES.
 */
statut_t seq_vider(seq_banque_t *banque, uint8_t numero);

/**
 * @brief Action 2 : ajoute un point à la fin de la séquence `numero`.
 * @return STATUT_HORS_LIMITES si numero invalide, séquence pleine, angle hors butées
 *         ou pince hors de [0, SEQ_PINCE_MAX]. Un refus ne change rien.
 */
statut_t seq_ajouter(seq_banque_t *banque, uint8_t numero, const butees_t *butees,
                     const int16_t angles[SEQ_NB_ARTICULATIONS], int16_t pince);

/** @brief Champ sequences_non_vides de INFO : bit i = la séquence i a au moins un point. */
uint8_t seq_non_vides(const seq_banque_t *banque);

/** @brief Aucun rejeu en cours. */
void seq_lecteur_init(seq_lecteur_t *lecteur);

/**
 * @brief Actions 3 et 4 : rejoue la séquence `numero`, une fois ou en boucle.
 *
 * Vérifications dans l'ordre de la doc 02 § 4.4 : valeurs (numero → STATUT_HORS_LIMITES),
 * état (MAINTIEN → MOUVEMENT, sinon STATUT_REFUSE_ETAT), séquence non vide (STATUT_REFUSE_ETAT),
 * premier trajet (limites nulles → STATUT_HORS_LIMITES). La machine et le lecteur ne changent
 * que si tout est accepté.
 *
 * @param consigne Consigne tenue, 0,1° : départ du premier trajet.
 */
statut_t seq_rejouer(seq_lecteur_t *lecteur, machine_t *m, const seq_banque_t *banque, uint8_t numero,
                     bool boucle, source_t source, const traj_limites_t *limites,
                     const int16_t consigne[SEQ_NB_ARTICULATIONS]);

/**
 * @brief Un cycle de 10 ms (tâche commande).
 * @param arret true en ARRET_CONTROLE : le trajet en cours ralentit jusqu'à l'arrêt ; en pause, fin immédiate.
 * @param consigne Angles, écrits pendant le rejeu.
 * @param pince Ouverture, écrite au début de chaque pause.
 * @return true quand le rejeu est fini (ou s'il n'y en a pas) : l'appelant signale alors me_arret_atteint().
 */
bool seq_avancer(seq_lecteur_t *lecteur, const seq_banque_t *banque, const traj_limites_t *limites, bool arret,
                 int16_t consigne[SEQ_NB_ARTICULATIONS], int16_t *pince);

/** @brief point_courant de la télémétrie : point en cours, ou SEQ_AUCUN_POINT. */
uint8_t seq_point_courant(const seq_lecteur_t *lecteur);

#ifdef __cplusplus
}
#endif

#endif /* SEQUENCE_H */
