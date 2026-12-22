/**
 * @file messages.c
 * @brief Sérialisation des messages de la liaison (doc 03 § 5), little-endian, champ par champ.
 */
#include "messages.h"

#include <stddef.h>

/* --- Longueurs attendues (doc 03 § 5.1 à § 5.3) ------------------------------------------ */

typedef struct
{
    uint8_t type;
    uint8_t len;
} longueur_t;

static const longueur_t COMMANDES[] = {
    {MSG_HEARTBEAT, 1U},   {MSG_SET_MODE, 1U},    {MSG_SET_GRIPPER, 2U}, {MSG_MOVE_JOINTS, 12U},
    {MSG_MOVE_POSE, 13U},  {MSG_JOG, 4U},         {MSG_STOP, 0U},        {MSG_HOME, 0U},
    {MSG_ACK_FAULT, 0U},   {MSG_SEQUENCE, 2U},    {MSG_SET_PARAMS, 12U}, {MSG_SAVE_PARAMS, 0U},
    {MSG_GET_PARAMS, 0U},  {MSG_GET_INFO, 0U},
};

static const longueur_t REPONSES[] = {
    {MSG_ACK, 1U}, {MSG_TELEMETRY_JOINTS, 20U}, {MSG_TELEMETRY_POSE, 20U}, {MSG_PARAMS, 12U}, {MSG_INFO, 8U},
};

/* Longueur du payload pour ce type, ou -1 s'il n'est pas dans la table. */
static int longueur(const longueur_t *table, size_t n, uint8_t type)
{
    for (size_t i = 0U; i < n; i++)
    {
        if (table[i].type == type)
        {
            return (int)table[i].len;
        }
    }
    return -1;
}

#define NB(t) (sizeof(t) / sizeof((t)[0]))

/* --- Lecture et écriture séquentielles --------------------------------------------------- */

typedef struct
{
    uint8_t *octets;
    uint8_t pos;
} ecrivain_t;

typedef struct
{
    const uint8_t *octets;
    uint8_t pos;
} lecteur_t;

static void put_u8(ecrivain_t *e, uint8_t v)
{
    e->octets[e->pos] = v;
    e->pos++;
}

static void put_u16(ecrivain_t *e, uint16_t v)
{
    put_u8(e, (uint8_t)(v & 0xFFU));
    put_u8(e, (uint8_t)(v >> 8));
}

static void put_i16(ecrivain_t *e, int16_t v)
{
    put_u16(e, (uint16_t)v);
}

static uint8_t get_u8(lecteur_t *l)
{
    const uint8_t v = l->octets[l->pos];
    l->pos++;
    return v;
}

static uint16_t get_u16(lecteur_t *l)
{
    const uint16_t bas = get_u8(l);
    const uint16_t haut = get_u8(l);
    return (uint16_t)(bas | (uint16_t)(haut << 8));
}

static int16_t get_i16(lecteur_t *l)
{
    return (int16_t)get_u16(l);
}

/* --- Structures partagées ---------------------------------------------------------------- */

static void put_params(ecrivain_t *e, const msg_params_t *prm)
{
    put_u16(e, prm->v_max_articulaire);
    put_u16(e, prm->a_max_articulaire);
    put_u16(e, prm->v_max_cartesienne);
    put_u16(e, prm->seuil_ecart);
    put_u8(e, prm->seuil_charge);
    put_u8(e, prm->seuil_temperature);
    put_u8(e, prm->couple_max_pince);
    put_u8(e, prm->reserve);
}

static void get_params(lecteur_t *l, msg_params_t *prm)
{
    prm->v_max_articulaire = get_u16(l);
    prm->a_max_articulaire = get_u16(l);
    prm->v_max_cartesienne = get_u16(l);
    prm->seuil_ecart = get_u16(l);
    prm->seuil_charge = get_u8(l);
    prm->seuil_temperature = get_u8(l);
    prm->couple_max_pince = get_u8(l);
    prm->reserve = get_u8(l);
}

/* --- Commandes --------------------------------------------------------------------------- */

statut_t msg_encoder_commande(const msg_commande_t *cmd, paquet_t *paquet)
{
    if ((cmd == NULL) || (paquet == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    const int len = longueur(COMMANDES, NB(COMMANDES), cmd->type);
    if (len < 0)
    {
        return STATUT_TYPE_INCONNU;
    }
    ecrivain_t e = {paquet->payload, 0U};
    switch (cmd->type)
    {
    case MSG_HEARTBEAT:
        put_u8(&e, cmd->u.flags);
        break;
    case MSG_SET_MODE:
        put_u8(&e, cmd->u.mode);
        break;
    case MSG_SET_GRIPPER:
        put_i16(&e, cmd->u.ouverture);
        break;
    case MSG_MOVE_JOINTS:
        for (size_t i = 0U; i < MSG_NB_ARTICULATIONS; i++)
        {
            put_i16(&e, cmd->u.articulaire.angles[i]);
        }
        put_u16(&e, cmd->u.articulaire.duree);
        break;
    case MSG_MOVE_POSE:
        put_i16(&e, cmd->u.pose.x);
        put_i16(&e, cmd->u.pose.y);
        put_i16(&e, cmd->u.pose.z);
        put_i16(&e, cmd->u.pose.tangage);
        put_i16(&e, cmd->u.pose.roulis);
        put_u16(&e, cmd->u.pose.duree);
        put_u8(&e, cmd->u.pose.type);
        break;
    case MSG_JOG:
        put_u8(&e, cmd->u.jog.repere);
        put_u8(&e, cmd->u.jog.axe);
        put_i16(&e, cmd->u.jog.vitesse);
        break;
    case MSG_SEQUENCE:
        put_u8(&e, cmd->u.sequence.action);
        put_u8(&e, cmd->u.sequence.numero);
        break;
    case MSG_SET_PARAMS:
        put_params(&e, &cmd->u.params);
        break;
    default: /* commandes sans payload */
        break;
    }
    paquet->type = cmd->type;
    paquet->seq = cmd->seq;
    paquet->len = (uint8_t)len;
    return STATUT_OK;
}

statut_t msg_decoder_commande(const paquet_t *paquet, msg_commande_t *cmd)
{
    if ((paquet == NULL) || (cmd == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    const int len = longueur(COMMANDES, NB(COMMANDES), paquet->type);
    if (len < 0)
    {
        return STATUT_TYPE_INCONNU;
    }
    if ((int)paquet->len != len)
    {
        return STATUT_LONGUEUR_INVALIDE;
    }
    lecteur_t l = {paquet->payload, 0U};
    cmd->type = paquet->type;
    cmd->seq = paquet->seq;
    switch (paquet->type)
    {
    case MSG_HEARTBEAT:
        cmd->u.flags = get_u8(&l);
        break;
    case MSG_SET_MODE:
        cmd->u.mode = get_u8(&l);
        break;
    case MSG_SET_GRIPPER:
        cmd->u.ouverture = get_i16(&l);
        break;
    case MSG_MOVE_JOINTS:
        for (size_t i = 0U; i < MSG_NB_ARTICULATIONS; i++)
        {
            cmd->u.articulaire.angles[i] = get_i16(&l);
        }
        cmd->u.articulaire.duree = get_u16(&l);
        break;
    case MSG_MOVE_POSE:
        cmd->u.pose.x = get_i16(&l);
        cmd->u.pose.y = get_i16(&l);
        cmd->u.pose.z = get_i16(&l);
        cmd->u.pose.tangage = get_i16(&l);
        cmd->u.pose.roulis = get_i16(&l);
        cmd->u.pose.duree = get_u16(&l);
        cmd->u.pose.type = get_u8(&l);
        break;
    case MSG_JOG:
        cmd->u.jog.repere = get_u8(&l);
        cmd->u.jog.axe = get_u8(&l);
        cmd->u.jog.vitesse = get_i16(&l);
        break;
    case MSG_SEQUENCE:
        cmd->u.sequence.action = get_u8(&l);
        cmd->u.sequence.numero = get_u8(&l);
        break;
    case MSG_SET_PARAMS:
        get_params(&l, &cmd->u.params);
        break;
    default:
        break;
    }
    return STATUT_OK;
}

/* --- Réponses ---------------------------------------------------------------------------- */

statut_t msg_encoder_reponse(const msg_reponse_t *rep, paquet_t *paquet)
{
    if ((rep == NULL) || (paquet == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    const int len = longueur(REPONSES, NB(REPONSES), rep->type);
    if (len < 0)
    {
        return STATUT_TYPE_INCONNU;
    }
    ecrivain_t e = {paquet->payload, 0U};
    switch (rep->type)
    {
    case MSG_ACK:
        put_u8(&e, rep->u.statut);
        break;
    case MSG_TELEMETRY_JOINTS:
    {
        const msg_telemetrie_articulaire_t *t = &rep->u.articulaire;
        put_u16(&e, t->horodatage);
        for (size_t i = 0U; i < MSG_NB_ARTICULATIONS; i++)
        {
            put_i16(&e, t->angles[i]);
        }
        put_i16(&e, t->pince);
        put_u8(&e, t->etat);
        put_u16(&e, t->defauts);
        put_u8(&e, t->dernier_statut);
        put_u8(&e, t->point_courant);
        put_u8(&e, t->source);
        break;
    }
    case MSG_TELEMETRY_POSE:
    {
        const msg_telemetrie_pose_t *t = &rep->u.pose;
        put_u16(&e, t->horodatage);
        put_i16(&e, t->x);
        put_i16(&e, t->y);
        put_i16(&e, t->z);
        put_i16(&e, t->tangage);
        put_i16(&e, t->roulis);
        put_u16(&e, t->tension);
        put_u16(&e, t->courant);
        put_u8(&e, t->temperature_max);
        put_u8(&e, t->charge_max);
        put_u8(&e, t->servo_charge_max);
        put_u8(&e, t->servos_ok);
        break;
    }
    case MSG_PARAMS:
        put_params(&e, &rep->u.params);
        break;
    default: /* MSG_INFO, seul type restant de la table */
    {
        const msg_info_t *i = &rep->u.info;
        put_u8(&e, i->version_majeure);
        put_u8(&e, i->version_mineure);
        put_u8(&e, i->version_correctif);
        put_u8(&e, i->cause_reset);
        put_u8(&e, i->servos_detectes);
        put_u8(&e, i->sequences_non_vides);
        put_u16(&e, i->tension_servos);
        break;
    }
    }
    paquet->type = rep->type;
    paquet->seq = rep->seq;
    paquet->len = (uint8_t)len;
    return STATUT_OK;
}

statut_t msg_decoder_reponse(const paquet_t *paquet, msg_reponse_t *rep)
{
    if ((paquet == NULL) || (rep == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    const int len = longueur(REPONSES, NB(REPONSES), paquet->type);
    if (len < 0)
    {
        return STATUT_TYPE_INCONNU;
    }
    if ((int)paquet->len != len)
    {
        return STATUT_LONGUEUR_INVALIDE;
    }
    lecteur_t l = {paquet->payload, 0U};
    rep->type = paquet->type;
    rep->seq = paquet->seq;
    switch (paquet->type)
    {
    case MSG_ACK:
        rep->u.statut = get_u8(&l);
        break;
    case MSG_TELEMETRY_JOINTS:
    {
        msg_telemetrie_articulaire_t *t = &rep->u.articulaire;
        t->horodatage = get_u16(&l);
        for (size_t i = 0U; i < MSG_NB_ARTICULATIONS; i++)
        {
            t->angles[i] = get_i16(&l);
        }
        t->pince = get_i16(&l);
        t->etat = get_u8(&l);
        t->defauts = get_u16(&l);
        t->dernier_statut = get_u8(&l);
        t->point_courant = get_u8(&l);
        t->source = get_u8(&l);
        break;
    }
    case MSG_TELEMETRY_POSE:
    {
        msg_telemetrie_pose_t *t = &rep->u.pose;
        t->horodatage = get_u16(&l);
        t->x = get_i16(&l);
        t->y = get_i16(&l);
        t->z = get_i16(&l);
        t->tangage = get_i16(&l);
        t->roulis = get_i16(&l);
        t->tension = get_u16(&l);
        t->courant = get_u16(&l);
        t->temperature_max = get_u8(&l);
        t->charge_max = get_u8(&l);
        t->servo_charge_max = get_u8(&l);
        t->servos_ok = get_u8(&l);
        break;
    }
    case MSG_PARAMS:
        get_params(&l, &rep->u.params);
        break;
    default: /* MSG_INFO */
    {
        msg_info_t *i = &rep->u.info;
        i->version_majeure = get_u8(&l);
        i->version_mineure = get_u8(&l);
        i->version_correctif = get_u8(&l);
        i->cause_reset = get_u8(&l);
        i->servos_detectes = get_u8(&l);
        i->sequences_non_vides = get_u8(&l);
        i->tension_servos = get_u16(&l);
        break;
    }
    }
    return STATUT_OK;
}

/* --- Règles de la liaison ---------------------------------------------------------------- */

bool msg_acquittee(uint8_t type)
{
    return (longueur(COMMANDES, NB(COMMANDES), type) >= 0) && (type != MSG_HEARTBEAT) && (type != MSG_JOG);
}

static bool dans(uint32_t v, uint32_t mini, uint32_t maxi)
{
    return (v >= mini) && (v <= maxi);
}

statut_t msg_params_valides(const msg_params_t *params)
{
    if (params == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    const bool ok = dans(params->v_max_articulaire, 10U, 3600U) && dans(params->a_max_articulaire, 10U, 2000U) &&
                    dans(params->v_max_cartesienne, 5U, 300U) && dans(params->seuil_ecart, 20U, 300U) &&
                    dans(params->seuil_charge, 20U, 100U) && dans(params->seuil_temperature, 40U, 55U) &&
                    dans(params->couple_max_pince, 10U, 100U) && (params->reserve == 0U);
    return ok ? STATUT_OK : STATUT_HORS_LIMITES;
}

void msg_derniere_init(msg_derniere_t *derniere)
{
    if (derniere != NULL)
    {
        derniere->valide = false;
        derniere->seq = 0U;
        derniere->statut = STATUT_OK;
    }
}

bool msg_est_reemission(const msg_derniere_t *derniere, const paquet_t *paquet, statut_t *statut)
{
    if ((derniere == NULL) || (paquet == NULL) || (statut == NULL))
    {
        return false;
    }
    if (!msg_acquittee(paquet->type) || !derniere->valide || (paquet->seq != derniere->seq))
    {
        return false;
    }
    *statut = derniere->statut;
    return true;
}

void msg_retenir(msg_derniere_t *derniere, const paquet_t *paquet, statut_t statut)
{
    if ((derniere == NULL) || (paquet == NULL) || !msg_acquittee(paquet->type))
    {
        return;
    }
    derniere->valide = true;
    derniere->seq = paquet->seq;
    derniere->statut = statut;
}
