/**
 * @file tension_adc.c
 * @brief Lecture de A0. Voir tension_adc.h.
 */
#include "tension_adc.h"

#include "hal_data.h"
#include "horloge.h"

/* Une préemption par `commande` avec les vrais servos peut durer 2 ms : elle ne doit pas compter. */
#define DELAI_US 5000U

bool tension_adc_ouvrir(void)
{
    return (R_ADC_Open(&g_adc_tension_ctrl, &g_adc_tension_cfg) == FSP_SUCCESS) &&
           (R_ADC_ScanCfg(&g_adc_tension_ctrl, &g_adc_tension_channel_cfg) == FSP_SUCCESS);
}

bool tension_adc_lire(uint16_t *brut)
{
    if (R_ADC_ScanStart(&g_adc_tension_ctrl) != FSP_SUCCESS)
    {
        return false;
    }
    const uint32_t debut = horloge_us();
    adc_status_t etat = {.state = ADC_STATE_SCAN_IN_PROGRESS};
    while (etat.state != ADC_STATE_IDLE)
    {
        if (((horloge_us() - debut) > DELAI_US) || (R_ADC_StatusGet(&g_adc_tension_ctrl, &etat) != FSP_SUCCESS))
        {
            (void)R_ADC_ScanStop(&g_adc_tension_ctrl);
            return false;
        }
    }
    return R_ADC_Read(&g_adc_tension_ctrl, ADC_CHANNEL_0, brut) == FSP_SUCCESS;
}
