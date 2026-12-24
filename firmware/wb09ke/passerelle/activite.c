/**
 * @file activite.c
 * @brief Part du temps où le processeur est éveillé. Voir activite.h.
 */
#include "activite.h"

#include <stddef.h>

#define TOUT 1000U

void act_init(activite_t *a, uint32_t maintenant_ms)
{
    if (a != NULL)
    {
        a->dormi = 0U;
        a->t_debut = maintenant_ms;
    }
}

uint32_t act_ecoules(uint32_t avant, uint32_t apres, uint32_t periode)
{
    return (avant >= apres) ? (avant - apres) : (avant + (periode - apres));
}

void act_dormi(activite_t *a, uint32_t cycles)
{
    if (a != NULL)
    {
        a->dormi += cycles;
    }
}

uint16_t act_eveille(activite_t *a, uint32_t maintenant_ms, uint32_t cycles_par_ms)
{
    if (a == NULL)
    {
        return TOUT;
    }
    const uint64_t total = (uint64_t)(maintenant_ms - a->t_debut) * cycles_par_ms;
    /* L'horloge en ms est arrondie : le sommeil peut dépasser un peu le total. */
    const uint64_t dormi = (a->dormi < total) ? a->dormi : total;
    uint16_t part = TOUT;
    if (total > 0U)
    {
        part = (uint16_t)(((total - dormi) * TOUT) / total);
    }
    act_init(a, maintenant_ms);
    return part;
}
