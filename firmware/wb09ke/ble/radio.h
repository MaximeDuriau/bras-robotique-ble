/**
 * @file radio.h
 * @brief Matériel utilisé par la pile Bluetooth : radio, son horloge, calcul de clés, aléatoire.
 */
#ifndef RADIO_H
#define RADIO_H

/** @brief À appeler avant BLE_STACK_Init(). Horloge système déjà sur RC64MPLL (main.c). */
void radio_demarrer(void);

#endif /* RADIO_H */
