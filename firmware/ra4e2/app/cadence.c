/**
 * @file cadence.c
 * @brief Réveil de `commande` par le GPT. Voir cadence.h.
 *
 * Le bus des servos réveille la même tâche par la même notification (bus_sci.c). Une notification ne
 * prouve donc rien : seul le compteur `tops`, augmenté par l'interruption, dit qu'un cycle commence.
 */
#include "cadence.h"

#include "FreeRTOS.h"
#include "hal_data.h"
#include "horloge.h"
#include "task.h"

#define TICK_US (portTICK_PERIOD_MS * 1000U)

static TaskHandle_t tache;
static volatile uint32_t tops; /* interruptions du GPT */
static uint32_t vus;           /* celles déjà rendues par cadence_attendre() */

/* Interruption du GPT (nom donné dans configuration.xml). */
void cadence_rappel(timer_callback_args_t *p_args)
{
    if (p_args->event == TIMER_EVENT_CYCLE_END)
    {
        BaseType_t changer = pdFALSE;
        tops = tops + 1U;
        vTaskNotifyGiveFromISR(tache, &changer);
        portYIELD_FROM_ISR(changer);
    }
}

bool cadence_demarrer(void)
{
    tache = xTaskGetCurrentTaskHandle();
    if (R_GPT_Open(&g_cadence_ctrl, &g_cadence_cfg) != FSP_SUCCESS)
    {
        return false;
    }
    const uint32_t phase = horloge_us() % TICK_US;
    const uint32_t attente = ((TICK_US + (TICK_US / 2U)) - phase) % TICK_US;
    R_BSP_SoftwareDelay(attente, BSP_DELAY_UNITS_MICROSECONDS); /* moins de 1 ms, une seule fois */
    return R_GPT_Start(&g_cadence_ctrl) == FSP_SUCCESS;
}

uint32_t cadence_attendre(void)
{
    while (tops == vus)
    {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    const uint32_t lus = tops;
    const uint32_t n = lus - vus;
    vus = lus;
    return n;
}

uint32_t cadence_retard_us(void)
{
    timer_status_t etat = {0};
    (void)R_GPT_StatusGet(&g_cadence_ctrl, &etat);
    const uint32_t par_us = (R_FSP_SystemClockHzGet(FSP_PRIV_CLOCK_PCLKD) >> g_cadence_cfg.source_div) / 10000U;
    return (etat.counter * 100U) / par_us; /* 6,25 pas par µs : calcul en centièmes */
}
