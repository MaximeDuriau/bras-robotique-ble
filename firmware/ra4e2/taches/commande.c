/**
 * @file commande.c
 * @brief Logique du cycle de commande de 10 ms. Voir commande.h.
 */
#include "commande.h"

#include <stddef.h>
#include <string.h>

void cmd_init(commande_t *cmd)
{
    if (cmd == NULL)
    {
        return;
    }
    cmd->etat_precedent = ETAT_INIT;
}

/* |consigne écrite au cycle précédent − mesure|, en 32 bits : 32767 − (−32768) tient en u16. */
static void ecarts(const controleur_t *c, const cmd_mesures_t *mes, cmd_sortie_t *sortie)
{
    for (uint8_t j = 0U; j < CMD_NB_ARTICULATIONS; j++)
    {
        const int32_t d = (int32_t)c->consigne[j] - (int32_t)mes->angles[j];
        sortie->ecart[j] = (uint16_t)((d >= 0) ? d : -d);
    }
}

/* Fait avancer le seul mouvement actif. Rend true quand plus rien ne bouge. */
static bool avancer(controleur_t *c)
{
    const bool arret = (c->machine.etat == ETAT_ARRET_CONTROLE);
    if (c->lecteur.actif)
    {
        const traj_limites_t limites = {c->config.limites.v_max_articulaire, c->config.limites.a_max_articulaire};
        return seq_avancer(&c->lecteur, &c->sequences, &limites, arret, c->consigne, &c->pince);
    }
    if (c->mvt.actif)
    {
        return mvt_avancer(&c->mvt, arret, c->consigne);
    }
    return jog_avancer(&c->jog, &c->config.limites, arret, c->consigne);
}

void cmd_cycle(commande_t *cmd, controleur_t *c, const cmd_mesures_t *mesures, cmd_sortie_t *sortie)
{
    if ((cmd == NULL) || (c == NULL) || (mesures == NULL) || (sortie == NULL))
    {
        return;
    }
    ecarts(c, mesures, sortie);

    switch (c->machine.etat)
    {
    case ETAT_MOUVEMENT:
    case ETAT_MANUEL: /* le jog ne finit qu'en ARRET_CONTROLE, où l'homme mort le mène */
    case ETAT_ARRET_CONTROLE:
        if (avancer(c))
        {
            me_arret_atteint(&c->machine); /* MAINTIEN, ou DEFAUT si un défaut attendait l'arrêt */
        }
        break;
    default: /* INIT, RELACHE, MAINTIEN, DEFAUT : aucun mouvement ne doit rester actif. */
        mvt_init(&c->mvt);
        seq_lecteur_init(&c->lecteur);
        c->jog.actif = false;
        break;
    }

    const etat_t etat = c->machine.etat;
    if (!me_couple_actif(&c->machine))
    {
        /* Bras libre : la consigne suit la mesure, rien ne saute quand le couple revient. */
        (void)memcpy(c->consigne, mesures->angles, sizeof c->consigne);
        c->pince = mesures->pince;
    }
    else if ((etat == ETAT_DEFAUT) && (cmd->etat_precedent != ETAT_DEFAUT) &&
             (defauts_reaction(c->machine.defauts) == DEFAUTS_REACTION_ARRET_IMMEDIAT))
    {
        /* Arrêt immédiat : tenir la position où le bras se trouve ; la pince garde sa consigne. */
        (void)memcpy(c->consigne, mesures->angles, sizeof c->consigne);
    }
    else
    {
        /* Position tenue, ou consigne du mouvement. */
    }
    cmd->etat_precedent = etat;

    (void)memcpy(sortie->angles, c->consigne, sizeof sortie->angles);
    sortie->pince = c->pince;
    sortie->couple = me_couple_actif(&c->machine);
    sortie->couple_max = ((etat == ETAT_DEFAUT) && ((c->machine.defauts & DEFAUTS_COUPLE_REDUIT) != 0U))
                             ? (uint8_t)DEFAUTS_COUPLE_REDUIT_POURCENT
                             : (uint8_t)CMD_COUPLE_PLEIN;
    sortie->couple_max_pince = c->params.couple_max_pince;
}
