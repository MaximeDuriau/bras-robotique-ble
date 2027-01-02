/**
 * @file fuzz.h
 * @brief Outils communs du fuzzing : lire l'entrée, vérifier une règle.
 *
 * Chaque cible (fuzz_*.c) définit LLVMFuzzerTestOneInput() : elle transforme des octets quelconques
 * en une suite d'actions, et vérifie après chacune les règles qui doivent toujours rester vraies.
 * Une même entrée donne toujours le même déroulement.
 */
#ifndef FUZZ_H
#define FUZZ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int LLVMFuzzerTestOneInput(const uint8_t *donnees, size_t taille);

/** Règle qui doit toujours être vraie. Fausse : le programme s'arrête, et l'entrée est gardée. */
#define VERIFIER(condition)                                                                            \
    do                                                                                                 \
    {                                                                                                  \
        if (!(condition))                                                                              \
        {                                                                                              \
            (void)fprintf(stderr, "\nREGLE FAUSSE : %s\n  %s:%d\n", #condition, __FILE__, __LINE__);    \
            (void)fflush(stderr);                                                                      \
            abort();                                                                                   \
        }                                                                                              \
    } while (0)

typedef struct
{
    const uint8_t *octets;
    size_t n;
    size_t i;
} entree_t;

static inline bool fini(const entree_t *e)
{
    return e->i >= e->n;
}

/** Octet suivant ; 0 quand l'entrée est finie. */
static inline uint8_t octet(entree_t *e)
{
    return fini(e) ? 0U : e->octets[e->i++];
}

static inline uint16_t mot(entree_t *e)
{
    const uint16_t bas = octet(e);
    return (uint16_t)(bas | (uint16_t)((uint16_t)octet(e) << 8));
}

/** Entier entre min et max compris. */
static inline int32_t entre(entree_t *e, int32_t min, int32_t max)
{
    return min + (int32_t)(mot(e) % (uint32_t)(max - min + 1));
}

static inline void remplir(entree_t *e, uint8_t *dst, size_t n)
{
    for (size_t k = 0U; k < n; k++)
    {
        dst[k] = octet(e);
    }
}

#endif /* FUZZ_H */
