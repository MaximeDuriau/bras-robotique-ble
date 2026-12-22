/**
 * @file radio.c
 * @brief Matériel utilisé par la pile Bluetooth. Voir radio.h.
 *
 * Mêmes réglages que l'exemple BLE_Peripheral_Lite de STM32CubeWB0 1.1.0. Écrit ici plutôt que
 * généré, pour que CubeMX ne l'efface pas.
 */
#include "radio.h"

#include "ble_stack.h"
#include "hw_aes.h"
#include "hw_pka.h"
#include "hw_rng.h"
#include "main.h"

static PKA_HandleTypeDef hpka;

static void activer_horloge_radio(void)
{
    if (__HAL_RCC_RADIO_IS_CLK_DISABLED())
    {
        __HAL_RCC_RADIO_FORCE_RESET();
        __HAL_RCC_RADIO_RELEASE_RESET();
        __HAL_RCC_RADIO_CLK_ENABLE();
    }
}

void radio_demarrer(void)
{
    RADIO_HandleTypeDef hradio = {0};
    activer_horloge_radio();
    hradio.Instance = RADIO;
    HAL_RADIO_Init(&hradio);

    while (LL_RADIO_TIMER_GetAbsoluteTime(WAKEUP) < 0x10U)
    {
        /* attendre que l'horloge de la radio tourne */
    }
    RADIO_TIMER_InitTypeDef horloge = {0};
    horloge.XTAL_StartupTime = 320;
    horloge.enableInitialCalibration = FALSE;
    horloge.periodicCalibrationInterval = 0;
    HAL_RADIO_TIMER_Init(&horloge);

    hpka.Instance = PKA;
    if ((HAL_PKA_Init(&hpka) != HAL_OK) || (HW_RNG_Init() != HW_RNG_SUCCESS))
    {
        Error_Handler();
    }
    HW_AES_Init();
    HW_PKA_Init();
}

/* --- Appelées par le HAL ------------------------------------------------------------------- */

void HAL_RADIO_MspInit(RADIO_HandleTypeDef *hradio)
{
    if (hradio->Instance != RADIO)
    {
        return;
    }
    RCC_PeriphCLKInitTypeDef horloge = {0};
    horloge.PeriphClockSelection = RCC_PERIPHCLK_RF;
    horloge.RFClockSelection = RCC_RF_CLK_16M;
    if (HAL_RCCEx_PeriphCLKConfig(&horloge) != HAL_OK)
    {
        Error_Handler();
    }
    activer_horloge_radio();
    /* La radio passe avant tout le reste : ses délais se comptent en microsecondes. */
    HAL_NVIC_SetPriority(RADIO_TXRX_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(RADIO_TXRX_IRQn);
    HAL_NVIC_SetPriority(RADIO_TXRX_SEQ_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(RADIO_TXRX_SEQ_IRQn);
}

void HAL_PKA_MspInit(PKA_HandleTypeDef *h)
{
    if (h->Instance == PKA)
    {
        __HAL_RCC_PKA_CLK_ENABLE();
        HAL_NVIC_SetPriority(PKA_IRQn, 1, 0);
        HAL_NVIC_EnableIRQ(PKA_IRQn);
    }
}

void HAL_RADIO_TxRxCallback(uint32_t drapeaux)
{
    BLE_STACK_RadioHandler(drapeaux);
}

/* --- Interruptions --------------------------------------------------------------------------- */

void PKA_IRQHandler(void)
{
    HAL_PKA_IRQHandler(&hpka);
}

void RADIO_TIMER_CPU_WKUP_IRQHandler(void)
{
    HAL_RADIO_TIMER_CPU_WKUP_IRQHandler();
}

void RADIO_TIMER_ERROR_IRQHandler(void)
{
    HAL_RADIO_TIMER_ERROR_IRQHandler();
}

void RADIO_TXRX_IRQHandler(void)
{
    HAL_RADIO_TXRX_IRQHandler();
}

void RADIO_TXRX_SEQ_IRQHandler(void)
{
    HAL_RADIO_TXRX_SEQ_IRQHandler();
}
