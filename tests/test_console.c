/**
 * @file test_console.c
 * @brief Tests de firmware/ra4e2/taches/console.c : lignes, commandes, jog, textes, et toute la chaîne
 *        jusqu'au faux bras.
 */
#include <string.h>

#include "bras_simule.h"
#include "cause_reset.h"
#include "commande.h"
#include "console.h"
#include "dispatcher.h"
#include "unity.h"

#define N MSG_NB_ARTICULATIONS

static console_t con;
static con_ordre_t o;
static char tampon[512];
static con_texte_t txt;

void setUp(void)
{
    con_init(&con);
    memset(&o, 0xA5, sizeof o);
    con_texte_init(&txt, tampon, sizeof tampon);
}

void tearDown(void) {}

static void lire(const char *ligne)
{
    memset(&o, 0xA5, sizeof o);
    con_interpreter(ligne, &o);
}

/* La ligne doit être refusée, avec un message qui contient `attendu`. */
static void refusee(const char *ligne, const char *attendu)
{
    lire(ligne);
    TEST_ASSERT_EQUAL_MESSAGE(CON_ERREUR, o.type, ligne);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(o.erreur, attendu), ligne);
}

static void commande(const char *ligne, uint8_t type)
{
    lire(ligne);
    TEST_ASSERT_EQUAL_MESSAGE(CON_COMMANDE, o.type, ligne);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(type, o.commande.type, ligne);
}

/* --- Réception des caractères ------------------------------------------------------------- */

/* Donne le texte caractère par caractère ; rend le nombre de lignes complètes. */
static unsigned taper(const char *texte)
{
    unsigned lignes = 0U;
    for (; *texte != '\0'; texte++)
    {
        if (con_caractere(&con, *texte))
        {
            lignes++;
            con_lire(&con, &o);
        }
    }
    return lignes;
}

static void test_lignes(void)
{
    TEST_ASSERT_EQUAL_UINT(0U, taper("pin"));
    TEST_ASSERT_EQUAL_UINT(1U, taper("g\n"));
    TEST_ASSERT_EQUAL(CON_PING, o.type);
    TEST_ASSERT_EQUAL_UINT(1U, taper("etat\r")); /* la ligne précédente est oubliée */
    TEST_ASSERT_EQUAL(CON_ETAT, o.type);
    TEST_ASSERT_EQUAL_UINT(1U, taper("\n")); /* fin de « \r\n » : ligne vide */
    TEST_ASSERT_EQUAL(CON_RIEN, o.type);
}

static void test_ligne_trop_longue(void)
{
    char longue[CON_LIGNE_MAX + 3U];
    memset(longue, ' ', sizeof longue);
    memcpy(longue, "stop", 4U);
    longue[CON_LIGNE_MAX] = '\n'; /* pile la taille maximale */
    longue[CON_LIGNE_MAX + 1U] = '\0';
    TEST_ASSERT_EQUAL_UINT(1U, taper(longue));
    TEST_ASSERT_EQUAL(CON_COMMANDE, o.type);

    longue[CON_LIGNE_MAX] = ' ';
    longue[CON_LIGNE_MAX + 1U] = '\n';
    longue[CON_LIGNE_MAX + 2U] = '\0';
    TEST_ASSERT_EQUAL_UINT(1U, taper(longue)); /* jamais exécutée coupée */
    TEST_ASSERT_EQUAL(CON_ERREUR, o.type);
    TEST_ASSERT_EQUAL_STRING("ligne trop longue", o.erreur);

    TEST_ASSERT_EQUAL_UINT(1U, taper("ping\n")); /* la suivante est normale */
    TEST_ASSERT_EQUAL(CON_PING, o.type);
}

/* --- Commandes ---------------------------------------------------------------------------- */

static void test_mots_seuls(void)
{
    static const struct
    {
        const char *ligne;
        con_type_t type;
    } CAS[] = {{"", CON_RIEN}, {" \t ", CON_RIEN},  {"aide", CON_AIDE},
               {"etat", CON_ETAT}, {"stats", CON_STATS}, {"liaison", CON_LIAISON}, {"  PING ", CON_PING}, {"AIDE", CON_AIDE}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        lire(CAS[i].ligne);
        TEST_ASSERT_EQUAL_MESSAGE(CAS[i].type, o.type, CAS[i].ligne);
    }
    commande("maintien", MSG_SET_MODE);
    TEST_ASSERT_EQUAL_UINT8(ETAT_MAINTIEN, o.commande.u.mode);
    commande("Relache", MSG_SET_MODE);
    TEST_ASSERT_EQUAL_UINT8(ETAT_RELACHE, o.commande.u.mode);
    commande("repos", MSG_HOME);
    commande("stop", MSG_STOP);
    commande("acquitter", MSG_ACK_FAULT);
    refusee("relache 1", "seule");
    refusee("sto", "inconnue");
    refusee("stopp", "inconnue");
    refusee("Z", "inconnue");
}

static void test_aller(void)
{
    static const int16_t attendu[N] = {300, 505, -900, 200, -455};
    commande("aller 30 50.5 -90 +20 -45,5", MSG_MOVE_JOINTS);
    TEST_ASSERT_EQUAL_INT16_ARRAY(attendu, o.commande.u.articulaire.angles, N);
    TEST_ASSERT_EQUAL_UINT16(0U, o.commande.u.articulaire.duree);
    commande("aller\t1  2 3 4 5 2.5", MSG_MOVE_JOINTS);
    TEST_ASSERT_EQUAL_UINT16(2500U, o.commande.u.articulaire.duree);
    refusee("aller 1 2 3 4", "usage : aller");
    refusee("aller 1 2 3 4 5 6 7", "usage : aller");
    refusee("aller 1 2 3 4 5 6 7 8 9 10", "usage : aller");
    refusee("aller 1 2 x 4 5", "usage : aller");
    refusee("aller 1 2 3 4 5 -1", "usage : aller");
}

static void test_nombres(void)
{
    static const char *const MAUVAIS[] = {"-", "+", "--1", "1-", "1.", ".5", "1.25", "1..2", "1a", "0x10",
                                          "3276.8", "32768", "99999999999", "\xC3\xA9", "/", ":"};
    char ligne[CON_LIGNE_MAX];
    for (size_t i = 0U; i < (sizeof MAUVAIS / sizeof MAUVAIS[0]); i++)
    {
        strcpy(ligne, "pince ");
        strcat(ligne, MAUVAIS[i]);
        refusee(ligne, "usage : pince");
    }
    commande("pince 3276.7", MSG_SET_GRIPPER); /* la borne de 100 % est vérifiée par le dispatcher */
    TEST_ASSERT_EQUAL_INT16(32767, o.commande.u.ouverture);
    commande("pince -3276.7", MSG_SET_GRIPPER);
    TEST_ASSERT_EQUAL_INT16(-32767, o.commande.u.ouverture);
    commande("pince 0.9", MSG_SET_GRIPPER);
    TEST_ASSERT_EQUAL_INT16(9, o.commande.u.ouverture);
    refusee("pince", "usage : pince");
    refusee("pince 1 2", "usage : pince");
}

static void test_poses(void)
{
    commande("pose 310 -179 64 -20 45", MSG_MOVE_POSE);
    const msg_cible_pose_t *p = &o.commande.u.pose;
    TEST_ASSERT_EQUAL_INT16(310, p->x);
    TEST_ASSERT_EQUAL_INT16(-179, p->y);
    TEST_ASSERT_EQUAL_INT16(64, p->z);
    TEST_ASSERT_EQUAL_INT16(-200, p->tangage);
    TEST_ASSERT_EQUAL_INT16(450, p->roulis);
    TEST_ASSERT_EQUAL_UINT16(0U, p->duree);
    TEST_ASSERT_EQUAL_UINT8(PLAN_POSE_ARTICULAIRE, p->type);
    commande("ligne 1 2 3 4.5 5 65.5", MSG_MOVE_POSE);
    TEST_ASSERT_EQUAL_INT16(45, p->tangage);
    TEST_ASSERT_EQUAL_UINT16(65500U, p->duree);
    TEST_ASSERT_EQUAL_UINT8(PLAN_POSE_LIGNE, p->type);
    refusee("ligne 1 2 3 4 5 65.6", "usage : ligne");
    refusee("ligne 1 2 3 4", "usage : ligne");
    refusee("pose 1 2 3 4 5 6 7", "usage : pose");
    refusee("pose 1.5 2 3 4 5", "usage : pose"); /* mm entiers */
    refusee("pose 1 2.5 3 4 5", "usage : pose");
    refusee("pose 1 2 3.5 4 5", "usage : pose");
    refusee("pose 1 2 3 a 5", "usage : pose");
    refusee("pose 1 2 3 4 a", "usage : pose");
}

static void test_jog(void)
{
    static const struct
    {
        const char *ligne;
        uint8_t repere, axe;
        int16_t vitesse;
        uint16_t duree;
    } CAS[] = {{"jog 1 10", 0U, 1U, 100, 1000U},     {"jog 5 -2.5 5", 0U, 5U, -25, 5000U},
               {"jog x 20 0.5", 1U, 0U, 20, 500U},   {"jog y 20", 1U, 1U, 20, 1000U},
               {"jog Z -20 2", 1U, 2U, -20, 2000U},  {"jog t 5", 1U, 3U, 50, 1000U},
               {"jog r 5.5", 1U, 4U, 55, 1000U}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        lire(CAS[i].ligne);
        TEST_ASSERT_EQUAL_MESSAGE(CON_JOG, o.type, CAS[i].ligne);
        TEST_ASSERT_EQUAL_HEX8(MSG_JOG, o.commande.type);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(CAS[i].repere, o.commande.u.jog.repere, CAS[i].ligne);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(CAS[i].axe, o.commande.u.jog.axe, CAS[i].ligne);
        TEST_ASSERT_EQUAL_INT16_MESSAGE(CAS[i].vitesse, o.commande.u.jog.vitesse, CAS[i].ligne);
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(CAS[i].duree, o.duree_ms, CAS[i].ligne);
    }
    static const char *const MAUVAIS[] = {"jog",      "jog 1",     "jog 0 1",    "jog 6 1",     "jog w 1",
                                          "jog 11 1", "jog xy 1",  "jog x 1.5",  "jog 1 a",     "jog 1 1 5.1",
                                          "jog 1 1 -1", "jog 1 1 1 1"};
    for (size_t i = 0U; i < (sizeof MAUVAIS / sizeof MAUVAIS[0]); i++)
    {
        refusee(MAUVAIS[i], "usage : jog");
    }
}

static void test_sequences(void)
{
    static const struct
    {
        const char *ligne;
        uint8_t action, numero;
    } CAS[] = {{"seq vider 0", DISP_SEQ_VIDER, 0U},
               {"seq ajouter 1", DISP_SEQ_AJOUTER, 1U},
               {"seq jouer 2", DISP_SEQ_REJOUER, 2U},
               {"seq boucle 3", DISP_SEQ_BOUCLE, 3U}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        commande(CAS[i].ligne, MSG_SEQUENCE);
        TEST_ASSERT_EQUAL_UINT8(CAS[i].action, o.commande.u.sequence.action);
        TEST_ASSERT_EQUAL_UINT8(CAS[i].numero, o.commande.u.sequence.numero);
    }
    refusee("seq", "usage : seq");
    refusee("seq jouer", "usage : seq");
    refusee("seq jouer 1 2", "usage : seq");
    refusee("seq jouer 4", "usage : seq");
    refusee("seq jouer -1", "usage : seq");
    refusee("seq jouer a", "usage : seq");
    refusee("seq effacer 1", "usage : seq");
}

static void test_demo_et_bloquer(void)
{
    lire("demo on");
    TEST_ASSERT_EQUAL(CON_DEMO, o.type);
    TEST_ASSERT_TRUE(o.actif);
    lire("demo off");
    TEST_ASSERT_EQUAL(CON_DEMO, o.type);
    TEST_ASSERT_FALSE(o.actif);
    lire("bloquer on");
    TEST_ASSERT_EQUAL(CON_BLOQUER, o.type);
    TEST_ASSERT_TRUE(o.actif);
    lire("bloquer off");
    TEST_ASSERT_EQUAL(CON_BLOQUER, o.type);
    TEST_ASSERT_FALSE(o.actif);
    refusee("demo", "usage : demo");
    refusee("demo oui", "usage : demo");
    refusee("demo on on", "usage : demo");
    refusee("bloquer", "usage : bloquer");
}

static void test_geler(void)
{
    static const struct
    {
        const char *ligne;
        con_tache_t tache;
    } CAS[] = {{"geler commande", CON_TACHE_COMMANDE},
               {"geler supervision", CON_TACHE_SUPERVISION},
               {"geler mesures", CON_TACHE_MESURES},
               {"geler liaison", CON_TACHE_LIAISON}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        lire(CAS[i].ligne);
        TEST_ASSERT_EQUAL_MESSAGE(CON_GELER, o.type, CAS[i].ligne);
        TEST_ASSERT_EQUAL_MESSAGE(CAS[i].tache, o.tache, CAS[i].ligne);
    }
    refusee("geler", "usage : geler");
    refusee("geler console", "usage : geler");
    refusee("geler commande liaison", "usage : geler");
}

/* --- Renouvellement du jog ---------------------------------------------------------------- */

static void test_jog_renouvele(void)
{
    msg_commande_t m;
    TEST_ASSERT_FALSE(con_jog_suivant(&con, 0U, &m));
    lire("jog z -20 0.2");
    const uint32_t t0 = UINT32_MAX - 100U; /* l'horloge reboucle pendant le jog */
    con_jog_demarrer(&con, &o, t0);
    for (uint32_t dt = 0U; dt < 200U; dt += CON_PERIODE_MS)
    {
        TEST_ASSERT_TRUE(con_jog_suivant(&con, t0 + dt, &m));
        TEST_ASSERT_EQUAL_HEX8(MSG_JOG, m.type);
        TEST_ASSERT_EQUAL_INT16(-20, m.u.jog.vitesse);
    }
    TEST_ASSERT_TRUE(con_jog_suivant(&con, t0 + 200U, &m)); /* un seul STOP */
    TEST_ASSERT_EQUAL_HEX8(MSG_STOP, m.type);
    TEST_ASSERT_FALSE(con_jog_suivant(&con, t0 + 250U, &m));

    con_jog_demarrer(&con, &o, 0U);
    con_jog_abandonner(&con);
    TEST_ASSERT_FALSE(con_jog_suivant(&con, 0U, &m));
}

/* --- Textes ------------------------------------------------------------------------------- */

static void test_ajouter_nombres(void)
{
    con_ajouter_entier(&txt, 0);
    con_ajouter(&txt, " ");
    con_ajouter_entier(&txt, -1230);
    con_ajouter(&txt, " ");
    con_ajouter_entier(&txt, INT32_MIN);
    con_ajouter(&txt, " ");
    con_ajouter_dixiemes(&txt, 0);
    con_ajouter(&txt, " ");
    con_ajouter_dixiemes(&txt, -5);
    con_ajouter(&txt, " ");
    con_ajouter_dixiemes(&txt, 1234);
    con_ajouter(&txt, " ");
    con_ajouter_dixiemes(&txt, INT32_MIN);
    TEST_ASSERT_EQUAL_STRING("0 -1230 -2147483648 0.0 -0.5 123.4 -214748364.8", tampon);
    TEST_ASSERT_EQUAL_UINT(strlen(tampon), txt.n);
}

static void test_texte_coupe(void)
{
    char petit[6];
    memset(petit, '#', sizeof petit);
    con_texte_init(&txt, petit, 5U);
    TEST_ASSERT_EQUAL_STRING("", petit);
    con_ajouter(&txt, "abc");
    con_ajouter(&txt, "def");
    con_ajouter(&txt, "g");
    TEST_ASSERT_EQUAL_STRING("abcd", petit);
    TEST_ASSERT_EQUAL_CHAR('#', petit[5]);
    con_texte_init(&txt, petit, 0U);
    con_ajouter(&txt, "x");
    TEST_ASSERT_EQUAL_STRING("abcd", petit);
}

static void test_texte_liaison(void)
{
    static serie_t serie;
    ser_init(&serie, SER_RA4E2);
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_liaison(&txt, &serie);
    TEST_ASSERT_NOT_NULL(strstr(tampon, "jamais vue"));

    serie.autre_vue = true;
    serie.rx.trames_ok = 11U;
    serie.echos = 12U;
    serie.envoyees = 13U;
    serie.jetees = 14U;
    serie.rx.erreurs_crc = 15U;
    serie.rx.erreurs_cobs = 16U;
    serie.rx.debordements = 17U;
    serie.perdus = 18U;
    serie.erreurs = 19U;
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_liaison(&txt, &serie);
    TEST_ASSERT_EQUAL_STRING("WB09KE            vue\n"
                             "trames reçues     11, dont 12 échos\n"
                             "trames envoyées   13, 14 jetées\n"
                             "erreurs           CRC 15, COBS 16, débordements 17, octets perdus 18, port 19\n",
                             tampon);
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_liaison(&txt, NULL);
    TEST_ASSERT_EQUAL_STRING("", tampon);
}

static void test_bus(void)
{
    con_interpreter("bus", &o);
    TEST_ASSERT_EQUAL(CON_BUS, o.type);
    con_interpreter("BUS boucle", &o);
    TEST_ASSERT_EQUAL(CON_BUS_BOUCLE, o.type);
    refusee("bus fil", "usage : bus");
    refusee("bus boucle 3", "usage : bus");

    static servo_bus_t bus;
    memset(&bus, 0, sizeof bus);
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_bus(&txt, &bus, 0U, 1U);
    TEST_ASSERT_EQUAL_STRING("servos trouvés    aucun\n"
                             "écho              non\n"
                             "erreurs           port 1, émission 0\n",
                             tampon);

    bus.cfg.echo = true;
    bus.cfg.present_mask = 0x06U; /* 2 et 3 attendus, 2 seulement trouvé */
    bus.tx_errors = 9U;
    bus.stats[1].responses = 10U;
    bus.stats[1].last_error = 32U;
    bus.stats[2].timeouts = 11U;
    bus.stats[2].frame_errors = 12U;
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_bus(&txt, &bus, 0x02U, 0U);
    TEST_ASSERT_EQUAL_STRING("servos trouvés    2 \n"
                             "écho              oui\n"
                             "erreurs           port 0, émission 9\n"
                             "servo 2           réponses 10, silences 0, trames fausses 0, code d'erreur 32\n"
                             "servo 3           réponses 0, silences 11, trames fausses 12, code d'erreur 0\n",
                             tampon);
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_bus(&txt, NULL, 0U, 0U);
    TEST_ASSERT_EQUAL_STRING("", tampon);

    con_ajouter_boucle(&txt, 50U, 50U, 33000U);
    TEST_ASSERT_EQUAL_STRING("trames intactes   50 sur 50\n"
                             "une trame         660 us   (sur la ligne : 640)\n"
                             "ok : le port du bus marche\n",
                             tampon);
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_boucle(&txt, 49U, 50U, 33000U);
    TEST_ASSERT_NOT_NULL(strstr(tampon, "échec : relie D11 à D12"));
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_boucle(&txt, 0U, 0U, 0U);
    TEST_ASSERT_NOT_NULL(strstr(tampon, "échec"));
}

static void test_memoire(void)
{
    con_interpreter("sauver", &o);
    TEST_ASSERT_EQUAL(CON_COMMANDE, o.type);
    TEST_ASSERT_EQUAL_HEX8(MSG_SAVE_PARAMS, o.commande.type);
    con_interpreter("seq sauver 3", &o);
    TEST_ASSERT_EQUAL(CON_COMMANDE, o.type);
    TEST_ASSERT_EQUAL_HEX8(MSG_SEQUENCE, o.commande.type);
    TEST_ASSERT_EQUAL_UINT8(DISP_SEQ_SAUVER, o.commande.u.sequence.action);
    TEST_ASSERT_EQUAL_UINT8(3U, o.commande.u.sequence.numero);
    con_interpreter("memoire", &o);
    TEST_ASSERT_EQUAL(CON_MEMOIRE, o.type);
    con_interpreter("memoire effacer", &o);
    TEST_ASSERT_EQUAL(CON_MEMOIRE_EFFACER, o.type);
    static const char *const FAUX[] = {"memoire efface", "memoire effacer tout"};
    for (size_t i = 0U; i < (sizeof FAUX / sizeof FAUX[0]); i++)
    {
        con_interpreter(FAUX[i], &o);
        TEST_ASSERT_EQUAL_MESSAGE(CON_ERREUR, o.type, FAUX[i]);
    }

    con_texte_t t;
    con_texte_init(&t, tampon, sizeof tampon);
    const sto_fiche_t rien[STO_NB_FICHES] = {{STO_VIDE, 0U, 0U}};
    con_ajouter_memoire(&t, rien, 0U);
    TEST_ASSERT_EQUAL_STRING("réglages     jamais sauvegardés, valeurs par défaut au démarrage\n"
                             "séquence 0   jamais sauvegardée\nséquence 1   jamais sauvegardée\n"
                             "séquence 2   jamais sauvegardée\nséquence 3   jamais sauvegardée\n",
                             tampon);
    con_texte_init(&t, tampon, sizeof tampon);
    const sto_fiche_t f[STO_NB_FICHES] = {
        {STO_GARDEE, 12U, 0U}, {STO_GARDEE, 1U, 32U}, {STO_GARDEE, 2U, 1U}, {STO_REFUSEE, 4U, 3U}, {STO_GARDEE, 7U, 0U}};
    con_ajouter_memoire(&t, f, 45000U);
    TEST_ASSERT_EQUAL_STRING("réglages     écriture n° 12\n"
                             "séquence 0   32 points, écriture n° 1\nséquence 1   1 point, écriture n° 2\n"
                             "séquence 2   hors des limites, ignorée au démarrage\n"
                             "séquence 3   vide, écriture n° 7\nécriture la plus longue 45000 us\n",
                             tampon);
    const sto_fiche_t refuses[STO_NB_FICHES] = {{STO_REFUSEE, 1U, 0U}};
    con_texte_init(&t, tampon, sizeof tampon);
    con_ajouter_memoire(&t, refuses, 0U);
    TEST_ASSERT_NOT_NULL(strstr(tampon, "réglages     hors des limites, ignorés au démarrage\n"));
    con_ajouter_memoire(&t, NULL, 0U);
}

static void test_tension(void)
{
    con_interpreter("tension", &o);
    TEST_ASSERT_EQUAL(CON_TENSION, o.type);
    con_interpreter("tension on", &o);
    TEST_ASSERT_EQUAL(CON_TENSION_ACTIVE, o.type);
    TEST_ASSERT_TRUE(o.actif);
    con_interpreter("tension off", &o);
    TEST_ASSERT_EQUAL(CON_TENSION_ACTIVE, o.type);
    TEST_ASSERT_FALSE(o.actif);
    refusee("tension 7", "usage : tension");

    static const struct
    {
        uint16_t brut;
        const char *texte;
    } CAS[] = {{0U, "0 mV : coupée"}, {1000U, "3248 mV : trop basse"}, {2278U, "7399 mV : bonne"}, {4095U, "13300 mV : TROP HAUTE"}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        tension_t t;
        tension_init(&t);
        tension_ajouter(&t, CAS[i].brut);
        con_texte_init(&txt, tampon, sizeof tampon);
        con_ajouter_tension(&txt, &t, i == 0U);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(tampon, CAS[i].texte), tampon);
        TEST_ASSERT_NOT_NULL(strstr(tampon, (i == 0U) ? "surveillée        oui" : "surveillée        non"));
    }
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_tension(&txt, NULL, true);
    TEST_ASSERT_EQUAL_STRING("", tampon);
}

static void test_causes_reset(void)
{
    static const struct
    {
        uint8_t cause;
        const char *nom;
    } CAS[] = {{CAUSE_ALIMENTATION, "mise sous tension"},
               {CAUSE_WATCHDOG, "watchdog (une tâche était bloquée)"},
               {CAUSE_LOGICIEL, "logiciel ou débogueur"},
               {CAUSE_BROCHE, "bouton reset"},
               {CAUSE_INCONNUE, "inconnue"},
               {4U, "inconnue"}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        con_texte_init(&txt, tampon, sizeof tampon);
        con_ajouter_cause_reset(&txt, CAS[i].cause);
        TEST_ASSERT_EQUAL_STRING(CAS[i].nom, tampon);
    }
}

static void resultat(statut_t st, etat_t etat, const char *attendu)
{
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_resultat(&txt, st, etat);
    TEST_ASSERT_EQUAL_STRING(attendu, tampon);
}

static void test_resultats(void)
{
    resultat(STATUT_OK, ETAT_MAINTIEN, "ok\n");
    resultat(STATUT_HORS_LIMITES, ETAT_MAINTIEN, "refus : valeur hors des limites\n");
    resultat(STATUT_HORS_ATTEINTE, ETAT_MAINTIEN, "refus : pose hors d'atteinte\n");
    resultat(STATUT_ERREUR_INTERNE, ETAT_MAINTIEN, "refus : erreur interne 5\n");
    resultat(STATUT_REFUSE_ETAT, ETAT_RELACHE,
             "refus : interdit dans l'état RELACHE (tape « maintien » d'abord)\n");
    resultat(STATUT_REFUSE_ETAT, ETAT_DEFAUT,
             "refus : interdit dans l'état DEFAUT (supprime la cause, puis tape « acquitter »)\n");
    resultat(STATUT_REFUSE_ETAT, ETAT_MOUVEMENT,
             "refus : interdit dans l'état MOUVEMENT (attends la fin, ou tape « stop »)\n");
    resultat(STATUT_REFUSE_ETAT, ETAT_MANUEL,
             "refus : interdit dans l'état MANUEL (attends la fin, ou tape « stop »)\n");
    resultat(STATUT_REFUSE_ETAT, ETAT_ARRET_CONTROLE, "refus : interdit dans l'état ARRET\n");
    resultat(STATUT_REFUSE_ETAT, (etat_t)7, "refus : interdit dans l'état ?\n");
}

static void test_etat(void)
{
    msg_telemetrie_articulaire_t art = {0U, {300, 505, -900, 200, -5}, 500, ETAT_MOUVEMENT, 0U, 0U, 255U,
                                        SOURCE_CONSOLE};
    msg_telemetrie_pose_t pose;
    memset(&pose, 0, sizeof pose);
    pose.x = 310;
    pose.y = -179;
    pose.z = 64;
    pose.tangage = -200;
    pose.roulis = 450;
    con_ajouter_etat(&txt, &art, &pose);
    TEST_ASSERT_EQUAL_STRING("état    MOUVEMENT, lancé par la console\n"
                             "défauts aucun\n"
                             "angles  30.0 50.5 -90.0 20.0 -0.5 deg\n"
                             "pince   50.0 %\n"
                             "outil   x 310  y -179  z 64 mm, tangage -20.0  roulis 45.0 deg\n",
                             tampon);
    art.source = SOURCE_LIAISON;
    con_ajouter_etat(&txt, &art, &pose);
    TEST_ASSERT_NOT_NULL(strstr(tampon, "MOUVEMENT, lancé par la liaison\n"));
    art.source = 3U;
    art.etat = ETAT_INIT;
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_etat(&txt, &art, &pose);
    TEST_ASSERT_NOT_NULL(strstr(tampon, "INIT\n"));
}

static void test_changements(void)
{
    con_ajouter_changement(&con, &txt, ETAT_INIT, 0U);
    TEST_ASSERT_EQUAL_STRING("", tampon);
    con_ajouter_changement(&con, &txt, ETAT_RELACHE, 0U);
    con_ajouter_changement(&con, &txt, ETAT_RELACHE, 0U); /* une seule fois */
    TEST_ASSERT_EQUAL_STRING("-> RELACHE\n", tampon);
    con_texte_init(&txt, tampon, sizeof tampon);
    con_ajouter_changement(&con, &txt, ETAT_RELACHE, DEFAUT_CLIENT_BLE_PERDU); /* défauts seuls */
    con_ajouter_changement(&con, &txt, ETAT_DEFAUT, DEFAUT_COLLISION | DEFAUT_SURINTENSITE);
    con_ajouter_changement(&con, &txt, ETAT_DEFAUT, DEFAUT_COLLISION | DEFAUT_SURINTENSITE);
    TEST_ASSERT_EQUAL_STRING("-> RELACHE : client BLE perdu\n-> DEFAUT : collision, surintensité\n", tampon);
}

/* Les noms suivent l'ordre des bits de defauts.h. */
static void test_nom_de_chaque_defaut(void)
{
    static const struct
    {
        uint16_t bit;
        const char *nom;
    } CAS[] = {{DEFAUT_SURCHARGE, "surcharge"},           {DEFAUT_SURCHAUFFE, "surchauffe"},
               {DEFAUT_SOUS_TENSION, "sous-tension"},     {DEFAUT_SERVO_MUET, "servo muet"},
               {DEFAUT_ERREUR_SERVO, "erreur servo"},     {DEFAUT_ARRET_URGENCE, "arrêt d'urgence"},
               {DEFAUT_LIAISON_PERDUE, "liaison perdue"}, {DEFAUT_RESET_WATCHDOG, "reset watchdog"}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        char attendu[64] = "-> DEFAUT : ";
        strcat(attendu, CAS[i].nom);
        strcat(attendu, "\n");
        con_texte_init(&txt, tampon, sizeof tampon);
        con_ajouter_changement(&con, &txt, ETAT_DEFAUT, CAS[i].bit);
        TEST_ASSERT_EQUAL_STRING(attendu, tampon);
    }
}

/* Chaque commande de l'aide est comprise. */
static void test_aide(void)
{
    static const char *const NOMS[] = {"maintien", "relache", "aller", "pose",    "ligne", "repos", "pince",
                                       "jog",      "stop",    "acquitter", "seq", "bloquer", "geler", "demo", "etat",
                                       "stats",    "ping",    "aide",  "liaison", "bus", "tension", "sauver", "memoire"};
    for (size_t i = 0U; i < (sizeof NOMS / sizeof NOMS[0]); i++)
    {
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(con_aide(), NOMS[i]), NOMS[i]);
        lire(NOMS[i]);
        TEST_ASSERT_TRUE_MESSAGE((o.type != CON_ERREUR) || (strstr(o.erreur, "inconnue") == NULL), NOMS[i]);
    }
}

/* --- Toute la chaîne : du texte au faux bras ----------------------------------------------- */

static controleur_t c;
static commande_t cmd;
static bras_simule_t bras;
static cmd_sortie_t sortie;
static disp_preparation_t prep;
static uint32_t t_ms;

static void bras_pret(void)
{
    disp_config_t cfg;
    bras_config(&cfg);
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&c, &cfg));
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&c.machine, 0U));
    cmd_init(&cmd);
    bras_init(&bras);
    memset(&sortie, 0, sizeof sortie);
    t_ms = 0U;
}

static statut_t donner(const msg_commande_t *m)
{
    disp_mesures_t mes;
    memcpy(mes.angles, bras.angles, sizeof mes.angles);
    mes.pince = bras.pince;
    mes.alimentation_presente = true;
    disp_preparer(&c, m, SOURCE_CONSOLE, &prep);
    disp_calculer(&prep);
    return disp_executer(&c, m, SOURCE_CONSOLE, &mes, t_ms, &prep);
}

static statut_t executer(const char *ligne)
{
    lire(ligne);
    TEST_ASSERT_EQUAL_MESSAGE(CON_COMMANDE, o.type, ligne);
    return donner(&o.commande);
}

/* 10 ms de carte : console, supervision (homme mort), commande. */
static void cycle(void)
{
    msg_commande_t m;
    if (((t_ms % CON_PERIODE_MS) == 0U) && con_jog_suivant(&con, t_ms, &m))
    {
        TEST_ASSERT_EQUAL(STATUT_OK, donner(&m));
    }
    me_superviser(&c.machine, 0U, t_ms);
    cmd_mesures_t mesures;
    bras_lire(&bras, &mesures);
    cmd_cycle(&cmd, &c, &mesures, &sortie);
    bras_appliquer(&bras, &sortie);
    t_ms += 10U;
}

static void attendre(etat_t etat)
{
    for (unsigned i = 0U; (i < 2000U) && (c.machine.etat != etat); i++)
    {
        cycle();
    }
    TEST_ASSERT_EQUAL(etat, c.machine.etat);
}

static void test_du_texte_au_bras(void)
{
    static const int16_t cible[N] = {300, 500, -900, 200, 450};
    bras_pret();
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, executer("aller 30 50 -90 20 45"));
    TEST_ASSERT_EQUAL(STATUT_OK, executer("maintien"));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, executer("aller 170 50 -90 20 45"));
    TEST_ASSERT_EQUAL(STATUT_OK, executer("aller 30 50 -90 20 45"));
    TEST_ASSERT_EQUAL(SOURCE_CONSOLE, c.machine.source);
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);
    attendre(ETAT_MAINTIEN);
    for (unsigned i = 0U; i < 5U; i++)
    {
        cycle();
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(cible, bras.angles, N);
    TEST_ASSERT_EQUAL(STATUT_OK, executer("ligne 310 179 24 -20 45"));
    cycle();
    TEST_ASSERT_EQUAL(STATUT_OK, executer("stop"));
    TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    attendre(ETAT_MAINTIEN);
    TEST_ASSERT_EQUAL(STATUT_OK, executer("seq vider 0"));
    TEST_ASSERT_EQUAL(STATUT_OK, executer("seq ajouter 0"));
    TEST_ASSERT_EQUAL(STATUT_OK, executer("seq jouer 0"));
    TEST_ASSERT_EQUAL(SOURCE_CONSOLE, c.machine.source);
    attendre(ETAT_MAINTIEN);
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, executer("pince 100.1"));
    TEST_ASSERT_EQUAL(STATUT_OK, executer("repos"));
}

/* Le jog ne s'arrête pas en route (homme mort de 200 ms), puis s'arrête tout seul. */
static void test_jog_jusqu_au_bras(void)
{
    bras_pret();
    TEST_ASSERT_EQUAL(STATUT_OK, executer("maintien"));
    const int16_t depart = bras.angles[0];
    lire("jog 1 10 2");
    con_jog_demarrer(&con, &o, t_ms);
    cycle();
    TEST_ASSERT_EQUAL(ETAT_MANUEL, c.machine.etat);
    TEST_ASSERT_EQUAL(SOURCE_CONSOLE, c.machine.source);
    while (t_ms < 2000U)
    {
        cycle();
        TEST_ASSERT_EQUAL(ETAT_MANUEL, c.machine.etat);
    }
    attendre(ETAT_MAINTIEN);
    TEST_ASSERT_UINT32_WITHIN(100U, 2100U, t_ms);
    TEST_ASSERT_INT16_WITHIN(15, 200, (int16_t)(bras.angles[0] - depart)); /* 10 deg/s pendant 2 s */
}

static void test_pointeurs_nuls(void)
{
    msg_commande_t m;
    msg_telemetrie_articulaire_t art;
    msg_telemetrie_pose_t pose;
    memset(&art, 0, sizeof art);
    memset(&pose, 0, sizeof pose);
    con_init(NULL);
    TEST_ASSERT_FALSE(con_caractere(NULL, '\n'));
    con_lire(NULL, &o);
    con_lire(&con, NULL);
    con_interpreter("ping", NULL);
    con_interpreter(NULL, &o);
    TEST_ASSERT_EQUAL(CON_RIEN, o.type);
    con_jog_demarrer(NULL, &o, 0U);
    con_jog_demarrer(&con, NULL, 0U);
    TEST_ASSERT_FALSE(con.jog_actif);
    con_jog_abandonner(NULL);
    con.jog_actif = true;
    TEST_ASSERT_FALSE(con_jog_suivant(NULL, 0U, &m));
    TEST_ASSERT_FALSE(con_jog_suivant(&con, 0U, NULL));
    con_texte_init(NULL, tampon, 1U);
    con_ajouter(NULL, "a");
    con_ajouter(&txt, NULL);
    con_ajouter_etat(&txt, NULL, &pose);
    con_ajouter_etat(&txt, &art, NULL);
    con_ajouter_changement(NULL, &txt, ETAT_DEFAUT, 0U);
    TEST_ASSERT_EQUAL_STRING("", tampon);
    con_texte_init(&txt, NULL, 10U);
    con_ajouter(&txt, "a");
    TEST_ASSERT_EQUAL_UINT(0U, txt.n);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_lignes);
    RUN_TEST(test_ligne_trop_longue);
    RUN_TEST(test_mots_seuls);
    RUN_TEST(test_aller);
    RUN_TEST(test_nombres);
    RUN_TEST(test_poses);
    RUN_TEST(test_jog);
    RUN_TEST(test_sequences);
    RUN_TEST(test_demo_et_bloquer);
    RUN_TEST(test_geler);
    RUN_TEST(test_texte_liaison);
    RUN_TEST(test_causes_reset);
    RUN_TEST(test_jog_renouvele);
    RUN_TEST(test_ajouter_nombres);
    RUN_TEST(test_texte_coupe);
    RUN_TEST(test_resultats);
    RUN_TEST(test_etat);
    RUN_TEST(test_changements);
    RUN_TEST(test_nom_de_chaque_defaut);
    RUN_TEST(test_aide);
    RUN_TEST(test_du_texte_au_bras);
    RUN_TEST(test_jog_jusqu_au_bras);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_bus);
    RUN_TEST(test_memoire);
    RUN_TEST(test_tension);
    return UNITY_END();
}
