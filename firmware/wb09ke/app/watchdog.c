/**
 * @file watchdog.c
 * @brief Watchdog matériel. Voir watchdog.h.
 *
 * Mêmes étapes que HAL_IWDG_Init() de ST, écrites ici pour ne pas ajouter de pilote généré.
 */
#include "watchdog.h"

#include "main.h"
#include "redemarrage.h"

_Static_assert(RED_BIT_PLANTAGE == RCC_CSR_LOCKUPRSTF, "RCC_CSR");
_Static_assert(RED_BIT_WATCHDOG == RCC_CSR_WDGRSTF, "RCC_CSR");
_Static_assert(RED_BIT_LOGICIEL == RCC_CSR_SFTRSTF, "RCC_CSR");
_Static_assert(RED_BIT_ALIMENTATION == RCC_CSR_PORRSTF, "RCC_CSR");
_Static_assert(RED_BIT_BROCHE == RCC_CSR_PADRSTF, "RCC_CSR");

#define CLE_DEMARRER   0xCCCCU
#define CLE_REGLER     0x5555U
#define CLE_RAFRAICHIR 0xAAAAU

/* Horloge lente choisie dans main.c (quartz, 32 768 Hz), divisée par 32 : 1000 coups font 0,98 s. */
#define DIVISEUR_32 3U
#define COUPS       999U

#define REGLAGE_MS 50U /* ST attend 48 ms au plus */

uint8_t watchdog_cause(void)
{
    /* Pas RCC->CSR : le programme de démarrage de la puce l'efface après l'avoir recopié ici (RM0505 § 6.6.15). */
    const uint8_t cause = red_cause(RAM_VR.ResetReason);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    return cause;
}

bool watchdog_demarrer(void)
{
    __HAL_RCC_WDG_CLK_ENABLE();
    /* Obligatoire : 2 périodes de l'horloge lente, soit 61 µs, avant d'y toucher (RCC_APB0ENR.WDGEN,
       RM0505). Sinon les réglages restent en attente pour toujours et il ne démarre pas. */
    HAL_Delay(1U);
    IWDG->KR = CLE_DEMARRER;
    IWDG->KR = CLE_REGLER;
    IWDG->PR = DIVISEUR_32;
    IWDG->RLR = COUPS;
    const uint32_t debut = HAL_GetTick();
    while (IWDG->SR != 0U)
    {
        if ((HAL_GetTick() - debut) > REGLAGE_MS)
        {
            return false;
        }
    }
    IWDG->KR = CLE_RAFRAICHIR;
    return true;
}

void watchdog_rafraichir(void)
{
    /* Seulement si l'horloge avance : arrêtée, la boucle tournerait sans plus aucun délai. */
    static uint32_t vu;
    const uint32_t maintenant = HAL_GetTick();
    if (maintenant != vu)
    {
        vu = maintenant;
        IWDG->KR = CLE_RAFRAICHIR;
    }
}
