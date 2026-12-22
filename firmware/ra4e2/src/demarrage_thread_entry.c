/**
 * @file demarrage_thread_entry.c
 * @brief Seule tâche créée par FSP : elle lance les nôtres (app/app.c).
 */
#include "app.h"
#include "demarrage_thread.h"

void demarrage_thread_entry(void *pvParameters)
{
    FSP_PARAMETER_NOT_USED(pvParameters);
    app_demarrer();
    vTaskSuspend(NULL); /* son travail est fini */
}
