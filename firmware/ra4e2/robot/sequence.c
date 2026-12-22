/**
 * @file sequence.c
 * @brief Séquences de points : enregistrement et rejeu. Voir sequence.h.
 */
#include "sequence.h"

#include <stddef.h>
#include <string.h>

/* --- Banque ------------------------------------------------------------------------------ */

void seq_banque_init(seq_banque_t *banque)
{
    if (banque == NULL)
    {
        return;
    }
    (void)memset(banque, 0, sizeof *banque);
}

statut_t seq_vider(seq_banque_t *banque, uint8_t numero)
{
    if (banque == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (numero >= SEQ_NB_SEQUENCES)
    {
        return STATUT_HORS_LIMITES;
    }
    banque->sequences[numero].n = 0U;
    return STATUT_OK;
}

statut_t seq_ajouter(seq_banque_t *banque, uint8_t numero, const butees_t *butees,
                     const int16_t angles[SEQ_NB_ARTICULATIONS], int16_t pince)
{
    if ((banque == NULL) || (butees == NULL) || (angles == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    if ((numero >= SEQ_NB_SEQUENCES) || (banque->sequences[numero].n >= SEQ_NB_POINTS) ||
        !butees_respectees(butees, angles) || (pince < 0) || (pince > SEQ_PINCE_MAX))
    {
        return STATUT_HORS_LIMITES;
    }
    sequence_t *s = &banque->sequences[numero];
    seq_point_t *p = &s->points[s->n];
    (void)memcpy(p->angles, angles, sizeof p->angles);
    p->pince = pince;
    s->n++;
    return STATUT_OK;
}

uint8_t seq_non_vides(const seq_banque_t *banque)
{
    uint8_t bits = 0U;
    if (banque == NULL)
    {
        return bits;
    }
    for (uint8_t i = 0U; i < SEQ_NB_SEQUENCES; i++)
    {
        if (banque->sequences[i].n > 0U)
        {
            bits |= (uint8_t)(1U << i);
        }
    }
    return bits;
}

/* --- Rejeu ------------------------------------------------------------------------------- */

void seq_lecteur_init(seq_lecteur_t *lecteur)
{
    if (lecteur == NULL)
    {
        return;
    }
    (void)memset(lecteur, 0, sizeof *lecteur);
    lecteur->actif = false;
    lecteur->phase = SEQ_PHASE_TRAJET;
}

/* Trajet en durée minimale de `depart` au point `point` de la séquence rejouée. */
static statut_t vers_le_point(seq_lecteur_t *lecteur, const sequence_t *s, uint8_t point,
                              const int16_t depart[SEQ_NB_ARTICULATIONS], const traj_limites_t *limites)
{
    lecteur->point = point;
    lecteur->phase = SEQ_PHASE_TRAJET;
    return traj_preparer(&lecteur->traj, depart, s->points[point].angles, 0U, limites);
}

statut_t seq_rejouer(seq_lecteur_t *lecteur, machine_t *m, const seq_banque_t *banque, uint8_t numero,
                     bool boucle, source_t source, const traj_limites_t *limites,
                     const int16_t consigne[SEQ_NB_ARTICULATIONS])
{
    if ((lecteur == NULL) || (m == NULL) || (banque == NULL) || (limites == NULL) || (consigne == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    /* 1. Valeurs. */
    if (numero >= SEQ_NB_SEQUENCES)
    {
        return STATUT_HORS_LIMITES;
    }
    /* 2. État, sur une copie de la machine. */
    machine_t essai = *m;
    statut_t statut = me_demarrer_mouvement(&essai, source);
    if (statut != STATUT_OK)
    {
        return statut;
    }
    /* 3. Faisabilité : au moins un point, premier trajet possible. */
    const sequence_t *s = &banque->sequences[numero];
    if (s->n == 0U)
    {
        return STATUT_REFUSE_ETAT;
    }
    seq_lecteur_t nouveau;
    seq_lecteur_init(&nouveau);
    statut = vers_le_point(&nouveau, s, 0U, consigne, limites);
    if (statut != STATUT_OK)
    {
        return statut;
    }
    nouveau.actif = true;
    nouveau.boucle = boucle;
    nouveau.numero = numero;
    *lecteur = nouveau;
    *m = essai;
    return STATUT_OK;
}

static bool terminer(seq_lecteur_t *lecteur)
{
    lecteur->actif = false;
    return true;
}

bool seq_avancer(seq_lecteur_t *lecteur, const seq_banque_t *banque, const traj_limites_t *limites, bool arret,
                 int16_t consigne[SEQ_NB_ARTICULATIONS], int16_t *pince)
{
    if ((lecteur == NULL) || !lecteur->actif || (banque == NULL) || (limites == NULL) || (consigne == NULL) ||
        (pince == NULL))
    {
        return true;
    }
    const sequence_t *s = &banque->sequences[lecteur->numero];
    if (lecteur->point >= s->n)
    {
        return terminer(lecteur); /* séquence vidée en route : le dispatcher l'interdit */
    }
    const seq_point_t *p = &s->points[lecteur->point];

    if (lecteur->phase == SEQ_PHASE_TRAJET)
    {
        if (arret)
        {
            traj_arreter(&lecteur->traj); /* sans effet si l'arrêt est déjà commencé */
        }
        if (!traj_avancer(&lecteur->traj, consigne))
        {
            return false;
        }
        if (arret)
        {
            return terminer(lecteur); /* arrêt contrôlé fini, sur le chemin */
        }
        /* Arrivé : la pince bouge pendant la pause. */
        *pince = p->pince;
        lecteur->phase = SEQ_PHASE_PAUSE;
        lecteur->pause = 0U;
        return false;
    }

    /* Pause : le bras est arrêté sur le point (la trajectoire y a écrit la consigne exacte). */
    if (arret)
    {
        return terminer(lecteur);
    }
    lecteur->pause++;
    if (lecteur->pause < SEQ_PAUSE_CYCLES)
    {
        return false;
    }
    uint8_t suivant = (uint8_t)(lecteur->point + 1U);
    if (suivant >= s->n)
    {
        if (!lecteur->boucle)
        {
            return terminer(lecteur);
        }
        suivant = 0U;
    }
    if (vers_le_point(lecteur, s, suivant, consigne, limites) != STATUT_OK) /* sans saut */
    {
        return terminer(lecteur); /* limites nulles : refusées par msg_params_valides() */
    }
    return false;
}

uint8_t seq_point_courant(const seq_lecteur_t *lecteur)
{
    if ((lecteur == NULL) || !lecteur->actif)
    {
        return SEQ_AUCUN_POINT;
    }
    return lecteur->point;
}
