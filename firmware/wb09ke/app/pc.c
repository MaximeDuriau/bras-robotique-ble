/**
 * @file pc.c
 * @brief Textes vers le PC, sans attendre. Voir pc.h.
 */
#include "pc.h"

#include <stdint.h>
#include <string.h>

#include "main.h"
#include "stm32wb0x_ll_usart.h"

#define TAILLE 1024U /* puissance de 2 */

static char tampon[TAILLE];
static uint32_t ecrits;
static uint32_t envoyes;

void pc_ecrire(const char *texte)
{
    const size_t n = strlen(texte);
    if (n > (TAILLE - (ecrits - envoyes)))
    {
        return;
    }
    for (size_t i = 0U; i < n; i++)
    {
        tampon[ecrits % TAILLE] = texte[i];
        ecrits++;
    }
}

void pc_envoyer(void)
{
    USART_TypeDef *port = hcom_uart[COM1].Instance;
    while ((ecrits != envoyes) && (LL_USART_IsActiveFlag_TXE_TXFNF(port) != 0U))
    {
        LL_USART_TransmitData8(port, (uint8_t)tampon[envoyes % TAILLE]);
        envoyes++;
    }
}
