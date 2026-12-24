/**
 * @file service.c
 * @brief Service Bluetooth « Robot Arm », sans la pile Bluetooth. Voir service.h.
 */
#include "service.h"

#include <string.h>

#include "redemarrage.h"

void srv_init(service_t *s, passerelle_t *passerelle)
{
    if (s != NULL)
    {
        (void)memset(s, 0, sizeof *s);
        s->passerelle = passerelle;
        s->cause_reset = RED_INCONNUE;
    }
}

static bool valide(const service_t *s, srv_carac_t carac)
{
    return (s != NULL) && (s->passerelle != NULL) && ((unsigned)carac < (unsigned)SRV_NB);
}

/* La RA4E2 arrête le mouvement en cours quand le client n'est plus là (ES-03). */
static void presence(service_t *s, bool present)
{
    s->present = present;
    s->muet = false;
    pas_client(s->passerelle, present);
}

void srv_connexion(service_t *s, bool connecte)
{
    if (!valide(s, SRV_MODE))
    {
        return;
    }
    s->connecte = connecte;
    s->surveille = false;
    s->signe = false;
    (void)memset(s->abonne, 0, sizeof s->abonne);
    (void)memset(s->due, 0, sizeof s->due);
    if (connecte)
    {
        s->notifiees = 0U;
        s->sautees = 0U;
    }
    presence(s, connecte);
}

void srv_abonner(service_t *s, srv_carac_t carac, bool actif)
{
    if (valide(s, carac))
    {
        if ((carac == SRV_TELE_ARTICULAIRE) && s->connecte && (actif || s->abonne[carac]))
        {
            presence(s, actif);
        }
        s->abonne[carac] = actif;
        /* Le statut change rarement : le client reçoit tout de suite la valeur du moment. */
        s->due[carac] = actif && (carac == SRV_STATUT);
    }
}

void srv_cycle(service_t *s, uint32_t maintenant_ms)
{
    if (!valide(s, SRV_MODE))
    {
        return;
    }
    if (s->signe)
    {
        s->signe = false;
        s->t_signe = maintenant_ms;
    }
    else if (s->surveille && s->present && ((maintenant_ms - s->t_signe) >= SRV_SILENCE_MS))
    {
        presence(s, false);
        s->muet = true;
    }
    else
    {
        /* rien à signaler */
    }
}

/* Type de message qui correspond à une écriture. @return 0 si la caractéristique ne s'écrit pas. */
static uint8_t type_ecrit(srv_carac_t carac)
{
    switch (carac)
    {
    case SRV_MODE:
        return MSG_SET_MODE;
    case SRV_PINCE:
        return MSG_SET_GRIPPER;
    case SRV_MVT_ARTICULAIRE:
        return MSG_MOVE_JOINTS;
    case SRV_MVT_CARTESIEN:
        return MSG_MOVE_POSE;
    case SRV_JOG:
        return MSG_JOG;
    case SRV_SEQUENCE:
        return MSG_SEQUENCE;
    case SRV_PARAMETRES:
        return MSG_SET_PARAMS;
    default:
        return 0U;
    }
}

/* « Commande système » : un numéro, sans payload vers la RA4E2. */
static srv_code_t lire_commande(const uint8_t *octets, size_t n, msg_commande_t *cmd)
{
    static const uint8_t TYPES[] = {MSG_ACK_FAULT, MSG_SAVE_PARAMS, MSG_STOP, MSG_HOME};
    if (n != 1U)
    {
        return SRV_LONGUEUR;
    }
    if ((octets[0] == 0U) || (octets[0] > sizeof TYPES))
    {
        return SRV_VALEUR;
    }
    (void)memset(cmd, 0, sizeof *cmd);
    cmd->type = TYPES[octets[0] - 1U];
    return SRV_OK;
}

static bool est_presence(srv_carac_t carac, const uint8_t *octets, size_t n)
{
    return (carac == SRV_COMMANDE) && (n == 1U) && (octets[0] == SRV_CMD_PRESENCE);
}

static srv_code_t decoder(srv_carac_t carac, const uint8_t *octets, size_t n, msg_commande_t *cmd)
{
    if (carac == SRV_COMMANDE)
    {
        return lire_commande(octets, n, cmd);
    }
    paquet_t paquet;
    (void)memset(&paquet, 0, sizeof paquet);
    paquet.type = type_ecrit(carac);
    if (paquet.type == 0U)
    {
        return SRV_ECRITURE_INTERDITE;
    }
    if (n > SRV_VALEUR_MAX)
    {
        return SRV_LONGUEUR;
    }
    paquet.len = (uint8_t)n;
    (void)memcpy(paquet.payload, octets, n);
    return (msg_decoder_commande(&paquet, cmd) == STATUT_OK) ? SRV_OK : SRV_LONGUEUR;
}

srv_code_t srv_ecrire(service_t *s, srv_carac_t carac, const uint8_t *octets, size_t n)
{
    msg_commande_t cmd;
    if (!valide(s, carac) || (octets == NULL))
    {
        return SRV_ECRITURE_INTERDITE;
    }
    if (est_presence(carac, octets, n)) /* acceptée même si la RA4E2 ne répond pas */
    {
        if (s->connecte)
        {
            s->surveille = true;
            s->signe = true;
            presence(s, true);
        }
        return SRV_OK;
    }
    const srv_code_t code = decoder(carac, octets, n, &cmd);
    if (code != SRV_OK)
    {
        return code;
    }
    s->signe = true;
    if (!s->passerelle->joignable)
    {
        return SRV_INJOIGNABLE;
    }
    if (s->connecte)
    {
        presence(s, true); /* avant d'envoyer : un retour annule ce qui attendait */
    }
    const bool accepte =
        (cmd.type == MSG_JOG) ? pas_jog(s->passerelle, &cmd.u.jog) : pas_commander(s->passerelle, &cmd);
    return accepte ? SRV_OK : SRV_OCCUPE;
}

/* Payload d'une réponse de la RA4E2, tel qu'il est arrivé. */
static size_t encoder(const msg_reponse_t *r, uint8_t *octets)
{
    paquet_t paquet;
    (void)msg_encoder_reponse(r, &paquet); /* PARAMS ou INFO : ne peut pas échouer */
    (void)memcpy(octets, paquet.payload, paquet.len);
    return paquet.len;
}

srv_code_t srv_lire(const service_t *s, srv_carac_t carac, uint8_t *octets, size_t *n)
{
    if (n != NULL)
    {
        *n = 0U;
    }
    if (!valide(s, carac) || (octets == NULL) || (n == NULL))
    {
        return SRV_LECTURE_INTERDITE;
    }
    const passerelle_t *p = s->passerelle;
    msg_reponse_t r;
    (void)memset(&r, 0, sizeof r);
    switch (carac)
    {
    case SRV_PINCE:
        if (!p->deja_joignable)
        {
            return SRV_PAS_ENCORE;
        }
        octets[0] = (uint8_t)((uint16_t)p->articulaire.pince & 0xFFU);
        octets[1] = (uint8_t)((uint16_t)p->articulaire.pince >> 8);
        *n = 2U;
        return SRV_OK;
    case SRV_PARAMETRES:
        if (!p->params_connus)
        {
            return SRV_PAS_ENCORE;
        }
        r.type = MSG_PARAMS;
        r.u.params = p->params;
        *n = encoder(&r, octets);
        return SRV_OK;
    case SRV_STATUT:
        octets[0] = (uint8_t)pas_statut(p);
        *n = 1U;
        return SRV_OK;
    case SRV_INFORMATIONS:
        if (!p->info_connue)
        {
            return SRV_PAS_ENCORE;
        }
        r.type = MSG_INFO;
        r.u.info = p->info;
        *n = encoder(&r, octets);
        octets[*n] = SRV_VERSION_MAJEURE;
        octets[*n + 1U] = SRV_VERSION_MINEURE;
        octets[*n + 2U] = SRV_VERSION_CORRECTIF;
        octets[*n + 3U] = s->cause_reset;
        *n += 4U;
        return SRV_OK;
    default:
        return SRV_LECTURE_INTERDITE;
    }
}

void srv_recu(service_t *s, const paquet_t *paquet)
{
    msg_reponse_t r;
    if (!valide(s, SRV_MODE) || (msg_decoder_reponse(paquet, &r) != STATUT_OK))
    {
        return;
    }
    if ((r.type != MSG_TELEMETRY_JOINTS) && (r.type != MSG_TELEMETRY_POSE))
    {
        return;
    }
    const srv_carac_t carac = (r.type == MSG_TELEMETRY_JOINTS) ? SRV_TELE_ARTICULAIRE : SRV_TELE_POSE;
    if (s->abonne[carac])
    {
        s->sautees += s->due[carac] ? 1U : 0U;
        s->due[carac] = true;
        (void)memcpy(s->valeurs[carac - SRV_TELE_ARTICULAIRE], paquet->payload, SRV_VALEUR_MAX);
    }
}

bool srv_notification(service_t *s, srv_carac_t *carac, uint8_t *octets, size_t *n)
{
    if (!valide(s, SRV_MODE) || (carac == NULL) || (octets == NULL) || (n == NULL))
    {
        return false;
    }
    const uint8_t statut = (uint8_t)pas_statut(s->passerelle);
    if (s->abonne[SRV_STATUT] && (s->due[SRV_STATUT] || (statut != s->statut_notifie)))
    {
        s->due[SRV_STATUT] = true;
        s->statut_notifie = statut;
        octets[0] = statut;
        *carac = SRV_STATUT;
        *n = 1U;
        return true;
    }
    for (srv_carac_t c = SRV_TELE_ARTICULAIRE; c <= SRV_TELE_POSE; c++)
    {
        if (s->due[c])
        {
            (void)memcpy(octets, s->valeurs[c - SRV_TELE_ARTICULAIRE], SRV_VALEUR_MAX);
            *carac = c;
            *n = SRV_VALEUR_MAX;
            return true;
        }
    }
    return false;
}

void srv_notifiee(service_t *s, srv_carac_t carac)
{
    if (valide(s, carac) && s->due[carac])
    {
        s->due[carac] = false;
        s->notifiees++;
    }
}
