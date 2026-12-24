/**
 * @file sommeil.h
 * @brief Arrêt du processeur entre deux événements (EC-02).
 *
 * Mode « Sleep » : seul le processeur s'arrête. La radio, les ports série et l'horloge de 1 ms
 * continuent, et n'importe quelle interruption le réveille : jamais plus de 1 ms de sommeil.
 *
 * Pas de mode DEEPSTOP : il coupe le port série, alors que la RA4E2 envoie sa télémétrie sans
 * arrêt et arrête le bras après 300 ms sans signe de vie (ES-02).
 */
#ifndef SOMMEIL_H
#define SOMMEIL_H

#include <stdbool.h>
#include <stdint.h>

/** 0 : ne jamais dormir, pour comparer la consommation (EC-03). */
#ifndef SOMMEIL_ACTIF
#define SOMMEIL_ACTIF 1
#endif

void sommeil_demarrer(void);

/** @brief Dort jusqu'à la prochaine interruption. @param permis Dernière vérification, interruptions coupées. */
void sommeil_dormir(bool (*permis)(void));

/** @brief Part du temps éveillée depuis le dernier appel, en millièmes. */
uint16_t sommeil_eveille(void);

#endif /* SOMMEIL_H */
