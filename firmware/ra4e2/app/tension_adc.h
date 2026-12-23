/**
 * @file tension_adc.h
 * @brief Lecture de A0 (P000, AN000) par l'ADC de la RA4E2, 12 bits, référence 3,3 V.
 *
 * Pilote r_adc de FSP, réglé dans configuration.xml : balayage unique lancé par logiciel, moyenne
 * matérielle de 4 conversions. Quelques µs par lecture : elle est attendue sur place, sans interruption.
 * Jamais plus de 3,3 V sur A0 : le diviseur 10 k / 3,3 k est obligatoire (doc 05 § 5).
 */
#ifndef TENSION_ADC_H
#define TENSION_ADC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Ouvre l'ADC, une fois. @return false si le pilote refuse. */
bool tension_adc_ouvrir(void);

/** @brief Une mesure (0 à 4095). À appeler depuis une tâche. @return false si l'ADC n'a pas répondu. */
bool tension_adc_lire(uint16_t *brut);

#ifdef __cplusplus
}
#endif

#endif /* TENSION_ADC_H */
