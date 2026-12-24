/**
 * @file affichage.h
 * @brief Textes de la WB09KE pour le PC (port série USB du ST-LINK). Sans matériel.
 */
#ifndef AFFICHAGE_H
#define AFFICHAGE_H

#include <stddef.h>

#include "appairage.h"
#include "passerelle.h"
#include "serie.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Assez pour la plus longue ligne, compteurs au maximum compris. */
#define AFF_LIGNE_MAX 320U

/**
 * @brief État du bras et compteurs, sur une ligne terminée par CR LF. `dst` finit toujours par 0.
 * @param eveille Part du temps où le processeur ne dort pas, en millièmes.
 */
void aff_etat(char *dst, size_t taille, const passerelle_t *p, const serie_t *s, uint16_t eveille);

/** @brief Résultat d'une commande, par exemple « SET_MODE : ok ». */
void aff_resultat(char *dst, size_t taille, const pas_resultat_t *r);

/** @brief Nouvelle de l'appairage. @param code Affiché seulement pour APR_CODE. */
void aff_appairage(char *dst, size_t taille, apr_nouvelle_t nouvelle, uint32_t code);

#ifdef __cplusplus
}
#endif

#endif /* AFFICHAGE_H */
