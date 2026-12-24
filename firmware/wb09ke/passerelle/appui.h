/**
 * @file appui.h
 * @brief Appui court, long ou très long sur un même bouton, sans matériel.
 */
#ifndef APPUI_H
#define APPUI_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define APU_REBOND_MS    30U
#define APU_LONG_MS      2000U
#define APU_TRES_LONG_MS 10000U

typedef enum
{
    APU_RIEN,
    APU_COURT,    /**< Au relâchement, avant APU_LONG_MS */
    APU_LONG,     /**< Bouton encore enfoncé : pas besoin de deviner quand relâcher */
    APU_TRES_LONG /**< Après APU_LONG, si on ne relâche pas */
} apu_type_t;

/** À mettre à zéro au départ. */
typedef struct
{
    bool brut;
    bool appuye;
    uint8_t rendu; /* dernier apu_type_t rendu pendant cet appui */
    uint32_t t_change;
    uint32_t t_appui;
} appui_t;

/** @brief À appeler à chaque tour. @param lu true si le bouton est enfoncé. */
apu_type_t apu_cycle(appui_t *a, bool lu, uint32_t maintenant_ms);

#ifdef __cplusplus
}
#endif

#endif /* APPUI_H */
