/**
 * @file rtt.h
 * @brief Échange de texte avec le PC par la sonde J-Link (SEGGER RTT), sans broche ni UART.
 *
 * La sonde lit et écrit la RAM pendant que le programme tourne. Elle y cherche un bloc qui
 * commence par « SEGGER RTT », puis suit deux tampons circulaires : montant (carte → PC) et
 * descendant (PC → carte). Écriture maison du format public, réduite à un tampon par sens.
 *
 * Jamais d'attente : si personne ne lit, ce qui ne tient pas est jeté.
 * Un seul appelant à la fois (la tâche console).
 */
#ifndef RTT_H
#define RTT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RTT_TAILLE_MONTANT    2048U /**< Plus que le plus long texte (l'aide) */
#define RTT_TAILLE_DESCENDANT 128U

/** Tampon circulaire, dans l'ordre imposé par SEGGER. Vide si ecriture == lecture. */
typedef struct
{
    const char *nom;
    char *donnees;
    uint32_t taille;
    volatile uint32_t ecriture;
    volatile uint32_t lecture;
    uint32_t mode; /**< 0 : ne bloque jamais */
} rtt_tampon_t;

typedef struct
{
    char identifiant[16];
    int32_t nb_montants;
    int32_t nb_descendants;
    rtt_tampon_t montant;
    rtt_tampon_t descendant;
} rtt_bloc_t;

/** Lu et écrit par la sonde. Ne pas utiliser directement (exposé pour les tests). */
extern rtt_bloc_t g_rtt;

/** @brief À appeler avant les autres. L'identifiant est écrit en dernier : la sonde ne voit qu'un bloc complet. */
void rtt_init(void);

/** @brief Envoie tout le texte, ou rien s'il ne tient pas. @return true si envoyé. */
bool rtt_ecrire(const char *texte, size_t longueur);

/** @brief Prend un caractère venu du PC. @return false s'il n'y en a pas. */
bool rtt_lire(char *car);

#ifdef __cplusplus
}
#endif

#endif /* RTT_H */
