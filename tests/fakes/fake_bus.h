/**
 * @file fake_bus.h
 * @brief Faux bus des servos pour tester servo_bus sur PC.
 *
 * Il enregistre tout ce qui est émis et rejoue des réponses préparées par le test :
 *  - fake_bus_reply() programme des octets qui « arriveront » juste après la
 *    prochaine émission, comme la réponse d'un servo ;
 *  - fake_bus_inject() met des octets tout de suite dans la réception, comme
 *    des parasites déjà présents sur la ligne ;
 *  - en mode écho, chaque émission est d'abord recopiée dans la réception,
 *    comme sur une ligne half-duplex dont le récepteur reste branché.
 * Un servo muet, c'est simplement une réponse qu'on ne programme pas.
 */
#ifndef FAKE_BUS_H
#define FAKE_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "servo_bus.h"

#define FAKE_BUS_BUF   1024U
#define FAKE_BUS_SLOTS 16U
#define FAKE_BUS_SLOT  64U

typedef struct
{
    uint8_t rx[FAKE_BUS_BUF]; /* octets disponibles à la lecture */
    size_t rx_len;
    size_t rx_pos;

    struct /* réponses programmées, chacune libérée à une émission donnée */
    {
        unsigned release_at; /* numéro de l'émission (fake->sends) qui la libère */
        size_t len;
        uint8_t data[FAKE_BUS_SLOT];
    } slots[FAKE_BUS_SLOTS];
    size_t n_slots;

    uint8_t last_frame[FAKE_BUS_BUF]; /* dernière trame émise */
    size_t last_frame_len;

    unsigned sends;
    unsigned receives;
    unsigned flushes;
    uint32_t last_timeout_us;

    bool echo;           /* recopie les émissions dans la réception */
    bool corrupt_echo;   /* l'écho revient avec son dernier octet inversé */
    bool fail_next_send; /* la prochaine émission échoue */
} fake_bus_t;

/** Remet le faux bus à zéro. */
void fake_bus_init(fake_bus_t *fake, bool echo);

/** Interface à passer à servo_bus_init. */
servo_bus_io_t fake_bus_io(fake_bus_t *fake);

/** Programme des octets bruts qui arriveront après la prochaine émission. */
void fake_bus_reply(fake_bus_t *fake, const uint8_t *data, size_t len);

/** Programme des octets bruts qui arriveront après la n-ième émission à venir (1 = la prochaine). */
void fake_bus_reply_on(fake_bus_t *fake, unsigned nth_send, const uint8_t *data, size_t len);

/** Programme une réponse valide d'un servo après la prochaine émission : FF FF id LEN erreur params CHK. */
void fake_bus_reply_frame(fake_bus_t *fake, uint8_t id, uint8_t error, const uint8_t *params, size_t n_params);

/** Idem, après la n-ième émission à venir. */
void fake_bus_reply_frame_on(fake_bus_t *fake, unsigned nth_send, uint8_t id, uint8_t error,
                             const uint8_t *params, size_t n_params);

/** Met des octets dans la réception immédiatement. */
void fake_bus_inject(fake_bus_t *fake, const uint8_t *data, size_t len);

/** Octets reçus mais pas encore lus par servo_bus. */
size_t fake_bus_unread(const fake_bus_t *fake);

#endif /* FAKE_BUS_H */
