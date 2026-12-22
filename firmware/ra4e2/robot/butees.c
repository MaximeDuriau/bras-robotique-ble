/**
 * @file butees.c
 * @brief Butées logicielles (EF-04). Voir butees.h.
 */
#include "butees.h"

#include <stddef.h>

bool butees_valides(const butees_t *butees)
{
    if (butees == NULL)
    {
        return false;
    }
    for (uint32_t i = 0U; i < BUTEES_NB_ARTICULATIONS; i++)
    {
        if ((butees->min[i] < BUTEES_ANGLE_MIN) || (butees->max[i] > BUTEES_ANGLE_MAX) ||
            (butees->min[i] >= butees->max[i]))
        {
            return false;
        }
    }
    return true;
}

bool butees_respectees(const butees_t *butees, const int16_t angles[BUTEES_NB_ARTICULATIONS])
{
    if ((angles == NULL) || !butees_valides(butees))
    {
        return false;
    }
    for (uint32_t i = 0U; i < BUTEES_NB_ARTICULATIONS; i++)
    {
        if ((angles[i] < butees->min[i]) || (angles[i] > butees->max[i]))
        {
            return false;
        }
    }
    return true;
}
