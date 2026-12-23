/**
 * @file horloge.h
 * @brief Horloge en µs, à partir du tick FreeRTOS affiné par SysTick.
 */
#ifndef HORLOGE_H
#define HORLOGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Heure en µs. À appeler depuis une tâche, interruptions permises.
 *
 * Reboucle toutes les 71 min : sans effet sur une différence.
 */
uint32_t horloge_us(void);

#ifdef __cplusplus
}
#endif

#endif /* HORLOGE_H */
