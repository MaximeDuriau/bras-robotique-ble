/**
 * @file fake_bus.c
 * @brief Faux bus des servos pour tester servo_bus sur PC.
 */
#include "fake_bus.h"

#include <assert.h>
#include <string.h>

#include "feetech_frame.h"

static void ajouter(uint8_t *buf, size_t *len, const uint8_t *data, size_t n)
{
    assert(*len + n <= FAKE_BUS_BUF);
    memcpy(&buf[*len], data, n);
    *len += n;
}

static bool fake_send(void *ctx, const uint8_t *data, size_t len)
{
    fake_bus_t *fake = ctx;

    fake->sends++;
    if (fake->fail_next_send)
    {
        fake->fail_next_send = false;
        return false;
    }

    assert(len <= FAKE_BUS_BUF);
    memcpy(fake->last_frame, data, len);
    fake->last_frame_len = len;

    /* L'écho arrive d'abord, puis les réponses des servos. */
    if (fake->echo)
    {
        const size_t debut = fake->rx_len;
        ajouter(fake->rx, &fake->rx_len, data, len);
        if (fake->corrupt_echo && (len > 0U))
        {
            fake->rx[debut + len - 1U] = (uint8_t)~fake->rx[debut + len - 1U];
        }
    }
    for (size_t i = 0U; i < fake->n_slots; i++)
    {
        if (fake->slots[i].release_at == fake->sends)
        {
            ajouter(fake->rx, &fake->rx_len, fake->slots[i].data, fake->slots[i].len);
        }
    }
    return true;
}

static size_t fake_receive(void *ctx, uint8_t *buf, size_t len, uint32_t timeout_us)
{
    fake_bus_t *fake = ctx;
    const size_t dispo = fake->rx_len - fake->rx_pos;
    const size_t n = (len < dispo) ? len : dispo;

    fake->receives++;
    fake->last_timeout_us = timeout_us;
    memcpy(buf, &fake->rx[fake->rx_pos], n);
    fake->rx_pos += n;
    return n;
}

static void fake_flush(void *ctx)
{
    fake_bus_t *fake = ctx;

    fake->flushes++;
    fake->rx_len = 0U;
    fake->rx_pos = 0U;
}

void fake_bus_init(fake_bus_t *fake, bool echo)
{
    memset(fake, 0, sizeof *fake);
    fake->echo = echo;
}

servo_bus_io_t fake_bus_io(fake_bus_t *fake)
{
    const servo_bus_io_t io = {fake_send, fake_receive, fake_flush, fake};
    return io;
}

void fake_bus_reply_on(fake_bus_t *fake, unsigned nth_send, const uint8_t *data, size_t len)
{
    assert((nth_send >= 1U) && (fake->n_slots < FAKE_BUS_SLOTS) && (len <= FAKE_BUS_SLOT));
    fake->slots[fake->n_slots].release_at = fake->sends + nth_send;
    fake->slots[fake->n_slots].len = len;
    memcpy(fake->slots[fake->n_slots].data, data, len);
    fake->n_slots++;
}

void fake_bus_reply(fake_bus_t *fake, const uint8_t *data, size_t len)
{
    fake_bus_reply_on(fake, 1U, data, len);
}

void fake_bus_reply_frame_on(fake_bus_t *fake, unsigned nth_send, uint8_t id, uint8_t error,
                             const uint8_t *params, size_t n_params)
{
    /* Une réponse a le même format qu'une instruction, avec l'octet d'erreur à la place de INSTR. */
    uint8_t trame[FAKE_BUS_SLOT];
    size_t longueur = 0U;
    const feetech_status_t statut = feetech_build(id, error, params, n_params, trame, sizeof trame, &longueur);

    assert(statut == FEETECH_OK);
    (void)statut;
    fake_bus_reply_on(fake, nth_send, trame, longueur);
}

void fake_bus_reply_frame(fake_bus_t *fake, uint8_t id, uint8_t error, const uint8_t *params, size_t n_params)
{
    fake_bus_reply_frame_on(fake, 1U, id, error, params, n_params);
}

void fake_bus_inject(fake_bus_t *fake, const uint8_t *data, size_t len)
{
    ajouter(fake->rx, &fake->rx_len, data, len);
}

size_t fake_bus_unread(const fake_bus_t *fake)
{
    return fake->rx_len - fake->rx_pos;
}
