/**
 * @file fake_servos.h
 * @brief Six faux servos Feetech au bout du bus : ils comprennent les trames et ont une mémoire.
 *
 * Contrairement à fake_bus (réponses écrites à l'avance), les réponses dépendent de ce qui est émis.
 * Un servo sous tension et sous couple rejoint aussitôt sa consigne.
 */
#ifndef FAKE_SERVOS_H
#define FAKE_SERVOS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "servo_bus.h"

#define FAKE_SERVOS_MEMOIRE 80U

typedef struct
{
    uint8_t memoire[SERVO_BUS_NB_SERVOS][FAKE_SERVOS_MEMOIRE]; /* [id - 1][adresse] */
    uint8_t branches;                                          /* servos sous tension */
    uint8_t erreur[SERVO_BUS_NB_SERVOS];                       /* octet d'erreur des réponses */
    bool echo;
    unsigned perdre; /* nombre de prochaines émissions que les servos n'entendent pas */
    uint8_t rx[512];
    size_t rx_len;
    size_t rx_pos;
    unsigned emissions;
    unsigned ecritures_eeprom; /* octets écrits sous l'adresse 40 */
    uint8_t derniere_lecture;  /* ID du dernier READ */
    unsigned octets;           /* octets passés sur la ligne, dans les deux sens */
} fake_servos_t;

/** Tous branchés, couple coupé, position 2048, 7,4 V, 30 °C. */
void fake_servos_init(fake_servos_t *f);

servo_bus_io_t fake_servos_io(fake_servos_t *f);

uint16_t fake_servos_u16(const fake_servos_t *f, uint8_t id, uint8_t adresse);
void fake_servos_ecrire_u16(fake_servos_t *f, uint8_t id, uint8_t adresse, uint16_t valeur);

/** Coupure puis retour de l'alimentation : couple coupé, consigne oubliée. */
void fake_servos_redemarrer(fake_servos_t *f, uint8_t id);

#endif /* FAKE_SERVOS_H */
