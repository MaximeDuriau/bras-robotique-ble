/**
 * @file redemarrage.c
 * @brief Cause du dernier redémarrage. Voir redemarrage.h.
 */
#include "redemarrage.h"

#include <stddef.h>

typedef struct
{
    uint32_t bit;
    uint8_t cause;
    const char *nom;
} ligne_t;

/* Dans l'ordre de priorité. La broche en dernier : un reset interne peut aussi la faire bouger. */
static const ligne_t CAUSES[] = {
    {RED_BIT_ALIMENTATION, RED_ALIMENTATION, "mise sous tension"},
    {RED_BIT_WATCHDOG, RED_WATCHDOG, "watchdog, le programme était bloqué"},
    {RED_BIT_PLANTAGE, RED_PLANTAGE, "plantage du processeur"},
    {RED_BIT_LOGICIEL, RED_LOGICIEL, "logiciel"},
    {RED_BIT_BROCHE, RED_BROCHE, "bouton reset"},
};

#define NB (sizeof CAUSES / sizeof CAUSES[0])

uint8_t red_cause(uint32_t csr)
{
    for (size_t i = 0U; i < NB; i++)
    {
        if ((csr & CAUSES[i].bit) != 0U)
        {
            return CAUSES[i].cause;
        }
    }
    return RED_INCONNUE;
}

const char *red_nom(uint8_t cause)
{
    for (size_t i = 0U; i < NB; i++)
    {
        if (CAUSES[i].cause == cause)
        {
            return CAUSES[i].nom;
        }
    }
    return "inconnue";
}
