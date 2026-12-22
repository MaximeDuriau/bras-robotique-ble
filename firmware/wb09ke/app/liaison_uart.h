/**
 * @file liaison_uart.h
 * @brief Port série vers la RA4E2 : LPUART1, 115 200 bauds, 8N1 (doc 03 § 1, doc 05 § 3).
 *
 * TX = PB6 (D15), RX = PB7 (D14). Les octets passent par les tampons de common/serie.h.
 */
#ifndef LIAISON_UART_H
#define LIAISON_UART_H

#include <stdbool.h>

#include "serie.h"

/** @brief Démarre la réception. À appeler une fois, après MX_LPUART1_UART_Init(). */
bool liaison_uart_ouvrir(serie_t *serie);

/** @brief Envoie ce qui attend dans le tampon, si la ligne est libre. Ne bloque pas. */
void liaison_uart_envoyer(void);

#endif /* LIAISON_UART_H */
