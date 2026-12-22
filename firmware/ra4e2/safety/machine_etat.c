/**
 * @file machine_etat.c
 * @brief Machine à états du bras (doc 02 § 5). Voir machine_etat.h.
 */
#include "machine_etat.h"

#include <stddef.h>

#include "defauts.h"

/* Bits signalés mais qui ne mènent pas en DEFAUT. */
#define EVENEMENTS ((uint16_t)(DEFAUT_LIAISON_PERDUE | DEFAUT_CLIENT_BLE_PERDU | DEFAUT_RESET_WATCHDOG))
#define PERTES     ((uint16_t)(DEFAUT_LIAISON_PERDUE | DEFAUT_CLIENT_BLE_PERDU))

static bool en_mouvement(const machine_t *m)
{
    return (m->etat == ETAT_MOUVEMENT) || (m->etat == ETAT_MANUEL);
}

static bool source_valide(source_t source)
{
    return (source == SOURCE_CONSOLE) || (source == SOURCE_LIAISON);
}

static void memoriser(machine_t *m, uint16_t bits)
{
    m->defauts = (uint16_t)(m->defauts | bits);
}

/* Le couple reste tel quel : le bras tient sa position s'il la tenait (doc 02 § 3). */
static void entrer_en_defaut(machine_t *m)
{
    m->etat = ETAT_DEFAUT;
    m->source = SOURCE_AUCUNE;
    m->defaut_en_attente = false;
}

static void entrer_en_maintien(machine_t *m)
{
    m->etat = ETAT_MAINTIEN;
    m->source = SOURCE_AUCUNE;
}

void me_init(machine_t *m)
{
    if (m == NULL)
    {
        return;
    }
    m->etat = ETAT_INIT;
    m->source = SOURCE_AUCUNE;
    m->couple = false;
    m->defaut_en_attente = false;
    m->defauts = 0U;
    m->dernier_jog_ms = 0U;
}

statut_t me_fin_init(machine_t *m, uint16_t causes)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (m->etat != ETAT_INIT)
    {
        return STATUT_REFUSE_ETAT;
    }
    causes = (uint16_t)(causes & DEFAUTS_CAUSES);
    if (causes != 0U)
    {
        memoriser(m, causes);
        entrer_en_defaut(m);
    }
    else
    {
        m->etat = ETAT_RELACHE;
    }
    return STATUT_OK;
}

statut_t me_set_mode(machine_t *m, uint8_t mode, bool alimentation_presente)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if ((mode != (uint8_t)ETAT_RELACHE) && (mode != (uint8_t)ETAT_MAINTIEN))
    {
        return STATUT_HORS_LIMITES;
    }
    if ((m->etat != ETAT_RELACHE) && (m->etat != ETAT_MAINTIEN))
    {
        return STATUT_REFUSE_ETAT;
    }
    if (mode == (uint8_t)ETAT_MAINTIEN)
    {
        if (!alimentation_presente)
        {
            return STATUT_REFUSE_ETAT;
        }
        /* L'appelant met d'abord chaque consigne à la position mesurée (ES-08). */
        m->couple = true;
        entrer_en_maintien(m);
    }
    else
    {
        m->couple = false;
        m->etat = ETAT_RELACHE;
        m->source = SOURCE_AUCUNE;
    }
    return STATUT_OK;
}

statut_t me_demarrer_mouvement(machine_t *m, source_t source)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (!source_valide(source))
    {
        return STATUT_HORS_LIMITES;
    }
    if (m->etat != ETAT_MAINTIEN)
    {
        return STATUT_REFUSE_ETAT;
    }
    m->etat = ETAT_MOUVEMENT;
    m->source = source;
    return STATUT_OK;
}

statut_t me_jog(machine_t *m, source_t source, uint32_t maintenant_ms)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (!source_valide(source))
    {
        return STATUT_HORS_LIMITES;
    }
    if (m->etat == ETAT_MAINTIEN)
    {
        m->etat = ETAT_MANUEL;
        m->source = source;
    }
    else if ((m->etat != ETAT_MANUEL) || (m->source != source))
    {
        return STATUT_REFUSE_ETAT;
    }
    else
    {
        /* Jog renouvelé par la source active. */
    }
    m->dernier_jog_ms = maintenant_ms;
    return STATUT_OK;
}

statut_t me_stop(machine_t *m)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (en_mouvement(m))
    {
        m->etat = ETAT_ARRET_CONTROLE;
    }
    return STATUT_OK;
}

void me_perte_source(machine_t *m, source_t perdue, uint16_t evenement)
{
    if (m == NULL)
    {
        return;
    }
    memoriser(m, (uint16_t)(evenement & PERTES));
    if (en_mouvement(m) && (m->source == perdue))
    {
        m->etat = ETAT_ARRET_CONTROLE;
    }
}

void me_arret_atteint(machine_t *m)
{
    if (m == NULL)
    {
        return;
    }
    if (m->etat == ETAT_MOUVEMENT)
    {
        entrer_en_maintien(m);
    }
    else if (m->etat == ETAT_ARRET_CONTROLE)
    {
        if (m->defaut_en_attente)
        {
            entrer_en_defaut(m);
        }
        else
        {
            entrer_en_maintien(m);
        }
    }
    else
    {
        /* Déjà à l'arrêt : rien à faire. */
    }
}

void me_superviser(machine_t *m, uint16_t causes, uint32_t maintenant_ms)
{
    if ((m == NULL) || (m->etat == ETAT_INIT))
    {
        return; /* Pendant le démarrage, c'est me_fin_init() qui décide. */
    }

    causes = (uint16_t)(causes & DEFAUTS_CAUSES);
    if (causes != 0U)
    {
        memoriser(m, causes);
        if ((causes & DEFAUT_ARRET_URGENCE) != 0U)
        {
            m->couple = false; /* Coupé matériellement ; les servos redémarrent sans couple. */
        }
        if (m->etat != ETAT_DEFAUT)
        {
            const bool deceleration_possible = en_mouvement(m) || (m->etat == ETAT_ARRET_CONTROLE);
            if ((defauts_reaction(causes) == DEFAUTS_REACTION_ARRET_CONTROLE) && deceleration_possible)
            {
                m->etat = ETAT_ARRET_CONTROLE;
                m->defaut_en_attente = true;
            }
            else
            {
                entrer_en_defaut(m);
            }
        }
    }

    /* Homme mort (ES-04) : décélération, puis MAINTIEN. */
    if ((m->etat == ETAT_MANUEL) && ((uint32_t)(maintenant_ms - m->dernier_jog_ms) >= ME_DELAI_JOG_MS))
    {
        m->etat = ETAT_ARRET_CONTROLE;
    }
}

statut_t me_acquitter(machine_t *m, uint16_t causes)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }
    if (m->etat != ETAT_DEFAUT)
    {
        /* Sans effet sur l'état ; les défauts d'un arrêt contrôlé en cours restent. */
        m->defauts = (uint16_t)(m->defauts & (uint16_t)~EVENEMENTS);
        return STATUT_OK;
    }
    if ((causes & DEFAUTS_CAUSES) != 0U)
    {
        return STATUT_REFUSE_ETAT;
    }
    m->defauts = 0U;
    if (m->couple)
    {
        entrer_en_maintien(m);
    }
    else
    {
        m->etat = ETAT_RELACHE;
    }
    return STATUT_OK;
}

void me_signaler(machine_t *m, uint16_t bits)
{
    if (m == NULL)
    {
        return;
    }
    memoriser(m, bits);
}

statut_t me_autoriser(const machine_t *m, me_commande_t commande)
{
    if (m == NULL)
    {
        return STATUT_ERREUR_INTERNE;
    }

    bool permis = false;
    switch (commande)
    {
    case ME_CMD_PINCE:
        permis = m->couple && ((m->etat == ETAT_MAINTIEN) || en_mouvement(m));
        break;
    case ME_CMD_SEQ_AJOUTER:
    case ME_CMD_SAUVER:
        permis = (m->etat == ETAT_RELACHE) || (m->etat == ETAT_MAINTIEN);
        break;
    default:
        permis = false;
        break;
    }
    return permis ? STATUT_OK : STATUT_REFUSE_ETAT;
}

bool me_couple_actif(const machine_t *m)
{
    return (m != NULL) && m->couple;
}
