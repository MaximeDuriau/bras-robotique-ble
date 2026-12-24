/**
 * @file test_passerelle.c
 * @brief Tests de firmware/wb09ke/passerelle : le test joue la RA4E2 et l'horloge.
 */
#include <string.h>

#include "affichage.h"
#include "passerelle.h"
#include "unity.h"

static passerelle_t p;
static uint32_t t;
static uint8_t seq_ra; /* compteur de la télémétrie */

static void recevoir(const msg_reponse_t *r)
{
    paquet_t paquet;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(r, &paquet));
    pas_recu(&p, &paquet, t);
}

static void repondre(uint8_t type, uint8_t seq)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = type;
    r.seq = seq;
    recevoir(&r);
}

static void telemetrie(void)
{
    repondre(MSG_TELEMETRY_JOINTS, seq_ra);
    seq_ra++;
}

static void acquitter(uint8_t seq, statut_t statut)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_ACK;
    r.seq = seq;
    r.u.statut = (uint8_t)statut;
    recevoir(&r);
}

/* Prochaine commande envoyée, sans les HEARTBEAT. */
static bool prochaine(msg_commande_t *cmd)
{
    paquet_t paquet;
    while (pas_prochain(&p, t, &paquet))
    {
        TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_commande(&paquet, cmd));
        if (cmd->type != MSG_HEARTBEAT)
        {
            return true;
        }
    }
    return false;
}

static uint8_t attendre(uint8_t type)
{
    msg_commande_t cmd;
    TEST_ASSERT_TRUE(prochaine(&cmd));
    TEST_ASSERT_EQUAL_HEX8(type, cmd.type);
    return cmd.seq;
}

static void rien(void)
{
    msg_commande_t cmd;
    TEST_ASSERT_FALSE(prochaine(&cmd));
}

static bool commander(uint8_t type)
{
    msg_commande_t cmd;
    memset(&cmd, 0, sizeof cmd);
    cmd.type = type;
    return pas_commander(&p, &cmd);
}

static void resultat(uint8_t type, pas_issue_t issue, statut_t statut)
{
    pas_resultat_t r;
    TEST_ASSERT_TRUE(pas_resultat(&p, &r));
    TEST_ASSERT_EQUAL_HEX8(type, r.type);
    TEST_ASSERT_EQUAL(issue, r.issue);
    TEST_ASSERT_EQUAL(statut, r.statut);
}

static void aucun_resultat(void)
{
    pas_resultat_t r;
    TEST_ASSERT_FALSE(pas_resultat(&p, &r));
}

/* RA4E2 joignable, synchronisée, paramètres lus. */
static void connecter(void)
{
    telemetrie();
    const uint8_t info = attendre(MSG_GET_INFO);
    acquitter(info, STATUT_OK);
    repondre(MSG_INFO, info);
    acquitter(attendre(MSG_GET_PARAMS), STATUT_OK);
    rien();
    aucun_resultat();
}

void setUp(void)
{
    pas_init(&p);
    t = 0xFFFFFF00U; /* l'horloge repasse par 0 pendant les tests */
    seq_ra = 250U;   /* le SEQ aussi */
}
void tearDown(void) {}

static void test_heartbeat(void)
{
    paquet_t paquet;
    unsigned n = 0U;
    pas_client(&p, true);
    pas_client(NULL, true);
    for (uint32_t i = 0U; i < 1000U; i++, t++)
    {
        while (pas_prochain(&p, t, &paquet))
        {
            TEST_ASSERT_EQUAL_HEX8(MSG_HEARTBEAT, paquet.type);
            TEST_ASSERT_EQUAL_HEX8(0x01U, paquet.payload[0]);
            TEST_ASSERT_EQUAL_UINT8(n, paquet.seq);
            TEST_ASSERT_EQUAL_UINT32(n * PAS_HEARTBEAT_MS, i);
            n++;
        }
    }
    TEST_ASSERT_EQUAL(10U, n);
}

static void test_injoignable_au_depart(void)
{
    const msg_jog_t jog = {0U, 1U, 100};
    TEST_ASSERT_EQUAL(PAS_INJOIGNABLE, pas_statut(&p));
    TEST_ASSERT_FALSE(commander(MSG_STOP));
    TEST_ASSERT_FALSE(pas_jog(&p, &jog));
    rien();
}

static void test_connexion(void)
{
    telemetrie();
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    /* Rien d'autre ne part avant l'ACK du GET_INFO. */
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    const uint8_t info = attendre(MSG_GET_INFO);
    rien();
    acquitter(info, STATUT_OK);
    const uint8_t home = attendre(MSG_HOME);
    TEST_ASSERT_EQUAL_UINT8(info + 1U, home);
    acquitter(home, STATUT_REFUSE_ETAT);
    resultat(MSG_HOME, PAS_ACQUITTEE, STATUT_REFUSE_ETAT);
    /* Les paramètres ne sont lus qu'une fois la file vide. */
    acquitter(attendre(MSG_GET_PARAMS), STATUT_OK);
    rien();
    aucun_resultat();
}

static void test_reemission_puis_abandon(void)
{
    connecter();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    const uint8_t seq = attendre(MSG_HOME);
    for (unsigned essai = 2U; essai <= PAS_ESSAIS; essai++)
    {
        t += PAS_ACK_MS - 1U;
        rien();
        t++;
        TEST_ASSERT_EQUAL_UINT8(seq, attendre(MSG_HOME));
    }
    TEST_ASSERT_EQUAL_UINT32(2U, p.reemissions);
    telemetrie();
    t += PAS_ACK_MS;
    rien();
    TEST_ASSERT_EQUAL_UINT32(1U, p.timeouts);
    resultat(MSG_HOME, PAS_ABANDONNEE, STATUT_OK);
    TEST_ASSERT_EQUAL(PAS_SANS_REPONSE, pas_statut(&p));
    /* L'ACK arrive trop tard. */
    acquitter(seq, STATUT_OK);
    TEST_ASSERT_EQUAL_UINT32(1U, p.inattendus);
    aucun_resultat();
    /* La commande suivante passe : statut de nouveau OK. */
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    acquitter(attendre(MSG_HOME), STATUT_OK);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
}

static void test_ack_d_une_autre_commande(void)
{
    connecter();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    const uint8_t seq = attendre(MSG_HOME);
    acquitter((uint8_t)(seq + 1U), STATUT_OK);
    aucun_resultat();
    acquitter(seq, STATUT_OK);
    resultat(MSG_HOME, PAS_ACQUITTEE, STATUT_OK);
}

static void test_file(void)
{
    static const uint8_t TYPES[] = {MSG_HOME, MSG_ACK_FAULT, MSG_SAVE_PARAMS, MSG_GET_PARAMS, MSG_GET_INFO};
    connecter();
    TEST_ASSERT_TRUE(commander(TYPES[0]));
    uint8_t seq = attendre(TYPES[0]); /* en cours : ne compte pas dans la file */
    for (unsigned i = 1U; i < 5U; i++)
    {
        TEST_ASSERT_TRUE(commander(TYPES[i]));
    }
    TEST_ASSERT_FALSE(commander(MSG_HOME)); /* pleine */
    for (unsigned i = 0U; i < 5U; i++)
    {
        rien();
        acquitter(seq, STATUT_OK);
        resultat(TYPES[i], PAS_ACQUITTEE, STATUT_OK);
        if (i < 4U)
        {
            const uint8_t suivant = attendre(TYPES[i + 1U]);
            TEST_ASSERT_EQUAL_UINT8((uint8_t)(seq + 1U), suivant);
            seq = suivant;
        }
    }
    rien();
}

static void test_stop_passe_devant(void)
{
    const msg_jog_t jog = {0U, 1U, 100};
    connecter();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    const uint8_t home = attendre(MSG_HOME);
    for (unsigned i = 0U; i < PAS_FILE; i++)
    {
        TEST_ASSERT_TRUE(commander(MSG_ACK_FAULT));
    }
    TEST_ASSERT_TRUE(pas_jog(&p, &jog));
    TEST_ASSERT_TRUE(commander(MSG_STOP)); /* même file pleine */
    const uint8_t stop = attendre(MSG_STOP); /* tout de suite, sans attendre l'ACK de HOME */
    TEST_ASSERT_NOT_EQUAL(home, stop);
    resultat(MSG_HOME, PAS_ANNULEE, STATUT_OK);
    for (unsigned i = 0U; i < PAS_FILE; i++)
    {
        resultat(MSG_ACK_FAULT, PAS_ANNULEE, STATUT_OK);
    }
    acquitter(home, STATUT_OK);
    aucun_resultat();
    acquitter(stop, STATUT_OK);
    resultat(MSG_STOP, PAS_ACQUITTEE, STATUT_OK);
    rien();
}

/* STOP avant la fin de la synchronisation : le GET_INFO garde la première place. */
static void test_stop_pendant_la_synchronisation(void)
{
    telemetrie();
    const uint8_t info = attendre(MSG_GET_INFO);
    TEST_ASSERT_TRUE(commander(MSG_STOP));
    rien();
    acquitter(info, STATUT_OK);
    TEST_ASSERT_EQUAL_UINT8(info + 1U, attendre(MSG_STOP));
}

static void test_synchronisation_sans_reponse(void)
{
    telemetrie();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    for (unsigned essai = 1U; essai <= PAS_ESSAIS; essai++)
    {
        (void)attendre(MSG_GET_INFO);
        t += PAS_ACK_MS;
        telemetrie();
    }
    /* Elle recommence, mais HOME n'attend pas : il partirait n'importe quand. */
    (void)attendre(MSG_GET_INFO);
    resultat(MSG_HOME, PAS_ANNULEE, STATUT_OK);
    TEST_ASSERT_EQUAL_UINT32(1U, p.timeouts);
}

static void test_liaison_perdue(void)
{
    const msg_jog_t jog = {0U, 1U, 100};
    connecter();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    (void)attendre(MSG_HOME);
    TEST_ASSERT_TRUE(commander(MSG_ACK_FAULT));
    TEST_ASSERT_TRUE(pas_jog(&p, &jog));
    t += PAS_MUET_MS - 1U;
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    TEST_ASSERT_TRUE(p.joignable);
    t++;
    rien();
    TEST_ASSERT_EQUAL(PAS_INJOIGNABLE, pas_statut(&p));
    resultat(MSG_HOME, PAS_ANNULEE, STATUT_OK);
    resultat(MSG_ACK_FAULT, PAS_ANNULEE, STATUT_OK);
    TEST_ASSERT_FALSE(commander(MSG_HOME));
    /* Au retour : resynchronisation, et aucune vieille commande. */
    seq_ra = (uint8_t)(seq_ra + 50U);
    connecter();
    TEST_ASSERT_EQUAL_UINT32(0U, p.trames_perdues);
    TEST_ASSERT_EQUAL_UINT32(0U, p.redemarrages);
}

static void test_juste_avant_la_perte(void)
{
    connecter();
    t += PAS_MUET_MS - 1U;
    rien();
    TEST_ASSERT_TRUE(p.joignable);
}

static void test_jog(void)
{
    msg_jog_t jog = {0U, 2U, 100};
    msg_commande_t cmd;
    connecter();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    (void)attendre(MSG_HOME);
    TEST_ASSERT_TRUE(pas_jog(&p, &jog));
    jog.vitesse = -200;
    TEST_ASSERT_TRUE(pas_jog(&p, &jog)); /* remplace le premier */
    TEST_ASSERT_TRUE(prochaine(&cmd));   /* sans attendre l'ACK de HOME */
    TEST_ASSERT_EQUAL_HEX8(MSG_JOG, cmd.type);
    TEST_ASSERT_EQUAL_UINT8(2U, cmd.u.jog.axe);
    TEST_ASSERT_EQUAL_INT16(-200, cmd.u.jog.vitesse);
    TEST_ASSERT_EQUAL_UINT8(1U, cmd.seq); /* compteur partagé avec le HEARTBEAT, qui a pris 0 */
    rien();
}

static void test_commande_non_acquittable(void)
{
    connecter();
    TEST_ASSERT_FALSE(commander(MSG_HEARTBEAT));
    TEST_ASSERT_FALSE(commander(MSG_JOG));
    TEST_ASSERT_FALSE(commander(MSG_ACK));
    TEST_ASSERT_FALSE(commander(0x7FU));
    rien();
}

static void test_redemarrage_de_la_ra4e2(void)
{
    connecter();
    TEST_ASSERT_TRUE(commander(MSG_HOME));
    (void)attendre(MSG_HOME);
    TEST_ASSERT_TRUE(commander(MSG_ACK_FAULT));
    seq_ra = 0U;
    repondre(MSG_INFO, seq_ra);
    seq_ra++;
    TEST_ASSERT_EQUAL_UINT32(1U, p.redemarrages);
    TEST_ASSERT_EQUAL(PAS_REDEMARRE, pas_statut(&p));
    resultat(MSG_HOME, PAS_ANNULEE, STATUT_OK);
    resultat(MSG_ACK_FAULT, PAS_ANNULEE, STATUT_OK);
    telemetrie();
    TEST_ASSERT_EQUAL_UINT32(0U, p.trames_perdues);
    const uint8_t info = attendre(MSG_GET_INFO);
    acquitter(info, STATUT_OK);
    repondre(MSG_INFO, info);
    TEST_ASSERT_EQUAL(PAS_REDEMARRE, pas_statut(&p));
    const uint8_t params = attendre(MSG_GET_PARAMS);
    acquitter(params, STATUT_OK);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    TEST_ASSERT_EQUAL_UINT32(1U, p.redemarrages);
}

/* La RA4E2 s'allume après la WB09KE : un démarrage, pas un redémarrage. */
static void test_premier_demarrage(void)
{
    seq_ra = 0U;
    repondre(MSG_INFO, seq_ra);
    seq_ra++;
    telemetrie();
    TEST_ASSERT_EQUAL_UINT32(0U, p.redemarrages);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    TEST_ASSERT_EQUAL_UINT32(0U, p.trames_perdues);
}

/* ACK de GET_INFO perdu : la réponse arrive deux fois, ce n'est pas un redémarrage. */
static void test_info_en_double(void)
{
    telemetrie();
    const uint8_t seq = attendre(MSG_GET_INFO);
    repondre(MSG_INFO, seq);
    t += PAS_ACK_MS;
    TEST_ASSERT_EQUAL_UINT8(seq, attendre(MSG_GET_INFO));
    acquitter(seq, STATUT_OK);
    repondre(MSG_INFO, seq);
    TEST_ASSERT_EQUAL_UINT32(0U, p.redemarrages);
}

/* 600 commandes : tous les SEQ sauf 0. */
static void test_seq_sans_zero(void)
{
    uint8_t attendu = 3U; /* GET_INFO et GET_PARAMS ont pris 1 et 2 */
    connecter();
    for (unsigned i = 0U; i < 600U; i++)
    {
        TEST_ASSERT_TRUE(commander(MSG_HOME));
        const uint8_t seq = attendre(MSG_HOME);
        TEST_ASSERT_EQUAL_UINT8(attendu, seq);
        acquitter(seq, STATUT_OK);
        attendu = (attendu == 255U) ? 1U : (uint8_t)(attendu + 1U);
    }
}

static void test_trames_perdues(void)
{
    connecter();
    seq_ra = (uint8_t)(seq_ra + 3U);
    telemetrie();
    TEST_ASSERT_EQUAL_UINT32(3U, p.trames_perdues);
    repondre(MSG_TELEMETRY_POSE, seq_ra);
    seq_ra++;
    telemetrie(); /* passe de 255 à 0 sans trou */
    telemetrie();
    TEST_ASSERT_EQUAL_UINT32(3U, p.trames_perdues);
}

static void test_valeurs_recues(void)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_JOINTS;
    r.u.articulaire.angles[2] = -123;
    r.u.articulaire.etat = 2U;
    recevoir(&r);
    TEST_ASSERT_EQUAL_INT16(-123, p.articulaire.angles[2]);
    TEST_ASSERT_FALSE(p.pose_connue || p.params_connus || p.info_connue);
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_POSE;
    r.seq = 1U;
    r.u.pose.x = 321;
    recevoir(&r);
    TEST_ASSERT_TRUE(p.pose_connue);
    TEST_ASSERT_EQUAL_INT16(321, p.pose.x);
    memset(&r, 0, sizeof r);
    r.type = MSG_PARAMS;
    r.u.params.seuil_charge = 77U;
    recevoir(&r);
    TEST_ASSERT_TRUE(p.params_connus);
    TEST_ASSERT_EQUAL_UINT8(77U, p.params.seuil_charge);
    memset(&r, 0, sizeof r);
    r.type = MSG_INFO;
    r.u.info.version_mineure = 9U;
    recevoir(&r);
    TEST_ASSERT_TRUE(p.info_connue);
    TEST_ASSERT_EQUAL_UINT8(9U, p.info.version_mineure);
}

/* Plus de 8 résultats non lus : on garde les plus récents. */
static void test_resultats_non_lus(void)
{
    connecter();
    for (unsigned i = 0U; i < (PAS_RESULTATS + 2U); i++)
    {
        TEST_ASSERT_TRUE(commander((i < 2U) ? MSG_HOME : MSG_ACK_FAULT));
        acquitter(attendre((i < 2U) ? MSG_HOME : MSG_ACK_FAULT), STATUT_OK);
    }
    for (unsigned i = 0U; i < PAS_RESULTATS; i++)
    {
        resultat(MSG_ACK_FAULT, PAS_ACQUITTEE, STATUT_OK);
    }
    aucun_resultat();
}

static void test_affichage_etat(void)
{
    static serie_t s;
    char ligne[AFF_LIGNE_MAX];
    ser_init(&s, SER_WB09KE);
    aff_etat(ligne, sizeof ligne, &p, &s, 63U);
    TEST_ASSERT_EQUAL_STRING("RA4E2 injoignable | reçues 0, perdues 0 | CRC 0, COBS 0, port 0 | réémises 0, abandons 0 | éveillée 6.3 %\r\n", ligne);

    telemetrie();
    p.articulaire.etat = 2U;
    p.articulaire.angles[0] = -5;
    p.articulaire.angles[1] = 1234;
    p.articulaire.angles[2] = -900;
    p.articulaire.angles[4] = 7;
    p.articulaire.pince = 1000;
    s.rx.trames_ok = 1U;
    p.trames_perdues = 2U;
    s.rx.erreurs_crc = 3U;
    s.rx.erreurs_cobs = 4U;
    s.erreurs = 5U;
    p.reemissions = 6U;
    p.timeouts = 7U;
    aff_etat(ligne, sizeof ligne, &p, &s, 63U);
    TEST_ASSERT_EQUAL_STRING("RA4E2 ok | MAINTIEN | angles -0.5 123.4 -90.0 0.0 0.7 | pince 100.0 % | reçues 1, perdues 2 | "
                             "CRC 3, COBS 4, port 5 | réémises 6, abandons 7 | éveillée 6.3 %\r\n",
                             ligne);
    p.articulaire.etat = 7U;
    aff_etat(ligne, sizeof ligne, &p, &s, 63U);
    TEST_ASSERT_NOT_NULL(strstr(ligne, "| ? |"));
}

/* La plus longue ligne possible tient, et un tampon trop court ne déborde pas. */
static void test_affichage_limites(void)
{
    static serie_t s;
    char ligne[AFF_LIGNE_MAX];
    ser_init(&s, SER_WB09KE);
    telemetrie();
    p.redemarre = true;
    p.articulaire.etat = 5U;
    for (unsigned i = 0U; i < MSG_NB_ARTICULATIONS; i++)
    {
        p.articulaire.angles[i] = INT16_MIN;
    }
    p.articulaire.pince = INT16_MIN;
    s.rx.trames_ok = s.rx.erreurs_crc = s.rx.erreurs_cobs = s.erreurs = UINT32_MAX;
    p.trames_perdues = p.reemissions = p.timeouts = UINT32_MAX;
    aff_etat(ligne, sizeof ligne, &p, &s, 63U);
    TEST_ASSERT_NOT_NULL(strstr(ligne, "-3276.8 -3276.8"));
    TEST_ASSERT_EQUAL_STRING("abandons 4294967295 | éveillée 6.3 %\r\n", strstr(ligne, "abandons"));
    for (size_t taille = 1U; taille < 100U; taille++)
    {
        memset(ligne, 0x55, sizeof ligne);
        aff_etat(ligne, taille, &p, &s, 1000U);
        TEST_ASSERT_EQUAL(taille - 1U, strlen(ligne));
        TEST_ASSERT_EQUAL_HEX8(0x55, ligne[taille]);
    }
    memset(ligne, 0x55, sizeof ligne);
    aff_etat(ligne, 0U, &p, &s, 0U);
    aff_etat(NULL, sizeof ligne, &p, &s, 0U);
    aff_etat(ligne, sizeof ligne, NULL, &s, 0U);
    aff_etat(ligne, sizeof ligne, &p, NULL, 0U);
    TEST_ASSERT_EQUAL_HEX8(0x55, ligne[0]);
}

static void verifier_resultat(uint8_t type, pas_issue_t issue, statut_t statut, const char *attendu)
{
    char ligne[80];
    const pas_resultat_t r = {type, issue, statut};
    aff_resultat(ligne, sizeof ligne, &r);
    TEST_ASSERT_EQUAL_STRING(attendu, ligne);
}

static void test_affichage_resultat(void)
{
    verifier_resultat(MSG_SET_MODE, PAS_ACQUITTEE, STATUT_OK, "SET_MODE : ok\r\n");
    verifier_resultat(MSG_STOP, PAS_ANNULEE, STATUT_OK, "STOP : annulée\r\n");
    verifier_resultat(MSG_GET_INFO, PAS_ABANDONNEE, STATUT_OK, "GET_INFO : aucune réponse\r\n");
    verifier_resultat(MSG_MOVE_POSE, PAS_ACQUITTEE, STATUT_HORS_ATTEINTE, "MOVE_POSE : hors d'atteinte\r\n");
    verifier_resultat(0x1DU, PAS_ACQUITTEE, (statut_t)7, "? : ?\r\n");
    verifier_resultat(MSG_HEARTBEAT, PAS_ACQUITTEE, STATUT_REFUSE_ETAT, "? : refusée (état)\r\n");
    char ligne[4] = "abc";
    const pas_resultat_t r = {MSG_STOP, PAS_ANNULEE, STATUT_OK};
    aff_resultat(ligne, 0U, &r);
    aff_resultat(NULL, 4U, &r);
    aff_resultat(ligne, 4U, NULL);
    TEST_ASSERT_EQUAL_STRING("abc", ligne);
}

static void test_arguments_invalides(void)
{
    paquet_t paquet;
    msg_commande_t cmd;
    msg_jog_t jog = {0U, 0U, 0};
    pas_resultat_t r;
    memset(&cmd, 0, sizeof cmd);
    memset(&paquet, 0, sizeof paquet);
    pas_init(NULL);
    pas_recu(NULL, &paquet, 0U);
    pas_recu(&p, NULL, 0U);
    paquet.type = MSG_ACK; /* longueur 0 au lieu de 1 */
    pas_recu(&p, &paquet, 0U);
    TEST_ASSERT_EQUAL_UINT32(2U, p.inattendus);
    connecter();
    TEST_ASSERT_FALSE(pas_commander(NULL, &cmd));
    TEST_ASSERT_FALSE(pas_commander(&p, NULL));
    TEST_ASSERT_FALSE(pas_jog(NULL, &jog));
    TEST_ASSERT_FALSE(pas_jog(&p, NULL));
    TEST_ASSERT_FALSE(pas_prochain(NULL, 0U, &paquet));
    TEST_ASSERT_FALSE(pas_prochain(&p, 0U, NULL));
    TEST_ASSERT_FALSE(pas_resultat(NULL, &r));
    TEST_ASSERT_FALSE(pas_resultat(&p, NULL));
    TEST_ASSERT_EQUAL(PAS_INJOIGNABLE, pas_statut(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_heartbeat);
    RUN_TEST(test_injoignable_au_depart);
    RUN_TEST(test_connexion);
    RUN_TEST(test_reemission_puis_abandon);
    RUN_TEST(test_ack_d_une_autre_commande);
    RUN_TEST(test_file);
    RUN_TEST(test_stop_passe_devant);
    RUN_TEST(test_stop_pendant_la_synchronisation);
    RUN_TEST(test_synchronisation_sans_reponse);
    RUN_TEST(test_liaison_perdue);
    RUN_TEST(test_juste_avant_la_perte);
    RUN_TEST(test_jog);
    RUN_TEST(test_commande_non_acquittable);
    RUN_TEST(test_redemarrage_de_la_ra4e2);
    RUN_TEST(test_premier_demarrage);
    RUN_TEST(test_info_en_double);
    RUN_TEST(test_seq_sans_zero);
    RUN_TEST(test_trames_perdues);
    RUN_TEST(test_valeurs_recues);
    RUN_TEST(test_resultats_non_lus);
    RUN_TEST(test_affichage_etat);
    RUN_TEST(test_affichage_limites);
    RUN_TEST(test_affichage_resultat);
    RUN_TEST(test_arguments_invalides);
    return UNITY_END();
}
