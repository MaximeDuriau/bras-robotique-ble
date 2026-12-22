/**
 * @file liaison_uart.c
 * @brief Port série vers la RA4E2. Voir liaison_uart.h.
 */
#include "liaison_uart.h"

#include "main.h"

extern UART_HandleTypeDef hlpuart1; /* main.c */

static serie_t *lien;
static uint8_t octet_rx;
static size_t en_envoi; /* octets confiés au port ; 0 = ligne libre */

/* Octet par octet : la FIFO de 8 octets absorbe les retards. */
static bool ecouter(void)
{
    return HAL_UART_Receive_IT(&hlpuart1, &octet_rx, 1U) == HAL_OK;
}

/* Interruption du port coupée, ou depuis l'interruption du port. */
static void lancer_bloc(void)
{
    const uint8_t *octets;
    const size_t n = ser_bloc(lien, &octets);
    if ((n > 0U) && (HAL_UART_Transmit_IT(&hlpuart1, octets, (uint16_t)n) == HAL_OK))
    {
        en_envoi = n;
    }
}

bool liaison_uart_ouvrir(serie_t *serie)
{
    if (serie == NULL)
    {
        return false;
    }
    lien = serie;
    en_envoi = 0U;
    return (HAL_UARTEx_EnableFifoMode(&hlpuart1) == HAL_OK) && ecouter();
}

void liaison_uart_envoyer(void)
{
    /* Seulement l'interruption de ce port : la radio ne doit pas attendre. */
    HAL_NVIC_DisableIRQ(LPUART1_IRQn);
    if (en_envoi == 0U)
    {
        lancer_bloc();
    }
    HAL_NVIC_EnableIRQ(LPUART1_IRQn);
}

/* --- Appelées par le HAL, depuis l'interruption ------------------------------------------- */

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &hlpuart1)
    {
        (void)ser_octet_recu(lien, octet_rx);
        (void)ecouter();
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &hlpuart1)
    {
        ser_bloc_envoye(lien, en_envoi);
        en_envoi = 0U;
        lancer_bloc();
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == &hlpuart1)
    {
        ser_erreur(lien);
        (void)ecouter(); /* après un débordement, le HAL a arrêté la réception ; sinon sans effet */
    }
}
