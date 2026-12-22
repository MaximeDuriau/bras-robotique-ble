/**
 * @file crc16.c
 * @brief CRC-16/CCITT-FALSE, calcul bit à bit.
 *
 * Version bit à bit plutôt qu'à table : pas de table de 512 octets en flash,
 * et largement assez rapide pour des trames de 37 octets au maximum.
 */
#include "crc16.h"

#define CRC16_POLY ((uint16_t)0x1021U)
#define CRC16_MSB  ((uint16_t)0x8000U)

uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t len)
{
    uint16_t reg = crc;

    if (data != NULL)
    {
        for (size_t i = 0U; i < len; i++)
        {
            reg ^= (uint16_t)((uint16_t)data[i] << 8U);

            for (uint8_t bit = 0U; bit < 8U; bit++)
            {
                if ((reg & CRC16_MSB) != 0U)
                {
                    reg = (uint16_t)((uint16_t)(reg << 1U) ^ CRC16_POLY);
                }
                else
                {
                    reg = (uint16_t)(reg << 1U);
                }
            }
        }
    }

    return reg;
}

uint16_t crc16_compute(const uint8_t *data, size_t len)
{
    return crc16_update(CRC16_INIT, data, len);
}
