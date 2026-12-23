/**
 * @file tension.c
 * @brief Tension de l'alimentation des servos. Voir tension.h.
 */
#include "tension.h"

#include <stddef.h>
#include <string.h>

#include "defauts.h"

uint16_t tension_convertir(uint16_t brut)
{
    const uint32_t b = (brut > TENSION_BRUT_MAX) ? TENSION_BRUT_MAX : brut;
    return (uint16_t)(((b * TENSION_PLEINE_MV) + (TENSION_BRUT_MAX / 2U)) / TENSION_BRUT_MAX);
}

void tension_init(tension_t *t)
{
    if (t != NULL)
    {
        (void)memset(t, 0, sizeof *t);
    }
}

void tension_ajouter(tension_t *t, uint16_t brut)
{
    if (t == NULL)
    {
        return;
    }
    if (t->echecs >= TENSION_ECHECS_MAX)
    {
        t->n = 0U; /* l'ADC revient : les vieilles mesures ne valent plus rien */
        t->place = 0U;
    }
    t->echecs = 0U;
    t->mv[t->place] = tension_convertir(brut);
    t->place = (uint8_t)((t->place + 1U) % TENSION_NB);
    if (t->n < TENSION_NB)
    {
        t->n++;
    }
}

void tension_echec(tension_t *t)
{
    if (t == NULL)
    {
        return;
    }
    t->echecs_total++;
    if (t->echecs < TENSION_ECHECS_MAX)
    {
        t->echecs++;
    }
}

static uint16_t petit(uint16_t a, uint16_t b)
{
    return (a < b) ? a : b;
}

static uint16_t grand(uint16_t a, uint16_t b)
{
    return (a > b) ? a : b;
}

uint16_t tension_filtree(const tension_t *t)
{
    if ((t == NULL) || (t->n == 0U) || (t->echecs >= TENSION_ECHECS_MAX))
    {
        return 0U;
    }
    if (t->n < TENSION_NB)
    {
        return t->mv[t->n - 1U]; /* pas encore de médiane : la dernière */
    }
    return grand(petit(t->mv[0], t->mv[1]), petit(grand(t->mv[0], t->mv[1]), t->mv[2]));
}

uint16_t tension_recouper(uint16_t mesuree, uint16_t servos_mv, bool repondent)
{
    if (!repondent)
    {
        return mesuree;
    }
    const uint16_t basse = (servos_mv == 0U) ? mesuree : petit(mesuree, servos_mv);
    return grand(basse, DEFAUTS_TENSION_AU_MV);
}
