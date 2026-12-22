/**
 * @file planification.c
 * @brief Commandes de mouvement : validation, préparation et exécution. Voir planification.h.
 */
#include "planification.h"

#include <stddef.h>
#include <string.h>

void mvt_init(mouvement_t *mvt)
{
    if (mvt == NULL)
    {
        return;
    }
    (void)memset(mvt, 0, sizeof *mvt);
    mvt->actif = false;
    mvt->type = MVT_ARTICULAIRE;
}

static bool config_valide(const plan_config_t *config)
{
    return (config != NULL) && (config->geo != NULL) && (config->butees != NULL);
}

/* Étape 2 : l'état permet-il de démarrer ? Essai sur une copie de la machine. */
static statut_t essayer_etat(const machine_t *m, source_t source, machine_t *essai)
{
    *essai = *m;
    return me_demarrer_mouvement(essai, source);
}

/* Fin d'une commande acceptée : machine et mouvement changent ensemble. */
static void valider(machine_t *m, const machine_t *essai, mouvement_t *mvt, const mouvement_t *nouveau)
{
    *mvt = *nouveau;
    mvt->actif = true;
    *m = *essai;
}

/* Trajet articulaire vers `cible`, dont les valeurs et l'état sont déjà vérifiés. */
static statut_t preparer_articulaire(const plan_config_t *config, const int16_t actuels[PLAN_NB_ARTICULATIONS],
                                     const int16_t cible[PLAN_NB_ARTICULATIONS], uint16_t duree_ms,
                                     mouvement_t *nouveau)
{
    const traj_limites_t limites = {config->limites.v_max_articulaire, config->limites.a_max_articulaire};
    nouveau->type = MVT_ARTICULAIRE;
    return traj_preparer(&nouveau->traj, actuels, cible, duree_ms, &limites);
}

statut_t plan_articulaire(machine_t *m, const plan_config_t *config, source_t source,
                          const int16_t actuels[PLAN_NB_ARTICULATIONS], const int16_t cible[PLAN_NB_ARTICULATIONS],
                          uint16_t duree_ms, mouvement_t *mvt)
{
    if ((m == NULL) || !config_valide(config) || (actuels == NULL) || (cible == NULL) || (mvt == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    /* 1. Valeurs. */
    if (!butees_respectees(config->butees, cible))
    {
        return STATUT_HORS_LIMITES;
    }
    /* 2. État. */
    machine_t essai;
    statut_t statut = essayer_etat(m, source, &essai);
    if (statut != STATUT_OK)
    {
        return statut;
    }
    /* 3. Faisabilité. */
    mouvement_t nouveau;
    mvt_init(&nouveau);
    statut = preparer_articulaire(config, actuels, cible, duree_ms, &nouveau);
    if (statut != STATUT_OK)
    {
        return statut;
    }
    valider(m, &essai, mvt, &nouveau);
    return STATUT_OK;
}

statut_t plan_pose(machine_t *m, const plan_config_t *config, source_t source,
                   const int16_t actuels[PLAN_NB_ARTICULATIONS], const plan_pose_t *pose, uint16_t duree_ms,
                   uint8_t type, mouvement_t *mvt)
{
    if ((m == NULL) || !config_valide(config) || (actuels == NULL) || (pose == NULL) || (mvt == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    /* 1. Valeurs. */
    if (type > PLAN_POSE_LIGNE)
    {
        return STATUT_HORS_LIMITES;
    }
    /* 2. État. */
    machine_t essai;
    statut_t statut = essayer_etat(m, source, &essai);
    if (statut != STATUT_OK)
    {
        return statut;
    }
    /* 3. Faisabilité. Unités de la liaison (mm, 0,1°) → mm et rad. */
    const cine_pose_t cible = {(float)pose->x, (float)pose->y, (float)pose->z, cine_rad(pose->tangage),
                               cine_rad(pose->roulis)};
    mouvement_t nouveau;
    mvt_init(&nouveau);
    if (type == PLAN_POSE_LIGNE)
    {
        nouveau.type = MVT_LIGNE;
        statut = ligne_preparer(&nouveau.ligne, config->geo, config->butees, actuels, &cible, duree_ms,
                                &config->limites);
    }
    else
    {
        int16_t angles[PLAN_NB_ARTICULATIONS];
        statut = cine_inverse_butees(config->geo, config->butees, &cible, actuels[0], angles);
        if (statut == STATUT_OK)
        {
            statut = preparer_articulaire(config, actuels, angles, duree_ms, &nouveau);
        }
    }
    if (statut != STATUT_OK)
    {
        return statut;
    }
    valider(m, &essai, mvt, &nouveau);
    return STATUT_OK;
}

statut_t plan_home(machine_t *m, const plan_config_t *config, source_t source,
                   const int16_t actuels[PLAN_NB_ARTICULATIONS], mouvement_t *mvt)
{
    if (config == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    return plan_articulaire(m, config, source, actuels, config->repos, 0U, mvt);
}

bool mvt_avancer(mouvement_t *mvt, bool arret, int16_t consigne[PLAN_NB_ARTICULATIONS])
{
    if ((mvt == NULL) || (consigne == NULL) || !mvt->actif)
    {
        return true;
    }
    bool fini;
    if (mvt->type == MVT_LIGNE)
    {
        if (arret)
        {
            ligne_arreter(&mvt->ligne);
        }
        fini = ligne_avancer(&mvt->ligne, consigne);
    }
    else
    {
        if (arret)
        {
            traj_arreter(&mvt->traj);
        }
        fini = traj_avancer(&mvt->traj, consigne);
    }
    if (fini)
    {
        mvt->actif = false;
    }
    return fini;
}

bool mvt_interrompu(const mouvement_t *mvt)
{
    return (mvt != NULL) && (mvt->type == MVT_LIGNE) && mvt->ligne.interrompue;
}
