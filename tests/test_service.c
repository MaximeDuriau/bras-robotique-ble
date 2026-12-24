/**
 * @file test_service.c
 * @brief Tests de firmware/wb09ke/passerelle/service : le test joue le téléphone et la RA4E2.
 *
 * Les octets attendus sont ceux de la doc 04 § 6, à essayer aussi avec nRF Connect.
 */
#include <string.h>

#include "service.h"
#include "unity.h"

static passerelle_t p;
static service_t s;
static uint32_t t;
static uint8_t seq_ra;

static void recevoir(msg_reponse_t *r)
{
    paquet_t paquet;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(r, &paquet));
    pas_recu(&p, &paquet, t);
    srv_recu(&s, &paquet);
}

static void telemetrie(int16_t pince)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_JOINTS;
    r.seq = seq_ra++;
    r.u.articulaire.pince = pince;
    r.u.articulaire.etat = 2U;
    recevoir(&r);
}

static void pose(int16_t x)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_POSE;
    r.seq = seq_ra++;
    r.u.pose.x = x;
    recevoir(&r);
}

static void acquitter(uint8_t seq)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_ACK;
    r.seq = seq;
    recevoir(&r);
}

static void info(uint8_t seq)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_INFO;
    r.seq = seq;
    r.u.info = (msg_info_t){1U, 2U, 3U, 4U, 6U, 7U, 0x1D4CU};
    recevoir(&r);
}

static void params(void)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_PARAMS;
    r.u.params = (msg_params_t){600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};
    recevoir(&r);
}

/* Prochaine commande vers la RA4E2, sans les HEARTBEAT. */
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

static msg_commande_t attendre(uint8_t type)
{
    msg_commande_t cmd;
    TEST_ASSERT_TRUE(prochaine(&cmd));
    TEST_ASSERT_EQUAL_HEX8(type, cmd.type);
    if (msg_acquittee(type))
    {
        acquitter(cmd.seq);
    }
    return cmd;
}

static void connecter(void)
{
    srv_connexion(&s, true);
    info(attendre(MSG_GET_INFO).seq);
    (void)attendre(MSG_GET_PARAMS);
    params();
}

void setUp(void)
{
    t = 1000U;
    seq_ra = 1U;
    pas_init(&p);
    srv_init(&s, &p);
    telemetrie(0);
    connecter();
}
void tearDown(void) {}

#define ECRIRE(carac, ...) srv_ecrire(&s, (carac), (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static void test_ecritures_de_la_doc(void)
{
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_MODE, 0x02));
    TEST_ASSERT_EQUAL_UINT8(2U, attendre(MSG_SET_MODE).u.mode);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_PINCE, 0xF4, 0x01));
    TEST_ASSERT_EQUAL_INT16(500, attendre(MSG_SET_GRIPPER).u.ouverture);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_MVT_ARTICULAIRE, 0, 0, 0, 0, 0x84, 0x03, 0x3E, 0xFE, 0, 0, 0xD0, 0x07));
    const msg_cible_articulaire_t a = attendre(MSG_MOVE_JOINTS).u.articulaire;
    TEST_ASSERT_EQUAL_INT16(900, a.angles[2]);
    TEST_ASSERT_EQUAL_INT16(-450, a.angles[3]);
    TEST_ASSERT_EQUAL_UINT16(2000U, a.duree);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_MVT_CARTESIEN, 0xC8, 0, 0, 0, 0x96, 0, 0, 0, 0, 0, 0, 0, 1));
    const msg_cible_pose_t c = attendre(MSG_MOVE_POSE).u.pose;
    TEST_ASSERT_EQUAL_INT16(200, c.x);
    TEST_ASSERT_EQUAL_INT16(150, c.z);
    TEST_ASSERT_EQUAL_UINT8(1U, c.type);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_SEQUENCE, 0x02, 0x01));
    const msg_sequence_t q = attendre(MSG_SEQUENCE).u.sequence;
    TEST_ASSERT_EQUAL_UINT8(2U, q.action);
    TEST_ASSERT_EQUAL_UINT8(1U, q.numero);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_PARAMETRES, 0x58, 0x02, 0xC8, 0, 0x50, 0, 0x64, 0, 80, 55, 50, 0));
    TEST_ASSERT_EQUAL_UINT16(600U, attendre(MSG_SET_PARAMS).u.params.v_max_articulaire);
    (void)attendre(MSG_GET_PARAMS); /* relus d'office après un changement */
}

static void test_commande_systeme(void)
{
    static const uint8_t TYPES[] = {MSG_ACK_FAULT, MSG_SAVE_PARAMS, MSG_STOP, MSG_HOME};
    for (uint8_t i = 0U; i < 4U; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, (uint8_t)(i + 1U)));
        (void)attendre(TYPES[i]);
    }
    TEST_ASSERT_EQUAL_HEX8(SRV_VALEUR, ECRIRE(SRV_COMMANDE, 0));
    TEST_ASSERT_EQUAL_HEX8(SRV_VALEUR, ECRIRE(SRV_COMMANDE, 6));
    TEST_ASSERT_EQUAL_HEX8(SRV_LONGUEUR, ECRIRE(SRV_COMMANDE, 3, 0));
    TEST_ASSERT_EQUAL_HEX8(SRV_LONGUEUR, srv_ecrire(&s, SRV_COMMANDE, (const uint8_t[]){3}, 0U));
    msg_commande_t cmd;
    TEST_ASSERT_FALSE(prochaine(&cmd));
}

static void test_jog_sans_file(void)
{
    for (unsigned i = 0U; i < 10U; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_JOG, 1, 2, 0xD8, 0xFF));
    }
    const msg_jog_t j = attendre(MSG_JOG).u.jog;
    TEST_ASSERT_EQUAL_UINT8(1U, j.repere);
    TEST_ASSERT_EQUAL_UINT8(2U, j.axe);
    TEST_ASSERT_EQUAL_INT16(-40, j.vitesse);
    msg_commande_t cmd;
    TEST_ASSERT_FALSE(prochaine(&cmd));
}

/* Toutes les longueurs de 0 à 40 : une seule est bonne pour chaque caractéristique. */
static void test_longueurs(void)
{
    static const struct
    {
        srv_carac_t carac;
        size_t n;
    } BONNES[] = {{SRV_MODE, 1U}, {SRV_PINCE, 2U}, {SRV_MVT_ARTICULAIRE, 12U}, {SRV_MVT_CARTESIEN, 13U},
                  {SRV_JOG, 4U},  {SRV_COMMANDE, 1U}, {SRV_SEQUENCE, 2U},     {SRV_PARAMETRES, 12U}};
    uint8_t octets[40];
    memset(octets, 1, sizeof octets);
    for (size_t i = 0U; i < sizeof BONNES / sizeof BONNES[0]; i++)
    {
        for (size_t n = 0U; n <= sizeof octets; n++)
        {
            setUp();
            TEST_ASSERT_EQUAL_HEX8((n == BONNES[i].n) ? SRV_OK : SRV_LONGUEUR, srv_ecrire(&s, BONNES[i].carac, octets, n));
        }
    }
}

static void test_acces_interdits(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    size_t n = 9U;
    const srv_carac_t sans_ecriture[] = {SRV_TELE_ARTICULAIRE, SRV_TELE_POSE, SRV_STATUT, SRV_INFORMATIONS, SRV_NB};
    for (size_t i = 0U; i < 5U; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(SRV_ECRITURE_INTERDITE, ECRIRE(sans_ecriture[i], 1));
    }
    const srv_carac_t sans_lecture[] = {SRV_MODE, SRV_MVT_ARTICULAIRE, SRV_JOG, SRV_COMMANDE, SRV_TELE_POSE, SRV_NB};
    for (size_t i = 0U; i < 6U; i++)
    {
        n = 9U;
        TEST_ASSERT_EQUAL_HEX8(SRV_LECTURE_INTERDITE, srv_lire(&s, sans_lecture[i], v, &n));
        TEST_ASSERT_EQUAL_UINT(0U, n);
    }
}

static void test_injoignable_et_occupe(void)
{
    for (unsigned i = 0U; i < PAS_FILE; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_MODE, 2));
    }
    TEST_ASSERT_EQUAL_HEX8(SRV_OCCUPE, ECRIRE(SRV_MODE, 2));
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, 3)); /* STOP passe toujours */

    t += PAS_MUET_MS;
    msg_commande_t cmd;
    TEST_ASSERT_FALSE(prochaine(&cmd));
    TEST_ASSERT_EQUAL_HEX8(SRV_INJOIGNABLE, ECRIRE(SRV_MODE, 2));
    TEST_ASSERT_EQUAL_HEX8(SRV_INJOIGNABLE, ECRIRE(SRV_JOG, 0, 0, 0, 0));
    TEST_ASSERT_EQUAL_HEX8(SRV_INJOIGNABLE, ECRIRE(SRV_COMMANDE, 3));
    TEST_ASSERT_EQUAL_HEX8(SRV_LONGUEUR, ECRIRE(SRV_MODE, 2, 2));
}

static void test_lectures(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    size_t n;
    telemetrie(-2);
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, srv_lire(&s, SRV_PINCE, v, &n));
    TEST_ASSERT_EQUAL_UINT(2U, n);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(((const uint8_t[]){0xFE, 0xFF}), v, 2U);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, srv_lire(&s, SRV_PARAMETRES, v, &n));
    TEST_ASSERT_EQUAL_UINT(12U, n);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(((const uint8_t[]){0x58, 0x02, 0xC8, 0, 0x50, 0, 0x64, 0, 80, 55, 50, 0}), v, 12U);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, srv_lire(&s, SRV_INFORMATIONS, v, &n));
    TEST_ASSERT_EQUAL_UINT(12U, n);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(((const uint8_t[]){1, 2, 3, 4, 6, 7, 0x4C, 0x1D, SRV_VERSION_MAJEURE,
                                                    SRV_VERSION_MINEURE, SRV_VERSION_CORRECTIF, 255}),
                                 v, 12U);
    s.cause_reset = 1U;
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, srv_lire(&s, SRV_INFORMATIONS, v, &n));
    TEST_ASSERT_EQUAL_UINT8(1U, v[11]);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, srv_lire(&s, SRV_STATUT, v, &n));
    TEST_ASSERT_EQUAL_UINT(1U, n);
    TEST_ASSERT_EQUAL_UINT8(PAS_OK, v[0]);
}

static void test_lectures_avant_la_ra4e2(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    size_t n;
    pas_init(&p);
    TEST_ASSERT_EQUAL_HEX8(SRV_PAS_ENCORE, srv_lire(&s, SRV_PINCE, v, &n));
    TEST_ASSERT_EQUAL_HEX8(SRV_PAS_ENCORE, srv_lire(&s, SRV_PARAMETRES, v, &n));
    TEST_ASSERT_EQUAL_HEX8(SRV_PAS_ENCORE, srv_lire(&s, SRV_INFORMATIONS, v, &n));
    TEST_ASSERT_EQUAL_UINT(0U, n);
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, srv_lire(&s, SRV_STATUT, v, &n));
    TEST_ASSERT_EQUAL_UINT8(PAS_INJOIGNABLE, v[0]);
}

static void rien_a_notifier(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    srv_carac_t c;
    size_t n;
    TEST_ASSERT_FALSE(srv_notification(&s, &c, v, &n));
}

static void notification(srv_carac_t attendue, size_t longueur, uint8_t *v)
{
    srv_carac_t c;
    size_t n;
    TEST_ASSERT_TRUE(srv_notification(&s, &c, v, &n));
    TEST_ASSERT_EQUAL(attendue, c);
    TEST_ASSERT_EQUAL_UINT(longueur, n);
}

static void test_notifications(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    telemetrie(1);
    pose(1);
    rien_a_notifier(); /* pas abonné */

    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    srv_abonner(&s, SRV_TELE_POSE, true);
    rien_a_notifier(); /* rien de nouveau */
    pose(0x0102);
    telemetrie(0x0304);
    notification(SRV_TELE_ARTICULAIRE, 20U, v);
    TEST_ASSERT_EQUAL_HEX8(0x04, v[12]); /* pince : après l'horodatage et les 5 angles */
    TEST_ASSERT_EQUAL_HEX8(0x03, v[13]);
    notification(SRV_TELE_ARTICULAIRE, 20U, v); /* la pile l'a refusée : toujours due */
    srv_notifiee(&s, SRV_TELE_ARTICULAIRE);
    notification(SRV_TELE_POSE, 20U, v);
    TEST_ASSERT_EQUAL_HEX8(0x02, v[2]);
    TEST_ASSERT_EQUAL_HEX8(0x01, v[3]);
    srv_notifiee(&s, SRV_TELE_POSE);
    rien_a_notifier();
    TEST_ASSERT_EQUAL_UINT32(2U, s.notifiees);
    TEST_ASSERT_EQUAL_UINT32(0U, s.sautees);
    srv_notifiee(&s, SRV_TELE_POSE); /* déjà partie : pas comptée deux fois */
    TEST_ASSERT_EQUAL_UINT32(2U, s.notifiees);

    srv_abonner(&s, SRV_TELE_ARTICULAIRE, false);
    telemetrie(5);
    rien_a_notifier();
}

static void test_radio_en_retard(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    telemetrie(1);
    telemetrie(2);
    telemetrie(3);
    notification(SRV_TELE_ARTICULAIRE, 20U, v);
    TEST_ASSERT_EQUAL_HEX8(3, v[12]);
    srv_notifiee(&s, SRV_TELE_ARTICULAIRE);
    rien_a_notifier();
    TEST_ASSERT_EQUAL_UINT32(2U, s.sautees);
    TEST_ASSERT_EQUAL_UINT32(1U, s.notifiees);
}

static void test_statut_notifie_aux_changements(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    msg_commande_t cmd;
    srv_abonner(&s, SRV_STATUT, true);
    notification(SRV_STATUT, 1U, v); /* tout de suite à l'abonnement */
    TEST_ASSERT_EQUAL_UINT8(PAS_OK, v[0]);
    srv_notifiee(&s, SRV_STATUT);
    rien_a_notifier();

    t += PAS_MUET_MS;
    TEST_ASSERT_FALSE(prochaine(&cmd));
    notification(SRV_STATUT, 1U, v);
    TEST_ASSERT_EQUAL_UINT8(PAS_INJOIGNABLE, v[0]);
    notification(SRV_STATUT, 1U, v); /* refusée par la pile : toujours due */
    srv_notifiee(&s, SRV_STATUT);
    rien_a_notifier();

    srv_abonner(&s, SRV_STATUT, false);
    telemetrie(0);
    rien_a_notifier();
}

static void test_depart_du_client(void)
{
    msg_commande_t cmd;
    paquet_t paquet;
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    srv_abonner(&s, SRV_STATUT, true);
    telemetrie(1);
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, 4));
    TEST_ASSERT_TRUE(prochaine(&cmd)); /* HOME est parti, pas encore acquitté */
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_MODE, 2));
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_JOG, 0, 0, 1, 0));

    srv_connexion(&s, false);
    TEST_ASSERT_FALSE(s.connecte);
    TEST_ASSERT_TRUE(pas_prochain(&p, t, &paquet)); /* tout de suite, sans attendre les 100 ms */
    TEST_ASSERT_EQUAL_HEX8(MSG_HEARTBEAT, paquet.type);
    TEST_ASSERT_EQUAL_HEX8(0U, paquet.payload[0]);
    for (unsigned i = 0U; i < 1000U; i++, t++)
    {
        telemetrie(2);
        while (prochaine(&cmd))
        {
            TEST_ASSERT_TRUE((cmd.type == MSG_GET_INFO) || (cmd.type == MSG_GET_PARAMS));
            acquitter(cmd.seq);
        }
    }
    rien_a_notifier(); /* abonnements oubliés */

    srv_connexion(&s, true);
    TEST_ASSERT_TRUE(s.connecte);
    TEST_ASSERT_EQUAL_UINT32(0U, s.notifiees);
    TEST_ASSERT_TRUE(pas_prochain(&p, t, &paquet));
    TEST_ASSERT_EQUAL_HEX8(MSG_HEARTBEAT, paquet.type);
    TEST_ASSERT_EQUAL_HEX8(1U, paquet.payload[0]);
    telemetrie(3);
    rien_a_notifier();
}

static void client_annonce(uint8_t attendu)
{
    paquet_t paquet;
    TEST_ASSERT_TRUE(pas_prochain(&p, t, &paquet)); /* tout de suite, sans attendre les 100 ms */
    TEST_ASSERT_EQUAL_HEX8(MSG_HEARTBEAT, paquet.type);
    TEST_ASSERT_EQUAL_HEX8(attendu, paquet.payload[0]);
    TEST_ASSERT_EQUAL(attendu != 0U, s.present);
}

/* Page web fermée : Windows coupe les abonnements, mais garde la connexion. */
static void test_client_qui_n_ecoute_plus(void)
{
    msg_commande_t cmd;
    TEST_ASSERT_TRUE(s.present); /* connecté, même sans jamais s'abonner */
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, false); /* ne l'était pas : rien ne change */
    TEST_ASSERT_TRUE(s.present);
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    srv_abonner(&s, SRV_TELE_POSE, true);
    srv_abonner(&s, SRV_TELE_POSE, false); /* une autre caractéristique ne compte pas */
    TEST_ASSERT_TRUE(s.present);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, 4));
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, false);
    TEST_ASSERT_TRUE(s.connecte);
    client_annonce(0U);
    while (prochaine(&cmd))
    {
        TEST_ASSERT_NOT_EQUAL(MSG_HOME, cmd.type); /* annulé */
        acquitter(cmd.seq);
    }

    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true); /* page rouverte */
    client_annonce(1U);
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, false);
    client_annonce(0U);
    while (prochaine(&cmd))
    {
        acquitter(cmd.seq);
    }

    TEST_ASSERT_EQUAL_HEX8(SRV_VALEUR, ECRIRE(SRV_COMMANDE, 9)); /* refusée : pas un retour */
    TEST_ASSERT_FALSE(s.present);
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, 4)); /* un client sans abonnement commande */
    client_annonce(1U);
    bool parti = false;
    while (prochaine(&cmd))
    {
        parti = parti || (cmd.type == MSG_HOME);
        acquitter(cmd.seq);
    }
    TEST_ASSERT_TRUE(parti);

    srv_connexion(&s, false);
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true); /* sans connexion : personne */
    TEST_ASSERT_FALSE(s.present);
    (void)ECRIRE(SRV_COMMANDE, 4);
    TEST_ASSERT_FALSE(s.present);
}

/* Avance de n ms, un tour de boucle par ms, pendant que la RA4E2 répond. */
static void tourner(uint32_t n)
{
    msg_commande_t cmd;
    for (uint32_t i = 0U; i < n; i++)
    {
        t++;
        if ((t % 50U) == 0U)
        {
            telemetrie(0);
        }
        srv_cycle(&s, t);
        while (prochaine(&cmd))
        {
            acquitter(cmd.seq);
        }
    }
}

/* Navigateur tué : la connexion et les abonnements restent, mais plus rien n'arrive. */
static void test_client_muet(void)
{
    msg_commande_t cmd;
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    tourner(3U * SRV_SILENCE_MS); /* jamais de « je suis là » (nRF Connect) : pas surveillé */
    TEST_ASSERT_TRUE(s.present);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE));
    TEST_ASSERT_FALSE(prochaine(&cmd)); /* la RA4E2 ne la voit pas */
    for (unsigned i = 0U; i < 5U; i++)
    {
        tourner(SRV_SILENCE_MS - 1U);
        TEST_ASSERT_TRUE(s.present);
        TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE));
    }
    tourner(SRV_SILENCE_MS - 1U);
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_JOG, 0, 0, 1, 0)); /* une commande compte aussi */
    tourner(SRV_SILENCE_MS);
    TEST_ASSERT_TRUE(s.present);
    TEST_ASSERT_FALSE(s.muet);

    TEST_ASSERT_EQUAL_HEX8(SRV_VALEUR, ECRIRE(SRV_COMMANDE, 9)); /* refusée : pas un signe de vie */
    t++;
    srv_cycle(&s, t);
    TEST_ASSERT_TRUE(s.connecte);
    TEST_ASSERT_TRUE(s.muet);
    client_annonce(0U);
    tourner(10U);

    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE)); /* il était seulement figé */
    TEST_ASSERT_FALSE(s.muet);
    client_annonce(1U);
    tourner(SRV_SILENCE_MS);
    TEST_ASSERT_TRUE(s.present);
}

static void test_client_muet_annule_la_commande(void)
{
    msg_commande_t cmd;
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE));
    srv_cycle(&s, t);
    t += SRV_SILENCE_MS;
    telemetrie(0);
    TEST_ASSERT_TRUE(pas_commander(&p, &(msg_commande_t){.type = MSG_HOME})); /* encore en file */
    srv_cycle(&s, t);
    client_annonce(0U);
    while (prochaine(&cmd))
    {
        TEST_ASSERT_NOT_EQUAL(MSG_HOME, cmd.type);
        acquitter(cmd.seq);
    }
}

static void test_presence_sans_ra4e2_ni_client(void)
{
    msg_commande_t cmd;
    t += PAS_MUET_MS;
    TEST_ASSERT_FALSE(prochaine(&cmd));
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE)); /* la RA4E2 est injoignable */
    TEST_ASSERT_EQUAL_HEX8(SRV_LONGUEUR, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE, 0));

    srv_connexion(&s, false);
    (void)ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE);
    TEST_ASSERT_FALSE(s.present);
    srv_connexion(&s, true); /* le client suivant n'est pas surveillé d'office */
    tourner(2U * SRV_SILENCE_MS);
    TEST_ASSERT_TRUE(s.present);

    /* Parti normalement : il n'est pas annoncé muet ensuite. */
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE));
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, false);
    tourner(2U * SRV_SILENCE_MS);
    TEST_ASSERT_FALSE(s.present);
    TEST_ASSERT_FALSE(s.muet);
    TEST_ASSERT_EQUAL_HEX8(SRV_OK, ECRIRE(SRV_COMMANDE, SRV_CMD_PRESENCE));
    srv_connexion(&s, false);
    tourner(2U * SRV_SILENCE_MS);
    TEST_ASSERT_FALSE(s.muet);
}

static void test_nouveau_client_compteurs_a_zero(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    srv_abonner(&s, SRV_TELE_ARTICULAIRE, true);
    telemetrie(1);
    telemetrie(2);
    notification(SRV_TELE_ARTICULAIRE, 20U, v);
    srv_notifiee(&s, SRV_TELE_ARTICULAIRE);
    srv_connexion(&s, false);
    TEST_ASSERT_EQUAL_UINT32(1U, s.notifiees); /* gardés pour le bilan de fin de connexion */
    TEST_ASSERT_EQUAL_UINT32(1U, s.sautees);
    srv_connexion(&s, true);
    TEST_ASSERT_EQUAL_UINT32(0U, s.notifiees + s.sautees);
}

static void test_pointeurs_nuls(void)
{
    uint8_t v[SRV_VALEUR_MAX];
    srv_carac_t c;
    size_t n;
    service_t vide;
    srv_init(NULL, &p);
    srv_init(&vide, NULL);
    srv_connexion(NULL, true);
    srv_cycle(NULL, 0U);
    srv_cycle(&vide, 0U);
    srv_connexion(&vide, true);
    TEST_ASSERT_FALSE(vide.connecte);
    srv_abonner(NULL, SRV_STATUT, true);
    srv_abonner(&s, SRV_NB, true);
    srv_recu(NULL, NULL);
    srv_recu(&s, NULL);
    srv_notifiee(NULL, SRV_STATUT);
    TEST_ASSERT_EQUAL_HEX8(SRV_ECRITURE_INTERDITE, srv_ecrire(NULL, SRV_MODE, v, 1U));
    TEST_ASSERT_EQUAL_HEX8(SRV_ECRITURE_INTERDITE, srv_ecrire(&s, SRV_MODE, NULL, 1U));
    TEST_ASSERT_EQUAL_HEX8(SRV_LECTURE_INTERDITE, srv_lire(NULL, SRV_STATUT, v, &n));
    TEST_ASSERT_EQUAL_HEX8(SRV_LECTURE_INTERDITE, srv_lire(&s, SRV_STATUT, NULL, &n));
    TEST_ASSERT_EQUAL_HEX8(SRV_LECTURE_INTERDITE, srv_lire(&s, SRV_STATUT, v, NULL));
    TEST_ASSERT_FALSE(srv_notification(NULL, &c, v, &n));
    TEST_ASSERT_FALSE(srv_notification(&s, NULL, v, &n));
    TEST_ASSERT_FALSE(srv_notification(&s, &c, NULL, &n));
    TEST_ASSERT_FALSE(srv_notification(&s, &c, v, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ecritures_de_la_doc);
    RUN_TEST(test_commande_systeme);
    RUN_TEST(test_jog_sans_file);
    RUN_TEST(test_longueurs);
    RUN_TEST(test_acces_interdits);
    RUN_TEST(test_injoignable_et_occupe);
    RUN_TEST(test_lectures);
    RUN_TEST(test_lectures_avant_la_ra4e2);
    RUN_TEST(test_notifications);
    RUN_TEST(test_radio_en_retard);
    RUN_TEST(test_statut_notifie_aux_changements);
    RUN_TEST(test_depart_du_client);
    RUN_TEST(test_client_qui_n_ecoute_plus);
    RUN_TEST(test_client_muet);
    RUN_TEST(test_client_muet_annule_la_commande);
    RUN_TEST(test_presence_sans_ra4e2_ni_client);
    RUN_TEST(test_nouveau_client_compteurs_a_zero);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
