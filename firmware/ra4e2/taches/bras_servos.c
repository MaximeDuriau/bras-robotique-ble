/**
 * @file bras_servos.c
 * @brief Le vrai bras. Voir bras_servos.h.
 */
#include "bras_servos.h"

#include <stddef.h>
#include <string.h>

#include "feetech_frame.h"
#include "sts3215_registres.h"

/* Goal_Position, Goal_Time, Goal_Velocity, Torque_Limit : 4 mots qui se suivent. */
#define CONSIGNE_LEN 8U
#define CONSIGNE_LIMITE 6U /* place de Torque_Limit dans le bloc */

/* Torque_Enable, Acceleration ; pour allumer, Goal_Position en plus. */
#define COUPLE_LEN 2U
#define ALLUMAGE_LEN 4U

/* Charge : 0 à 1000 (0,1 %) et un bit de signe au-dessus (à confirmer, doc 07 § 3). */
#define CHARGE_MASQUE 0x03FFU

/* Places dans le bloc de diagnostic, qui commence à Present_Load. */
#define DIAG_TENSION     (STS_REG_PRESENT_VOLTAGE - STS_DIAGNOSTIC_ADDR)
#define DIAG_TEMPERATURE (STS_REG_PRESENT_TEMPERATURE - STS_DIAGNOSTIC_ADDR)

#define ESSAIS_LECTURE 3U

static bool present(const bras_servos_t *b, uint8_t id)
{
    return (b->config.presents & SERVO_BUS_BIT(id)) != 0U;
}

/* Le couple reste coupé partout. Accélération à 0 : la RA4E2 fait la trajectoire. */
static void couper(bras_servos_t *b)
{
    static const uint8_t ZEROS[SERVO_BUS_NB_SERVOS * COUPLE_LEN] = {0U};
    (void)servo_bus_sync_write(&b->bus, STS_REG_TORQUE_ENABLE, COUPLE_LEN, ZEROS);
    b->couple = 0U;
}

static bool vers_unites(const bras_servos_t *b, uint8_t id, uint16_t pas, int16_t *valeur)
{
    return (id == BSV_ID_PINCE) ? servo_conv_pas_vers_pince(pas, &b->config.pince, valeur)
                                : servo_conv_pas_vers_angle(pas, b->config.sens[id - 1U], valeur);
}

static bool vers_pas(const bras_servos_t *b, uint8_t id, const cmd_sortie_t *sortie, uint16_t *pas)
{
    return (id == BSV_ID_PINCE) ? servo_conv_pince_vers_pas(sortie->pince, &b->config.pince, pas)
                                : servo_conv_angle_vers_pas(sortie->angles[id - 1U], b->config.sens[id - 1U], pas);
}

static void retenir_position(bras_servos_t *b, uint8_t id, int16_t valeur)
{
    if (id == BSV_ID_PINCE)
    {
        b->positions.pince = valeur;
    }
    else
    {
        b->positions.angles[id - 1U] = valeur;
    }
}

bool bsv_demarrer(bras_servos_t *b, const bsv_config_t *config, uint8_t *trouves)
{
    if ((b == NULL) || (config == NULL) || (trouves == NULL))
    {
        return false;
    }
    *trouves = 0U;
    (void)memset(b, 0, sizeof *b);
    const servo_bus_config_t bus = {config->io, config->delai_us, false, config->presents};
    if (servo_bus_init(&b->bus, &bus) != SERVO_BUS_OK)
    {
        return false;
    }
    b->config = *config;
    (void)memcpy(b->positions.angles, config->repos, sizeof b->positions.angles);

    couper(b); /* avant tout : le bras a pu garder son couple pendant un redémarrage de la carte */
    (void)servo_bus_detect_echo(&b->bus);
    couper(b); /* la première trame a pu se perdre, et l'écho est connu maintenant */

    const bool tous = (servo_bus_detect(&b->bus, trouves) == SERVO_BUS_OK);
    cmd_mesures_t mesures;
    for (uint8_t i = 0U; (i < ESSAIS_LECTURE) && (b->lus != config->presents); i++)
    {
        bsv_lire(b, &mesures);
    }
    return tous;
}

void bsv_lire(bras_servos_t *b, cmd_mesures_t *mesures)
{
    if ((b == NULL) || (mesures == NULL))
    {
        return;
    }
    uint8_t donnees[SERVO_BUS_NB_SERVOS * 2U];
    uint8_t ok = 0U;
    (void)servo_bus_sync_read(&b->bus, STS_REG_PRESENT_POSITION, 2U, donnees, &ok);
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if ((ok & SERVO_BUS_BIT(id)) == 0U)
        {
            continue; /* servo_bus compte l'échec ; au troisième, SERVO_MUET */
        }
        const uint16_t pas = feetech_get_u16(&donnees[(id - 1U) * 2U]);
        int16_t valeur;
        if (!vers_unites(b, id, pas, &valeur))
        {
            b->hors_plage++;
            continue;
        }
        retenir_position(b, id, valeur);
        b->pas[id - 1U] = pas;
        b->lus = (uint8_t)(b->lus | SERVO_BUS_BIT(id));
    }
    *mesures = b->positions;
}

/* Consignes et limites. Un servo sans couple confirmé suit sa propre position. */
static bool ecrire_consignes(bras_servos_t *b, const cmd_sortie_t *sortie)
{
    uint8_t blocs[SERVO_BUS_NB_SERVOS * CONSIGNE_LEN] = {0U}; /* durée et vitesse à 0 : pas de rampe interne */
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if (!present(b, id))
        {
            continue;
        }
        uint8_t *bloc = &blocs[(id - 1U) * CONSIGNE_LEN];
        uint16_t pas = b->pas[id - 1U];
        if (((b->couple & SERVO_BUS_BIT(id)) != 0U) && !vers_pas(b, id, sortie, &pas))
        {
            b->hors_plage++;
            pas = b->pas[id - 1U];
        }
        const uint8_t limite = (id == BSV_ID_PINCE) ? sortie->couple_max_pince : sortie->couple_max;
        feetech_put_u16(bloc, pas);
        feetech_put_u16(&bloc[CONSIGNE_LIMITE], (uint16_t)((uint16_t)limite * 10U)); /* % -> 0,1 % */
    }
    return servo_bus_sync_write(&b->bus, STS_REG_GOAL_POSITION, CONSIGNE_LEN, blocs) == SERVO_BUS_OK;
}

/*
 * Allume les servos qui ne le sont pas encore, un par un, avec acquittement. La position mesurée est
 * dans la même trame : le SYNC_WRITE des consignes a pu se perdre, et le servo sauterait vers une
 * vieille consigne.
 */
static void allumer(bras_servos_t *b)
{
    if ((b->essais == 0U) || (b->couple == b->config.presents))
    {
        return;
    }
    b->essais--;
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if (!present(b, id) || ((b->couple & SERVO_BUS_BIT(id)) != 0U))
        {
            continue;
        }
        uint8_t bloc[ALLUMAGE_LEN] = {1U, 0U};
        feetech_put_u16(&bloc[COUPLE_LEN], b->pas[id - 1U]);
        const servo_bus_status_t s = servo_bus_write(&b->bus, id, STS_REG_TORQUE_ENABLE, bloc, ALLUMAGE_LEN);
        if ((s == SERVO_BUS_OK) || (s == SERVO_BUS_ERR_SERVO)) /* une erreur du servo devient ERREUR_SERVO */
        {
            b->couple = (uint8_t)(b->couple | SERVO_BUS_BIT(id));
        }
    }
}

/* Les servos absents (banc) « suivent » parfaitement : aucun écart de suivi. */
static void suivre_absents(bras_servos_t *b, const cmd_sortie_t *sortie)
{
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if (!present(b, id))
        {
            retenir_position(b, id, (id == BSV_ID_PINCE) ? sortie->pince : sortie->angles[id - 1U]);
        }
    }
}

void bsv_appliquer(bras_servos_t *b, const cmd_sortie_t *sortie)
{
    if ((b == NULL) || (sortie == NULL))
    {
        return;
    }
    suivre_absents(b, sortie);
    if (sortie->couple && !b->couple_demande)
    {
        b->couple_permis = bsv_pret(b);
        b->essais = BSV_ESSAIS_COUPLE;
    }
    b->couple_demande = sortie->couple;

    if (!sortie->couple || !b->couple_permis)
    {
        couper(b);
        return;
    }
    const uint8_t muets = servo_bus_mute_mask(&b->bus);
    if (muets != 0U)
    {
        b->couple = (uint8_t)(b->couple & (uint8_t)~muets);
        b->essais = 0U; /* plus d'allumage automatique */
    }
    if (ecrire_consignes(b, sortie))
    {
        allumer(b);
    }
}

void bsv_diagnostiquer(bras_servos_t *b)
{
    if ((b == NULL) || (b->config.presents == 0U))
    {
        return;
    }
    do
    {
        b->dernier_diag = (uint8_t)((b->dernier_diag % SERVO_BUS_NB_SERVOS) + 1U);
    } while (!present(b, b->dernier_diag));

    const uint8_t id = b->dernier_diag;
    uint8_t d[STS_DIAGNOSTIC_LEN];
    const servo_bus_status_t s = servo_bus_read(&b->bus, id, STS_DIAGNOSTIC_ADDR, STS_DIAGNOSTIC_LEN, d);
    if ((s != SERVO_BUS_OK) && (s != SERVO_BUS_ERR_SERVO))
    {
        return;
    }
    b->charge[id - 1U] = (uint8_t)((feetech_get_u16(d) & CHARGE_MASQUE) / 10U);
    b->tension_mv[id - 1U] = (uint16_t)((uint16_t)d[DIAG_TENSION] * 100U);
    b->temperature[id - 1U] = d[DIAG_TEMPERATURE];
}

void bsv_diagnostic(const bras_servos_t *b, sup_mesures_t *mesures)
{
    if ((b == NULL) || (mesures == NULL))
    {
        return;
    }
    (void)memcpy(mesures->charge, b->charge, sizeof mesures->charge);
    (void)memcpy(mesures->temperature, b->temperature, sizeof mesures->temperature);
    const uint8_t muets = servo_bus_mute_mask(&b->bus);
    uint16_t tension = 0U;
    for (uint8_t i = 0U; i < SERVO_BUS_NB_SERVOS; i++)
    {
        const bool muet = (muets & (1U << i)) != 0U; /* sa dernière tension ne vaut plus rien */
        if (!muet && (b->tension_mv[i] != 0U) && ((tension == 0U) || (b->tension_mv[i] < tension)))
        {
            tension = b->tension_mv[i];
        }
    }
    mesures->tension_mv = tension;
    mesures->servos_muets = muets;
    mesures->servos_en_erreur = servo_bus_servo_error_mask(&b->bus);
}

bool bsv_repondent(const bras_servos_t *b)
{
    if (b == NULL)
    {
        return false;
    }
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        const servo_bus_stats_t *s = &b->bus.stats[id - 1U];
        if (present(b, id) && (s->responses > 0U) && (s->consecutive_failures == 0U))
        {
            return true;
        }
    }
    return false;
}

bool bsv_pret(const bras_servos_t *b)
{
    return (b != NULL) && b->config.calibre && (b->config.presents != 0U) && (b->lus == b->config.presents) &&
           (servo_bus_mute_mask(&b->bus) == 0U);
}
