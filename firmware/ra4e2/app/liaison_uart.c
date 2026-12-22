/**
 * @file liaison_uart.c
 * @brief Port série de la liaison avec la WB09KE. Voir liaison_uart.h.
 */
#include "liaison_uart.h"

#include "hal_data.h"

#define ERREURS (UART_EVENT_ERR_PARITY | UART_EVENT_ERR_FRAMING | UART_EVENT_ERR_OVERFLOW)

static serie_t *serie;
static TaskHandle_t a_reveiller;
static volatile size_t en_cours; /* octets confiés au pilote, 0 si la ligne est libre */

/* Sous section critique, ou dans l'interruption. */
static void bloc_suivant(void)
{
    const uint8_t *octets;
    const size_t n = ser_bloc(serie, &octets);
    if ((n > 0U) && (R_SCI_UART_Write(&g_uart_liaison_ctrl, octets, (uint32_t)n) == FSP_SUCCESS))
    {
        en_cours = n;
    }
}

bool liaison_uart_ouvrir(serie_t *s, TaskHandle_t tache)
{
    serie = s;
    a_reveiller = tache;
    en_cours = 0U;
    return R_SCI_UART_Open(&g_uart_liaison_ctrl, &g_uart_liaison_cfg) == FSP_SUCCESS;
}

void liaison_uart_envoyer(void)
{
    taskENTER_CRITICAL();
    if (en_cours == 0U)
    {
        bloc_suivant();
    }
    taskEXIT_CRITICAL();
}

/* Appelée par les interruptions du pilote FSP. */
void liaison_uart_rappel(uart_callback_args_t *p_args)
{
    BaseType_t changer = pdFALSE;
    if (p_args->event == UART_EVENT_RX_CHAR)
    {
        if (ser_octet_recu(serie, (uint8_t)p_args->data))
        {
            vTaskNotifyGiveFromISR(a_reveiller, &changer);
        }
    }
    else if (p_args->event == UART_EVENT_TX_COMPLETE)
    {
        ser_bloc_envoye(serie, en_cours);
        en_cours = 0U;
        bloc_suivant();
    }
    else if (((uint32_t)p_args->event & (uint32_t)ERREURS) != 0U)
    {
        ser_erreur(serie);
    }
    else
    {
        /* TX_DATA_EMPTY : les derniers octets partent encore, TX_COMPLETE suit. */
    }
    portYIELD_FROM_ISR(changer);
}
