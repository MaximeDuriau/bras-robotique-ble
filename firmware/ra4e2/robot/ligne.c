/**
 * @file ligne.c
 * @brief Mouvement cartésien en ligne droite (doc 08 § 4.2). Voir ligne.h.
 *
 * Tout est en float (FPU simple précision du Cortex-M33) : aucune constante double.
 * Angles en 0,1° (float) à l'intérieur, comme les consignes, pour mesurer les vitesses.
 */
#include "ligne.h"

#include <math.h>
#include <stddef.h>

#define PI_F               3.14159265f
#define DIXIEMES_PAR_RAD   (1800.0f / PI_F)
#define PERIODE_MS         ((float)TRAJ_PERIODE_MS)
#define MS_PAR_S           1000.0f
#define VITESSE_MAX_PROFIL 1.875f /* max de ds/dτ */
#define PENTE_NULLE        1e-3f  /* 0,1°/s : en dessous, l'articulation ne contraint pas l'arrêt */
#define MARGE_FREINAGE     0.9f

static int16_t arrondir(float x)
{
    return (x >= 0.0f) ? (int16_t)(x + 0.5f) : (int16_t)(x - 0.5f);
}

static void interpoler(const cine_pose_t *depart, const cine_pose_t *delta, float s, cine_pose_t *pose)
{
    pose->x = depart->x + (delta->x * s);
    pose->y = depart->y + (delta->y * s);
    pose->z = depart->z + (delta->z * s);
    pose->tangage = depart->tangage + (delta->tangage * s);
    pose->roulis = depart->roulis + (delta->roulis * s);
}

/* Angles (0,1°) qui placent l'outil sur `pose` ; false si inaccessible ou hors butées. */
static bool angles_pour(const cine_geometrie_t *geo, const butees_t *butees, const cine_pose_t *pose,
                        float q1_actuel, float q[LIGNE_NB_ARTICULATIONS])
{
    float rad[LIGNE_NB_ARTICULATIONS];
    int16_t arrondis[LIGNE_NB_ARTICULATIONS];
    if (cine_inverse(geo, pose, q1_actuel / DIXIEMES_PAR_RAD, rad) != STATUT_OK)
    {
        return false;
    }
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        q[i] = rad[i] * DIXIEMES_PAR_RAD;
        arrondis[i] = cine_dixiemes(rad[i]);
    }
    return butees_respectees(butees, arrondis);
}

/*
 * Vérifie les 51 points du trajet. Donne les angles d'arrivée et le plus grand
 * écart d'une articulation entre deux points voisins.
 */
static statut_t verifier_trajet(const cine_geometrie_t *geo, const butees_t *butees,
                                const int16_t depart[LIGNE_NB_ARTICULATIONS], const cine_pose_t *pose_depart,
                                const cine_pose_t *delta, int16_t arrivee[LIGNE_NB_ARTICULATIONS], float *ecart_max)
{
    float precedent[LIGNE_NB_ARTICULATIONS];
    float q[LIGNE_NB_ARTICULATIONS];
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        precedent[i] = (float)depart[i];
    }
    *ecart_max = 0.0f;

    for (uint32_t n = 0U; n <= LIGNE_NB_INTERVALLES; n++)
    {
        cine_pose_t pose;
        interpoler(pose_depart, delta, (float)n / (float)LIGNE_NB_INTERVALLES, &pose);
        if (!angles_pour(geo, butees, &pose, precedent[0], q))
        {
            return STATUT_HORS_ATTEINTE;
        }
        for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
        {
            const float ecart = fabsf(q[i] - precedent[i]);
            /* Départ : la solution coude en haut doit être la pose actuelle du bras.
             * Ensuite : un saut entre deux points voisins trahit une singularité. */
            if (ecart > ((n == 0U) ? LIGNE_ECART_DEPART : LIGNE_SAUT_MAX))
            {
                return STATUT_HORS_ATTEINTE;
            }
            *ecart_max = fmaxf(*ecart_max, ecart);
            precedent[i] = q[i];
        }
    }
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        arrivee[i] = arrondir(q[i]);
    }
    return STATUT_OK;
}

statut_t ligne_preparer(ligne_t *ligne, const cine_geometrie_t *geo, const butees_t *butees,
                        const int16_t depart[LIGNE_NB_ARTICULATIONS], const cine_pose_t *arrivee, uint16_t duree_ms,
                        const ligne_limites_t *limites)
{
    if ((ligne == NULL) || (geo == NULL) || (butees == NULL) || (depart == NULL) || (arrivee == NULL) ||
        (limites == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    if ((limites->v_max_articulaire == 0U) || (limites->a_max_articulaire == 0U) ||
        (limites->v_max_cartesienne == 0U))
    {
        return STATUT_HORS_LIMITES;
    }

    /* Pose de départ : cinématique directe des angles actuels. */
    float rad[LIGNE_NB_ARTICULATIONS];
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        rad[i] = cine_rad(depart[i]);
    }
    cine_pose_t pose_depart;
    cine_directe(geo, rad, &pose_depart);
    const cine_pose_t delta = {arrivee->x - pose_depart.x, arrivee->y - pose_depart.y, arrivee->z - pose_depart.z,
                               arrivee->tangage - pose_depart.tangage, arrivee->roulis - pose_depart.roulis};

    int16_t angles_arrivee[LIGNE_NB_ARTICULATIONS];
    float ecart_max = 0.0f;
    const statut_t statut = verifier_trajet(geo, butees, depart, &pose_depart, &delta, angles_arrivee, &ecart_max);
    if (statut != STATUT_OK)
    {
        return statut;
    }

    /* Durée minimale : la plus grande de trois bornes. Les limites sont déjà vérifiées,
     * traj_duree_min ne peut pas échouer ici. */
    const traj_limites_t lim_art = {limites->v_max_articulaire, limites->a_max_articulaire};
    uint32_t t_articulaire_ms = 0U;
    (void)traj_duree_min(depart, angles_arrivee, &lim_art, &t_articulaire_ms); /* départ → arrivée, dont a_max */
    const float distance = sqrtf((delta.x * delta.x) + (delta.y * delta.y) + (delta.z * delta.z));
    const float t_cartesien_ms = VITESSE_MAX_PROFIL * MS_PAR_S * distance / (float)limites->v_max_cartesienne;
    /* Le long du trajet : l'écart entre deux points voisins est parcouru en 1/50 de la
     * course, à une vitesse de profil d'au plus 1,875 fois la moyenne. */
    const float t_trajet_ms = VITESSE_MAX_PROFIL * MS_PAR_S * ecart_max * (float)LIGNE_NB_INTERVALLES /
                              (float)limites->v_max_articulaire;
    const uint32_t duree_min = (uint32_t)ceilf(fmaxf((float)t_articulaire_ms, fmaxf(t_cartesien_ms, t_trajet_ms)));

    uint32_t duree = duree_ms;
    if (duree == 0U)
    {
        duree = duree_min;
    }
    else if (duree < duree_min)
    {
        return STATUT_HORS_LIMITES; /* trop rapide (ES-11) */
    }
    else
    {
        /* Durée demandée acceptée. */
    }

    ligne->geo = geo;
    ligne->butees = butees;
    ligne->depart = pose_depart;
    ligne->delta = delta;
    ligne->duree_ms = (float)duree;
    ligne->t_ms = 0.0f;
    ligne->k = 1.0f;
    ligne->v_max = (float)limites->v_max_articulaire;
    ligne->a_max = (float)limites->a_max_articulaire * 10.0f;
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        ligne->q[i] = (float)depart[i];
        ligne->v[i] = 0.0f;
    }
    ligne->en_arret = false;
    ligne->interrompue = false;
    ligne->fini = false;
    return STATUT_OK;
}

/* Un cycle de freinage articulaire : chaque vitesse baisse de a_max × 10 ms, sans dépasser les butées. */
static void freiner(ligne_t *ligne)
{
    const float dv = ligne->a_max * (PERIODE_MS / MS_PAR_S);
    bool bouge = false;
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        float v = ligne->v[i];
        if (v > dv)
        {
            v -= dv;
        }
        else if (v < -dv)
        {
            v += dv;
        }
        else
        {
            v = 0.0f;
        }
        float q = ligne->q[i] + (v * (PERIODE_MS / MS_PAR_S));
        const float min = (float)ligne->butees->min[i];
        const float max = (float)ligne->butees->max[i];
        if ((q > max) || (q < min))
        {
            q = fminf(fmaxf(q, min), max);
            v = 0.0f;
        }
        ligne->q[i] = q;
        ligne->v[i] = v;
        bouge = bouge || (v != 0.0f);
    }
    ligne->fini = !bouge;
}

static void interrompre(ligne_t *ligne)
{
    ligne->interrompue = true;
    freiner(ligne);
}

/*
 * Arrêt contrôlé : comme pour le trajet articulaire (trajectoire.c), k baisse autant que
 * possible sans qu'aucune vitesse ne change de plus de a_max × 10 ms. La pente de chaque
 * articulation (sa vitesse si k valait 1) est estimée sur le pas qui vient d'être fait.
 */
static void ralentir(ligne_t *ligne, const float q_suivant[LIGNE_NB_ARTICULATIONS], float pas_ms)
{
    /* La pente est estimée avec un pas de retard : on vise 90 % de a_max (dépassement mesuré : 8 %). */
    const float dv = MARGE_FREINAGE * ligne->a_max * (PERIODE_MS / MS_PAR_S);
    float k_suivant = 0.0f;
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        const float p = (q_suivant[i] - ligne->q[i]) * MS_PAR_S / pas_ms;
        if (fabsf(p) > PENTE_NULLE)
        {
            /* |p·k' − p·k| ≤ dv  ⇒  k' ≥ k − dv / |p| */
            k_suivant = fmaxf(k_suivant, ligne->k - (dv / fabsf(p)));
        }
    }
    ligne->k = fminf(k_suivant, ligne->k);
}

static void suivre(ligne_t *ligne)
{
    const float pas_ms = fminf(ligne->k * PERIODE_MS, ligne->duree_ms - ligne->t_ms);
    const float t_suivant = ligne->t_ms + pas_ms;
    const float tau = (ligne->duree_ms > 0.0f) ? (t_suivant / ligne->duree_ms) : 1.0f;

    cine_pose_t pose;
    float q[LIGNE_NB_ARTICULATIONS];
    interpoler(&ligne->depart, &ligne->delta, traj_profil(tau), &pose);
    if (!angles_pour(ligne->geo, ligne->butees, &pose, ligne->q[0], q))
    {
        interrompre(ligne); /* pose devenue inaccessible */
        return;
    }
    const float ecart_max = ligne->v_max * LIGNE_MARGE_VITESSE * (PERIODE_MS / MS_PAR_S);
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        if (fabsf(q[i] - ligne->q[i]) > ecart_max)
        {
            interrompre(ligne); /* approche d'une singularité */
            return;
        }
    }

    if (ligne->en_arret && (pas_ms > 0.0f))
    {
        ralentir(ligne, q, pas_ms);
    }
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        ligne->v[i] = (q[i] - ligne->q[i]) * (MS_PAR_S / PERIODE_MS);
        ligne->q[i] = q[i];
    }
    ligne->t_ms = t_suivant;

    /* v garde la vitesse du dernier pas : quelques 0,1°/s au plus, le bras est arrêté au cycle suivant. */
    if ((ligne->t_ms >= ligne->duree_ms) || (ligne->k <= 0.0f))
    {
        ligne->k = fmaxf(ligne->k, 0.0f);
        ligne->fini = true;
    }
}

bool ligne_avancer(ligne_t *ligne, int16_t consigne[LIGNE_NB_ARTICULATIONS])
{
    if ((ligne == NULL) || (consigne == NULL))
    {
        return true;
    }
    if (!ligne->fini)
    {
        if (ligne->interrompue)
        {
            freiner(ligne);
        }
        else
        {
            suivre(ligne);
        }
    }
    for (uint32_t i = 0U; i < LIGNE_NB_ARTICULATIONS; i++)
    {
        consigne[i] = arrondir(ligne->q[i]);
    }
    return ligne->fini;
}

void ligne_arreter(ligne_t *ligne)
{
    if ((ligne == NULL) || ligne->fini)
    {
        return;
    }
    ligne->en_arret = true;
}
