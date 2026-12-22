/**
 * @file liaison_uart.h
 * @brief Port série de la liaison avec la WB09KE : SCI0, 115 200 bauds, 8N1.
 *
 * D1 (P411) émet, D0 (P410) reçoit. Pilote r_sci_uart de FSP, réglé dans configuration.xml.
 * Les octets passent par les tampons de common/serie.h.
 */
#ifndef LIAISON_UART_H
#define LIAISON_UART_H

#include <stdbool.h>

#include "FreeRTOS.h"
#include "serie.h"
#include "task.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Ouvre le port. À appeler depuis la tâche qui lit `serie`, une fois.
 * @param tache Réveillée (xTaskNotifyGive) à chaque fin de trame.
 * @return false si le pilote refuse de s'ouvrir.
 */
bool liaison_uart_ouvrir(serie_t *serie, TaskHandle_t tache);

/** @brief Envoie ce que ser_emettre() a mis dans le tampon, sans attendre. */
void liaison_uart_envoyer(void);

#ifdef __cplusplus
}
#endif

#endif /* LIAISON_UART_H */
