/**
 * @file cinematique.c
 * @brief Cinématique directe et inverse (doc 08 § 2 et § 3). Voir cinematique.h.
 *
 * Tout est en float (FPU simple précision du Cortex-M33) : aucune constante double.
 */
#include "cinematique.h"

#include <math.h>
#include <stddef.h>

#define PI_F               3.14159265f
#define DEUX_PI_F          (2.0f * PI_F)
#define DIXIEMES_PAR_RAD   (1800.0f / PI_F)
#define DIXIEMES_MAX       32767.0f
#define RAYON_SINGULIER_MM 1.0f  /* outil à moins de 1 mm de l'axe de la base : q1 indéterminé */
#define TOLERANCE_COSINUS  1e-5f /* bras tendu : le cosinus calculé dépasse 1 de quelques ulp */

/* Dimensions du modèle URDF so101_new_calib (doc 08 § 1), en mm. */
const cine_geometrie_t CINE_GEOMETRIE_SO101 = {
    116.6000f, /* h0 */
    30.3992f,  /* r0 */
    116.0000f, /* L1 */
    135.0002f, /* L2 */
    159.4232f, /* L3, jusqu'à gripper_frame_link */
    {0.0f, 0.0f, 0.0f},
};

/* Ramène un angle dans [−π, π]. */
static float ramener(float angle)
{
    return remainderf(angle, DEUX_PI_F);
}

void cine_directe(const cine_geometrie_t *geo, const float q[CINE_NB_ARTICULATIONS], cine_pose_t *pose)
{
    if ((geo == NULL) || (q == NULL) || (pose == NULL))
    {
        return;
    }
    const float theta1 = q[1] + geo->decalage[0];
    const float theta2 = q[1] + q[2] + geo->decalage[1];
    const float theta3 = q[1] + q[2] + q[3] + geo->decalage[2];

    const float r = geo->r0 + (geo->l1 * cosf(theta1)) + (geo->l2 * cosf(theta2)) + (geo->l3 * cosf(theta3));
    pose->z = geo->h0 + (geo->l1 * sinf(theta1)) + (geo->l2 * sinf(theta2)) + (geo->l3 * sinf(theta3));
    pose->x = r * cosf(q[0]);
    pose->y = r * sinf(q[0]);
    pose->tangage = ramener(theta3);
    pose->roulis = ramener(q[4]);
}

static bool pose_finie(const cine_pose_t *pose)
{
    return isfinite(pose->x) && isfinite(pose->y) && isfinite(pose->z) && isfinite(pose->tangage) &&
           isfinite(pose->roulis);
}

statut_t cine_inverse(const cine_geometrie_t *geo, const cine_pose_t *pose, float q1_actuel,
                      float q[CINE_NB_ARTICULATIONS])
{
    if ((geo == NULL) || (pose == NULL) || (q == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (!pose_finie(pose) || !isfinite(q1_actuel))
    {
        return STATUT_HORS_ATTEINTE;
    }

    /* 1. Base. Sur son axe, l'orientation est indéterminée : on garde l'actuelle. */
    const float q1 = (hypotf(pose->x, pose->y) < RAYON_SINGULIER_MM) ? q1_actuel : atan2f(pose->y, pose->x);

    /* 2-3. Distance horizontale dans le plan du bras, puis point du poignet. */
    const float r = (pose->x * cosf(q1)) + (pose->y * sinf(q1));
    const float rw = r - geo->r0 - (geo->l3 * cosf(pose->tangage));
    const float zw = pose->z - geo->h0 - (geo->l3 * sinf(pose->tangage));

    /* 4. Loi des cosinus dans le triangle épaule, coude, poignet. */
    float c = ((rw * rw) + (zw * zw) - (geo->l1 * geo->l1) - (geo->l2 * geo->l2)) / (2.0f * geo->l1 * geo->l2);
    if (!(fabsf(c) <= 1.0f + TOLERANCE_COSINUS))
    {
        return STATUT_HORS_ATTEINTE; /* trop loin, trop près (ou géométrie dégénérée) */
    }
    c = fminf(fmaxf(c, -1.0f), 1.0f);

    /* 5-7. Coude en haut : angle relatif des segments 1 et 2 négatif. */
    const float beta = -acosf(c);
    const float theta1 = atan2f(zw, rw) - atan2f(geo->l2 * sinf(beta), geo->l1 + (geo->l2 * cosf(beta)));
    const float theta2 = theta1 + beta;

    float resultat[CINE_NB_ARTICULATIONS];
    resultat[0] = ramener(q1);
    resultat[1] = ramener(theta1 - geo->decalage[0]);
    resultat[2] = ramener(beta - (geo->decalage[1] - geo->decalage[0]));
    resultat[3] = ramener(pose->tangage - theta2 - (geo->decalage[2] - geo->decalage[1]));
    resultat[4] = ramener(pose->roulis); /* 8. */

    for (uint32_t i = 0U; i < CINE_NB_ARTICULATIONS; i++)
    {
        q[i] = resultat[i];
    }
    return STATUT_OK;
}

statut_t cine_inverse_butees(const cine_geometrie_t *geo, const butees_t *butees, const cine_pose_t *pose,
                             int16_t q1_actuel, int16_t angles[CINE_NB_ARTICULATIONS])
{
    if ((butees == NULL) || (angles == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }

    float q[CINE_NB_ARTICULATIONS];
    const statut_t statut = cine_inverse(geo, pose, cine_rad(q1_actuel), q);
    if (statut != STATUT_OK)
    {
        return statut;
    }

    /* 9. Butées : une pose atteignable hors butées est refusée, jamais tronquée (EF-04). */
    int16_t resultat[CINE_NB_ARTICULATIONS];
    for (uint32_t i = 0U; i < CINE_NB_ARTICULATIONS; i++)
    {
        resultat[i] = cine_dixiemes(q[i]);
    }
    if (!butees_respectees(butees, resultat))
    {
        return STATUT_HORS_ATTEINTE;
    }
    for (uint32_t i = 0U; i < CINE_NB_ARTICULATIONS; i++)
    {
        angles[i] = resultat[i];
    }
    return STATUT_OK;
}

float cine_rad(int16_t dixiemes)
{
    return (float)dixiemes / DIXIEMES_PAR_RAD;
}

int16_t cine_dixiemes(float rad)
{
    if (!isfinite(rad))
    {
        return 0;
    }
    const float v = fminf(fmaxf(rad * DIXIEMES_PAR_RAD, -DIXIEMES_MAX), DIXIEMES_MAX);
    return (v >= 0.0f) ? (int16_t)(v + 0.5f) : (int16_t)(v - 0.5f);
}
