/**
 * @file test_deux_cartes.c
 * @brief Les deux programmes face à face : passerelle (WB09KE) et dispatcher + télémétrie (RA4E2).
 *
 * Entre les deux, une ligne à 115 200 bauds qui abîme ou perd des octets au hasard. Un tour = 1 ms.
 * « Ajouter un point » sert de témoin : exécutée deux fois, la séquence aurait un point de trop.
 */
#include <stdio.h>
#include <string.h>

#include "dispatcher.h"
#include "passerelle.h"
#include "serie.h"
#include "telemetrie.h"
#include "unity.h"

#define N               PLAN_NB_ARTICULATIONS
#define OCTETS_PAR_MS   11U
#define SEQ_VIDER       1U
#define SEQ_AJOUTER     2U

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const int16_t repos[N] = {0, 700, -1300, 600, 0};

/* RA4E2 */
static controleur_t c;
static disp_mesures_t mes;
static tele_t tele;
static serie_t ligne_ra;
static bool ra_allumee;

/* WB09KE */
static passerelle_t p;
static serie_t ligne_wb;

static uint32_t t;
static uint32_t alea;
static uint32_t defauts_pour_mille; /* octets abîmés ou perdus */
static bool cable;

static uint32_t hasard(void)
{
    alea ^= alea << 13;
    alea ^= alea >> 17;
    alea ^= alea << 5;
    return alea;
}

static void demarrer_ra4e2(void)
{
    disp_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.geo = &CINE_GEOMETRIE_SO101;
    cfg.butees = &butees;
    memcpy(cfg.repos, repos, sizeof repos);
    cfg.params = (msg_params_t){600U, 200U, 80U, 100U, 80U, 55U, 50U, 0U};
    TEST_ASSERT_EQUAL(STATUT_OK, disp_init(&c, &cfg));
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&c.machine, 0U));
    ser_init(&ligne_ra, SER_RA4E2);
    tele_init(&tele);
    ra_allumee = true;
}

static void demarrer_wb09ke(void)
{
    pas_init(&p);
    ser_init(&ligne_wb, SER_WB09KE);
}

void setUp(void)
{
    memset(&mes, 0, sizeof mes);
    memcpy(mes.angles, repos, sizeof repos);
    mes.alimentation_presente = true;
    t = 5000U;
    alea = 2463534242U;
    defauts_pour_mille = 0U;
    cable = true;
    demarrer_ra4e2();
    demarrer_wb09ke();
}
void tearDown(void) {}

/* Un milliseconde de ligne, dans un sens. */
static void transporter(serie_t *de, serie_t *vers)
{
    for (uint32_t i = 0U; i < OCTETS_PAR_MS; i++)
    {
        const uint8_t *bloc;
        if (ser_bloc(de, &bloc) == 0U)
        {
            return;
        }
        uint8_t octet = bloc[0];
        ser_bloc_envoye(de, 1U);
        if (!cable)
        {
            continue;
        }
        if ((hasard() % 1000U) < defauts_pour_mille)
        {
            if ((hasard() & 1U) != 0U)
            {
                continue;
            }
            octet ^= (uint8_t)(1U << (hasard() % 8U));
        }
        (void)ser_octet_recu(vers, octet);
    }
}

static void tour_ra4e2(void)
{
    paquet_t paquet;
    disp_reponses_t rep;
    tele_mesures_t m;
    tele_sortie_t sortie;
    while (ser_recevoir(&ligne_ra, &paquet))
    {
        disp_traiter(&c, &paquet, &mes, t, &rep);
        for (uint8_t i = 0U; i < rep.n; i++)
        {
            (void)ser_emettre(&ligne_ra, &rep.paquets[i]);
        }
    }
    memset(&m, 0, sizeof m);
    tele_cycle(&tele, &c, &m, t, &sortie);
    for (uint8_t i = 0U; i < sortie.n; i++)
    {
        (void)ser_emettre(&ligne_ra, &sortie.paquets[i]);
    }
}

static void tour(void)
{
    paquet_t paquet;
    t++;
    if (ra_allumee)
    {
        tour_ra4e2();
    }
    while (ser_recevoir(&ligne_wb, &paquet))
    {
        pas_recu(&p, &paquet, t);
    }
    while (pas_prochain(&p, t, &paquet))
    {
        (void)ser_emettre(&ligne_wb, &paquet);
    }
    transporter(&ligne_ra, &ligne_wb);
    transporter(&ligne_wb, &ligne_ra);
}

static void tours(uint32_t n)
{
    for (uint32_t i = 0U; i < n; i++)
    {
        tour();
    }
}

static msg_commande_t sequence(uint8_t action)
{
    msg_commande_t cmd;
    memset(&cmd, 0, sizeof cmd);
    cmd.type = MSG_SEQUENCE;
    cmd.u.sequence.action = action;
    return cmd;
}

static msg_commande_t simple(uint8_t type)
{
    msg_commande_t cmd;
    memset(&cmd, 0, sizeof cmd);
    cmd.type = type;
    return cmd;
}

/* Attend le résultat de la commande envoyée. */
static pas_resultat_t executer(msg_commande_t cmd)
{
    pas_resultat_t r = {0U, PAS_ANNULEE, STATUT_OK};
    uint32_t reste = 2000U;
    while (!pas_commander(&p, &cmd))
    {
        tour();
        TEST_ASSERT_TRUE(reste-- > 0U);
    }
    while (!pas_resultat(&p, &r))
    {
        tour();
        TEST_ASSERT_TRUE(reste-- > 0U);
    }
    TEST_ASSERT_EQUAL_HEX8(cmd.type, r.type);
    return r;
}

static void test_ligne_propre(void)
{
    tours(1000U);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    TEST_ASSERT_TRUE(p.pose_connue && p.params_connus && p.info_connue);
    TEST_ASSERT_EQUAL_UINT16(600U, p.params.v_max_articulaire);
    msg_commande_t mode = simple(MSG_SET_MODE);
    mode.u.mode = 2U;
    const uint32_t debut = t;
    const pas_resultat_t r = executer(mode);
    TEST_ASSERT_EQUAL(PAS_ACQUITTEE, r.issue);
    TEST_ASSERT_EQUAL(STATUT_OK, r.statut);
    TEST_ASSERT_TRUE((t - debut) <= 10U);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, c.machine.etat);
    tours(60U);
    TEST_ASSERT_EQUAL_UINT8(2U, p.articulaire.etat);
    TEST_ASSERT_EQUAL_UINT32(0U, p.reemissions + p.timeouts + p.trames_perdues + p.inattendus + p.redemarrages);
    TEST_ASSERT_EQUAL_UINT32(0U, ligne_ra.rx.erreurs_crc + ligne_ra.rx.erreurs_cobs + ligne_ra.jetees + ligne_ra.echos);
    TEST_ASSERT_EQUAL_UINT32(0U, ligne_wb.rx.erreurs_crc + ligne_wb.rx.erreurs_cobs + ligne_wb.jetees + ligne_wb.echos);
}

/* 1 octet sur 100 abîmé : environ une trame sur cinq. Chaque commande est exécutée une seule fois. */
static void test_ligne_mauvaise(void)
{
    uint32_t acquittees = 0U;
    uint32_t reemissions = 0U;
    defauts_pour_mille = 10U;
    for (unsigned serie = 0U; serie < 60U; serie++)
    {
        pas_resultat_t r;
        do
        {
            r = executer(sequence(SEQ_VIDER));
        } while (r.issue != PAS_ACQUITTEE);
        TEST_ASSERT_EQUAL_UINT8(0U, c.sequences.sequences[0].n);
        uint8_t sures = 0U;
        uint8_t douteuses = 0U;
        for (unsigned i = 0U; i < 20U; i++)
        {
            r = executer(sequence(SEQ_AJOUTER));
            if (r.issue == PAS_ACQUITTEE)
            {
                TEST_ASSERT_EQUAL(STATUT_OK, r.statut);
                sures++;
            }
            else
            {
                douteuses++;
            }
        }
        const uint8_t n = c.sequences.sequences[0].n;
        TEST_ASSERT_TRUE(n >= sures);
        TEST_ASSERT_TRUE(n <= (uint8_t)(sures + douteuses));
        acquittees += sures;
    }
    reemissions = p.reemissions;
    TEST_ASSERT_TRUE(acquittees > 1100U); /* sur 1 200 */
    TEST_ASSERT_TRUE(reemissions > 200U); /* la ligne était vraiment mauvaise */
    TEST_ASSERT_TRUE(p.trames_perdues > 0U);
}

/* La WB09KE redémarre seule : son SEQ repart de 0 et tombe sur celui de la dernière commande.
 * STOP doit quand même arrêter le bras. */
static void test_stop_apres_un_redemarrage_de_la_wb09ke(void)
{
    for (uint8_t avant = 0U; avant < 6U; avant++)
    {
        setUp();
        tours(200U);
        pas_client(&p, true);
        tours(200U);
        for (uint8_t i = 0U; i < avant; i++)
        {
            (void)executer(sequence(SEQ_VIDER));
        }
        msg_commande_t mode = simple(MSG_SET_MODE);
        mode.u.mode = 2U;
        (void)executer(mode);
        mes.angles[0] = 0;
        msg_commande_t mvt = simple(MSG_MOVE_JOINTS);
        memcpy(mvt.u.articulaire.angles, repos, sizeof repos);
        mvt.u.articulaire.angles[0] = 900;
        const pas_resultat_t r = executer(mvt);
        TEST_ASSERT_EQUAL(STATUT_OK, r.statut);
        TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, c.machine.etat);

        demarrer_wb09ke();
        pas_client(&p, true);
        const pas_resultat_t stop = executer(simple(MSG_STOP));
        TEST_ASSERT_EQUAL(PAS_ACQUITTEE, stop.issue);
        TEST_ASSERT_EQUAL(ETAT_ARRET_CONTROLE, c.machine.etat);
    }
}

/* Le client part à n'importe quel moment d'un mouvement, sur une ligne qui abîme des octets : le bras
 * finit toujours arrêté, et aucune réémission ne le relance. */
static void test_client_parti_pendant_un_mouvement(void)
{
    unsigned partis = 0U;
    for (uint32_t delai = 0U; delai < 150U; delai++)
    {
        setUp();
        alea += delai * 7919U;
        tours(200U);
        pas_client(&p, true);
        tours(200U);
        msg_commande_t mode = simple(MSG_SET_MODE);
        mode.u.mode = 2U;
        (void)executer(mode);
        mes.angles[0] = 0;
        msg_commande_t mvt = simple(MSG_MOVE_JOINTS);
        memcpy(mvt.u.articulaire.angles, repos, sizeof repos);
        mvt.u.articulaire.angles[0] = 900;
        defauts_pour_mille = 30U;
        TEST_ASSERT_TRUE(pas_commander(&p, &mvt));
        tours(delai);
        partis += (c.machine.etat == ETAT_MOUVEMENT) ? 1U : 0U;
        pas_client(&p, false);
        /* 100 ms par HEARTBEAT : sur cette ligne, il en faut parfois plusieurs. */
        for (uint32_t i = 0U; (i < 1000U) && (c.client_connecte || (i < 50U)); i++)
        {
            tour();
        }
        const etat_t etat = c.machine.etat;
        TEST_ASSERT_TRUE((etat == ETAT_ARRET_CONTROLE) || (etat == ETAT_MAINTIEN));
        tours(400U);
        TEST_ASSERT_EQUAL(etat, c.machine.etat);
        TEST_ASSERT_FALSE(c.client_connecte);
    }
    TEST_ASSERT_TRUE(partis > 100U); /* le mouvement avait vraiment commencé */
}

static void test_cable_debranche(void)
{
    tours(500U);
    cable = false;
    const msg_commande_t ajouter = sequence(SEQ_AJOUTER);
    TEST_ASSERT_TRUE(pas_commander(&p, &ajouter));
    TEST_ASSERT_TRUE(pas_commander(&p, &ajouter));
    tours(400U);
    TEST_ASSERT_EQUAL(PAS_INJOIGNABLE, pas_statut(&p));
    TEST_ASSERT_FALSE(pas_commander(&p, &ajouter));
    cable = true;
    tours(500U);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    TEST_ASSERT_EQUAL_UINT8(0U, c.sequences.sequences[0].n); /* rien de vieux n'est parti */
    TEST_ASSERT_EQUAL_UINT32(0U, p.redemarrages);
    const pas_resultat_t premier = executer(ajouter); /* d'abord les deux résultats de la coupure */
    TEST_ASSERT_NOT_EQUAL(PAS_ACQUITTEE, premier.issue);
}

static void test_redemarrage_de_la_ra4e2(void)
{
    tours(500U);
    demarrer_ra4e2();
    bool vu = false;
    for (uint32_t i = 0U; i < 200U; i++)
    {
        tour();
        vu = vu || (pas_statut(&p) == PAS_REDEMARRE);
    }
    TEST_ASSERT_TRUE(vu);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p)); /* paramètres relus */
    TEST_ASSERT_EQUAL_UINT32(1U, p.redemarrages);
}

static void test_ra4e2_allumee_apres(void)
{
    ra_allumee = false;
    tours(1000U);
    TEST_ASSERT_EQUAL(PAS_INJOIGNABLE, pas_statut(&p));
    demarrer_ra4e2();
    tours(200U);
    TEST_ASSERT_EQUAL(PAS_OK, pas_statut(&p));
    TEST_ASSERT_EQUAL_UINT32(0U, p.redemarrages);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ligne_propre);
    RUN_TEST(test_ligne_mauvaise);
    RUN_TEST(test_stop_apres_un_redemarrage_de_la_wb09ke);
    RUN_TEST(test_client_parti_pendant_un_mouvement);
    RUN_TEST(test_cable_debranche);
    RUN_TEST(test_redemarrage_de_la_ra4e2);
    RUN_TEST(test_ra4e2_allumee_apres);
    return UNITY_END();
}
