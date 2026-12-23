/**
 * @file horloge.c
 * @brief Horloge en µs. Voir horloge.h.
 *
 * SysTick décompte de LOAD à 0 à chaque tick. Pas le compteur DWT : il reste figé quand le
 * débogueur se déconnecte.
 */
#include "horloge.h"

#include "FreeRTOS.h"
#include "bsp_api.h"
#include "task.h"

uint32_t horloge_us(void)
{
    TickType_t tick;
    uint32_t reste;
    do
    {
        tick = xTaskGetTickCount();
        reste = SysTick->VAL;
    } while (tick != xTaskGetTickCount()); /* un tick est passé entre les deux : on relit */
    const uint32_t ecoules = (SysTick->LOAD - reste) / (SystemCoreClock / 1000000U);
    return ((uint32_t)tick * portTICK_PERIOD_MS * 1000U) + ecoules;
}
