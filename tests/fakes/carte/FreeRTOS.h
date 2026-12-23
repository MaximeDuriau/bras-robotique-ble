/**
 * @file FreeRTOS.h
 * @brief Le strict nécessaire de FreeRTOS et de FSP pour compiler app/cadence.c sur PC. Voir test_cadence.c.
 */
#ifndef FAUX_FREERTOS_H
#define FAUX_FREERTOS_H

#include <stdint.h>

typedef void *TaskHandle_t;
typedef int BaseType_t;
typedef uint32_t TickType_t;
#define pdFALSE            0
#define pdTRUE             1
#define portMAX_DELAY      UINT32_MAX
#define portTICK_PERIOD_MS 1U
#define portYIELD_FROM_ISR(x) ((void)(x))

TaskHandle_t xTaskGetCurrentTaskHandle(void);
void vTaskNotifyGiveFromISR(TaskHandle_t tache, BaseType_t *changer);
uint32_t ulTaskNotifyTake(BaseType_t effacer, TickType_t delai);

#endif /* FAUX_FREERTOS_H */
