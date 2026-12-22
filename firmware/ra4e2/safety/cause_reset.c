/**
 * @file cause_reset.c
 * @brief Cause du dernier redémarrage. Voir cause_reset.h.
 */
#include "cause_reset.h"

#define RSTSR0_PORF   0x01U
#define RSTSR1_IWDTRF 0x0001U
#define RSTSR1_WDTRF  0x0002U
#define RSTSR1_SWRF   0x0004U
#define RSTSR2_CWSF   0x01U

uint8_t cause_reset(uint8_t rstsr0, uint16_t rstsr1, uint8_t rstsr2)
{
    if ((rstsr0 & RSTSR0_PORF) != 0U)
    {
        return CAUSE_ALIMENTATION;
    }
    if ((rstsr1 & (RSTSR1_IWDTRF | RSTSR1_WDTRF)) != 0U)
    {
        return CAUSE_WATCHDOG;
    }
    if ((rstsr1 & RSTSR1_SWRF) != 0U)
    {
        return CAUSE_LOGICIEL;
    }
    /* La broche reset ne lève aucun bit : on la reconnaît par élimination. */
    if ((rstsr0 == 0U) && (rstsr1 == 0U) && ((rstsr2 & RSTSR2_CWSF) != 0U))
    {
        return CAUSE_BROCHE;
    }
    return CAUSE_INCONNUE;
}
