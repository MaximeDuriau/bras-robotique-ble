/**
 * @file bus_sci.c
 * @brief Port série du bus des servos. Voir bus_sci.h.
 */
#include "bus_sci.h"

#include <stddef.h>
#include <string.h>

#include "FreeRTOS.h"
#include "hal_data.h"
#include "horloge.h"
#include "task.h"

#define ERREURS (UART_EVENT_ERR_PARITY | UART_EVENT_ERR_FRAMING | UART_EVENT_ERR_OVERFLOW)

/* Le tampon est vidé avant chaque émission : il contient au plus un écho et les réponses des 6 servos. */
#define TAMPON (2U * SERVO_BUS_FRAME_MAX)

/* Marge sur la durée d'une émission avant de la déclarer en échec. */
#define MARGE_EMISSION_US 2000U

#define TICK_US (1000U * portTICK_PERIOD_MS)

static uint8_t tampon[TAMPON];
static volatile size_t recus;          /* octets écrits par l'interruption */
static size_t lus;                     /* octets rendus à servo_bus */
static volatile size_t seuil;          /* réveiller la tâche à partir de ce nombre d'octets reçus */
static volatile bool emission_finie;
static volatile TaskHandle_t a_reveiller;
static volatile uint32_t erreurs;

static bool assez_recu(size_t voulu)
{
    return recus >= voulu;
}

static bool emission_terminee(size_t inutile)
{
    (void)inutile;
    return emission_finie;
}

/*
 * Attend la condition pendant au plus delai_us. La tâche dort tant qu'il reste au moins un tick ;
 * la fin du délai, plus courte qu'un tick, est attendue sur place : le délai est donc exact.
 */
static bool attendre(bool (*condition)(size_t), size_t valeur, uint32_t delai_us)
{
    const uint32_t debut = horloge_us();
    while (!condition(valeur))
    {
        const uint32_t ecoule = horloge_us() - debut;
        if (ecoule >= delai_us)
        {
            return condition(valeur); /* arrivé pendant une préemption, juste avant l'échéance ? */
        }
        if ((delai_us - ecoule) >= TICK_US)
        {
            (void)ulTaskNotifyTake(pdTRUE, 1U); /* un réveil d'un échange précédent est sans effet : on reboucle */
        }
    }
    return true;
}

static bool emettre(void *ctx, const uint8_t *data, size_t len)
{
    (void)ctx;
    a_reveiller = xTaskGetCurrentTaskHandle();
    emission_finie = false;
    if (R_SCI_UART_Write(&g_uart_servos_ctrl, data, (uint32_t)len) != FSP_SUCCESS)
    {
        return false;
    }
    if (!attendre(emission_terminee, 0U, ((uint32_t)len * BUS_SCI_OCTET_US) + MARGE_EMISSION_US))
    {
        (void)R_SCI_UART_Abort(&g_uart_servos_ctrl, UART_DIR_TX);
        return false;
    }
    return true;
}

static size_t recevoir(void *ctx, uint8_t *buf, size_t len, uint32_t timeout_us)
{
    (void)ctx;
    const size_t voulu = lus + len;
    a_reveiller = xTaskGetCurrentTaskHandle();
    seuil = voulu; /* avant de tester `recus` : un octet arrivé entre-temps est vu par l'un ou par l'autre */
    (void)attendre(assez_recu, voulu, timeout_us);
    seuil = SIZE_MAX;

    const size_t disponibles = recus - lus;
    const size_t n = (disponibles < len) ? disponibles : len;
    (void)memcpy(buf, &tampon[lus], n);
    lus += n;
    return n;
}

static void vider(void *ctx)
{
    (void)ctx;
    taskENTER_CRITICAL();
    recus = 0U;
    lus = 0U;
    taskEXIT_CRITICAL();
}

bool bus_sci_ouvrir(void)
{
    seuil = SIZE_MAX;
    return R_SCI_UART_Open(&g_uart_servos_ctrl, &g_uart_servos_cfg) == FSP_SUCCESS;
}

servo_bus_io_t bus_sci_io(void)
{
    const servo_bus_io_t io = {emettre, recevoir, vider, NULL};
    return io;
}

uint32_t bus_sci_erreurs(void)
{
    return erreurs;
}

/* Appelée par les interruptions du pilote FSP. */
void bus_sci_rappel(uart_callback_args_t *p_args)
{
    bool reveiller = false;
    if (p_args->event == UART_EVENT_RX_CHAR)
    {
        const size_t n = recus;
        if (n < TAMPON)
        {
            tampon[n] = (uint8_t)p_args->data;
            recus = n + 1U;
            reveiller = (n + 1U) == seuil;
        }
        else
        {
            erreurs++;
        }
    }
    else if (p_args->event == UART_EVENT_TX_COMPLETE) /* TEND : le dernier bit est parti */
    {
        emission_finie = true;
        reveiller = true;
    }
    else if (((uint32_t)p_args->event & (uint32_t)ERREURS) != 0U)
    {
        erreurs++; /* l'octet est perdu : la somme de contrôle ou le délai le verront */
    }
    else
    {
        /* TX_DATA_EMPTY : les derniers octets partent encore, TX_COMPLETE suit. */
    }

    BaseType_t changer = pdFALSE;
    if (reveiller && (a_reveiller != NULL))
    {
        vTaskNotifyGiveFromISR(a_reveiller, &changer);
    }
    portYIELD_FROM_ISR(changer);
}
