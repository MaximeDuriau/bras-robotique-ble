/**
 * @file sommeil.c
 * @brief Arrêt du processeur entre deux événements. Voir sommeil.h.
 */
#include "sommeil.h"

#include <stddef.h>

#include "activite.h"
#include "main.h"

static activite_t activite;

void sommeil_demarrer(void)
{
    act_init(&activite, HAL_GetTick());
}

void sommeil_dormir(bool (*permis)(void))
{
#if SOMMEIL_ACTIF
    /* Interruptions coupées : une interruption arrivée après la vérification empêche quand même de
     * dormir, puis s'exécute dès __enable_irq(). Sans ça, son travail attendrait le réveil suivant. */
    __disable_irq();
    if ((permis == NULL) || permis())
    {
        CLEAR_BIT(SCB->SCR, SCB_SCR_SLEEPDEEP_Msk);
        const uint32_t avant = SysTick->VAL;
        __DSB();
        __WFI();
        act_dormi(&activite, act_ecoules(avant, SysTick->VAL, SysTick->LOAD + 1U));
    }
    __enable_irq();
#else
    (void)permis;
#endif
}

uint16_t sommeil_eveille(void)
{
    return act_eveille(&activite, HAL_GetTick(), SysTick->LOAD + 1U);
}
