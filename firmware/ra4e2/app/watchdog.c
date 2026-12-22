/**
 * @file watchdog.c
 * @brief Watchdog matériel et cause du redémarrage. Voir watchdog.h.
 *
 * Registres directs : le pilote r_wdt de FSP n'est pas dans le projet, et il écrirait les
 * mêmes valeurs (codes vérifiés dans r_wdt.c et r_wdt_api.h de FSP 6.7.0).
 */
#include "watchdog.h"

#include "bsp_api.h"
#include "cause_reset.h"

#define WDTCR_16384_CYCLES (3U << 0) /* TOPS */
#define WDTCR_DIVISE_512   (6U << 4) /* CKS */
#define WDTCR_FIN_0        (3U << 8) /* RPES, RPSS : pas de fenêtre, rafraîchir est permis à tout moment */
#define WDTCR_DEBUT_100    (3U << 12)
#define WDTRCR_REDEMARRER  0x80U /* et non une interruption */
#define WDTCSTPR_TOUJOURS  0x00U /* compte aussi en veille (tâche idle) */

/* HOCO 20 MHz × 10 / 4 : à revoir si les horloges changent dans FSP. */
#define PCLKB_HZ 50000000ULL
_Static_assert(BSP_CFG_PCLKB_DIV == BSP_CLOCKS_SYS_CLOCK_DIV_4, "PCLKB a changé : revoir le délai du watchdog");
_Static_assert(((16384ULL * 512ULL * 1000ULL) / PCLKB_HZ) == WATCHDOG_DELAI_MS, "WATCHDOG_DELAI_MS est faux");

uint8_t watchdog_cause_reset(void)
{
    const uint8_t rstsr0 = R_SYSTEM->RSTSR0;
    const uint16_t rstsr1 = R_SYSTEM->RSTSR1;
    const uint8_t rstsr2 = R_SYSTEM->RSTSR2;

    /* Lus juste avant, puis écrits à 0 : l'ordre demandé par le registre. Pas de protection à
     * lever : le bit PRC5 des RA plus récentes n'existe pas dans le PRCR de la RA4E2. */
    R_SYSTEM->RSTSR0 = 0U;
    R_SYSTEM->RSTSR1 = 0U;
    R_SYSTEM->RSTSR2 = 1U; /* CWSF : retombe à la mise sous tension */

    return cause_reset(rstsr0, rstsr1, rstsr2);
}

void watchdog_demarrer(void)
{
    /* Par défaut, le compteur s'arrête dès que la sonde est branchée. */
    R_DEBUG->DBGSTOPCR_b.DBGSTOP_WDT = 0U;

    /* Ces registres ne s'écrivent qu'une fois, avant le premier rafraîchissement. */
    R_WDT->WDTRCR = WDTRCR_REDEMARRER;
    R_WDT->WDTCR = (uint16_t)(WDTCR_16384_CYCLES | WDTCR_DIVISE_512 | WDTCR_FIN_0 | WDTCR_DEBUT_100);
    R_WDT->WDTCSTPR = WDTCSTPR_TOUJOURS;
    watchdog_rafraichir(); /* lance le compteur */
}

void watchdog_rafraichir(void)
{
    /* Deux écritures, dans cet ordre. */
    R_WDT->WDTRR = 0x00U;
    R_WDT->WDTRR = 0xFFU;
}
