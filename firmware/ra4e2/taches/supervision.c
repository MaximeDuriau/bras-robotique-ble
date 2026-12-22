/**
 * @file supervision.c
 * @brief Logique du cycle de supervision de 20 ms. Voir supervision.h.
 */
#include "supervision.h"

#include <stddef.h>

void sup_init(supervision_t *sup)
{
    if (sup == NULL)
    {
        return;
    }
    sup->vivantes = 0U;
}

void sup_signaler_vivante(supervision_t *sup, uint8_t taches)
{
    if (sup == NULL)
    {
        return;
    }
    sup->vivantes = (uint8_t)(sup->vivantes | (taches & SUP_TACHES_SURVEILLEES));
}

/* Entrées de la détection : écarts et charges des articulations, température de tous les servos. */
static void preparer(const controleur_t *c, const sup_mesures_t *mes, defauts_mesures_t *d)
{
    uint8_t chaud = 0U;
    for (uint8_t i = 0U; i < SUP_NB_SERVOS; i++)
    {
        chaud = (mes->temperature[i] > chaud) ? mes->temperature[i] : chaud;
    }
    for (uint8_t i = 0U; i < SUP_NB_ARTICULATIONS; i++)
    {
        d->ecart[i] = mes->ecart[i];
        d->charge[i] = mes->charge[i];
    }
    d->couple_actif = me_couple_actif(&c->machine);
    d->temperature_max = chaud;
    d->tension_mv = mes->tension_mv;
    d->servos_muets = mes->servos_muets;
    d->servos_en_erreur = mes->servos_en_erreur;
}

bool sup_cycle(supervision_t *sup, controleur_t *c, const sup_mesures_t *mesures, uint32_t maintenant_ms)
{
    if ((sup == NULL) || (c == NULL) || (mesures == NULL))
    {
        return false;
    }
    defauts_mesures_t d;
    preparer(c, mesures, &d);
    const uint16_t causes = defauts_evaluer(&c->defauts, &d, maintenant_ms); /* gardé dans c->defauts.causes */
    me_superviser(&c->machine, causes, maintenant_ms);
    disp_surveiller(c, maintenant_ms);

    if (sup->vivantes != SUP_TACHES_SURVEILLEES)
    {
        return false; /* une tâche ne s'est pas signalée : le watchdog matériel finira par redémarrer */
    }
    sup->vivantes = 0U;
    return true;
}
