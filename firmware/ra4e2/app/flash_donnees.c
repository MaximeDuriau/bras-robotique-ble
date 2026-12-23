/**
 * @file flash_donnees.c
 * @brief Data flash. Voir flash_donnees.h.
 */
#include "flash_donnees.h"

#include <string.h>

#include "hal_data.h"
#include "stockage.h"

#if (BSP_DATA_FLASH_SIZE_BYTES != (STO_NB_BLOCS * STO_BLOC)) || (BSP_FEATURE_FLASH_HP_DF_BLOCK_SIZE != STO_BLOC)
#error "La data flash n'a pas la taille prévue par stockage.h"
#endif

#define DEBUT BSP_FEATURE_FLASH_DATA_FLASH_START

static bool ouverte;

bool flash_donnees_ouvrir(void)
{
    ouverte = (R_FLASH_HP_Open(&g_flash_donnees_ctrl, &g_flash_donnees_cfg) == FSP_SUCCESS);
    return ouverte;
}

bool flash_donnees_effacer(void *ctx, uint32_t bloc)
{
    (void)ctx;
    return ouverte && (bloc < STO_NB_BLOCS) &&
           (R_FLASH_HP_Erase(&g_flash_donnees_ctrl, DEBUT + (bloc * STO_BLOC), 1U) == FSP_SUCCESS);
}

bool flash_donnees_ecrire(void *ctx, uint32_t adresse, const uint8_t *octets, uint32_t n)
{
    (void)ctx;
    return ouverte &&
           (R_FLASH_HP_Write(&g_flash_donnees_ctrl, (uint32_t)(uintptr_t)octets, DEBUT + adresse, n) == FSP_SUCCESS);
}

void flash_donnees_lire(void *ctx, uint32_t adresse, uint8_t *octets, uint32_t n)
{
    (void)ctx;
    (void)memcpy(octets, (const void *)(uintptr_t)(DEBUT + adresse), n);
}
