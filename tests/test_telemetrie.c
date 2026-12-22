/**
 * @file test_telemetrie.c
 * @brief Tests de firmware/ra4e2/liaison/telemetrie (doc 03 § 4, § 5.2 et § 5.3).
 */
#include <math.h>
#include <string.h>

#include "telemetrie.h"
#include "unity.h"

#define N PLAN_NB_ARTICULATIONS

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const msg_params_t PARAMS = {600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};
static const msg_info_t INFO = {0U, 1U, 0U, 3U, 0x3FU, 0x00U, 7400U};

static controleur_t c;
static tele_mesures_t mes;
static tele_t tele;
static tele_sortie_t sortie;

void setUp(void)
{
    disp_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.geo = &CINE_GEOMETRIE_SO101;
    cfg.butees = &butees;
    cfg.params = PARAMS;
    cfg.info = INFO;
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&c, &cfg));
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&c.machine, 0U));
    memset(&mes, 0, sizeof mes);
    const int16_t repos[N] = {0, 700, -1300, 600, 0};
    memcpy(mes.angles, repos, sizeof repos);
    mes.servos_ok = 0x3FU;
    tele_init(&tele);
}

void tearDown(void) {}

/* --- TELEMETRY_JOINTS ------------------------------------------------------------------- */

static void test_articulaire_champs(void)
{
    const int16_t angles[N] = {1, -2, 3, -4, 5};
    memcpy(mes.angles, angles, sizeof angles);
    mes.pince = 321;
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&c.machine, 2U, true));
    c.machine.source = SOURCE_LIAISON;
    c.dernier_statut = STATUT_HORS_ATTEINTE;
    me_signaler(&c.machine, DEFAUT_RESET_WATCHDOG);

    msg_telemetrie_articulaire_t t;
    memset(&t, 0xEE, sizeof t);
    tele_articulaire(&c, &mes, 70000U, &t);
    TEST_ASSERT_EQUAL_UINT16(70000U - 65536U, t.horodatage); /* modulo 65 536 */
    TEST_ASSERT_EQUAL_INT16_ARRAY(angles, t.angles, N);
    TEST_ASSERT_EQUAL_INT16(321, t.pince);
    TEST_ASSERT_EQUAL_UINT8(ETAT_MAINTIEN, t.etat);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_RESET_WATCHDOG, t.defauts);
    TEST_ASSERT_EQUAL_UINT8(STATUT_HORS_ATTEINTE, t.dernier_statut);
    TEST_ASSERT_EQUAL_UINT8(TELE_AUCUN_POINT, t.point_courant);
    TEST_ASSERT_EQUAL_UINT8(SOURCE_LIAISON, t.source);
}

/* point_courant : le point du rejeu, seulement pendant le mouvement ou son arrêt contrôlé. */
static void test_articulaire_point_courant(void)
{
    const butees_t larges = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
    const int16_t point[N] = {300, 500, -900, 200, 450};
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&c.machine, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 1U, &larges, point, 0));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&c.sequences, 1U, &larges, point, 0));
    const traj_limites_t lim = {600U, 200U};
    TEST_ASSERT_EQUAL(STATUT_OK,
                      seq_rejouer(&c.lecteur, &c.machine, &c.sequences, 1U, false, SOURCE_LIAISON, &lim, c.consigne));
    c.lecteur.point = 1U;

    msg_telemetrie_articulaire_t t;
    tele_articulaire(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(1U, t.point_courant);
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&c.machine));
    tele_articulaire(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(1U, t.point_courant);
    /* Couple coupé par un défaut : le rejeu n'est plus en cours. */
    c.machine.etat = ETAT_DEFAUT;
    tele_articulaire(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(TELE_AUCUN_POINT, t.point_courant);
    c.machine.etat = ETAT_MAINTIEN;
    tele_articulaire(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(TELE_AUCUN_POINT, t.point_courant);
    c.machine.etat = ETAT_MOUVEMENT;
    c.lecteur.actif = false; /* MOVE_JOINTS : pas de séquence */
    tele_articulaire(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(TELE_AUCUN_POINT, t.point_courant);
}

static void test_articulaire_defauts_presents_pas_encore_memorises(void)
{
    /* La détection vient de voir une surchauffe ; la supervision ne l'a pas encore traitée. */
    me_signaler(&c.machine, DEFAUT_LIAISON_PERDUE);
    c.defauts.causes = DEFAUT_SURCHAUFFE;
    msg_telemetrie_articulaire_t t;
    tele_articulaire(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_HEX16(DEFAUT_LIAISON_PERDUE | DEFAUT_SURCHAUFFE, t.defauts);
}

/* --- TELEMETRY_POSE --------------------------------------------------------------------- */

static void test_pose_par_cinematique_directe(void)
{
    const int16_t angles[N] = {-300, 650, -1200, 450, 450};
    memcpy(mes.angles, angles, sizeof angles);
    float q[N];
    for (size_t i = 0U; i < N; i++)
    {
        q[i] = cine_rad(angles[i]);
    }
    cine_pose_t attendue;
    cine_directe(&CINE_GEOMETRIE_SO101, q, &attendue);
    TEST_ASSERT_TRUE(attendue.y < -10.0f); /* le cas couvre bien un arrondi de valeur négative */

    msg_telemetrie_pose_t t;
    memset(&t, 0xEE, sizeof t);
    tele_pose(&c, &mes, 131072U + 7U, &t);
    TEST_ASSERT_EQUAL_UINT16(7U, t.horodatage);
    TEST_ASSERT_EQUAL_INT16((int16_t)roundf(attendue.x), t.x);
    TEST_ASSERT_EQUAL_INT16((int16_t)roundf(attendue.y), t.y);
    TEST_ASSERT_EQUAL_INT16((int16_t)roundf(attendue.z), t.z);
    TEST_ASSERT_EQUAL_INT16(cine_dixiemes(attendue.tangage), t.tangage);
    TEST_ASSERT_EQUAL_INT16(cine_dixiemes(attendue.roulis), t.roulis);
    TEST_ASSERT_EQUAL_INT16(450, t.roulis); /* le roulis est l'angle du poignet */
}

static void test_pose_arrondis_et_bornes(void)
{
    /* Géométrie réduite à la colonne : x = r0·cos q1, y = r0·sin q1, z = h0. */
    cine_geometrie_t geo;
    memset(&geo, 0, sizeof geo);
    c.config.geo = &geo;
    memset(mes.angles, 0, sizeof mes.angles);
    msg_telemetrie_pose_t t;

    geo.r0 = 10.5f;
    geo.h0 = -2.5f;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_INT16(11, t.x); /* au plus proche, moitiés loin de zéro */
    TEST_ASSERT_EQUAL_INT16(-3, t.z);
    TEST_ASSERT_EQUAL_INT16(0, t.y);

    geo.r0 = 10.49f;
    geo.h0 = -2.49f;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_INT16(10, t.x);
    TEST_ASSERT_EQUAL_INT16(-2, t.z);

    geo.r0 = 40000.0f;
    geo.h0 = -40000.0f;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_INT16(32767, t.x);
    TEST_ASSERT_EQUAL_INT16(-32767, t.z);

    geo.h0 = NAN;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_INT16(0, t.z);
}

static void test_pose_mesures_des_servos(void)
{
    const uint8_t temperatures[6] = {40, 41, 42, 43, 44, 58};
    const uint8_t charges[6] = {10, 20, 90, 30, 95, 5};
    memcpy(mes.temperature, temperatures, sizeof temperatures);
    memcpy(mes.charge, charges, sizeof charges);
    mes.tension_mv = 7350U;
    mes.courant_ma = 1820U;
    mes.servos_ok = 0x2FU; /* le servo 5 ne répond plus : ses 95 % sont périmés */

    msg_telemetrie_pose_t t;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(58U, t.temperature_max); /* la pince compte pour la température */
    TEST_ASSERT_EQUAL_UINT8(90U, t.charge_max);
    TEST_ASSERT_EQUAL_UINT8(3U, t.servo_charge_max); /* numéroté de 1 à 6 */
    TEST_ASSERT_EQUAL_UINT16(7350U, t.tension);
    TEST_ASSERT_EQUAL_UINT16(1820U, t.courant);
    TEST_ASSERT_EQUAL_HEX8(0x2FU, t.servos_ok);

    mes.servos_ok = 0x1FU; /* pince muette : sa température est périmée */
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(44U, t.temperature_max);
    TEST_ASSERT_EQUAL_UINT8(95U, t.charge_max);
    TEST_ASSERT_EQUAL_UINT8(5U, t.servo_charge_max);
}

static void test_pose_egalite_et_aucun_servo(void)
{
    const uint8_t charges[6] = {50, 50, 50, 50, 50, 50};
    memcpy(mes.charge, charges, sizeof charges);
    msg_telemetrie_pose_t t;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(1U, t.servo_charge_max); /* égalité : le premier */

    const uint8_t chauds[6] = {70, 70, 70, 70, 70, 70};
    memcpy(mes.temperature, chauds, sizeof chauds);
    mes.servos_ok = 0x00U;
    mes.charge[5] = 99U;
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(0U, t.temperature_max);
    TEST_ASSERT_EQUAL_UINT8(0U, t.charge_max);
    TEST_ASSERT_EQUAL_UINT8(0U, t.servo_charge_max);

    mes.servos_ok = 0xC0U; /* bits 6 et 7 : pas des servos */
    tele_pose(&c, &mes, 0U, &t);
    TEST_ASSERT_EQUAL_UINT8(0U, t.servo_charge_max);
}

/* --- Cadence ---------------------------------------------------------------------------- */

static uint8_t type_de(const paquet_t *p)
{
    msg_reponse_t r;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(p, &r));
    return r.type;
}

static void cycle(uint32_t t_ms)
{
    memset(&sortie, 0xEE, sizeof sortie);
    tele_cycle(&tele, &c, &mes, t_ms, &sortie);
}

static void test_demarrage_info_puis_telemetries(void)
{
    cycle(5000U);
    TEST_ASSERT_EQUAL_UINT8(3U, sortie.n);
    TEST_ASSERT_EQUAL_HEX8(MSG_INFO, type_de(&sortie.paquets[0]));
    TEST_ASSERT_EQUAL_HEX8(MSG_TELEMETRY_JOINTS, type_de(&sortie.paquets[1]));
    TEST_ASSERT_EQUAL_HEX8(MSG_TELEMETRY_POSE, type_de(&sortie.paquets[2]));
    for (uint8_t i = 0U; i < 3U; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(i, sortie.paquets[i].seq);
    }
    msg_reponse_t r;
    TEST_ASSERT_EQUAL(STATUT_OK, msg_decoder_reponse(&sortie.paquets[0], &r));
    TEST_ASSERT_EQUAL_MEMORY(&INFO, &r.u.info, sizeof INFO);

    cycle(5010U); /* rien n'est dû 10 ms plus tard, et INFO ne repart pas */
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.n);
}

static void test_cadence_20_et_5_hz(void)
{
    unsigned nb_info = 0U;
    unsigned nb_art = 0U;
    unsigned nb_pose = 0U;
    uint8_t seq_attendu = 0U;
    for (uint32_t t_ms = 0U; t_ms < 1000U; t_ms += 10U)
    {
        cycle(t_ms);
        for (uint8_t i = 0U; i < sortie.n; i++)
        {
            TEST_ASSERT_EQUAL_UINT8(seq_attendu, sortie.paquets[i].seq); /* un SEQ par message, sans trou */
            seq_attendu++;
            const uint8_t type = type_de(&sortie.paquets[i]);
            nb_info += (type == MSG_INFO) ? 1U : 0U;
            nb_art += (type == MSG_TELEMETRY_JOINTS) ? 1U : 0U;
            nb_pose += (type == MSG_TELEMETRY_POSE) ? 1U : 0U;
        }
    }
    TEST_ASSERT_EQUAL_UINT(1U, nb_info);
    TEST_ASSERT_EQUAL_UINT(20U, nb_art);
    TEST_ASSERT_EQUAL_UINT(5U, nb_pose);
}

static void test_retard_un_seul_message(void)
{
    cycle(0U);
    cycle(130U); /* la tâche a pris du retard : une seule télémétrie, pas de rattrapage */
    TEST_ASSERT_EQUAL_UINT8(1U, sortie.n);
    TEST_ASSERT_EQUAL_HEX8(MSG_TELEMETRY_JOINTS, type_de(&sortie.paquets[0]));
    cycle(170U); /* 40 ms après la précédente */
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.n);
    cycle(180U);
    TEST_ASSERT_EQUAL_UINT8(1U, sortie.n);
    cycle(200U); /* pose due (200 ms), articulaire pas encore (20 ms) */
    TEST_ASSERT_EQUAL_UINT8(1U, sortie.n);
    TEST_ASSERT_EQUAL_HEX8(MSG_TELEMETRY_POSE, type_de(&sortie.paquets[0]));
}

static void test_horloge_et_seq_qui_rebouclent(void)
{
    cycle(0xFFFFFFE0U);
    TEST_ASSERT_EQUAL_UINT8(3U, sortie.n);
    tele.seq = 255U;
    cycle(0x0000000FU); /* 47 ms plus tard */
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.n);
    cycle(0x00000012U); /* 50 ms */
    TEST_ASSERT_EQUAL_UINT8(1U, sortie.n);
    TEST_ASSERT_EQUAL_UINT8(255U, sortie.paquets[0].seq);
    cycle(0x00000044U); /* 50 ms de plus */
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.paquets[0].seq);
}

static void test_pointeurs_nuls(void)
{
    msg_telemetrie_articulaire_t ta;
    msg_telemetrie_pose_t tp;
    sortie.n = 7U;
    tele_cycle(NULL, &c, &mes, 0U, &sortie);
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.n);
    sortie.n = 7U;
    tele_cycle(&tele, NULL, &mes, 0U, &sortie);
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.n);
    sortie.n = 7U;
    tele_cycle(&tele, &c, NULL, 0U, &sortie);
    TEST_ASSERT_EQUAL_UINT8(0U, sortie.n);
    tele_cycle(&tele, &c, &mes, 0U, NULL);
    TEST_ASSERT_FALSE(tele.demarre); /* rien n'a été envoyé */
    tele_init(NULL);
    tele_articulaire(NULL, &mes, 0U, &ta);
    tele_articulaire(&c, NULL, 0U, &ta);
    tele_articulaire(&c, &mes, 0U, NULL);
    tele_pose(NULL, &mes, 0U, &tp);
    tele_pose(&c, NULL, 0U, &tp);
    tele_pose(&c, &mes, 0U, NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_articulaire_champs);
    RUN_TEST(test_articulaire_point_courant);
    RUN_TEST(test_articulaire_defauts_presents_pas_encore_memorises);
    RUN_TEST(test_pose_par_cinematique_directe);
    RUN_TEST(test_pose_arrondis_et_bornes);
    RUN_TEST(test_pose_mesures_des_servos);
    RUN_TEST(test_pose_egalite_et_aucun_servo);
    RUN_TEST(test_demarrage_info_puis_telemetries);
    RUN_TEST(test_cadence_20_et_5_hz);
    RUN_TEST(test_retard_un_seul_message);
    RUN_TEST(test_horloge_et_seq_qui_rebouclent);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
