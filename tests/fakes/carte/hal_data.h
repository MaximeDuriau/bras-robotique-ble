/**
 * @file hal_data.h
 * @brief Faux timer GPT de FSP, pour app/cadence.c. Voir FreeRTOS.h.
 */
#ifndef FAUX_HAL_DATA_H
#define FAUX_HAL_DATA_H

#include <stdint.h>

typedef int fsp_err_t;
#define FSP_SUCCESS 0
typedef enum { TIMER_EVENT_CYCLE_END, TIMER_EVENT_CREST } timer_event_t;
typedef struct { timer_event_t event; } timer_callback_args_t;
typedef struct { uint32_t counter; } timer_status_t;
typedef struct { uint32_t source_div; } timer_cfg_t;
typedef struct { int ouvert; } gpt_instance_ctrl_t;

#define FSP_PRIV_CLOCK_PCLKD         3
#define BSP_DELAY_UNITS_MICROSECONDS 1U

extern gpt_instance_ctrl_t g_cadence_ctrl;
extern const timer_cfg_t g_cadence_cfg;
void cadence_rappel(timer_callback_args_t *p_args);

fsp_err_t R_GPT_Open(gpt_instance_ctrl_t *ctrl, const timer_cfg_t *cfg);
fsp_err_t R_GPT_Start(gpt_instance_ctrl_t *ctrl);
fsp_err_t R_GPT_StatusGet(gpt_instance_ctrl_t *ctrl, timer_status_t *etat);
uint32_t R_FSP_SystemClockHzGet(int horloge);
void R_BSP_SoftwareDelay(uint32_t duree, uint32_t unite);

#endif /* FAUX_HAL_DATA_H */
