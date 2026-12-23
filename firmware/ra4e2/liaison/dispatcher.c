/**
 * @file dispatcher.c
 * @brief Commandes de la liaison : anti-doublon, validation (doc 03 § 5.4), exécution, réponses.
 */
#include "dispatcher.h"

#include <string.h>

/* --- Paramètres -------------------------------------------------------------------------- */

static void appliquer_params(controleur_t *c, const msg_params_t *params)
{
    const defauts_seuils_t seuils = {params->seuil_ecart, params->seuil_charge, params->seuil_temperature};
    c->params = *params;
    c->config.limites.v_max_articulaire = params->v_max_articulaire;
    c->config.limites.a_max_articulaire = params->a_max_articulaire;
    c->config.limites.v_max_cartesienne = params->v_max_cartesienne;
    defauts_regler(&c->defauts, &seuils);
}

statut_t disp_init(controleur_t *c, const disp_config_t *config)
{
    if ((c == NULL) || (config == NULL) || (config->geo == NULL) || (config->butees == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    if ((msg_params_valides(&config->params) != STATUT_OK) || !butees_valides(config->butees))
    {
        return STATUT_HORS_LIMITES;
    }
    memset(c, 0, sizeof *c);
    me_init(&c->machine);
    mvt_init(&c->mvt);
    seq_banque_init(&c->sequences);
    seq_lecteur_init(&c->lecteur);
    const defauts_seuils_t seuils = {config->params.seuil_ecart, config->params.seuil_charge,
                                     config->params.seuil_temperature};
    defauts_init(&c->defauts, &seuils);
    c->config.geo = config->geo;
    c->config.butees = config->butees;
    memcpy(c->config.repos, config->repos, sizeof c->config.repos);
    appliquer_params(c, &config->params);
    c->info = config->info;
    disp_sequences_relues(c);
    msg_derniere_init(&c->derniere);
    c->dernier_statut = STATUT_OK;
    return STATUT_OK;
}

void disp_sequences_relues(controleur_t *c)
{
    if (c != NULL)
    {
        c->info.sequences_non_vides = seq_non_vides(&c->sequences);
    }
}

/* --- Réponses ---------------------------------------------------------------------------- */

static void repondre_ack(disp_reponses_t *rep, uint8_t seq, statut_t statut)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_ACK;
    r.seq = seq;
    r.u.statut = (uint8_t)statut;
    (void)msg_encoder_reponse(&r, &rep->paquets[rep->n]);
    rep->n++;
}

/* PARAMS ou INFO après GET_PARAMS / GET_INFO, avec le SEQ de la demande. */
static void repondre_donnees(const controleur_t *c, disp_reponses_t *rep, uint8_t type_demande, uint8_t seq)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.seq = seq;
    if (type_demande == MSG_GET_PARAMS)
    {
        r.type = MSG_PARAMS;
        r.u.params = c->params;
    }
    else if (type_demande == MSG_GET_INFO)
    {
        r.type = MSG_INFO;
        r.u.info = c->info;
    }
    else
    {
        return;
    }
    (void)msg_encoder_reponse(&r, &rep->paquets[rep->n]);
    rep->n++;
}

/* --- Validation des valeurs (doc 03 § 5.4) ----------------------------------------------- */

static statut_t valider_jog(const controleur_t *c, const msg_jog_t *jog)
{
    int32_t v_max;
    if (jog->repere == 0U) /* articulaire : axes 1 à 5, en 0,1°/s */
    {
        if ((jog->axe < 1U) || (jog->axe > PLAN_NB_ARTICULATIONS))
        {
            return STATUT_HORS_LIMITES;
        }
        v_max = (int32_t)c->params.v_max_articulaire;
    }
    else if (jog->repere == 1U) /* cartésien : x, y, z en mm/s ; tangage, roulis en 0,1°/s */
    {
        if (jog->axe > 4U)
        {
            return STATUT_HORS_LIMITES;
        }
        v_max = (jog->axe <= 2U) ? (int32_t)c->params.v_max_cartesienne : (int32_t)c->params.v_max_articulaire;
    }
    else
    {
        return STATUT_HORS_LIMITES;
    }
    const int32_t v = (int32_t)jog->vitesse; /* en 32 bits : |−32768| ne déborde pas */
    if ((v > v_max) || (-v > v_max))
    {
        return STATUT_HORS_LIMITES;
    }
    return STATUT_OK;
}


/* --- Exécution --------------------------------------------------------------------------- */

/* Un mouvement vient de démarrer : les autres, terminés ou non, sont annulés. */
static void un_seul_mouvement(controleur_t *c, bool garder_mvt, bool garder_lecteur)
{
    if (!garder_mvt)
    {
        mvt_init(&c->mvt);
    }
    if (!garder_lecteur)
    {
        seq_lecteur_init(&c->lecteur);
    }
}

static bool est_mouvement(uint8_t type)
{
    return (type == MSG_MOVE_JOINTS) || (type == MSG_MOVE_POSE) || (type == MSG_HOME);
}

static bool est_sauvegarde(const msg_commande_t *cmd)
{
    return (cmd->type == MSG_SAVE_PARAMS) ||
           ((cmd->type == MSG_SEQUENCE) && (cmd->u.sequence.action == DISP_SEQ_SAUVER));
}

/* La préparation est-elle celle de cette commande ? */
static bool prepare_pour(const disp_preparation_t *prep, const msg_commande_t *cmd, source_t source)
{
    return prep->utile && (prep->commande.type == cmd->type) && (prep->commande.seq == cmd->seq) &&
           (prep->source == source);
}

/* Déjà acceptée ou refusée à la photo, et écrite entre-temps : il ne reste que le résultat. */
static statut_t resultat_sauvegarde(const msg_commande_t *cmd, source_t source, const disp_preparation_t *prep)
{
    return prepare_pour(prep, cmd, source) ? prep->statut : STATUT_ERREUR_INTERNE;
}

/* Toutes les actions, sauf sauvegarder. */
static statut_t sequence(controleur_t *c, const msg_sequence_t *s, source_t source, const disp_mesures_t *mes)
{
    if ((s->numero >= SEQ_NB_SEQUENCES) || (s->action < DISP_SEQ_VIDER) || (s->action > DISP_SEQ_BOUCLE))
    {
        return STATUT_HORS_LIMITES;
    }
    statut_t st;
    switch (s->action)
    {
    case DISP_SEQ_VIDER:
        st = me_autoriser(&c->machine, ME_CMD_SEQ_AJOUTER); /* pas pendant un rejeu */
        if (st == STATUT_OK)
        {
            st = seq_vider(&c->sequences, s->numero);
        }
        break;
    case DISP_SEQ_AJOUTER:
        st = me_autoriser(&c->machine, ME_CMD_SEQ_AJOUTER);
        if (st == STATUT_OK)
        {
            /* Couple coupé : le bras guidé à la main ; en MAINTIEN : la consigne tenue. */
            const bool relache = (c->machine.etat == ETAT_RELACHE);
            st = seq_ajouter(&c->sequences, s->numero, c->config.butees, relache ? mes->angles : c->consigne,
                             relache ? mes->pince : c->pince);
        }
        break;
    default: /* DISP_SEQ_REJOUER, DISP_SEQ_BOUCLE */
    {
        const traj_limites_t limites = {c->config.limites.v_max_articulaire, c->config.limites.a_max_articulaire};
        st = seq_rejouer(&c->lecteur, &c->machine, &c->sequences, s->numero, s->action == DISP_SEQ_BOUCLE,
                         source, &limites, c->consigne);
        if (st == STATUT_OK)
        {
            un_seul_mouvement(c, false, true);
        }
        break;
    }
    }
    disp_sequences_relues(c);
    return st;
}

static void heartbeat(controleur_t *c, uint8_t flags)
{
    const bool connecte = (flags & 0x01U) != 0U;
    if (c->client_connecte && !connecte)
    {
        me_perte_source(&c->machine, SOURCE_LIAISON, DEFAUT_CLIENT_BLE_PERDU); /* ES-03 */
    }
    c->client_connecte = connecte;
}

/* La consigne et les limites sont-elles celles de la photo ? (géométrie, butées et repos ne changent jamais) */
static bool a_jour(const controleur_t *c, const disp_preparation_t *prep)
{
    const ligne_limites_t *a = &c->config.limites;
    const ligne_limites_t *b = &prep->config.limites;
    return (memcmp(c->consigne, prep->consigne, sizeof c->consigne) == 0) &&
           (a->v_max_articulaire == b->v_max_articulaire) && (a->a_max_articulaire == b->a_max_articulaire) &&
           (a->v_max_cartesienne == b->v_max_cartesienne);
}

/* Démarre le mouvement calculé hors verrou : l'état réel est vérifié ici, pas celui de la photo. */
static statut_t demarrer_prepare(controleur_t *c, const msg_commande_t *cmd, source_t source,
                                 const disp_preparation_t *prep)
{
    if (!prepare_pour(prep, cmd, source))
    {
        return STATUT_ERREUR_INTERNE; /* préparation d'un autre paquet */
    }
    if (prep->statut != STATUT_OK)
    {
        return prep->statut;
    }
    if (!a_jour(c, prep))
    {
        return STATUT_REFUSE_ETAT; /* trajet périmé : il ne partirait plus de la consigne */
    }
    const statut_t st = me_demarrer_mouvement(&c->machine, source);
    if (st == STATUT_OK)
    {
        c->mvt = prep->mvt;
        un_seul_mouvement(c, true, false);
    }
    return st;
}

static statut_t executer(controleur_t *c, const msg_commande_t *cmd, source_t source, const disp_mesures_t *mes,
                         uint32_t maintenant_ms, const disp_preparation_t *prep)
{
    statut_t st;
    switch (cmd->type)
    {
    case MSG_SET_MODE:
        st = me_set_mode(&c->machine, cmd->u.mode, mes->alimentation_presente);
        if ((st == STATUT_OK) && (cmd->u.mode == (uint8_t)ETAT_MAINTIEN))
        {
            /* ES-08 : le couple s'applique sur la position mesurée, sans saut. */
            memcpy(c->consigne, mes->angles, sizeof c->consigne);
            c->pince = mes->pince;
        }
        break;
    case MSG_SET_GRIPPER:
        if ((cmd->u.ouverture < 0) || (cmd->u.ouverture > DISP_PINCE_MAX))
        {
            st = STATUT_HORS_LIMITES;
        }
        else
        {
            st = me_autoriser(&c->machine, ME_CMD_PINCE);
            if (st == STATUT_OK)
            {
                c->pince = cmd->u.ouverture;
            }
        }
        break;
    case MSG_MOVE_JOINTS:
    case MSG_MOVE_POSE:
    case MSG_HOME:
        st = demarrer_prepare(c, cmd, source, prep);
        break;
    case MSG_JOG:
        st = valider_jog(c, &cmd->u.jog);
        if (st == STATUT_OK)
        {
            const bool entree = (c->machine.etat != ETAT_MANUEL);
            st = me_jog(&c->machine, source, maintenant_ms);
            if ((st == STATUT_OK) && entree)
            {
                /* Toujours depuis la consigne tenue, même si un ancien jog n'a pas été terminé. */
                st = jog_demarrer(&c->jog, c->config.geo, c->config.butees, c->consigne);
                un_seul_mouvement(c, false, false);
            }
        }
        if (st == STATUT_OK)
        {
            st = jog_ordre(&c->jog, cmd->u.jog.repere, cmd->u.jog.axe, cmd->u.jog.vitesse);
        }
        break;
    case MSG_STOP:
        st = me_stop(&c->machine);
        break;
    case MSG_ACK_FAULT:
        st = me_acquitter(&c->machine, c->defauts.causes);
        break;
    case MSG_SEQUENCE:
        st = est_sauvegarde(cmd) ? resultat_sauvegarde(cmd, source, prep) : sequence(c, &cmd->u.sequence, source, mes);
        break;
    case MSG_SET_PARAMS:
        st = msg_params_valides(&cmd->u.params);
        if (st == STATUT_OK)
        {
            appliquer_params(c, &cmd->u.params);
        }
        break;
    case MSG_SAVE_PARAMS:
        st = resultat_sauvegarde(cmd, source, prep);
        break;
    default: /* GET_PARAMS, GET_INFO : toujours acceptées, la réponse suit l'ACK */
        st = STATUT_OK;
        break;
    }
    return st;
}

/* --- Points d'entrée --------------------------------------------------------------------- */

void disp_photographier(const controleur_t *c, const paquet_t *recu, disp_preparation_t *prep)
{
    if (prep == NULL)
    {
        return;
    }
    prep->utile = false;
    prep->a_ecrire = false;
    if ((c == NULL) || (recu == NULL))
    {
        return;
    }
    statut_t st;
    msg_commande_t cmd;
    if (msg_est_reemission(&c->derniere, recu, &st) || (msg_decoder_commande(recu, &cmd) != STATUT_OK))
    {
        return; /* disp_installer() répondra sans rien exécuter */
    }
    disp_preparer(c, &cmd, SOURCE_LIAISON, prep);
}

/* Copie ce qu'il faut écrire, si la sauvegarde est permise. */
static void preparer_sauvegarde(const controleur_t *c, const msg_commande_t *cmd, disp_preparation_t *prep)
{
    const bool params = (cmd->type == MSG_SAVE_PARAMS);
    if (!params && (cmd->u.sequence.numero >= SEQ_NB_SEQUENCES))
    {
        prep->statut = STATUT_HORS_LIMITES;
        return;
    }
    prep->statut = me_autoriser(&c->machine, ME_CMD_SAUVER);
    if (prep->statut != STATUT_OK)
    {
        return;
    }
    prep->a_ecrire = true;
    prep->statut = STATUT_ERREUR_INTERNE; /* tant que personne n'a écrit */
    if (params)
    {
        prep->params = c->params;
    }
    else
    {
        prep->sequence = c->sequences.sequences[cmd->u.sequence.numero];
    }
}

void disp_preparer(const controleur_t *c, const msg_commande_t *cmd, source_t source, disp_preparation_t *prep)
{
    if (prep == NULL)
    {
        return;
    }
    prep->utile = false;
    prep->a_ecrire = false;
    if ((c == NULL) || (cmd == NULL) || !(est_mouvement(cmd->type) || est_sauvegarde(cmd)))
    {
        return;
    }
    prep->commande = *cmd;
    prep->source = source;
    if (est_sauvegarde(cmd))
    {
        preparer_sauvegarde(c, cmd, prep);
        prep->utile = true;
        return;
    }
    prep->machine = c->machine;
    prep->config = c->config;
    memcpy(prep->consigne, c->consigne, sizeof prep->consigne);
    prep->utile = true;
}

void disp_calculer(disp_preparation_t *prep)
{
    if ((prep == NULL) || !prep->utile || !est_mouvement(prep->commande.type))
    {
        return;
    }
    mvt_init(&prep->mvt);
    const msg_commande_t *cmd = &prep->commande;
    if (cmd->type == MSG_MOVE_JOINTS)
    {
        prep->statut = plan_articulaire(&prep->machine, &prep->config, prep->source, prep->consigne,
                                        cmd->u.articulaire.angles, cmd->u.articulaire.duree, &prep->mvt);
    }
    else if (cmd->type == MSG_MOVE_POSE)
    {
        const plan_pose_t pose = {cmd->u.pose.x, cmd->u.pose.y, cmd->u.pose.z, cmd->u.pose.tangage,
                                  cmd->u.pose.roulis};
        prep->statut = plan_pose(&prep->machine, &prep->config, prep->source, prep->consigne, &pose,
                                 cmd->u.pose.duree, cmd->u.pose.type, &prep->mvt);
    }
    else /* HOME */
    {
        prep->statut = plan_home(&prep->machine, &prep->config, prep->source, prep->consigne, &prep->mvt);
    }
}

void disp_traiter(controleur_t *c, const paquet_t *recu, const disp_mesures_t *mesures, uint32_t maintenant_ms,
                  disp_reponses_t *reponses)
{
    disp_preparation_t prep;
    disp_photographier(c, recu, &prep);
    disp_calculer(&prep);
    disp_installer(c, recu, mesures, maintenant_ms, &prep, reponses);
}

void disp_installer(controleur_t *c, const paquet_t *recu, const disp_mesures_t *mesures, uint32_t maintenant_ms,
                    const disp_preparation_t *prep, disp_reponses_t *reponses)
{
    if (reponses == NULL)
    {
        return;
    }
    reponses->n = 0U;
    if ((c == NULL) || (recu == NULL) || (mesures == NULL) || (prep == NULL))
    {
        return;
    }

    /* Toute trame valide prouve que la liaison vit (doc 03 § 7). */
    c->derniere_trame_ms = maintenant_ms;
    c->liaison_active = true;

    /* 1. Réémission (ACK perdu) : même réponse, sans réexécuter (doc 03 § 4). */
    statut_t st;
    if (msg_est_reemission(&c->derniere, recu, &st))
    {
        repondre_ack(reponses, recu->seq, st);
        if (st == STATUT_OK)
        {
            repondre_donnees(c, reponses, recu->type, recu->seq);
        }
        return;
    }

    /* 2. Décodage, 3. exécution. */
    msg_commande_t cmd;
    st = msg_decoder_commande(recu, &cmd);
    if (st == STATUT_OK)
    {
        if (cmd.type == MSG_HEARTBEAT)
        {
            heartbeat(c, cmd.u.flags);
            return;
        }
        st = executer(c, &cmd, SOURCE_LIAISON, mesures, maintenant_ms, prep);
    }
    else if (recu->type == MSG_HEARTBEAT)
    {
        return; /* heartbeat mal formé : ni réponse ni statut */
    }
    else
    {
        /* Erreur de décodage : signalée comme une commande refusée. */
    }
    c->dernier_statut = st;

    /* 4. Réponses : rien pour JOG ; ACK (même sur type inconnu), puis données. */
    if (recu->type == MSG_JOG)
    {
        return;
    }
    repondre_ack(reponses, recu->seq, st);
    if (st == STATUT_OK)
    {
        repondre_donnees(c, reponses, recu->type, recu->seq);
    }
    msg_retenir(&c->derniere, recu, st);
}

statut_t disp_executer(controleur_t *c, const msg_commande_t *cmd, source_t source, const disp_mesures_t *mesures,
                       uint32_t maintenant_ms, const disp_preparation_t *prep)
{
    if ((c == NULL) || (cmd == NULL) || (mesures == NULL) || (prep == NULL))
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (cmd->type == MSG_HEARTBEAT)
    {
        return STATUT_TYPE_INCONNU;
    }
    return executer(c, cmd, source, mesures, maintenant_ms, prep);
}

void disp_surveiller(controleur_t *c, uint32_t maintenant_ms)
{
    if ((c == NULL) || !c->liaison_active)
    {
        return;
    }
    if ((uint32_t)(maintenant_ms - c->derniere_trame_ms) >= DISP_DELAI_LIAISON_MS)
    {
        c->liaison_active = false;
        c->client_connecte = false; /* une WB09KE muette ne garantit plus aucun client */
        me_perte_source(&c->machine, SOURCE_LIAISON, DEFAUT_LIAISON_PERDUE); /* ES-02 */
    }
}
