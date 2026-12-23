/**
 * @file fake_servos.c
 * @brief Six faux servos Feetech. Voir fake_servos.h.
 */
#include "fake_servos.h"

#include <assert.h>
#include <string.h>

#include "feetech_frame.h"
#include "sts3215_registres.h"

#define DIFFUSION 0xFEU

static bool branche(const fake_servos_t *f, uint8_t id)
{
    return (id >= 1U) && (id <= SERVO_BUS_NB_SERVOS) && ((f->branches & SERVO_BUS_BIT(id)) != 0U);
}

static void ecrire(fake_servos_t *f, uint8_t id, uint8_t adresse, const uint8_t *data, size_t n)
{
    if (!branche(f, id))
    {
        return;
    }
    assert(adresse + n <= FAKE_SERVOS_MEMOIRE);
    memcpy(&f->memoire[id - 1U][adresse], data, n);
    f->ecritures_eeprom += (adresse < STS_REG_TORQUE_ENABLE) ? (unsigned)n : 0U;
    if (f->memoire[id - 1U][STS_REG_TORQUE_ENABLE] == 1U)
    {
        memcpy(&f->memoire[id - 1U][STS_REG_PRESENT_POSITION], &f->memoire[id - 1U][STS_REG_GOAL_POSITION], 2U);
    }
}

static void repondre(fake_servos_t *f, uint8_t id, const uint8_t *params, size_t n)
{
    size_t len = 0U;
    if (!branche(f, id))
    {
        return;
    }
    const feetech_status_t s =
        feetech_build(id, f->erreur[id - 1U], params, n, &f->rx[f->rx_len], sizeof f->rx - f->rx_len, &len);
    assert(s == FEETECH_OK);
    (void)s;
    f->rx_len += len;
    f->octets += (unsigned)len;
}

static bool emettre(void *ctx, const uint8_t *d, size_t len)
{
    fake_servos_t *f = ctx;
    f->emissions++;
    f->octets += (unsigned)len;
    if (f->echo)
    {
        memcpy(&f->rx[f->rx_len], d, len);
        f->rx_len += len;
    }
    if (f->perdre > 0U)
    {
        f->perdre--;
        return true;
    }

    /* FF FF ID LEN INSTR PARAMS CHK */
    uint8_t somme = 0U;
    for (size_t i = 2U; i < (len - 1U); i++)
    {
        somme = (uint8_t)(somme + d[i]);
    }
    assert((len >= 6U) && (d[0] == 0xFFU) && (d[1] == 0xFFU) && ((size_t)d[3] + 4U == len));
    assert(d[len - 1U] == (uint8_t)~somme);
    const uint8_t id = d[2];
    const uint8_t *p = &d[5];
    const size_t n = len - 6U;
    switch (d[4])
    {
    case 0x01U: /* PING */
        repondre(f, id, NULL, 0U);
        break;
    case 0x02U: /* READ */
        f->derniere_lecture = id;
        if (branche(f, id))
        {
            repondre(f, id, &f->memoire[id - 1U][p[0]], p[1]);
        }
        break;
    case 0x03U: /* WRITE */
        ecrire(f, id, p[0], &p[1], n - 1U);
        repondre(f, id, NULL, 0U);
        break;
    case 0x82U: /* SYNC_READ */
        assert(id == DIFFUSION);
        for (size_t i = 2U; i < n; i++)
        {
            if (branche(f, p[i]))
            {
                repondre(f, p[i], &f->memoire[p[i] - 1U][p[0]], p[1]);
            }
        }
        break;
    case 0x83U: /* SYNC_WRITE */
        assert(id == DIFFUSION);
        for (size_t i = 2U; i < n; i += (size_t)p[1] + 1U)
        {
            ecrire(f, p[i], p[0], &p[i + 1U], p[1]);
        }
        break;
    default:
        assert(false);
        break;
    }
    return true;
}

static size_t recevoir(void *ctx, uint8_t *buf, size_t len, uint32_t timeout_us)
{
    fake_servos_t *f = ctx;
    (void)timeout_us;
    const size_t dispo = f->rx_len - f->rx_pos;
    const size_t n = (len < dispo) ? len : dispo;
    memcpy(buf, &f->rx[f->rx_pos], n);
    f->rx_pos += n;
    return n;
}

static void vider(void *ctx)
{
    fake_servos_t *f = ctx;
    f->rx_len = 0U;
    f->rx_pos = 0U;
}

void fake_servos_init(fake_servos_t *f)
{
    memset(f, 0, sizeof *f);
    f->branches = SERVO_BUS_ALL_MASK;
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        fake_servos_ecrire_u16(f, id, STS_REG_PRESENT_POSITION, 2048U);
        f->memoire[id - 1U][STS_REG_PRESENT_VOLTAGE] = 74U;
        f->memoire[id - 1U][STS_REG_PRESENT_TEMPERATURE] = 30U;
    }
}

servo_bus_io_t fake_servos_io(fake_servos_t *f)
{
    const servo_bus_io_t io = {emettre, recevoir, vider, f};
    return io;
}

uint16_t fake_servos_u16(const fake_servos_t *f, uint8_t id, uint8_t adresse)
{
    return feetech_get_u16(&f->memoire[id - 1U][adresse]);
}

void fake_servos_ecrire_u16(fake_servos_t *f, uint8_t id, uint8_t adresse, uint16_t valeur)
{
    feetech_put_u16(&f->memoire[id - 1U][adresse], valeur);
}

void fake_servos_redemarrer(fake_servos_t *f, uint8_t id)
{
    f->memoire[id - 1U][STS_REG_TORQUE_ENABLE] = 0U;
    fake_servos_ecrire_u16(f, id, STS_REG_GOAL_POSITION, 0U);
    f->branches = (uint8_t)(f->branches | SERVO_BUS_BIT(id));
}
