/**
 * @file affichage.h
 * @brief Textes de la WB09KE pour le PC (port série USB du ST-LINK). Sans matériel.
 */
#ifndef AFFICHAGE_H
#define AFFICHAGE_H

#include <stddef.h>

#include "passerelle.h"
#include "serie.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Assez pour la plus longue ligne, compteurs au maximum compris. */
#define AFF_LIGNE_MAX 320U

/** @brief État du bras et compteurs, sur une ligne terminée par CR LF. `dst` finit toujours par 0. */
void aff_etat(char *dst, size_t taille, const passerelle_t *p, const serie_t *s);

/** @brief Résultat d'une commande, par exemple « SET_MODE : ok ». */
void aff_resultat(char *dst, size_t taille, const pas_resultat_t *r);

#ifdef __cplusplus
}
#endif

#endif /* AFFICHAGE_H */
