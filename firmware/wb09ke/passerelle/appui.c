/**
 * @file appui.c
 * @brief Durée des appuis sur un bouton. Voir appui.h.
 */
#include "appui.h"

#include <stddef.h>

apu_type_t apu_cycle(appui_t *a, bool lu, uint32_t maintenant_ms)
{
    if (a == NULL)
    {
        return APU_RIEN;
    }
    if (lu != a->brut)
    {
        a->brut = lu;
        a->t_change = maintenant_ms;
    }
    if ((a->brut != a->appuye) && ((maintenant_ms - a->t_change) >= APU_REBOND_MS))
    {
        a->appuye = a->brut;
        if (a->appuye)
        {
            a->t_appui = a->t_change;
            a->rendu = (uint8_t)APU_RIEN;
        }
        else if (a->rendu == (uint8_t)APU_RIEN)
        {
            return APU_COURT;
        }
        else
        {
            /* fin d'un appui long, déjà rendu */
        }
    }
    if (!a->appuye || !a->brut)
    {
        return APU_RIEN;
    }
    const uint32_t duree = maintenant_ms - a->t_appui;
    if ((a->rendu == (uint8_t)APU_RIEN) && (duree >= APU_LONG_MS))
    {
        a->rendu = (uint8_t)APU_LONG;
        return APU_LONG;
    }
    if ((a->rendu == (uint8_t)APU_LONG) && (duree >= APU_TRES_LONG_MS))
    {
        a->rendu = (uint8_t)APU_TRES_LONG;
        return APU_TRES_LONG;
    }
    return APU_RIEN;
}
