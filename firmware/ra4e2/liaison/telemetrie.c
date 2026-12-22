/**
 * @file telemetrie.c
 * @brief Construction et cadence des messages spontanés de la RA4E2 (doc 03 § 5.2 et § 5.3).
 */
#include "telemetrie.h"

#include <math.h>
#include <string.h>

#define MM_MAX 32767.0f

void tele_init(tele_t *t)
{
    if (t != NULL)
    {
        memset(t, 0, sizeof *t);
    }
}

/* --- Contenu des messages ---------------------------------------------------------------- */

/* mm, au plus proche, borné à ±32767 ; 0 si la valeur n'est pas finie. */
static int16_t arrondir_mm(float v)
{
    if (!(v == v)) /* NaN */
    {
        return 0;
    }
    if (v >= MM_MAX)
    {
        return 32767;
    }
    if (v <= -MM_MAX)
    {
        return -32767;
    }
    return (int16_t)roundf(v);
}

void tele_articulaire(const controleur_t *c, const tele_mesures_t *m, uint32_t maintenant_ms,
                      msg_telemetrie_articulaire_t *tele)
{
    if ((c == NULL) || (m == NULL) || (tele == NULL))
    {
        return;
    }
    tele->horodatage = (uint16_t)(maintenant_ms & 0xFFFFU);
    memcpy(tele->angles, m->angles, sizeof tele->angles);
    tele->pince = m->pince;
    tele->etat = (uint8_t)c->machine.etat;
    /* Les causes présentes aussi : une alarme se voit avant que la supervision ne la mémorise. */
    tele->defauts = (uint16_t)(c->machine.defauts | c->defauts.causes);
    tele->dernier_statut = (uint8_t)c->dernier_statut;
    /* Un rejeu interrompu sans arrêt contrôlé (couple coupé) ne compte plus. */
    const bool en_mouvement = (c->machine.etat == ETAT_MOUVEMENT) || (c->machine.etat == ETAT_ARRET_CONTROLE);
    tele->point_courant = en_mouvement ? seq_point_courant(&c->lecteur) : TELE_AUCUN_POINT;
    tele->source = (uint8_t)c->machine.source;
}

void tele_pose(const controleur_t *c, const tele_mesures_t *m, uint32_t maintenant_ms, msg_telemetrie_pose_t *tele)
{
    if ((c == NULL) || (m == NULL) || (tele == NULL))
    {
        return;
    }
    float q[PLAN_NB_ARTICULATIONS];
    for (size_t i = 0U; i < PLAN_NB_ARTICULATIONS; i++)
    {
        q[i] = cine_rad(m->angles[i]);
    }
    cine_pose_t pose;
    cine_directe(c->config.geo, q, &pose);

    tele->horodatage = (uint16_t)(maintenant_ms & 0xFFFFU);
    tele->x = arrondir_mm(pose.x);
    tele->y = arrondir_mm(pose.y);
    tele->z = arrondir_mm(pose.z);
    tele->tangage = cine_dixiemes(pose.tangage);
    tele->roulis = cine_dixiemes(pose.roulis);
    tele->tension = m->tension_mv;
    tele->courant = m->courant_ma;

    /* Maxima sur les servos qui répondent : les valeurs d'un servo muet sont périmées. */
    tele->temperature_max = 0U;
    tele->charge_max = 0U;
    tele->servo_charge_max = 0U;
    for (uint8_t i = 0U; i < TELE_NB_SERVOS; i++)
    {
        if ((m->servos_ok & (1U << i)) == 0U)
        {
            continue;
        }
        if (m->temperature[i] > tele->temperature_max)
        {
            tele->temperature_max = m->temperature[i];
        }
        if ((tele->servo_charge_max == 0U) || (m->charge[i] > tele->charge_max))
        {
            tele->charge_max = m->charge[i];
            tele->servo_charge_max = (uint8_t)(i + 1U);
        }
    }
    tele->servos_ok = m->servos_ok;
}

/* --- Cadence ----------------------------------------------------------------------------- */

static void emettre(tele_t *t, msg_reponse_t *r, tele_sortie_t *sortie)
{
    r->seq = t->seq;
    t->seq++;
    (void)msg_encoder_reponse(r, &sortie->paquets[sortie->n]);
    sortie->n++;
}

static bool echue(uint32_t maintenant_ms, uint32_t derniere_ms, uint32_t periode_ms)
{
    return (uint32_t)(maintenant_ms - derniere_ms) >= periode_ms;
}

void tele_cycle(tele_t *t, const controleur_t *c, const tele_mesures_t *m, uint32_t maintenant_ms,
                tele_sortie_t *sortie)
{
    if (sortie == NULL)
    {
        return;
    }
    sortie->n = 0U;
    if ((t == NULL) || (c == NULL) || (m == NULL))
    {
        return;
    }

    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    const bool premier = !t->demarre;
    if (premier)
    {
        /* INFO spontané : la WB09KE sait que la RA4E2 vient de démarrer (doc 03 § 7). */
        r.type = MSG_INFO;
        r.u.info = c->info;
        emettre(t, &r, sortie);
        t->demarre = true;
    }
    if (premier || echue(maintenant_ms, t->derniere_articulaire_ms, TELE_PERIODE_ARTICULAIRE_MS))
    {
        r.type = MSG_TELEMETRY_JOINTS;
        tele_articulaire(c, m, maintenant_ms, &r.u.articulaire);
        emettre(t, &r, sortie);
        t->derniere_articulaire_ms = maintenant_ms;
    }
    if (premier || echue(maintenant_ms, t->derniere_pose_ms, TELE_PERIODE_POSE_MS))
    {
        r.type = MSG_TELEMETRY_POSE;
        tele_pose(c, m, maintenant_ms, &r.u.pose);
        emettre(t, &r, sortie);
        t->derniere_pose_ms = maintenant_ms;
    }
}
