/* generated thread header file - do not edit */
#ifndef DEMARRAGE_THREAD_H_
#define DEMARRAGE_THREAD_H_
#include "bsp_api.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "hal_data.h"
#ifdef __cplusplus
                extern "C" void demarrage_thread_entry(void * pvParameters);
                #else
extern void demarrage_thread_entry(void *pvParameters);
#endif
FSP_HEADER
FSP_FOOTER
#endif /* DEMARRAGE_THREAD_H_ */
