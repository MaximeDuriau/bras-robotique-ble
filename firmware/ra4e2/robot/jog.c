/**
 * @file jog.c
 * @brief Pilotage manuel (doc 08 § 4.4). Voir jog.h.
 *
 * Vitesses en unités de l'axe par seconde (0,1°/s ou mm/s), positions en 0,1° (float).
 * Freinage en temps discret : à chaque cycle la vitesse baisse au plus de dv, et le
 * déplacement d'un cycle vaut v × 10 ms. Depuis v = m·dv, la distance d'arrêt vaut donc
 * dv·dt·f(m), avec f(m) = (n + 1)·m − n(n + 1)/2 et n = ⌊m⌋ (somme de m, m − 1, …, m − n).
 * En suivant la plus grande vitesse permise par la distance restante, on décélère
 * exactement de dv par cycle et on s'arrête pile sur la limite.
 */
#include "jog.h"

#include <math.h>
#include <stddef.h>

#define PI_F             3.14159265f
#define DIXIEMES_PAR_RAD (1800.0f / PI_F)
#define DT               ((float)JOG_PERIODE_MS / 1000.0f)

void jog_init(jog_t *jog)
{
    if (jog != NULL)
    {
        *jog = (jog_t){0};
    }
}

static int16_t arrondir(float x)
{
    return (x >= 0.0f) ? (int16_t)(x + 0.5f) : (int16_t)(x - 0.5f);
}

static void pose_actuelle(jog_t *jog)
{
    float rad[JOG_NB_ARTICULATIONS];
    for (size_t i = 0U; i < JOG_NB_ARTICULATIONS; i++)
    {
        rad[i] = jog->q[i] / DIXIEMES_PAR_RAD;
    }
    cine_directe(jog->geo, rad, &jog->pose);
}

statut_t jog_demarrer(jog_t *jog, const cine_geometrie_t *geo, const butees_t *butees,
                      const int16_t consigne[JOG_NB_ARTICULATIONS])
{
    if ((jog == NULL) || (geo == NULL) || (butees == NULL) || (consigne == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    jog_init(jog);
    jog->geo = geo;
    jog->butees = butees;
    for (size_t i = 0U; i < JOG_NB_ARTICULATIONS; i++)
    {
        jog->q[i] = (float)consigne[i];
    }
    jog->repere = JOG_REPERE_ARTICULAIRE;
    jog->axe = 1U;
    jog->repere_actif = JOG_REPERE_ARTICULAIRE;
    jog->axe_actif = 1U;
    pose_actuelle(jog);
    jog->actif = true;
    return STATUT_OK;
}

statut_t jog_ordre(jog_t *jog, uint8_t repere, uint8_t axe, int16_t vitesse)
{
    if (jog == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (!jog->actif)
    {
        return STATUT_REFUSE_ETAT;
    }
    const bool valide = ((repere == JOG_REPERE_ARTICULAIRE) && (axe >= 1U) && (axe <= JOG_NB_ARTICULATIONS)) ||
                        ((repere == JOG_REPERE_CARTESIEN) && (axe < JOG_NB_ARTICULATIONS));
    if (!valide)
    {
        return STATUT_HORS_LIMITES;
    }
    jog->repere = repere;
    jog->axe = axe;
    jog->vitesse = vitesse;
    return STATUT_OK;
}

/* --- Freinage ----------------------------------------------------------------------------- */

/* v rapprochée de cible d'au plus dv. */
static float rampe(float v, float cible, float dv)
{
    if (cible > v + dv)
    {
        return v + dv;
    }
    if (cible < v - dv)
    {
        return v - dv;
    }
    return cible;
}

/* Distance d'arrêt depuis la vitesse v ≥ 0, ce cycle compris. */
static float distance_arret(float v, float dv)
{
    const float m = v / dv;
    const float n = floorf(m);
    return (((n + 1.0f) * m) - ((n * (n + 1.0f)) / 2.0f)) * dv * DT;
}

/* Plus grande vitesse ≥ 0 dont la distance d'arrêt ne dépasse pas d. */
static float vitesse_permise(float d, float dv)
{
    if (d <= 0.0f)
    {
        return 0.0f;
    }
    const float u = d / (dv * DT);
    /* n(n + 1)/2 ≤ u : une erreur d'arrondi sur n ne change v que de l'ordre du float. */
    const float n = floorf((sqrtf(1.0f + (8.0f * u)) - 1.0f) / 2.0f);
    const float m = (u + ((n * (n + 1.0f)) / 2.0f)) / (n + 1.0f);
    return m * dv;
}

/* --- Articulaire -------------------------------------------------------------------------- */

static void avancer_articulaire(jog_t *jog, float cible, float dv)
{
    const size_t i = (size_t)jog->axe_actif - 1U;
    const float haut = (float)jog->butees->max[i];
    const float bas = (float)jog->butees->min[i];
    float v = rampe(jog->v, cible, dv);
    if (v > 0.0f)
    {
        v = fminf(v, vitesse_permise(haut - jog->q[i], dv));
    }
    else
    {
        v = fmaxf(v, -vitesse_permise(jog->q[i] - bas, dv));
    }
    /* Le dernier pas tombe sur la butée à l'erreur du float près, bien en deçà de l'arrondi à 0,1°. */
    jog->q[i] += v * DT;
    jog->v = v;
}

/* --- Cartésien ---------------------------------------------------------------------------- */

/* Pose décalée de d (mm, ou 0,1° pour tangage et roulis) sur l'axe actif. */
static cine_pose_t decaler(const jog_t *jog, float d)
{
    cine_pose_t p = jog->pose;
    switch (jog->axe_actif)
    {
    case 0U:
        p.x += d;
        break;
    case 1U:
        p.y += d;
        break;
    case 2U:
        p.z += d;
        break;
    case 3U:
        p.tangage += d / DIXIEMES_PAR_RAD;
        break;
    default:
        p.roulis += d / DIXIEMES_PAR_RAD;
        break;
    }
    return p;
}

/* Angles (0,1°) de la pose décalée de d ; false si inaccessible ou hors butées. */
static bool angles_pour(const jog_t *jog, float d, float q[JOG_NB_ARTICULATIONS])
{
    const cine_pose_t p = decaler(jog, d);
    float rad[JOG_NB_ARTICULATIONS];
    int16_t arrondis[JOG_NB_ARTICULATIONS];
    if (cine_inverse(jog->geo, &p, jog->q[0] / DIXIEMES_PAR_RAD, rad) != STATUT_OK)
    {
        return false;
    }
    for (size_t i = 0U; i < JOG_NB_ARTICULATIONS; i++)
    {
        q[i] = rad[i] * DIXIEMES_PAR_RAD;
        arrondis[i] = arrondir(q[i]);
    }
    return butees_respectees(jog->butees, arrondis);
}

/* Plus grand écart d'une articulation avec la consigne actuelle, en 0,1°. */
static float saut(const jog_t *jog, const float q[JOG_NB_ARTICULATIONS])
{
    float max = 0.0f;
    for (size_t i = 0U; i < JOG_NB_ARTICULATIONS; i++)
    {
        max = fmaxf(max, fabsf(q[i] - jog->q[i]));
    }
    return max;
}

static void avancer_cartesien(jog_t *jog, float cible, float dv, float v_max_art)
{
    float q[JOG_NB_ARTICULATIONS];
    float v = rampe(jog->v, cible, dv);

    /* 1. Vitesse des articulations : réduite à v_max_art, sans freiner plus fort que la rampe. */
    if ((v != 0.0f) && angles_pour(jog, v * DT, q))
    {
        const float v_art = saut(jog, q) / DT;
        if (v_art > v_max_art)
        {
            const float plancher = fmaxf(fabsf(jog->v) - dv, 0.0f);
            v = copysignf(fmaxf(fabsf(v) * (v_max_art / v_art), plancher), v);
        }
    }

    /* 2. Point d'arrêt : accessible et dans les butées, sinon on freine. */
    if ((v != 0.0f) && !angles_pour(jog, copysignf(distance_arret(fabsf(v), dv), v), q))
    {
        v = rampe(jog->v, 0.0f, dv);
    }

    /* 3. Le pas lui-même. */
    if (v != 0.0f)
    {
        if (!angles_pour(jog, v * DT, q) || (saut(jog, q) > (JOG_MARGE_SAUT * v_max_art * DT)))
        {
            jog->v = 0.0f; /* inaccessible, hors butées, ou bascule de coude */
            return;
        }
        jog->pose = decaler(jog, v * DT);
        for (size_t i = 0U; i < JOG_NB_ARTICULATIONS; i++)
        {
            jog->q[i] = q[i];
        }
    }
    jog->v = v;
}

/* --- Cycle -------------------------------------------------------------------------------- */

bool jog_avancer(jog_t *jog, const ligne_limites_t *limites, bool arret, int16_t consigne[JOG_NB_ARTICULATIONS])
{
    if ((jog == NULL) || (limites == NULL) || (consigne == NULL) || !jog->actif)
    {
        return true;
    }

    /* À l'arrêt, on passe à l'axe demandé. */
    if ((jog->v == 0.0f) && ((jog->repere != jog->repere_actif) || (jog->axe != jog->axe_actif)))
    {
        jog->repere_actif = jog->repere;
        jog->axe_actif = jog->axe;
        if (jog->repere_actif == JOG_REPERE_CARTESIEN)
        {
            pose_actuelle(jog);
        }
    }

    const float v_max_art = (float)limites->v_max_articulaire;
    const float dv_art = (float)limites->a_max_articulaire * 10.0f * DT; /* °/s² → 0,1°/s par cycle */
    const bool lineaire = (jog->repere_actif == JOG_REPERE_CARTESIEN) && (jog->axe_actif < 3U);
    const float v_max = lineaire ? (float)limites->v_max_cartesienne : v_max_art;
    /* Même durée de mise en vitesse qu'en articulaire. */
    const float dv = lineaire ? (dv_art * v_max / v_max_art) : dv_art;

    const bool suivre = !arret && (jog->repere == jog->repere_actif) && (jog->axe == jog->axe_actif);
    const float cible = suivre ? fmaxf(-v_max, fminf(v_max, (float)jog->vitesse)) : 0.0f;

    if (jog->repere_actif == JOG_REPERE_ARTICULAIRE)
    {
        avancer_articulaire(jog, cible, dv);
    }
    else
    {
        avancer_cartesien(jog, cible, dv, v_max_art);
    }

    for (size_t i = 0U; i < JOG_NB_ARTICULATIONS; i++)
    {
        consigne[i] = arrondir(jog->q[i]);
    }
    if (arret && (jog->v == 0.0f))
    {
        jog->actif = false;
        return true;
    }
    return false;
}
