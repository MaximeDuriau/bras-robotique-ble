/**
 * @file defauts.c
 * @brief Détection des défauts (doc 02 § 6). Voir defauts.h.
 */
#include "defauts.h"

#include <stddef.h>

/* Défauts qui laissent le temps de décélérer avant d'aller en DEFAUT. */
#define DEFAUTS_CONTROLES ((uint16_t)(DEFAUT_SURCHAUFFE | DEFAUT_SOUS_TENSION))

static uint16_t bit_ecart(uint32_t i)
{
    return (uint16_t)(1U << i);
}

static uint16_t bit_charge(uint32_t i)
{
    return (uint16_t)(1U << (8U + i));
}

/*
 * Filtre de durée : vrai quand la condition dure depuis au moins `duree` ms.
 * Le bit `bit` de d->depassements dit si un dépassement est en cours, *debut sa date.
 */
static bool filtrer(defauts_t *d, uint16_t bit, uint32_t *debut, bool depasse, uint32_t maintenant, uint32_t duree)
{
    if (!depasse)
    {
        d->depassements = (uint16_t)(d->depassements & (uint16_t)~bit);
        return false;
    }
    if ((d->depassements & bit) == 0U)
    {
        d->depassements = (uint16_t)(d->depassements | bit);
        *debut = maintenant;
    }
    /* Soustraction non signée : juste même si l'horloge repasse par 0. */
    return (uint32_t)(maintenant - *debut) >= duree;
}

void defauts_init(defauts_t *d, const defauts_seuils_t *seuils)
{
    if (d == NULL)
    {
        return;
    }
    for (uint32_t i = 0U; i < DEFAUTS_NB_ARTICULATIONS; i++)
    {
        d->debut_ecart[i] = 0U;
        d->debut_charge[i] = 0U;
    }
    d->depassements = 0U;
    d->causes = 0U;
    /* Sans seuils, tout vaut 0 : le moindre écart est un défaut (sûr par défaut). */
    d->seuils.seuil_ecart = 0U;
    d->seuils.seuil_charge = 0U;
    d->seuils.seuil_temperature = 0U;
    defauts_regler(d, seuils);
}

void defauts_regler(defauts_t *d, const defauts_seuils_t *seuils)
{
    if ((d == NULL) || (seuils == NULL))
    {
        return;
    }
    d->seuils = *seuils;
}

uint16_t defauts_evaluer(defauts_t *d, const defauts_mesures_t *m, uint32_t maintenant_ms)
{
    if ((d == NULL) || (m == NULL))
    {
        return 0U;
    }

    uint16_t causes = 0U;

    /* Collision et surcharge : seulement couple actif (bras relâché = guidé à la main). */
    if (m->couple_actif)
    {
        for (uint32_t i = 0U; i < DEFAUTS_NB_ARTICULATIONS; i++)
        {
            const bool collision = filtrer(d, bit_ecart(i), &d->debut_ecart[i],
                                           m->ecart[i] > d->seuils.seuil_ecart, maintenant_ms,
                                           DEFAUTS_DUREE_COLLISION_MS);
            const bool surcharge = filtrer(d, bit_charge(i), &d->debut_charge[i],
                                           m->charge[i] > d->seuils.seuil_charge, maintenant_ms,
                                           DEFAUTS_DUREE_SURCHARGE_MS);
            if (collision)
            {
                causes = (uint16_t)(causes | DEFAUT_COLLISION);
            }
            if (surcharge)
            {
                causes = (uint16_t)(causes | DEFAUT_SURCHARGE);
            }
        }
    }
    else
    {
        d->depassements = 0U;
    }

    /* Surchauffe, avec hystérésis : le défaut retombe 5 °C sous le seuil. */
    const int32_t seuil_temp = (int32_t)d->seuils.seuil_temperature;
    const bool chaud_avant = (d->causes & DEFAUT_SURCHAUFFE) != 0U;
    const int32_t limite_temp = chaud_avant ? (seuil_temp - (int32_t)DEFAUTS_HYST_TEMPERATURE) : seuil_temp;
    if ((int32_t)m->temperature_max > limite_temp)
    {
        causes = (uint16_t)(causes | DEFAUT_SURCHAUFFE);
    }

    /* Alimentation : coupée (arrêt d'urgence) ou trop basse, avec hystérésis à la remontée. */
    if (m->tension_mv < DEFAUTS_TENSION_AU_MV)
    {
        causes = (uint16_t)(causes | DEFAUT_ARRET_URGENCE);
    }
    else
    {
        const bool bas_avant = (d->causes & (DEFAUT_SOUS_TENSION | DEFAUT_ARRET_URGENCE)) != 0U;
        const uint32_t limite_mv = bas_avant ? (DEFAUTS_TENSION_MIN_MV + DEFAUTS_HYST_TENSION_MV)
                                             : DEFAUTS_TENSION_MIN_MV;
        if (m->tension_mv < limite_mv)
        {
            causes = (uint16_t)(causes | DEFAUT_SOUS_TENSION);
        }
    }

    /* Servos : seuils déjà appliqués par servo_bus (3 absences, octet d'erreur). */
    if (m->servos_muets != 0U)
    {
        causes = (uint16_t)(causes | DEFAUT_SERVO_MUET);
    }
    if (m->servos_en_erreur != 0U)
    {
        causes = (uint16_t)(causes | DEFAUT_ERREUR_SERVO);
    }

    d->causes = causes;
    return causes;
}

defauts_reaction_t defauts_reaction(uint16_t defauts)
{
    const uint16_t causes = (uint16_t)(defauts & DEFAUTS_CAUSES);

    if ((causes & (uint16_t)~DEFAUTS_CONTROLES) != 0U)
    {
        return DEFAUTS_REACTION_ARRET_IMMEDIAT;
    }
    if (causes != 0U)
    {
        return DEFAUTS_REACTION_ARRET_CONTROLE;
    }
    return DEFAUTS_REACTION_AUCUNE;
}
