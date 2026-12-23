/**
 * @file console.c
 * @brief Console de test. Voir console.h.
 *
 * Pas de printf ni de strtol : petits, sans allocation, et les bornes sont vérifiées ici.
 */
#include "console.h"

#include <string.h>

#include "cause_reset.h"
#include "defauts.h"
#include "dispatcher.h"

#define MOTS_MAX 8U /* `ligne` : 1 nom + 5 valeurs + 1 durée, et un de plus pour voir l'excès */

/* --- Lecture des lignes ------------------------------------------------------------------- */

void con_init(console_t *con)
{
    if (con != NULL)
    {
        (void)memset(con, 0, sizeof *con);
        con->etat = ETAT_INIT;
    }
}

bool con_caractere(console_t *con, char car)
{
    if (con == NULL)
    {
        return false;
    }
    if (con->complete) /* la ligne précédente a été lue */
    {
        con->complete = false;
        con->trop_longue = false;
        con->n = 0U;
    }
    if ((car == '\n') || (car == '\r'))
    {
        con->complete = true;
    }
    else if (con->n < CON_LIGNE_MAX)
    {
        con->ligne[con->n] = car;
        con->n++;
    }
    else
    {
        con->trop_longue = true;
    }
    con->ligne[con->n] = '\0';
    return con->complete;
}

static void erreur(con_ordre_t *ordre, const char *texte)
{
    ordre->type = CON_ERREUR;
    ordre->erreur = texte;
}

void con_lire(const console_t *con, con_ordre_t *ordre)
{
    if ((con == NULL) || (ordre == NULL))
    {
        return;
    }
    if (con->trop_longue)
    {
        (void)memset(ordre, 0, sizeof *ordre);
        erreur(ordre, "ligne trop longue");
        return;
    }
    con_interpreter(con->ligne, ordre);
}

/* --- Interprétation ----------------------------------------------------------------------- */

typedef struct
{
    char texte[CON_LIGNE_MAX + 1U];
    const char *mot[MOTS_MAX];
    uint8_t n;
} mots_t;

/* Découpe aux espaces, en minuscules. */
static void decouper(const char *ligne, mots_t *m)
{
    (void)memset(m, 0, sizeof *m);
    bool dans_un_mot = false;
    for (size_t i = 0U; (i < CON_LIGNE_MAX) && (ligne[i] != '\0'); i++)
    {
        const char car = ligne[i];
        if ((car == ' ') || (car == '\t'))
        {
            dans_un_mot = false; /* texte[i] vaut déjà zéro : fin du mot */
            continue;
        }
        m->texte[i] = ((car >= 'A') && (car <= 'Z')) ? (char)(car - 'A' + 'a') : car;
        if (!dans_un_mot && (m->n < MOTS_MAX))
        {
            m->mot[m->n] = &m->texte[i];
            m->n++;
        }
        dans_un_mot = true;
    }
}

static bool est(const char *mot, const char *attendu)
{
    return strcmp(mot, attendu) == 0;
}

/* Nombre avec `decimales` (0 ou 1) chiffre après la virgule, rendu en unités de 10^-decimales. */
static bool nombre(const char *s, uint8_t decimales, int16_t *valeur)
{
    const bool negatif = (*s == '-');
    if (negatif || (*s == '+'))
    {
        s++;
    }
    if ((*s < '0') || (*s > '9'))
    {
        return false;
    }
    int32_t v = 0;
    while ((*s >= '0') && (*s <= '9'))
    {
        v = (v * 10) + (*s - '0');
        if (v > INT16_MAX)
        {
            return false;
        }
        s++;
    }
    if (decimales == 1U)
    {
        v *= 10;
        if ((*s == '.') || (*s == ','))
        {
            s++;
            if ((*s < '0') || (*s > '9'))
            {
                return false;
            }
            v += *s - '0';
            s++;
        }
    }
    if ((*s != '\0') || (v > INT16_MAX))
    {
        return false;
    }
    *valeur = (int16_t)(negatif ? -v : v);
    return true;
}

/* Durée en secondes, rendue en ms. */
static bool duree(const char *s, uint16_t *ms)
{
    int16_t dixiemes;
    if (!nombre(s, 1U, &dixiemes) || (dixiemes < 0) || (dixiemes > 655)) /* 65,5 s : maximum du protocole */
    {
        return false;
    }
    *ms = (uint16_t)((uint32_t)dixiemes * 100U);
    return true;
}

static bool aller(const mots_t *m, msg_commande_t *cmd)
{
    if ((m->n < 6U) || (m->n > 7U))
    {
        return false;
    }
    cmd->type = MSG_MOVE_JOINTS;
    for (uint8_t i = 0U; i < MSG_NB_ARTICULATIONS; i++)
    {
        if (!nombre(m->mot[i + 1U], 1U, &cmd->u.articulaire.angles[i]))
        {
            return false;
        }
    }
    return (m->n == 6U) || duree(m->mot[6], &cmd->u.articulaire.duree);
}

static bool pose(const mots_t *m, uint8_t type, msg_commande_t *cmd)
{
    if ((m->n < 6U) || (m->n > 7U))
    {
        return false;
    }
    msg_cible_pose_t *p = &cmd->u.pose;
    cmd->type = MSG_MOVE_POSE;
    p->type = type;
    return nombre(m->mot[1], 0U, &p->x) && nombre(m->mot[2], 0U, &p->y) && nombre(m->mot[3], 0U, &p->z) &&
           nombre(m->mot[4], 1U, &p->tangage) && nombre(m->mot[5], 1U, &p->roulis) &&
           ((m->n == 6U) || duree(m->mot[6], &p->duree));
}

static bool jog(const mots_t *m, con_ordre_t *ordre)
{
    static const char AXES[] = "xyztr"; /* cartésien : axes 0 à 4 */
    if ((m->n < 3U) || (m->n > 4U) || (m->mot[1][1] != '\0'))
    {
        return false;
    }
    const char axe = m->mot[1][0];
    msg_jog_t *j = &ordre->commande.u.jog;
    uint8_t decimales = 1U;
    if ((axe >= '1') && (axe <= '5'))
    {
        j->repere = 0U;
        j->axe = (uint8_t)(axe - '0');
    }
    else
    {
        const char *trouve = strchr(AXES, axe); /* axe n'est jamais '\0' : un mot n'est pas vide */
        if (trouve == NULL)
        {
            return false;
        }
        j->repere = 1U;
        j->axe = (uint8_t)(trouve - AXES);
        decimales = (uint8_t)((j->axe <= 2U) ? 0U : 1U); /* x, y, z : mm/s entiers */
    }
    ordre->type = CON_JOG;
    ordre->commande.type = MSG_JOG;
    ordre->duree_ms = CON_JOG_DUREE_DEFAUT_MS;
    if (!nombre(m->mot[2], decimales, &j->vitesse))
    {
        return false;
    }
    return (m->n == 3U) || (duree(m->mot[3], &ordre->duree_ms) && (ordre->duree_ms <= CON_JOG_DUREE_MAX_MS));
}

static bool sequence(const mots_t *m, msg_commande_t *cmd)
{
    static const struct
    {
        const char *nom;
        uint8_t action;
    } ACTIONS[] = {{"vider", DISP_SEQ_VIDER},
                   {"ajouter", DISP_SEQ_AJOUTER},
                   {"jouer", DISP_SEQ_REJOUER},
                   {"boucle", DISP_SEQ_BOUCLE},
                   {"sauver", DISP_SEQ_SAUVER}};
    int16_t numero;
    if ((m->n != 3U) || !nombre(m->mot[2], 0U, &numero) || (numero < 0) || (numero >= (int16_t)SEQ_NB_SEQUENCES))
    {
        return false;
    }
    cmd->type = MSG_SEQUENCE;
    cmd->u.sequence.numero = (uint8_t)numero;
    for (size_t i = 0U; i < (sizeof ACTIONS / sizeof ACTIONS[0]); i++)
    {
        if (est(m->mot[1], ACTIONS[i].nom))
        {
            cmd->u.sequence.action = ACTIONS[i].action;
            return true;
        }
    }
    return false;
}

static bool marche_arret(const mots_t *m, bool *actif)
{
    if (m->n != 2U)
    {
        return false;
    }
    *actif = est(m->mot[1], "on");
    return *actif || est(m->mot[1], "off");
}

static bool geler(const mots_t *m, con_tache_t *tache)
{
    static const char *const NOMS[CON_TACHE_AUCUNE] = {"commande", "supervision", "mesures", "liaison"};
    if (m->n != 2U)
    {
        return false;
    }
    for (unsigned i = 0U; i < (unsigned)CON_TACHE_AUCUNE; i++)
    {
        if (est(m->mot[1], NOMS[i]))
        {
            *tache = (con_tache_t)i;
            return true;
        }
    }
    return false;
}

static bool bus(const mots_t *m, con_type_t *type)
{
    if (m->n == 1U)
    {
        *type = CON_BUS;
        return true;
    }
    *type = CON_BUS_BOUCLE;
    return (m->n == 2U) && est(m->mot[1], "boucle");
}

/* Mots seuls, sans argument. */
static bool simple(const char *nom, con_ordre_t *ordre)
{
    static const struct
    {
        const char *nom;
        con_type_t type;
        uint8_t message;
        uint8_t mode;
    } SIMPLES[] = {{"aide", CON_AIDE, 0U, 0U},
                   {"etat", CON_ETAT, 0U, 0U},
                   {"stats", CON_STATS, 0U, 0U},
                   {"liaison", CON_LIAISON, 0U, 0U},
                   {"ping", CON_PING, 0U, 0U},
                   {"maintien", CON_COMMANDE, MSG_SET_MODE, (uint8_t)ETAT_MAINTIEN},
                   {"relache", CON_COMMANDE, MSG_SET_MODE, (uint8_t)ETAT_RELACHE},
                   {"repos", CON_COMMANDE, MSG_HOME, 0U},
                   {"stop", CON_COMMANDE, MSG_STOP, 0U},
                   {"sauver", CON_COMMANDE, MSG_SAVE_PARAMS, 0U},
                   {"acquitter", CON_COMMANDE, MSG_ACK_FAULT, 0U}};
    for (size_t i = 0U; i < (sizeof SIMPLES / sizeof SIMPLES[0]); i++)
    {
        if (est(nom, SIMPLES[i].nom))
        {
            ordre->type = SIMPLES[i].type;
            ordre->commande.type = SIMPLES[i].message;
            ordre->commande.u.mode = SIMPLES[i].mode;
            return true;
        }
    }
    return false;
}

void con_interpreter(const char *ligne, con_ordre_t *ordre)
{
    if (ordre == NULL)
    {
        return;
    }
    (void)memset(ordre, 0, sizeof *ordre); /* CON_RIEN */
    if (ligne == NULL)
    {
        return;
    }
    mots_t m;
    decouper(ligne, &m);
    if (m.n == 0U)
    {
        return;
    }
    const char *nom = m.mot[0];
    if (simple(nom, ordre))
    {
        if (m.n != 1U)
        {
            erreur(ordre, "cette commande s'écrit seule, sans valeur");
        }
        return;
    }

    bool ok;
    const char *usage;
    ordre->type = CON_COMMANDE;
    if (est(nom, "aller"))
    {
        ok = aller(&m, &ordre->commande);
        usage = "usage : aller <b1> <b2> <b3> <b4> <b5> [secondes]   ex. aller 30 50 -90 20 45";
    }
    else if (est(nom, "pose"))
    {
        ok = pose(&m, PLAN_POSE_ARTICULAIRE, &ordre->commande);
        usage = "usage : pose <x> <y> <z> <tangage> <roulis> [secondes]   ex. pose 310 179 64 -20 45";
    }
    else if (est(nom, "ligne"))
    {
        ok = pose(&m, PLAN_POSE_LIGNE, &ordre->commande);
        usage = "usage : ligne <x> <y> <z> <tangage> <roulis> [secondes]   ex. ligne 310 179 24 -20 45";
    }
    else if (est(nom, "pince"))
    {
        ordre->commande.type = MSG_SET_GRIPPER;
        ok = (m.n == 2U) && nombre(m.mot[1], 1U, &ordre->commande.u.ouverture);
        usage = "usage : pince <0 à 100 %>";
    }
    else if (est(nom, "jog"))
    {
        ok = jog(&m, ordre);
        usage = "usage : jog <1-5 ou x y z t r> <vitesse> [secondes, 5 au plus]   ex. jog z -20 2";
    }
    else if (est(nom, "seq"))
    {
        ok = sequence(&m, &ordre->commande);
        usage = "usage : seq <vider|ajouter|jouer|boucle|sauver> <0 à 3>";
    }
    else if (est(nom, "demo"))
    {
        ordre->type = CON_DEMO;
        ok = marche_arret(&m, &ordre->actif);
        usage = "usage : demo on|off";
    }
    else if (est(nom, "bloquer"))
    {
        ordre->type = CON_BLOQUER;
        ok = marche_arret(&m, &ordre->actif);
        usage = "usage : bloquer on|off";
    }
    else if (est(nom, "bus"))
    {
        ok = bus(&m, &ordre->type);
        usage = "usage : bus [boucle]";
    }
    else if (est(nom, "memoire"))
    {
        ordre->type = (m.n == 1U) ? CON_MEMOIRE : CON_MEMOIRE_EFFACER;
        ok = (m.n == 1U) || ((m.n == 2U) && est(m.mot[1], "effacer"));
        usage = "usage : memoire [effacer]";
    }
    else if (est(nom, "tension"))
    {
        ordre->type = (m.n == 1U) ? CON_TENSION : CON_TENSION_ACTIVE;
        ok = (m.n == 1U) || marche_arret(&m, &ordre->actif);
        usage = "usage : tension [on|off]";
    }
    else if (est(nom, "geler"))
    {
        ordre->type = CON_GELER;
        ok = geler(&m, &ordre->tache);
        usage = "usage : geler <commande|supervision|mesures|liaison>";
    }
    else
    {
        ok = false;
        usage = "commande inconnue : tape « aide »";
    }
    if (!ok)
    {
        erreur(ordre, usage);
    }
}

/* --- Jog ---------------------------------------------------------------------------------- */

void con_jog_demarrer(console_t *con, const con_ordre_t *ordre, uint32_t maintenant_ms)
{
    if ((con == NULL) || (ordre == NULL))
    {
        return;
    }
    con->jog_actif = true;
    con->jog = ordre->commande;
    con->jog_duree_ms = ordre->duree_ms;
    con->jog_debut_ms = maintenant_ms;
}

void con_jog_abandonner(console_t *con)
{
    if (con != NULL)
    {
        con->jog_actif = false;
    }
}

bool con_jog_suivant(console_t *con, uint32_t maintenant_ms, msg_commande_t *commande)
{
    if ((con == NULL) || (commande == NULL) || !con->jog_actif)
    {
        return false;
    }
    if ((uint32_t)(maintenant_ms - con->jog_debut_ms) < con->jog_duree_ms)
    {
        *commande = con->jog;
    }
    else
    {
        (void)memset(commande, 0, sizeof *commande);
        commande->type = MSG_STOP;
        con->jog_actif = false;
    }
    return true;
}

/* --- Textes ------------------------------------------------------------------------------- */

void con_texte_init(con_texte_t *t, char *tampon, size_t taille)
{
    if (t != NULL)
    {
        t->tampon = tampon;
        t->taille = (tampon == NULL) ? 0U : taille;
        t->n = 0U;
        if (t->taille > 0U)
        {
            tampon[0] = '\0';
        }
    }
}

void con_ajouter(con_texte_t *t, const char *texte)
{
    if ((t == NULL) || (texte == NULL) || (t->taille == 0U))
    {
        return;
    }
    for (; (*texte != '\0') && (t->n < (t->taille - 1U)); texte++)
    {
        t->tampon[t->n] = *texte;
        t->n++;
    }
    t->tampon[t->n] = '\0';
}

/* Valeur absolue, avec la virgule avant les `decimales` (0 ou 1) derniers chiffres. */
static void ajouter_nombre(con_texte_t *t, int32_t valeur, uint8_t decimales)
{
    char inverse[14]; /* « -214748364.8 » et le zéro */
    size_t i = sizeof inverse - 1U;
    uint32_t reste = (valeur < 0) ? (0U - (uint32_t)valeur) : (uint32_t)valeur;
    inverse[i] = '\0';
    if (decimales == 1U)
    {
        inverse[--i] = (char)('0' + (char)(reste % 10U));
        inverse[--i] = '.';
        reste /= 10U;
    }
    do
    {
        inverse[--i] = (char)('0' + (char)(reste % 10U));
        reste /= 10U;
    } while (reste != 0U);
    if (valeur < 0)
    {
        inverse[--i] = '-';
    }
    con_ajouter(t, &inverse[i]);
}

void con_ajouter_entier(con_texte_t *t, int32_t valeur)
{
    ajouter_nombre(t, valeur, 0U);
}

void con_ajouter_dixiemes(con_texte_t *t, int32_t dixiemes)
{
    ajouter_nombre(t, dixiemes, 1U);
}

const char *con_aide(void)
{
    return "Angles en degrés, distances en mm. [ ] : facultatif.\n"
           "  maintien                    allume le couple : à faire en premier\n"
           "  relache                     coupe le couple\n"
           "  aller b1 b2 b3 b4 b5 [s]    angles des 5 articulations\n"
           "  pose x y z tang roul [s]    pose de l'outil, par le chemin le plus simple\n"
           "  ligne x y z tang roul [s]   pose de l'outil, en ligne droite\n"
           "  repos                       position de repos\n"
           "  pince 0-100                 ouverture en %\n"
           "  jog axe vitesse [s]         axe 1 à 5 (deg/s), x y z (mm/s), t r (deg/s)\n"
           "  stop                        arrêt en douceur\n"
           "  acquitter                   efface un défaut\n"
           "  seq vider|ajouter|jouer|boucle|sauver n   séquences 0 à 3\n"
           "  sauver                      garde les réglages après extinction\n"
           "  memoire [effacer]           ce qui est gardé après extinction\n"
           "  bloquer on|off              bloque le faux bras (collision)\n"
           "  geler tache                 bloque commande, supervision, mesures ou liaison :\n"
           "                              le watchdog redémarre la carte\n"
           "  demo on|off                 scénario automatique\n"
           "  liaison                     compteurs de la liaison avec la WB09KE\n"
           "  bus                         cherche les servos, compteurs du bus\n"
           "  bus boucle                  essai du port du bus : D11 relié à D12, sans servo\n"
           "  tension [on|off]            alimentation des servos sur A0 ; on : surveillée\n"
           "  etat, stats, ping, aide\n";
}

static const char *nom_etat(etat_t etat)
{
    static const char *const NOMS[] = {"INIT", "RELACHE", "MAINTIEN", "MOUVEMENT", "MANUEL", "ARRET", "DEFAUT"};
    return ((unsigned)etat < (sizeof NOMS / sizeof NOMS[0])) ? NOMS[(unsigned)etat] : "?";
}

static void ajouter_defauts(con_texte_t *t, uint16_t defauts)
{
    static const char *const NOMS[] = {"collision",   "surcharge",       "surchauffe",     "sous-tension",
                                       "servo muet",  "erreur servo",    "arrêt d'urgence", "liaison perdue",
                                       "client BLE perdu", "reset watchdog", "surintensité"};
    const char *separateur = "";
    for (size_t i = 0U; i < (sizeof NOMS / sizeof NOMS[0]); i++)
    {
        if ((defauts & (1U << i)) != 0U)
        {
            con_ajouter(t, separateur);
            con_ajouter(t, NOMS[i]);
            separateur = ", ";
        }
    }
    if (defauts == 0U)
    {
        con_ajouter(t, "aucun");
    }
}

static void compteur(con_texte_t *t, const char *nom, uint32_t valeur, const char *suite)
{
    con_ajouter(t, nom);
    con_ajouter_entier(t, (int32_t)(valeur & 0x7FFFFFFFU));
    con_ajouter(t, suite);
}

void con_ajouter_liaison(con_texte_t *t, const serie_t *serie)
{
    if (serie == NULL)
    {
        return;
    }
    con_ajouter(t, serie->autre_vue ? "WB09KE            vue\n" : "WB09KE            jamais vue (battement simulé)\n");
    compteur(t, "trames reçues     ", serie->rx.trames_ok, ", dont ");
    compteur(t, "", serie->echos, " échos\n");
    compteur(t, "trames envoyées   ", serie->envoyees, ", ");
    compteur(t, "", serie->jetees, " jetées\n");
    compteur(t, "erreurs           CRC ", serie->rx.erreurs_crc, ", ");
    compteur(t, "COBS ", serie->rx.erreurs_cobs, ", ");
    compteur(t, "débordements ", serie->rx.debordements, ", ");
    compteur(t, "octets perdus ", serie->perdus, ", ");
    compteur(t, "port ", serie->erreurs, "\n");
}

void con_ajouter_bus(con_texte_t *t, const servo_bus_t *bus, uint8_t trouves, uint32_t erreurs_port)
{
    if (bus == NULL)
    {
        return;
    }
    con_ajouter(t, "servos trouvés    ");
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if ((trouves & SERVO_BUS_BIT(id)) != 0U)
        {
            compteur(t, "", id, " ");
        }
    }
    con_ajouter(t, ((trouves & SERVO_BUS_ALL_MASK) == 0U) ? "aucun\n" : "\n");
    con_ajouter(t, bus->cfg.echo ? "écho              oui\n" : "écho              non\n");
    compteur(t, "erreurs           port ", erreurs_port, ", ");
    compteur(t, "émission ", bus->tx_errors, "\n");
    for (uint8_t id = 1U; id <= SERVO_BUS_NB_SERVOS; id++)
    {
        if (((trouves | bus->cfg.present_mask) & SERVO_BUS_BIT(id)) == 0U)
        {
            continue;
        }
        const servo_bus_stats_t *s = servo_bus_stats(bus, id);
        compteur(t, "servo ", id, "           réponses ");
        compteur(t, "", s->responses, ", ");
        compteur(t, "silences ", s->timeouts, ", ");
        compteur(t, "trames fausses ", s->frame_errors, ", ");
        compteur(t, "code d'erreur ", s->last_error, "\n");
    }
}

void con_ajouter_tension(con_texte_t *t, const tension_t *tension, bool surveillee)
{
    if (tension == NULL)
    {
        return;
    }
    const uint16_t mv = tension_filtree(tension);
    const char *sens;
    if (mv < DEFAUTS_TENSION_AU_MV)
    {
        sens = "coupée (arrêt d'urgence)";
    }
    else if (mv < DEFAUTS_TENSION_MIN_MV)
    {
        sens = "trop basse";
    }
    else if (mv <= TENSION_MAX_MV)
    {
        sens = "bonne";
    }
    else
    {
        sens = "TROP HAUTE : ne branche pas les servos (7,4 V)";
    }
    compteur(t, "alimentation      ", mv, " mV : ");
    con_ajouter(t, sens);
    compteur(t, "\néchecs de l'ADC   ", tension->echecs_total, "\n");
    con_ajouter(t, surveillee ? "surveillée        oui\n" : "surveillée        non (tape « tension on »)\n");
}

void con_ajouter_boucle(con_texte_t *t, uint32_t intactes, uint32_t n, uint32_t duree_us)
{
    compteur(t, "trames intactes   ", intactes, " sur ");
    compteur(t, "", n, "\n");
    if ((intactes == n) && (n > 0U))
    {
        compteur(t, "une trame         ", duree_us / n, " us   (");
        compteur(t, "sur la ligne : ", SERVO_BUS_LOOPBACK_LEN * 10U, ")\n");
        con_ajouter(t, "ok : le port du bus marche\n");
    }
    else
    {
        con_ajouter(t, "échec : relie D11 à D12 par un fil, sans aucun servo\n");
    }
}

static void ajouter_fiche(con_texte_t *t, const sto_fiche_t *f, bool sequence)
{
    if (f->etat == STO_VIDE)
    {
        con_ajouter(t, sequence ? "jamais sauvegardée\n" : "jamais sauvegardés, valeurs par défaut au démarrage\n");
        return;
    }
    if (f->etat == STO_REFUSEE)
    {
        con_ajouter(t, sequence ? "hors des limites, ignorée au démarrage\n" : "hors des limites, ignorés au démarrage\n");
        return;
    }
    if (sequence && (f->points == 0U))
    {
        con_ajouter(t, "vide, ");
    }
    else if (sequence)
    {
        con_ajouter_entier(t, (int32_t)f->points);
        con_ajouter(t, (f->points > 1U) ? " points, " : " point, ");
    }
    con_ajouter(t, "écriture n° ");
    con_ajouter_entier(t, (int32_t)f->numero);
    con_ajouter(t, "\n");
}

void con_ajouter_memoire(con_texte_t *t, const sto_fiche_t fiches[STO_NB_FICHES], uint32_t duree_max_us)
{
    if (fiches == NULL)
    {
        return;
    }
    con_ajouter(t, "réglages     ");
    ajouter_fiche(t, &fiches[0], false);
    for (uint8_t i = 1U; i < STO_NB_FICHES; i++)
    {
        con_ajouter(t, "séquence ");
        con_ajouter_entier(t, (int32_t)i - 1);
        con_ajouter(t, "   ");
        ajouter_fiche(t, &fiches[i], true);
    }
    if (duree_max_us > 0U)
    {
        compteur(t, "écriture la plus longue ", duree_max_us, " us\n");
    }
}

void con_ajouter_cause_reset(con_texte_t *t, uint8_t cause)
{
    const char *nom;
    switch (cause)
    {
    case CAUSE_ALIMENTATION:
        nom = "mise sous tension";
        break;
    case CAUSE_WATCHDOG:
        nom = "watchdog (une tâche était bloquée)";
        break;
    case CAUSE_LOGICIEL:
        nom = "logiciel ou débogueur";
        break;
    case CAUSE_BROCHE:
        nom = "bouton reset";
        break;
    default:
        nom = "inconnue";
        break;
    }
    con_ajouter(t, nom);
}

void con_ajouter_resultat(con_texte_t *t, statut_t statut, etat_t etat)
{
    switch (statut)
    {
    case STATUT_OK:
        con_ajouter(t, "ok\n");
        break;
    case STATUT_HORS_LIMITES:
        con_ajouter(t, "refus : valeur hors des limites\n");
        break;
    case STATUT_HORS_ATTEINTE:
        con_ajouter(t, "refus : pose hors d'atteinte\n");
        break;
    case STATUT_REFUSE_ETAT:
        con_ajouter(t, "refus : interdit dans l'état ");
        con_ajouter(t, nom_etat(etat));
        if (etat == ETAT_RELACHE)
        {
            con_ajouter(t, " (tape « maintien » d'abord)");
        }
        else if (etat == ETAT_DEFAUT)
        {
            con_ajouter(t, " (supprime la cause, puis tape « acquitter »)");
        }
        else if ((etat == ETAT_MOUVEMENT) || (etat == ETAT_MANUEL))
        {
            con_ajouter(t, " (attends la fin, ou tape « stop »)");
        }
        else
        {
            /* Rien à conseiller. */
        }
        con_ajouter(t, "\n");
        break;
    default:
        con_ajouter(t, "refus : erreur interne ");
        con_ajouter_entier(t, (int32_t)statut);
        con_ajouter(t, "\n");
        break;
    }
}

void con_ajouter_etat(con_texte_t *t, const msg_telemetrie_articulaire_t *art, const msg_telemetrie_pose_t *pose)
{
    static const char *const SOURCES[] = {"", ", lancé par la console", ", lancé par la liaison"};
    if ((art == NULL) || (pose == NULL))
    {
        return;
    }
    con_ajouter(t, "état    ");
    con_ajouter(t, nom_etat((etat_t)art->etat));
    con_ajouter(t, (art->source < (sizeof SOURCES / sizeof SOURCES[0])) ? SOURCES[art->source] : "");
    con_ajouter(t, "\ndéfauts ");
    ajouter_defauts(t, art->defauts);
    con_ajouter(t, "\nangles  ");
    for (uint8_t i = 0U; i < MSG_NB_ARTICULATIONS; i++)
    {
        con_ajouter_dixiemes(t, art->angles[i]);
        con_ajouter(t, " ");
    }
    con_ajouter(t, "deg\npince   ");
    con_ajouter_dixiemes(t, art->pince);
    con_ajouter(t, " %\noutil   x ");
    con_ajouter_entier(t, pose->x);
    con_ajouter(t, "  y ");
    con_ajouter_entier(t, pose->y);
    con_ajouter(t, "  z ");
    con_ajouter_entier(t, pose->z);
    con_ajouter(t, " mm, tangage ");
    con_ajouter_dixiemes(t, pose->tangage);
    con_ajouter(t, "  roulis ");
    con_ajouter_dixiemes(t, pose->roulis);
    con_ajouter(t, " deg\n");
}

void con_ajouter_changement(console_t *con, con_texte_t *t, etat_t etat, uint16_t defauts)
{
    if ((con == NULL) || ((con->etat == etat) && (con->defauts == defauts)))
    {
        return;
    }
    con->etat = etat;
    con->defauts = defauts;
    con_ajouter(t, "-> ");
    con_ajouter(t, nom_etat(etat));
    if (defauts != 0U)
    {
        con_ajouter(t, " : ");
        ajouter_defauts(t, defauts);
    }
    con_ajouter(t, "\n");
}
