/**
 * @file bras_simule.c
 * @brief Faux bras. Voir bras_simule.h.
 */
#include "bras_simule.h"

#include <stddef.h>
#include <string.h>

/* À recopier dans tools/web-dashboard/config.js : l'interface vérifie avant d'envoyer. */
static const butees_t BUTEES = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const int16_t REPOS[CMD_NB_ARTICULATIONS] = {0, 700, -1300, 600, 0};
/* 60 °/s, 200 °/s², 80 mm/s, écart 10°, charge 80 %, 55 °C, pince 50 % */
static const msg_params_t PARAMS = {600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};

void bras_config(disp_config_t *config)
{
    if (config == NULL)
    {
        return;
    }
    (void)memset(config, 0, sizeof *config);
    config->geo = &CINE_GEOMETRIE_SO101;
    config->butees = &BUTEES;
    (void)memcpy(config->repos, REPOS, sizeof config->repos);
    config->params = PARAMS;
    config->info.version_mineure = 1U;
    config->info.servos_detectes = 0x3FU;
    config->info.tension_servos = BRAS_TENSION_MV;
}

void bras_init(bras_simule_t *bras)
{
    if (bras == NULL)
    {
        return;
    }
    (void)memcpy(bras->angles, REPOS, sizeof bras->angles);
    bras->pince = 0;
    bras->bloque = false;
}

void bras_lire(const bras_simule_t *bras, cmd_mesures_t *mesures)
{
    if ((bras == NULL) || (mesures == NULL))
    {
        return;
    }
    (void)memcpy(mesures->angles, bras->angles, sizeof mesures->angles);
    mesures->pince = bras->pince;
}

/* Position suivante : vers la consigne, d'au plus `pas`. */
static int16_t vers(int16_t position, int16_t consigne, int32_t pas)
{
    const int32_t reste = (int32_t)consigne - position;
    if (reste > pas)
    {
        return (int16_t)(position + pas);
    }
    if (reste < -pas)
    {
        return (int16_t)(position - pas);
    }
    return consigne;
}

void bras_appliquer(bras_simule_t *bras, const cmd_sortie_t *sortie)
{
    if ((bras == NULL) || (sortie == NULL) || !sortie->couple || bras->bloque)
    {
        return;
    }
    for (uint8_t j = 0U; j < CMD_NB_ARTICULATIONS; j++)
    {
        bras->angles[j] = vers(bras->angles[j], sortie->angles[j], BRAS_PAS_MAX);
    }
    bras->pince = vers(bras->pince, sortie->pince, BRAS_PAS_PINCE_MAX);
}

void bras_diagnostic(const bras_simule_t *bras, sup_mesures_t *mesures)
{
    if ((bras == NULL) || (mesures == NULL))
    {
        return;
    }
    (void)memset(mesures->charge, BRAS_CHARGE, sizeof mesures->charge);
    (void)memset(mesures->temperature, BRAS_TEMPERATURE, sizeof mesures->temperature);
    mesures->tension_mv = BRAS_TENSION_MV;
    mesures->servos_muets = 0U;
    mesures->servos_en_erreur = 0U;
}
