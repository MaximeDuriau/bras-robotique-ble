/**
 * @file passerelle.c
 * @brief Côté WB09KE de la liaison avec la RA4E2. Voir passerelle.h.
 */
#include "passerelle.h"

#include <string.h>

#define SEQ_DEMARRAGE 0U /* INFO spontané : premier message de la RA4E2 */
#define FLAG_CLIENT   0x01U

void pas_init(passerelle_t *p)
{
    if (p != NULL)
    {
        (void)memset(p, 0, sizeof *p);
        p->seq = SEQ_DEMARRAGE + 1U;
        p->a_synchroniser = true;
        p->params_a_lire = true;
    }
}

static void noter(passerelle_t *p, uint8_t type, pas_issue_t issue, statut_t statut)
{
    if (p->n_resultats == PAS_RESULTATS)
    {
        p->n_resultats--;
        (void)memmove(&p->resultats[0], &p->resultats[1], p->n_resultats * sizeof p->resultats[0]);
    }
    const pas_resultat_t r = {type, issue, statut};
    p->resultats[p->n_resultats] = r;
    p->n_resultats++;
}

/* La commande en cours est finie. */
static void terminer(passerelle_t *p, pas_issue_t issue, statut_t statut)
{
    p->occupe = false;
    if (!p->interne)
    {
        p->sans_reponse = (issue == PAS_ABANDONNEE);
        noter(p, p->en_cours.type, issue, statut);
    }
}

static void vider_file(passerelle_t *p)
{
    for (uint8_t i = 0U; i < p->n_file; i++)
    {
        noter(p, p->file[i].type, PAS_ANNULEE, STATUT_OK);
    }
    p->n_file = 0U;
    p->jog_du = false;
}

/* Liaison perdue ou RA4E2 redémarrée : plus rien de ce qui attendait n'a de sens. */
static void tout_annuler(passerelle_t *p)
{
    if (p->occupe)
    {
        terminer(p, PAS_ANNULEE, STATUT_OK);
    }
    vider_file(p);
    p->a_synchroniser = true;
    p->params_a_lire = true;
}

bool pas_commander(passerelle_t *p, const msg_commande_t *cmd)
{
    paquet_t essai;
    if ((p == NULL) || (cmd == NULL) || !p->joignable || (msg_encoder_commande(cmd, &essai) != STATUT_OK) ||
        !msg_acquittee(cmd->type))
    {
        return false;
    }
    if (cmd->type == MSG_STOP)
    {
        /* Le GET_INFO de synchronisation reste : sans lui, STOP pourrait passer pour une réémission. */
        if (p->occupe && !p->a_synchroniser)
        {
            terminer(p, PAS_ANNULEE, STATUT_OK);
        }
        vider_file(p);
    }
    if (p->n_file == PAS_FILE)
    {
        return false;
    }
    p->file[p->n_file] = *cmd;
    p->n_file++;
    return true;
}

bool pas_jog(passerelle_t *p, const msg_jog_t *jog)
{
    if ((p == NULL) || (jog == NULL) || !p->joignable)
    {
        return false;
    }
    p->jog = *jog;
    p->jog_du = true;
    return true;
}

void pas_client(passerelle_t *p, bool connecte)
{
    if ((p == NULL) || (connecte == ((p->flags & FLAG_CLIENT) != 0U)))
    {
        return;
    }
    p->flags ^= FLAG_CLIENT;
    p->heartbeat_envoye = false;
    tout_annuler(p);
}

static void ack_recu(passerelle_t *p, const msg_reponse_t *r)
{
    if (!p->occupe || (r->seq != p->en_cours.seq))
    {
        p->inattendus++; /* ACK en retard d'une commande annulée ou déjà acquittée */
        return;
    }
    if (p->en_cours.type == MSG_GET_INFO)
    {
        p->a_synchroniser = false;
    }
    if (p->en_cours.type == MSG_GET_PARAMS)
    {
        p->params_a_lire = false;
        p->redemarre = false;
    }
    if (p->en_cours.type == MSG_SET_PARAMS)
    {
        p->params_a_lire = true; /* pour que le client relise les valeurs vraiment en service */
    }
    terminer(p, PAS_ACQUITTEE, r->u.statut);
}

/* INFO et télémétries partagent un compteur de SEQ : un trou est une trame perdue. */
static void suivre_seq(passerelle_t *p, uint8_t seq)
{
    if (p->seq_tele_connu)
    {
        p->trames_perdues += (uint8_t)(seq - p->seq_tele - 1U);
    }
    p->seq_tele = seq;
    p->seq_tele_connu = true;
}

static void info_recue(passerelle_t *p, const msg_reponse_t *r)
{
    p->info = r->u.info;
    p->info_connue = true;
    if (r->seq != SEQ_DEMARRAGE)
    {
        return; /* réponse à notre GET_INFO */
    }
    /* INFO spontané : la RA4E2 vient de démarrer. */
    if (p->deja_joignable)
    {
        p->redemarrages++;
        p->redemarre = true;
    }
    p->seq_tele_connu = false;
    suivre_seq(p, r->seq);
    tout_annuler(p);
}

void pas_recu(passerelle_t *p, const paquet_t *paquet, uint32_t maintenant_ms)
{
    msg_reponse_t r;
    if (p == NULL)
    {
        return;
    }
    if (msg_decoder_reponse(paquet, &r) != STATUT_OK)
    {
        p->inattendus++;
        return;
    }
    switch (r.type)
    {
    case MSG_ACK:
        ack_recu(p, &r);
        break;
    case MSG_TELEMETRY_JOINTS:
        suivre_seq(p, r.seq);
        p->articulaire = r.u.articulaire;
        p->t_telemetrie = maintenant_ms;
        p->joignable = true;
        p->deja_joignable = true;
        break;
    case MSG_TELEMETRY_POSE:
        suivre_seq(p, r.seq);
        p->pose = r.u.pose;
        p->pose_connue = true;
        break;
    case MSG_PARAMS:
        p->params = r.u.params;
        p->params_connus = true;
        break;
    default: /* MSG_INFO : msg_decoder_reponse() a rejeté tous les autres types */
        info_recue(p, &r);
        break;
    }
}

/* Choisit la commande suivante. @return false s'il n'y en a pas. */
static bool choisir(passerelle_t *p)
{
    msg_commande_t cmd;
    (void)memset(&cmd, 0, sizeof cmd);
    p->interne = true;
    if (p->a_synchroniser)
    {
        cmd.type = MSG_GET_INFO;
    }
    else if (p->n_file > 0U)
    {
        cmd = p->file[0];
        p->n_file--;
        (void)memmove(&p->file[0], &p->file[1], p->n_file * sizeof p->file[0]);
        p->interne = false;
    }
    else if (p->params_a_lire)
    {
        cmd.type = MSG_GET_PARAMS;
    }
    else
    {
        return false;
    }
    cmd.seq = p->seq;
    p->seq++;
    if (p->seq == SEQ_DEMARRAGE)
    {
        p->seq++;
    }
    p->en_cours = cmd;
    p->occupe = true;
    p->essais = 0U;
    return true;
}

/* @return true si la commande en cours doit partir, pour la première fois ou de nouveau. */
static bool commande_due(passerelle_t *p, uint32_t maintenant_ms)
{
    if (p->occupe)
    {
        if ((maintenant_ms - p->t_envoi) < PAS_ACK_MS)
        {
            return false;
        }
        if (p->essais < PAS_ESSAIS)
        {
            p->reemissions++;
            return true;
        }
        p->timeouts++;
        terminer(p, PAS_ABANDONNEE, STATUT_OK);
        if (p->a_synchroniser)
        {
            vider_file(p); /* la RA4E2 ne nous entend pas : ne rien garder pour plus tard */
        }
    }
    return p->joignable && choisir(p);
}

bool pas_prochain(passerelle_t *p, uint32_t maintenant_ms, paquet_t *paquet)
{
    if ((p == NULL) || (paquet == NULL))
    {
        return false;
    }
    if (p->joignable && ((maintenant_ms - p->t_telemetrie) >= PAS_MUET_MS))
    {
        p->joignable = false;
        p->seq_tele_connu = false; /* une coupure n'est pas une suite de trames perdues */
        tout_annuler(p);
    }

    msg_commande_t cmd;
    (void)memset(&cmd, 0, sizeof cmd);
    if (!p->heartbeat_envoye || ((maintenant_ms - p->t_heartbeat) >= PAS_HEARTBEAT_MS))
    {
        p->heartbeat_envoye = true;
        p->t_heartbeat = maintenant_ms;
        cmd.type = MSG_HEARTBEAT;
        cmd.u.flags = p->flags;
        cmd.seq = p->seq_libre;
        p->seq_libre++;
    }
    else if (p->jog_du)
    {
        p->jog_du = false;
        cmd.type = MSG_JOG;
        cmd.u.jog = p->jog;
        cmd.seq = p->seq_libre;
        p->seq_libre++;
    }
    else if (commande_due(p, maintenant_ms))
    {
        cmd = p->en_cours;
        p->essais++;
        p->t_envoi = maintenant_ms;
    }
    else
    {
        return false;
    }
    return msg_encoder_commande(&cmd, paquet) == STATUT_OK;
}

bool pas_resultat(passerelle_t *p, pas_resultat_t *resultat)
{
    if ((p == NULL) || (resultat == NULL) || (p->n_resultats == 0U))
    {
        return false;
    }
    *resultat = p->resultats[0];
    p->n_resultats--;
    (void)memmove(&p->resultats[0], &p->resultats[1], p->n_resultats * sizeof p->resultats[0]);
    return true;
}

pas_statut_t pas_statut(const passerelle_t *p)
{
    if ((p == NULL) || !p->joignable)
    {
        return PAS_INJOIGNABLE;
    }
    if (p->redemarre)
    {
        return PAS_REDEMARRE;
    }
    return p->sans_reponse ? PAS_SANS_REPONSE : PAS_OK;
}
