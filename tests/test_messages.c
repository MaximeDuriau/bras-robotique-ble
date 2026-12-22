/**
 * @file test_messages.c
 * @brief Tests de firmware/common/messages (doc 03 § 4 et § 5).
 */
#include <stddef.h>
#include <string.h>

#include "messages.h"
#include "unity.h"

static paquet_t p;

void setUp(void)
{
    memset(&p, 0, sizeof p);
}

void tearDown(void) {}

static msg_commande_t commande(uint8_t type)
{
    msg_commande_t c;
    memset(&c, 0, sizeof c);
    c.type = type;
    c.seq = 42U;
    return c;
}

static msg_params_t params_defaut(void)
{
    const msg_params_t prm = {600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};
    return prm;
}

/* --- Disposition des octets (doc 03 § 5.3) ---------------------------------------------- */

static void test_set_gripper_exemple_de_la_doc(void)
{
    msg_commande_t c = commande(MSG_SET_GRIPPER);
    c.seq = 7U;
    c.u.ouverture = 150;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    const uint8_t attendu[] = {0x96, 0x00};
    TEST_ASSERT_EQUAL_HEX8(0x11, p.type);
    TEST_ASSERT_EQUAL_UINT8(7U, p.seq);
    TEST_ASSERT_EQUAL_UINT8(2U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 2U);
}

static void test_disposition_move_joints(void)
{
    msg_commande_t c = commande(MSG_MOVE_JOINTS);
    const int16_t angles[5] = {-1, 0x0102, -1800, 1799, 0x7F00};
    memcpy(c.u.articulaire.angles, angles, sizeof angles);
    c.u.articulaire.duree = 0xBEEFU;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    const uint8_t attendu[12] = {0xFF, 0xFF, 0x02, 0x01, 0xF8, 0xF8, 0x07, 0x07, 0x00, 0x7F, 0xEF, 0xBE};
    TEST_ASSERT_EQUAL_UINT8(12U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 12U);
}

static void test_disposition_move_pose(void)
{
    msg_commande_t c = commande(MSG_MOVE_POSE);
    const msg_cible_pose_t pose = {250, -80, 0x0180, -300, 200, 1500U, 1U};
    c.u.pose = pose;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    const uint8_t attendu[13] = {0xFA, 0x00, 0xB0, 0xFF, 0x80, 0x01, 0xD4, 0xFE, 0xC8, 0x00, 0xDC, 0x05, 0x01};
    TEST_ASSERT_EQUAL_UINT8(13U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 13U);
}

static void test_disposition_jog_sequence_mode(void)
{
    msg_commande_t c = commande(MSG_JOG);
    const msg_jog_t jog = {1U, 2U, -40};
    c.u.jog = jog;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    const uint8_t a_jog[4] = {0x01, 0x02, 0xD8, 0xFF};
    TEST_ASSERT_EQUAL_UINT8(4U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(a_jog, p.payload, 4U);

    c = commande(MSG_SEQUENCE);
    c.u.sequence.action = 3U;
    c.u.sequence.numero = 2U;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    const uint8_t a_seq[2] = {0x03, 0x02};
    TEST_ASSERT_EQUAL_UINT8(2U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(a_seq, p.payload, 2U);

    c = commande(MSG_SET_MODE);
    c.u.mode = 2U;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    TEST_ASSERT_EQUAL_UINT8(1U, p.len);
    TEST_ASSERT_EQUAL_HEX8(0x02, p.payload[0]);

    c = commande(MSG_HEARTBEAT);
    c.u.flags = 0x03U;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    TEST_ASSERT_EQUAL_UINT8(1U, p.len);
    TEST_ASSERT_EQUAL_HEX8(0x03, p.payload[0]);
}

static void test_disposition_params(void)
{
    msg_commande_t c = commande(MSG_SET_PARAMS);
    const msg_params_t prm = {0x0102U, 0x0304U, 0x0506U, 0x0708U, 0x09U, 0x0AU, 0x0BU, 0x00U};
    c.u.params = prm;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(&c, &p));
    const uint8_t attendu[12] = {0x02, 0x01, 0x04, 0x03, 0x06, 0x05, 0x08, 0x07, 0x09, 0x0A, 0x0B, 0x00};
    TEST_ASSERT_EQUAL_UINT8(12U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 12U);
}

static void test_disposition_ack(void)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_ACK;
    r.seq = 7U;
    r.u.statut = STATUT_HORS_ATTEINTE;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    TEST_ASSERT_EQUAL_HEX8(0x80, p.type);
    TEST_ASSERT_EQUAL_UINT8(7U, p.seq);
    TEST_ASSERT_EQUAL_UINT8(1U, p.len);
    TEST_ASSERT_EQUAL_HEX8(0x06, p.payload[0]);
}

static void test_disposition_telemetrie_articulaire(void)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_JOINTS;
    const msg_telemetrie_articulaire_t t = {0x1234U, {1, -2, 3, -4, 5}, 0x0300, 3U, 0x0401U, 6U, 255U, 2U};
    r.u.articulaire = t;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    /* 20 octets : horodatage, 5 angles, pince, état, défauts (u16 à l'offset 15), statut, point, source. */
    const uint8_t attendu[20] = {0x34, 0x12, 0x01, 0x00, 0xFE, 0xFF, 0x03, 0x00, 0xFC, 0xFF,
                                 0x05, 0x00, 0x00, 0x03, 0x03, 0x01, 0x04, 0x06, 0xFF, 0x02};
    TEST_ASSERT_EQUAL_UINT8(20U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 20U);
}

static void test_disposition_telemetrie_pose(void)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_TELEMETRY_POSE;
    const msg_telemetrie_pose_t t = {0x0001U, 297, -5, 109, -300, 450, 7400U, 1200U, 41U, 37U, 3U, 0x3FU};
    r.u.pose = t;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    const uint8_t attendu[20] = {0x01, 0x00, 0x29, 0x01, 0xFB, 0xFF, 0x6D, 0x00, 0xD4, 0xFE,
                                 0xC2, 0x01, 0xE8, 0x1C, 0xB0, 0x04, 0x29, 0x25, 0x03, 0x3F};
    TEST_ASSERT_EQUAL_UINT8(20U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 20U);
}

static void test_disposition_info(void)
{
    msg_reponse_t r;
    memset(&r, 0, sizeof r);
    r.type = MSG_INFO;
    const msg_info_t info = {0U, 1U, 0U, 1U, 0x3FU, 0x05U, 7400U};
    r.u.info = info;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    const uint8_t attendu[8] = {0x00, 0x01, 0x00, 0x01, 0x3F, 0x05, 0xE8, 0x1C};
    TEST_ASSERT_EQUAL_UINT8(8U, p.len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(attendu, p.payload, 8U);
}

/* --- Allers-retours --------------------------------------------------------------------- */

static void verifier_commande(const msg_commande_t *c)
{
    msg_commande_t d;
    memset(&d, 0xEE, sizeof d);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_commande(c, &p));
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_commande(&p, &d));
    TEST_ASSERT_EQUAL_HEX8(c->type, d.type);
    TEST_ASSERT_EQUAL_UINT8(c->seq, d.seq);
    switch (c->type)
    {
    case MSG_HEARTBEAT:
        TEST_ASSERT_EQUAL_HEX8(c->u.flags, d.u.flags);
        break;
    case MSG_SET_MODE:
        TEST_ASSERT_EQUAL_UINT8(c->u.mode, d.u.mode);
        break;
    case MSG_SET_GRIPPER:
        TEST_ASSERT_EQUAL_INT16(c->u.ouverture, d.u.ouverture);
        break;
    case MSG_MOVE_JOINTS:
        TEST_ASSERT_EQUAL_INT16_ARRAY(c->u.articulaire.angles, d.u.articulaire.angles, 5U);
        TEST_ASSERT_EQUAL_UINT16(c->u.articulaire.duree, d.u.articulaire.duree);
        break;
    case MSG_MOVE_POSE:
        TEST_ASSERT_EQUAL_INT16(c->u.pose.x, d.u.pose.x);
        TEST_ASSERT_EQUAL_INT16(c->u.pose.y, d.u.pose.y);
        TEST_ASSERT_EQUAL_INT16(c->u.pose.z, d.u.pose.z);
        TEST_ASSERT_EQUAL_INT16(c->u.pose.tangage, d.u.pose.tangage);
        TEST_ASSERT_EQUAL_INT16(c->u.pose.roulis, d.u.pose.roulis);
        TEST_ASSERT_EQUAL_UINT16(c->u.pose.duree, d.u.pose.duree);
        TEST_ASSERT_EQUAL_UINT8(c->u.pose.type, d.u.pose.type);
        break;
    case MSG_JOG:
        TEST_ASSERT_EQUAL_UINT8(c->u.jog.repere, d.u.jog.repere);
        TEST_ASSERT_EQUAL_UINT8(c->u.jog.axe, d.u.jog.axe);
        TEST_ASSERT_EQUAL_INT16(c->u.jog.vitesse, d.u.jog.vitesse);
        break;
    case MSG_SEQUENCE:
        TEST_ASSERT_EQUAL_UINT8(c->u.sequence.action, d.u.sequence.action);
        TEST_ASSERT_EQUAL_UINT8(c->u.sequence.numero, d.u.sequence.numero);
        break;
    case MSG_SET_PARAMS:
        TEST_ASSERT_EQUAL_MEMORY(&c->u.params, &d.u.params, sizeof c->u.params);
        break;
    default:
        TEST_ASSERT_EQUAL_UINT8(0U, p.len); /* commandes sans payload */
        break;
    }
}

static void test_aller_retour_commandes(void)
{
    msg_commande_t c = commande(MSG_HEARTBEAT);
    c.u.flags = 0x01U;
    verifier_commande(&c);
    c = commande(MSG_SET_MODE);
    c.u.mode = 1U;
    verifier_commande(&c);
    c = commande(MSG_SET_GRIPPER);
    c.u.ouverture = -32768;
    verifier_commande(&c);
    c = commande(MSG_MOVE_JOINTS);
    const int16_t angles[5] = {-32768, 32767, 0, -1, 1};
    memcpy(c.u.articulaire.angles, angles, sizeof angles);
    c.u.articulaire.duree = 65535U;
    verifier_commande(&c);
    c = commande(MSG_MOVE_POSE);
    const msg_cible_pose_t pose = {-32768, 32767, -1, 1, 0, 65535U, 255U};
    c.u.pose = pose;
    verifier_commande(&c);
    c = commande(MSG_JOG);
    const msg_jog_t jog = {255U, 0U, -32768};
    c.u.jog = jog;
    verifier_commande(&c);
    c = commande(MSG_SEQUENCE);
    c.u.sequence.action = 5U;
    c.u.sequence.numero = 3U;
    verifier_commande(&c);
    c = commande(MSG_SET_PARAMS);
    const msg_params_t prm = {65535U, 1U, 0x8000U, 2U, 255U, 3U, 4U, 5U};
    c.u.params = prm;
    verifier_commande(&c);
    const uint8_t sans_payload[] = {MSG_STOP, MSG_HOME, MSG_ACK_FAULT, MSG_SAVE_PARAMS, MSG_GET_PARAMS, MSG_GET_INFO};
    for (size_t i = 0U; i < sizeof sans_payload; i++)
    {
        c = commande(sans_payload[i]);
        verifier_commande(&c);
    }
}

static void test_aller_retour_reponses(void)
{
    msg_reponse_t r;
    msg_reponse_t d;

    memset(&r, 0, sizeof r);
    r.type = MSG_ACK;
    r.seq = 9U;
    r.u.statut = STATUT_REFUSE_ETAT;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&p, &d));
    TEST_ASSERT_EQUAL_HEX8(MSG_ACK, d.type);
    TEST_ASSERT_EQUAL_UINT8(9U, d.seq);
    TEST_ASSERT_EQUAL_UINT8(STATUT_REFUSE_ETAT, d.u.statut);

    const msg_telemetrie_articulaire_t ta = {65535U, {-32768, 32767, -1, 1, 0}, -7, 6U, 0x07FFU, 1U, 31U, 1U};
    r.type = MSG_TELEMETRY_JOINTS;
    r.u.articulaire = ta;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    memset(&d, 0xEE, sizeof d);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&p, &d));
    TEST_ASSERT_EQUAL_UINT16(ta.horodatage, d.u.articulaire.horodatage);
    TEST_ASSERT_EQUAL_INT16_ARRAY(ta.angles, d.u.articulaire.angles, 5U);
    TEST_ASSERT_EQUAL_INT16(ta.pince, d.u.articulaire.pince);
    TEST_ASSERT_EQUAL_UINT8(ta.etat, d.u.articulaire.etat);
    TEST_ASSERT_EQUAL_UINT16(ta.defauts, d.u.articulaire.defauts);
    TEST_ASSERT_EQUAL_UINT8(ta.dernier_statut, d.u.articulaire.dernier_statut);
    TEST_ASSERT_EQUAL_UINT8(ta.point_courant, d.u.articulaire.point_courant);
    TEST_ASSERT_EQUAL_UINT8(ta.source, d.u.articulaire.source);

    const msg_telemetrie_pose_t tp = {1U, -1, 2, -3, 4, -5, 6000U, 65535U, 60U, 100U, 6U, 0x3FU};
    r.type = MSG_TELEMETRY_POSE;
    r.u.pose = tp;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    memset(&d, 0xEE, sizeof d);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&p, &d));
    TEST_ASSERT_EQUAL_UINT16(tp.horodatage, d.u.pose.horodatage);
    TEST_ASSERT_EQUAL_INT16(tp.x, d.u.pose.x);
    TEST_ASSERT_EQUAL_INT16(tp.y, d.u.pose.y);
    TEST_ASSERT_EQUAL_INT16(tp.z, d.u.pose.z);
    TEST_ASSERT_EQUAL_INT16(tp.tangage, d.u.pose.tangage);
    TEST_ASSERT_EQUAL_INT16(tp.roulis, d.u.pose.roulis);
    TEST_ASSERT_EQUAL_UINT16(tp.tension, d.u.pose.tension);
    TEST_ASSERT_EQUAL_UINT16(tp.courant, d.u.pose.courant);
    TEST_ASSERT_EQUAL_UINT8(tp.temperature_max, d.u.pose.temperature_max);
    TEST_ASSERT_EQUAL_UINT8(tp.charge_max, d.u.pose.charge_max);
    TEST_ASSERT_EQUAL_UINT8(tp.servo_charge_max, d.u.pose.servo_charge_max);
    TEST_ASSERT_EQUAL_UINT8(tp.servos_ok, d.u.pose.servos_ok);

    r.type = MSG_PARAMS;
    r.u.params = params_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    memset(&d, 0xEE, sizeof d);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&p, &d));
    TEST_ASSERT_EQUAL_MEMORY(&r.u.params, &d.u.params, sizeof r.u.params);

    const msg_info_t info = {1U, 2U, 3U, 255U, 0x2AU, 0x0FU, 65535U};
    r.type = MSG_INFO;
    r.u.info = info;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_encoder_reponse(&r, &p));
    memset(&d, 0xEE, sizeof d);
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&p, &d));
    TEST_ASSERT_EQUAL_MEMORY(&r.u.info, &d.u.info, sizeof r.u.info);
}

/* --- Refus ------------------------------------------------------------------------------ */

typedef struct
{
    uint8_t type;
    uint8_t len;
} longueur_t;

static const longueur_t longueurs_commandes[] = {
    {MSG_HEARTBEAT, 1U},  {MSG_SET_MODE, 1U},  {MSG_SET_GRIPPER, 2U}, {MSG_MOVE_JOINTS, 12U},
    {MSG_MOVE_POSE, 13U}, {MSG_JOG, 4U},       {MSG_STOP, 0U},        {MSG_HOME, 0U},
    {MSG_ACK_FAULT, 0U},  {MSG_SEQUENCE, 2U},  {MSG_SET_PARAMS, 12U}, {MSG_SAVE_PARAMS, 0U},
    {MSG_GET_PARAMS, 0U}, {MSG_GET_INFO, 0U},
};

static const longueur_t longueurs_reponses[] = {
    {MSG_ACK, 1U}, {MSG_TELEMETRY_JOINTS, 20U}, {MSG_TELEMETRY_POSE, 20U}, {MSG_PARAMS, 12U}, {MSG_INFO, 8U},
};

static void test_longueur_invalide(void)
{
    msg_commande_t c;
    msg_reponse_t r;
    for (size_t i = 0U; i < sizeof longueurs_commandes / sizeof longueurs_commandes[0]; i++)
    {
        p.type = longueurs_commandes[i].type;
        p.len = longueurs_commandes[i].len;
        TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_commande(&p, &c));
        p.len = (uint8_t)(longueurs_commandes[i].len + 1U);
        TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, msg_decoder_commande(&p, &c));
        if (longueurs_commandes[i].len > 0U)
        {
            p.len = (uint8_t)(longueurs_commandes[i].len - 1U);
            TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, msg_decoder_commande(&p, &c));
        }
    }
    for (size_t i = 0U; i < sizeof longueurs_reponses / sizeof longueurs_reponses[0]; i++)
    {
        p.type = longueurs_reponses[i].type;
        p.len = longueurs_reponses[i].len;
        TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&p, &r));
        p.len = (uint8_t)(longueurs_reponses[i].len + 1U);
        TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, msg_decoder_reponse(&p, &r));
        p.len = (uint8_t)(longueurs_reponses[i].len - 1U);
        TEST_ASSERT_EQUAL(STATUT_LONGUEUR_INVALIDE, msg_decoder_reponse(&p, &r));
    }
}

static void test_type_inconnu(void)
{
    msg_commande_t c;
    msg_reponse_t r;
    const uint8_t inconnus[] = {0x00, 0x02, 0x0F, 0x1D, 0x7F, 0x80, 0x84, 0xFF};
    for (size_t i = 0U; i < sizeof inconnus; i++)
    {
        p.type = inconnus[i];
        p.len = 0U;
        TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, msg_decoder_commande(&p, &c)); /* une réponse n'est pas une commande */
        c = commande(inconnus[i]);
        TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, msg_encoder_commande(&c, &p));
    }
    const uint8_t pas_des_reponses[] = {0x00, 0x12, 0x7F, 0x85, 0xFF};
    for (size_t i = 0U; i < sizeof pas_des_reponses; i++)
    {
        p.type = pas_des_reponses[i];
        p.len = 0U;
        TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, msg_decoder_reponse(&p, &r));
        memset(&r, 0, sizeof r);
        r.type = pas_des_reponses[i];
        TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, msg_encoder_reponse(&r, &p));
    }
}

static void test_type_inconnu_avant_la_longueur(void)
{
    /* Un type inconnu de longueur quelconque est signalé comme inconnu. */
    msg_commande_t c;
    p.type = 0x20U;
    p.len = 5U;
    TEST_ASSERT_EQUAL(STATUT_TYPE_INCONNU, msg_decoder_commande(&p, &c));
}

static void test_commandes_acquittees(void)
{
    for (size_t i = 0U; i < sizeof longueurs_commandes / sizeof longueurs_commandes[0]; i++)
    {
        const uint8_t t = longueurs_commandes[i].type;
        TEST_ASSERT_EQUAL((t != MSG_HEARTBEAT) && (t != MSG_JOG), msg_acquittee(t));
    }
    TEST_ASSERT_FALSE(msg_acquittee(MSG_ACK));
    TEST_ASSERT_FALSE(msg_acquittee(0x20U));
}

/* --- Bornes de params (doc 03 § 5.3) ---------------------------------------------------- */

static void test_params_bornes(void)
{
    msg_params_t prm = params_defaut();
    TEST_ASSERT_EQUAL(STATUT_OK, msg_params_valides(&prm));

    const msg_params_t mini = {10U, 10U, 5U, 20U, 20U, 40U, 10U, 0U};
    const msg_params_t maxi = {3600U, 2000U, 300U, 300U, 100U, 55U, 100U, 0U};
    TEST_ASSERT_EQUAL(STATUT_OK, msg_params_valides(&mini));
    TEST_ASSERT_EQUAL(STATUT_OK, msg_params_valides(&maxi));

    prm = mini; prm.v_max_articulaire = 9U;    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.v_max_articulaire = 3601U; TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = mini; prm.a_max_articulaire = 9U;    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.a_max_articulaire = 2001U; TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = mini; prm.v_max_cartesienne = 4U;    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.v_max_cartesienne = 301U;  TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = mini; prm.seuil_ecart = 19U;         TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.seuil_ecart = 301U;        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = mini; prm.seuil_charge = 19U;        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.seuil_charge = 101U;       TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = mini; prm.seuil_temperature = 39U;   TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.seuil_temperature = 56U;   TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = mini; prm.couple_max_pince = 9U;     TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = maxi; prm.couple_max_pince = 101U;   TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    prm = params_defaut(); prm.reserve = 1U;   TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, msg_params_valides(&prm));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_params_valides(NULL));
}

/* --- Anti-doublon (doc 03 § 4) ---------------------------------------------------------- */

static void test_reemission(void)
{
    msg_derniere_t d;
    statut_t s = STATUT_OK;
    msg_derniere_init(&d);
    p.type = MSG_MOVE_JOINTS;
    p.seq = 0U;
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, &s)); /* la WB09KE commence à 0 : rien n'est encore exécuté */
    p.seq = 5U;
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, &s)); /* première commande depuis le démarrage */

    msg_retenir(&d, &p, STATUT_HORS_ATTEINTE);
    TEST_ASSERT_TRUE(msg_est_reemission(&d, &p, &s));
    TEST_ASSERT_EQUAL(STATUT_HORS_ATTEINTE, s); /* même ACK */

    p.type = MSG_STOP; /* même SEQ, autre type : c'est quand même une réémission (doc 03 § 4) */
    TEST_ASSERT_TRUE(msg_est_reemission(&d, &p, &s));

    p.seq = 6U;
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, &s));

    /* HEARTBEAT et JOG ont leur propre compteur : jamais des réémissions, jamais retenus. */
    p.seq = 5U;
    p.type = MSG_JOG;
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, &s));
    p.type = MSG_HEARTBEAT;
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, &s));
    p.seq = 9U;
    msg_retenir(&d, &p, STATUT_OK);
    TEST_ASSERT_EQUAL_UINT8(5U, d.seq);

    /* Après 255, le SEQ revient à 0 : seul le dernier compte. */
    p.type = MSG_HOME;
    p.seq = 0U;
    msg_retenir(&d, &p, STATUT_OK);
    p.seq = 5U;
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, &s));
}

static void test_pointeurs_nuls(void)
{
    msg_commande_t c = commande(MSG_STOP);
    msg_reponse_t r;
    msg_derniere_t d;
    statut_t s;
    memset(&r, 0, sizeof r);
    r.type = MSG_ACK;
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_encoder_commande(NULL, &p));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_encoder_commande(&c, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_decoder_commande(NULL, &c));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_decoder_commande(&p, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_encoder_reponse(NULL, &p));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_encoder_reponse(&r, NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_decoder_reponse(NULL, &r));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, msg_decoder_reponse(&p, NULL));
    msg_derniere_init(&d);
    TEST_ASSERT_FALSE(msg_est_reemission(NULL, &p, &s));
    TEST_ASSERT_FALSE(msg_est_reemission(&d, NULL, &s));
    TEST_ASSERT_FALSE(msg_est_reemission(&d, &p, NULL));
    msg_retenir(NULL, &p, STATUT_OK);
    msg_retenir(&d, NULL, STATUT_OK);
    TEST_ASSERT_FALSE(d.valide);
    msg_derniere_init(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_set_gripper_exemple_de_la_doc);
    RUN_TEST(test_disposition_move_joints);
    RUN_TEST(test_disposition_move_pose);
    RUN_TEST(test_disposition_jog_sequence_mode);
    RUN_TEST(test_disposition_params);
    RUN_TEST(test_disposition_ack);
    RUN_TEST(test_disposition_telemetrie_articulaire);
    RUN_TEST(test_disposition_telemetrie_pose);
    RUN_TEST(test_disposition_info);
    RUN_TEST(test_aller_retour_commandes);
    RUN_TEST(test_aller_retour_reponses);
    RUN_TEST(test_longueur_invalide);
    RUN_TEST(test_type_inconnu);
    RUN_TEST(test_type_inconnu_avant_la_longueur);
    RUN_TEST(test_commandes_acquittees);
    RUN_TEST(test_params_bornes);
    RUN_TEST(test_reemission);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
