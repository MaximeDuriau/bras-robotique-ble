/**
 * @file trajectoire.c
 * @brief Mouvement articulaire synchronisé et arrêt contrôlé (doc 08 § 4). Voir trajectoire.h.
 *
 * Tout est en float (FPU simple précision du Cortex-M33) : aucune constante double.
 */
#include "trajectoire.h"

#include <math.h>
#include <stddef.h>

#define VITESSE_MAX_PROFIL 1.875f     /* max de ds/dτ */
#define ACCEL_MAX_PROFIL   5.7735027f /* max de d²s/dτ² = 10/√3 */
#define MS_PAR_S           1000.0f
#define PERIODE_MS         ((float)TRAJ_PERIODE_MS)
#define PENTE_NULLE        1e-6f      /* 0,1°/s : en dessous, l'articulation ne contraint pas l'arrêt */

static float borner(float tau)
{
    if (tau < 0.0f)
    {
        return 0.0f;
    }
    if (tau > 1.0f)
    {
        return 1.0f;
    }
    return tau;
}

/* 10τ³ − 15τ⁴ + 6τ⁵, précis seulement près de 0 (près de 1, les termes s'annulent). */
static float profil_debut(float t)
{
    return t * t * t * (10.0f + (t * (-15.0f + (6.0f * t))));
}

float traj_profil(float tau)
{
    /* Le profil est symétrique : s(τ) = 1 − s(1 − τ). La seconde moitié est calculée
     * depuis l'autre bout, ce qui le garde croissant et précis jusqu'à τ = 1. */
    const float t = borner(tau);
    return (t <= 0.5f) ? profil_debut(t) : (1.0f - profil_debut(1.0f - t));
}

float traj_profil_derivee(float tau)
{
    /* 30τ² − 60τ³ + 30τ⁴ = 30 (τ(1 − τ))², forme précise près de τ = 1. */
    const float t = borner(tau);
    const float u = t * (1.0f - t);
    return 30.0f * u * u;
}

statut_t traj_duree_min(const int16_t depart[TRAJ_NB_ARTICULATIONS], const int16_t arrivee[TRAJ_NB_ARTICULATIONS],
                        const traj_limites_t *limites, uint32_t *duree_ms)
{
    if ((depart == NULL) || (arrivee == NULL) || (limites == NULL) || (duree_ms == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    if ((limites->v_max == 0U) || (limites->a_max == 0U))
    {
        return STATUT_HORS_LIMITES;
    }

    const float v_max = (float)limites->v_max;         /* 0,1°/s */
    const float a_max = (float)limites->a_max * 10.0f; /* °/s² → 0,1°/s² */
    float plus_longue_ms = 0.0f;

    for (uint32_t i = 0U; i < TRAJ_NB_ARTICULATIONS; i++)
    {
        const float course = fabsf((float)arrivee[i] - (float)depart[i]);
        /* Calcul direct en ms : les cas ronds (1875 ms, 2500 ms) restent exacts. */
        const float t_vitesse_ms = (VITESSE_MAX_PROFIL * MS_PAR_S) * course / v_max;
        const float t_accel_ms = MS_PAR_S * sqrtf(ACCEL_MAX_PROFIL * course / a_max);
        plus_longue_ms = fmaxf(plus_longue_ms, fmaxf(t_vitesse_ms, t_accel_ms));
    }
    *duree_ms = (uint32_t)ceilf(plus_longue_ms);
    return STATUT_OK;
}

statut_t traj_preparer(traj_t *traj, const int16_t depart[TRAJ_NB_ARTICULATIONS],
                       const int16_t arrivee[TRAJ_NB_ARTICULATIONS], uint16_t duree_ms,
                       const traj_limites_t *limites)
{
    if (traj == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }

    uint32_t duree_min_ms = 0U;
    const statut_t statut = traj_duree_min(depart, arrivee, limites, &duree_min_ms);
    if (statut != STATUT_OK)
    {
        return statut;
    }

    uint32_t duree = duree_ms;
    if (duree == 0U)
    {
        duree = duree_min_ms;
    }
    else if (duree < duree_min_ms)
    {
        return STATUT_HORS_LIMITES; /* trop rapide pour v_max ou a_max (ES-11) */
    }
    else
    {
        /* Durée demandée acceptée. */
    }

    for (uint32_t i = 0U; i < TRAJ_NB_ARTICULATIONS; i++)
    {
        traj->depart[i] = (float)depart[i];
        traj->delta[i] = (float)arrivee[i] - (float)depart[i];
    }
    traj->duree_ms = (float)duree;
    traj->t_ms = 0.0f;
    traj->k = 1.0f;
    traj->a_max = (float)limites->a_max * 10.0f;
    traj->en_arret = false;
    traj->fini = false;
    return STATUT_OK;
}

/* Vitesse de l'articulation i au temps t, si le temps s'écoulait normalement (k = 1), en 0,1°/s. */
static float pente(const traj_t *traj, uint32_t i, float t_ms)
{
    if (traj->duree_ms <= 0.0f)
    {
        return 0.0f;
    }
    return traj->delta[i] * traj_profil_derivee(t_ms / traj->duree_ms) * MS_PAR_S / traj->duree_ms;
}

static int16_t arrondir(float x)
{
    return (x >= 0.0f) ? (int16_t)(x + 0.5f) : (int16_t)(x - 0.5f);
}

static void consignes(const traj_t *traj, int16_t consigne[TRAJ_NB_ARTICULATIONS])
{
    const float tau = (traj->duree_ms > 0.0f) ? (traj->t_ms / traj->duree_ms) : 1.0f;
    const float s = traj_profil(tau);
    for (uint32_t i = 0U; i < TRAJ_NB_ARTICULATIONS; i++)
    {
        consigne[i] = arrondir(traj->depart[i] + (traj->delta[i] * s));
    }
}

/*
 * Un cycle d'arrêt contrôlé : le temps avance de k × 10 ms, puis k baisse autant que
 * possible tant qu'aucune articulation ne change de vitesse de plus de a_max × 10 ms.
 * Garder k est toujours permis (la trajectoire elle-même respecte a_max), donc la
 * borne trouvée ne dépasse jamais k.
 */
static void ralentir(traj_t *traj)
{
    const float t_suivant = fminf(traj->t_ms + (traj->k * PERIODE_MS), traj->duree_ms);
    const float dv_max = traj->a_max * (PERIODE_MS / MS_PAR_S);
    float k_suivant = 0.0f;

    for (uint32_t i = 0U; i < TRAJ_NB_ARTICULATIONS; i++)
    {
        const float vitesse = pente(traj, i, traj->t_ms) * traj->k;
        const float p = pente(traj, i, t_suivant);
        if (fabsf(p) > PENTE_NULLE)
        {
            /* |p·k' − vitesse| ≤ dv_max  ⇒  k' ≥ (vitesse·signe(p) − dv_max) / |p| */
            const float vitesse_dans_le_sens = (p > 0.0f) ? vitesse : -vitesse;
            k_suivant = fmaxf(k_suivant, (vitesse_dans_le_sens - dv_max) / fabsf(p));
        }
    }

    traj->t_ms = t_suivant;
    traj->k = fminf(k_suivant, traj->k);
    if (traj->k <= 0.0f)
    {
        traj->k = 0.0f;
        traj->fini = true;
    }
}

bool traj_avancer(traj_t *traj, int16_t consigne[TRAJ_NB_ARTICULATIONS])
{
    if ((traj == NULL) || (consigne == NULL))
    {
        return true;
    }

    if (!traj->fini)
    {
        if (traj->en_arret)
        {
            ralentir(traj);
        }
        else
        {
            traj->t_ms += PERIODE_MS;
        }
        if (traj->t_ms >= traj->duree_ms)
        {
            traj->t_ms = traj->duree_ms;
            traj->fini = true;
        }
    }

    consignes(traj, consigne);
    return traj->fini;
}

void traj_arreter(traj_t *traj)
{
    if ((traj == NULL) || traj->fini)
    {
        return;
    }
    traj->en_arret = true;
}

void traj_vitesses(const traj_t *traj, float vitesse[TRAJ_NB_ARTICULATIONS])
{
    if ((traj == NULL) || (vitesse == NULL))
    {
        return;
    }
    for (uint32_t i = 0U; i < TRAJ_NB_ARTICULATIONS; i++)
    {
        vitesse[i] = pente(traj, i, traj->t_ms) * traj->k;
    }
}
