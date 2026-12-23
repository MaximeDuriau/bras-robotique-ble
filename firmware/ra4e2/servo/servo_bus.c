/**
 * @file servo_bus.c
 * @brief Transactions sur le bus des servos Feetech (doc 07 § 7).
 */
#include "servo_bus.h"

#include <string.h>

/* FF FF ID LEN : assez pour connaître la longueur du reste de la réponse. */
#define EN_TETE_LEN 4U

/* Résultat de la lecture d'une réponse. */
typedef enum
{
    RECU_OK,
    RECU_RIEN,     /* aucun octet avant le délai maximal */
    RECU_INVALIDE, /* trame lue en entier mais fausse : on reste calé sur la suivante */
    RECU_PERDU     /* impossible de savoir où commence la trame suivante : tout est jeté */
} reception_t;

/* ------------------------------------------------------------------------- */
/* Outils internes                                                           */
/* ------------------------------------------------------------------------- */

static bool id_valide(uint8_t id)
{
    return (id >= 1U) && (id <= SERVO_BUS_NB_SERVOS);
}

static bool longueur_valide(uint8_t len)
{
    return (len >= 1U) && (len <= SERVO_BUS_MAX_DATA);
}

static void noter_echec(servo_bus_t *bus, uint8_t id, bool silence)
{
    servo_bus_stats_t *s = &bus->stats[id - 1U];

    if (silence)
    {
        s->timeouts++;
    }
    else
    {
        s->frame_errors++;
    }
    if (s->consecutive_failures < UINT8_MAX)
    {
        s->consecutive_failures++;
    }
}

static void noter_reponse(servo_bus_t *bus, uint8_t id, uint8_t erreur)
{
    servo_bus_stats_t *s = &bus->stats[id - 1U];

    s->responses++;
    s->consecutive_failures = 0U;
    s->last_error = erreur;
}

/* Liste des servos présents, dans l'ordre des ID. Rend leur nombre. */
static size_t lister_presents(const servo_bus_t *bus, uint8_t ids[SERVO_BUS_NB_SERVOS])
{
    size_t n = 0U;

    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if ((bus->cfg.present_mask & SERVO_BUS_BIT(id)) != 0U)
        {
            ids[n++] = id;
        }
    }
    return n;
}

/* Les trames construites ici tiennent toujours dans bus->tx : un échec serait un bug. */
static servo_bus_status_t trame_construite(feetech_status_t statut)
{
    return (statut == FEETECH_OK) ? SERVO_BUS_OK : SERVO_BUS_ERR_ARG;
}

/* Jette les vieux octets, émet bus->tx[0..len) et relit l'écho si la ligne le renvoie. */
static servo_bus_status_t emettre(servo_bus_t *bus, size_t len)
{
    const servo_bus_io_t *io = &bus->cfg.io;

    io->flush(io->ctx);
    if (!io->send(io->ctx, bus->tx, len))
    {
        bus->tx_errors++;
        return SERVO_BUS_ERR_TX;
    }
    if (bus->cfg.echo)
    {
        const size_t n = io->receive(io->ctx, bus->rx, len, bus->cfg.timeout_us);
        if ((n != len) || (memcmp(bus->rx, bus->tx, len) != 0))
        {
            bus->tx_errors++;
            io->flush(io->ctx);
            return SERVO_BUS_ERR_ECHO;
        }
    }
    return SERVO_BUS_OK;
}

static reception_t perdre(servo_bus_t *bus)
{
    bus->cfg.io.flush(bus->cfg.io.ctx);
    return RECU_PERDU;
}

/*
 * Lit une réponse de n_params paramètres : d'abord l'en-tête, qui donne la
 * longueur, puis le reste. rep->params pointe dans bus->rx.
 */
static reception_t recevoir(servo_bus_t *bus, size_t n_params, feetech_response_t *rep)
{
    const servo_bus_io_t *io = &bus->cfg.io;
    size_t lus = 0U;

    const size_t n = io->receive(io->ctx, bus->rx, EN_TETE_LEN, bus->cfg.timeout_us);
    if (n == 0U)
    {
        return RECU_RIEN;
    }
    /* Avec l'en-tête seul, une trame bien partie est forcément « incomplète ». */
    if ((n < EN_TETE_LEN) ||
        (feetech_parse_response(bus->rx, EN_TETE_LEN, rep, &lus) != FEETECH_ERR_INCOMPLETE) ||
        ((size_t)bus->rx[3] != (n_params + 2U)))
    {
        return perdre(bus);
    }

    const size_t reste = n_params + 2U; /* ERREUR, paramètres, CHK */
    if (io->receive(io->ctx, &bus->rx[EN_TETE_LEN], reste, bus->cfg.timeout_us) < reste)
    {
        return perdre(bus);
    }
    if (feetech_parse_response(bus->rx, EN_TETE_LEN + reste, rep, &lus) != FEETECH_OK)
    {
        return RECU_INVALIDE; /* seule la somme de contrôle peut encore être fausse */
    }
    return RECU_OK;
}

/* Émission d'une instruction à un servo et lecture de sa réponse. */
static servo_bus_status_t transaction(servo_bus_t *bus, uint8_t id, size_t trame_len, uint8_t n_params, uint8_t *out)
{
    const servo_bus_status_t emission = emettre(bus, trame_len);
    if (emission != SERVO_BUS_OK)
    {
        noter_echec(bus, id, true);
        return emission;
    }

    feetech_response_t rep;
    const reception_t recu = recevoir(bus, n_params, &rep);
    if (recu == RECU_RIEN)
    {
        noter_echec(bus, id, true);
        return SERVO_BUS_ERR_TIMEOUT;
    }
    if ((recu != RECU_OK) || (rep.id != id))
    {
        noter_echec(bus, id, false);
        return SERVO_BUS_ERR_FRAME;
    }

    if (n_params > 0U)
    {
        memcpy(out, rep.params, n_params);
    }
    noter_reponse(bus, id, rep.error);
    return (rep.error == 0U) ? SERVO_BUS_OK : SERVO_BUS_ERR_SERVO;
}

/* ------------------------------------------------------------------------- */
/* API                                                                       */
/* ------------------------------------------------------------------------- */

servo_bus_status_t servo_bus_init(servo_bus_t *bus, const servo_bus_config_t *cfg)
{
    if ((bus == NULL) || (cfg == NULL) || (cfg->io.send == NULL) || (cfg->io.receive == NULL) ||
        (cfg->io.flush == NULL) || ((cfg->present_mask & (uint8_t)~SERVO_BUS_ALL_MASK) != 0U))
    {
        return SERVO_BUS_ERR_ARG;
    }

    memset(bus, 0, sizeof *bus);
    bus->cfg = *cfg;
    return SERVO_BUS_OK;
}

servo_bus_status_t servo_bus_ping(servo_bus_t *bus, uint8_t id)
{
    size_t len = 0U;

    if ((bus == NULL) || !id_valide(id))
    {
        return SERVO_BUS_ERR_ARG;
    }
    if (trame_construite(feetech_build_ping(id, bus->tx, sizeof bus->tx, &len)) != SERVO_BUS_OK)
    {
        return SERVO_BUS_ERR_ARG;
    }
    return transaction(bus, id, len, 0U, NULL);
}

servo_bus_status_t servo_bus_read(servo_bus_t *bus, uint8_t id, uint8_t addr, uint8_t len, uint8_t *out)
{
    size_t trame_len = 0U;

    if ((bus == NULL) || !id_valide(id) || !longueur_valide(len) || (out == NULL))
    {
        return SERVO_BUS_ERR_ARG;
    }
    if (trame_construite(feetech_build_read(id, addr, len, bus->tx, sizeof bus->tx, &trame_len)) != SERVO_BUS_OK)
    {
        return SERVO_BUS_ERR_ARG;
    }
    return transaction(bus, id, trame_len, len, out);
}

servo_bus_status_t servo_bus_write(servo_bus_t *bus, uint8_t id, uint8_t addr, const uint8_t *data, uint8_t len)
{
    size_t trame_len = 0U;

    if ((bus == NULL) || !id_valide(id) || !longueur_valide(len) || (data == NULL))
    {
        return SERVO_BUS_ERR_ARG;
    }
    if (trame_construite(feetech_build_write(id, addr, data, len, bus->tx, sizeof bus->tx, &trame_len)) !=
        SERVO_BUS_OK)
    {
        return SERVO_BUS_ERR_ARG;
    }
    return transaction(bus, id, trame_len, 0U, NULL); /* l'acquittement n'a pas de paramètre */
}

servo_bus_status_t servo_bus_sync_write(servo_bus_t *bus, uint8_t addr, uint8_t len, const uint8_t *data)
{
    uint8_t ids[SERVO_BUS_NB_SERVOS];
    uint8_t blocs[SERVO_BUS_NB_SERVOS * SERVO_BUS_MAX_DATA];
    size_t trame_len = 0U;

    if ((bus == NULL) || !longueur_valide(len) || (data == NULL))
    {
        return SERVO_BUS_ERR_ARG;
    }

    const size_t n = lister_presents(bus, ids);
    if (n == 0U)
    {
        return SERVO_BUS_OK;
    }
    for (size_t i = 0U; i < n; i++)
    {
        memcpy(&blocs[i * len], &data[(size_t)(ids[i] - 1U) * len], len);
    }
    if (trame_construite(feetech_build_sync_write(addr, len, ids, blocs, n, bus->tx, sizeof bus->tx, &trame_len)) !=
        SERVO_BUS_OK)
    {
        return SERVO_BUS_ERR_ARG;
    }
    return emettre(bus, trame_len); /* aucun servo ne répond à un SYNC_WRITE */
}

servo_bus_status_t servo_bus_sync_read(servo_bus_t *bus, uint8_t addr, uint8_t len, uint8_t *out, uint8_t *ok_mask)
{
    uint8_t ids[SERVO_BUS_NB_SERVOS];
    size_t trame_len = 0U;

    if (ok_mask == NULL)
    {
        return SERVO_BUS_ERR_ARG;
    }
    *ok_mask = 0U;
    if ((bus == NULL) || !longueur_valide(len) || (out == NULL))
    {
        return SERVO_BUS_ERR_ARG;
    }

    const size_t n = lister_presents(bus, ids);
    if (n == 0U)
    {
        return SERVO_BUS_OK;
    }
    if (trame_construite(feetech_build_sync_read(addr, len, ids, n, bus->tx, sizeof bus->tx, &trame_len)) !=
        SERVO_BUS_OK)
    {
        return SERVO_BUS_ERR_ARG;
    }

    const servo_bus_status_t emission = emettre(bus, trame_len);
    if (emission != SERVO_BUS_OK)
    {
        for (size_t i = 0U; i < n; i++)
        {
            noter_echec(bus, ids[i], true);
        }
        return emission;
    }

    /* Les servos répondent dans l'ordre de la liste ; k est le prochain attendu. */
    bool erreur_servo = false;
    size_t k = 0U;
    while (k < n)
    {
        feetech_response_t rep;
        const reception_t recu = recevoir(bus, len, &rep);
        if (recu != RECU_OK)
        {
            noter_echec(bus, ids[k], recu == RECU_RIEN);
            k++;
            continue;
        }

        size_t j = k;
        while ((j < n) && (ids[j] != rep.id))
        {
            j++;
        }
        if (j == n)
        {
            /* ID qui n'est pas (ou plus) attendu : la trame ne compte pour personne. */
            noter_echec(bus, ids[k], false);
            k++;
            continue;
        }

        /* Les servos sautés n'ont pas répondu à leur tour. */
        for (; k < j; k++)
        {
            noter_echec(bus, ids[k], true);
        }
        memcpy(&out[(size_t)(rep.id - 1U) * len], rep.params, len);
        noter_reponse(bus, rep.id, rep.error);
        *ok_mask = (uint8_t)(*ok_mask | SERVO_BUS_BIT(rep.id));
        erreur_servo = erreur_servo || (rep.error != 0U);
        k = j + 1U;
    }

    if (*ok_mask != bus->cfg.present_mask)
    {
        return SERVO_BUS_ERR_MISSING;
    }
    return erreur_servo ? SERVO_BUS_ERR_SERVO : SERVO_BUS_OK;
}

servo_bus_status_t servo_bus_detect(servo_bus_t *bus, uint8_t *found_mask)
{
    if ((bus == NULL) || (found_mask == NULL))
    {
        return SERVO_BUS_ERR_ARG;
    }

    *found_mask = 0U;
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        const servo_bus_status_t statut = servo_bus_ping(bus, id);
        if ((statut == SERVO_BUS_OK) || (statut == SERVO_BUS_ERR_SERVO))
        {
            *found_mask = (uint8_t)(*found_mask | SERVO_BUS_BIT(id));
        }
    }

    const uint8_t presents = bus->cfg.present_mask;
    return ((*found_mask & presents) == presents) ? SERVO_BUS_OK : SERVO_BUS_ERR_MISSING;
}

servo_bus_status_t servo_bus_detect_echo(servo_bus_t *bus)
{
    size_t len = 0U;

    if ((bus == NULL) || (trame_construite(feetech_build_ping(1U, bus->tx, sizeof bus->tx, &len)) != SERVO_BUS_OK))
    {
        return SERVO_BUS_ERR_ARG;
    }

    const servo_bus_io_t *io = &bus->cfg.io;
    io->flush(io->ctx);
    if (!io->send(io->ctx, bus->tx, len))
    {
        bus->tx_errors++;
        return SERVO_BUS_ERR_TX;
    }
    const size_t n = io->receive(io->ctx, bus->rx, len, bus->cfg.timeout_us);
    bus->cfg.echo = (n == len) && (memcmp(bus->rx, bus->tx, len) == 0);
    if (bus->cfg.echo)
    {
        /* La réponse du servo 1, de même longueur, ne doit pas tomber dans la prochaine émission. */
        (void)io->receive(io->ctx, bus->rx, len, bus->cfg.timeout_us);
    }
    return SERVO_BUS_OK;
}

uint32_t servo_bus_loopback(servo_bus_t *bus, uint32_t n_frames)
{
    uint32_t intactes = 0U;

    if (bus == NULL)
    {
        return 0U;
    }
    const servo_bus_io_t *io = &bus->cfg.io;
    for (uint32_t k = 0U; k < n_frames; k++)
    {
        for (size_t i = 0U; i < SERVO_BUS_LOOPBACK_LEN; i++)
        {
            /* 37 est impair : toutes les valeurs passent, et chaque trame diffère de la précédente. */
            bus->tx[i] = (uint8_t)((((uint32_t)i * 37U) + k) & 0xFFU);
        }
        io->flush(io->ctx);
        if (!io->send(io->ctx, bus->tx, SERVO_BUS_LOOPBACK_LEN))
        {
            bus->tx_errors++;
            continue;
        }
        const size_t n = io->receive(io->ctx, bus->rx, SERVO_BUS_LOOPBACK_LEN, bus->cfg.timeout_us);
        if ((n == SERVO_BUS_LOOPBACK_LEN) && (memcmp(bus->rx, bus->tx, SERVO_BUS_LOOPBACK_LEN) == 0))
        {
            intactes++;
        }
    }
    return intactes;
}

const servo_bus_stats_t *servo_bus_stats(const servo_bus_t *bus, uint8_t id)
{
    if ((bus == NULL) || !id_valide(id))
    {
        return NULL;
    }
    return &bus->stats[id - 1U];
}

uint8_t servo_bus_mute_mask(const servo_bus_t *bus)
{
    uint8_t masque = 0U;

    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if (bus->stats[id - 1U].consecutive_failures >= SERVO_BUS_MUTE_THRESHOLD)
        {
            masque = (uint8_t)(masque | SERVO_BUS_BIT(id));
        }
    }
    return (uint8_t)(masque & bus->cfg.present_mask);
}

uint8_t servo_bus_servo_error_mask(const servo_bus_t *bus)
{
    uint8_t masque = 0U;

    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if (bus->stats[id - 1U].last_error != 0U)
        {
            masque = (uint8_t)(masque | SERVO_BUS_BIT(id));
        }
    }
    return (uint8_t)(masque & bus->cfg.present_mask);
}

void servo_bus_reset_faults(servo_bus_t *bus)
{
    for (size_t i = 0U; i < SERVO_BUS_NB_SERVOS; i++)
    {
        bus->stats[i].consecutive_failures = 0U;
        bus->stats[i].last_error = 0U;
    }
}
