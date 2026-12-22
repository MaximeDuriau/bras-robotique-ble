/**
 * @file scenario.c
 * @brief Scénario de démonstration. Voir scenario.h.
 */
#include "scenario.h"

#include <stddef.h>
#include <string.h>

#define CLIENT_CONNECTE 0x01U /* HEARTBEAT, bit 0 */
#define MODE_MAINTIEN   2U

static const msg_cible_articulaire_t CIBLE = {{300, 500, -900, 200, 450}, 0U};
/* CIBLE amène l'outil en (310, 179, 64) mm : ici, 40 mm plus bas, même orientation. */
static const msg_cible_pose_t LIGNE = {310, 179, 24, -200, 450, 0U, PLAN_POSE_LIGNE};

void scn_init(scenario_t *s)
{
    if (s != NULL)
    {
        (void)memset(s, 0, sizeof *s);
        scn_relancer(s);
    }
}

void scn_relancer(scenario_t *s)
{
    if (s != NULL)
    {
        s->etape = SCN_MAINTIEN;
        s->envoyee = false;
        s->pause = SCN_PAUSE_CYCLES; /* la première commande part tout de suite */
    }
}

void scn_battement(scenario_t *s, paquet_t *paquet)
{
    if ((s == NULL) || (paquet == NULL))
    {
        return;
    }
    msg_commande_t m;
    (void)memset(&m, 0, sizeof m);
    m.type = MSG_HEARTBEAT;
    m.seq = s->seq_battement;
    m.u.flags = CLIENT_CONNECTE;
    s->seq_battement++;
    (void)msg_encoder_commande(&m, paquet);
}

/* Commande de l'étape. */
static void commande(scn_etape_t etape, msg_commande_t *m)
{
    switch (etape)
    {
    case SCN_MAINTIEN:
        m->type = MSG_SET_MODE;
        m->u.mode = MODE_MAINTIEN;
        break;
    case SCN_LIGNE:
        m->type = MSG_MOVE_POSE;
        m->u.pose = LIGNE;
        break;
    case SCN_HOME:
        m->type = MSG_HOME;
        break;
    case SCN_ACQUITTER:
        m->type = MSG_ACK_FAULT;
        break;
    case SCN_ARTICULAIRE:
    case SCN_COLLISION:
    default:
        m->type = MSG_MOVE_JOINTS;
        m->u.articulaire = CIBLE;
        break;
    }
}

/* L'étape est finie : passe à la suivante. */
static void suivante(scenario_t *s)
{
    if (s->etape == SCN_ACQUITTER)
    {
        s->etape = SCN_ARTICULAIRE;
        s->tours++;
    }
    else
    {
        s->etape = (scn_etape_t)(s->etape + 1);
    }
    s->envoyee = false;
    s->pause = 0U;
}

void scn_cycle(scenario_t *s, etat_t etat, paquet_t *paquet)
{
    if ((s == NULL) || (paquet == NULL))
    {
        return;
    }
    const etat_t fin = (s->etape == SCN_COLLISION) ? ETAT_DEFAUT : ETAT_MAINTIEN;
    if (s->envoyee && (etat == fin))
    {
        suivante(s);
    }

    if (!s->envoyee && (s->pause >= SCN_PAUSE_CYCLES))
    {
        msg_commande_t m;
        (void)memset(&m, 0, sizeof m);
        commande(s->etape, &m);
        m.seq = s->seq;
        s->seq++;
        s->envoyee = true;
        (void)msg_encoder_commande(&m, paquet);
        return;
    }
    if (!s->envoyee)
    {
        s->pause++;
    }
    scn_battement(s, paquet);
}

void scn_reponses(scenario_t *s, const disp_reponses_t *reponses)
{
    if ((s == NULL) || (reponses == NULL))
    {
        return;
    }
    for (uint8_t i = 0U; i < reponses->n; i++)
    {
        msg_reponse_t r;
        if ((msg_decoder_reponse(&reponses->paquets[i], &r) != STATUT_OK) ||
            ((r.type == MSG_ACK) && (r.u.statut != (uint8_t)STATUT_OK)))
        {
            s->refus++;
        }
    }
}

bool scn_bras_bloque(const scenario_t *s)
{
    return (s != NULL) && (s->etape == SCN_COLLISION);
}
