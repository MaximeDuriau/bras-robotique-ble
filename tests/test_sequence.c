/**
 * @file test_sequence.c
 * @brief Tests de firmware/ra4e2/robot/sequence (EF-10, doc 08 § 4.5, doc 03 § 5.4).
 */
#include <stddef.h>
#include <string.h>

#include "sequence.h"
#include "unity.h"

#define N         SEQ_NB_ARTICULATIONS
#define MAX_CYCLE 20000U

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const traj_limites_t limites = {600U, 200U};
static const int16_t repos[N] = {0, 700, -1300, 600, 0};

static const seq_point_t points[3] = {
    {{300, 500, -900, 200, 450}, 800},
    {{-200, 900, -1200, -100, -300}, 100},
    {{0, 700, -1300, 600, 0}, 500},
};

static seq_banque_t banque;
static seq_lecteur_t lecteur;
static machine_t m;
static int16_t consigne[N];
static int16_t pince;

/* Sorties attendues, cycle par cycle. */
static int16_t attendu[MAX_CYCLE][N];
static int16_t attendu_pince[MAX_CYCLE];
static uint8_t attendu_point[MAX_CYCLE];

static void mettre_en_maintien(void)
{
    me_init(&m);
    TEST_ASSERT_EQUAL(STATUT_OK, me_fin_init(&m, 0U));
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
}

void setUp(void)
{
    seq_banque_init(&banque);
    seq_lecteur_init(&lecteur);
    mettre_en_maintien();
    memcpy(consigne, repos, sizeof consigne);
    pince = 300;
}

void tearDown(void) {}

static void remplir(uint8_t numero, unsigned n)
{
    for (unsigned i = 0U; i < n; i++)
    {
        TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&banque, numero, &butees, points[i].angles, points[i].pince));
    }
}

/*
 * Référence : pour chaque point, le trajet en durée minimale depuis le point précédent
 * (trajectoire.c), puis SEQ_PAUSE_CYCLES cycles sur le point. La pince change au cycle d'arrivée.
 * Rend le nombre de cycles, à partir de la case `debut`.
 */
static unsigned reference(unsigned debut, const int16_t depart[N], unsigned n, const traj_limites_t *lim,
                          int16_t pince_depart)
{
    unsigned k = debut;
    int16_t courant[N];
    int16_t p = pince_depart;
    memcpy(courant, depart, sizeof courant);
    for (unsigned i = 0U; i < n; i++)
    {
        traj_t ref;
        TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&ref, courant, points[i].angles, 0U, lim));
        bool fini = false;
        while (!fini)
        {
            fini = traj_avancer(&ref, attendu[k]);
            if (fini)
            {
                p = points[i].pince;
            }
            attendu_pince[k] = p;
            attendu_point[k] = (uint8_t)i;
            k++;
        }
        for (unsigned j = 0U; j < SEQ_PAUSE_CYCLES; j++)
        {
            memcpy(attendu[k], points[i].angles, sizeof attendu[k]);
            attendu_pince[k] = p;
            /* Le dernier cycle de pause prépare déjà le trajet suivant. */
            attendu_point[k] = (uint8_t)((j == (SEQ_PAUSE_CYCLES - 1U)) ? ((i + 1U) % n) : i);
            k++;
        }
        memcpy(courant, points[i].angles, sizeof courant);
    }
    return k - debut;
}

/* Un cycle de la tâche commande. */
static bool cycle(void)
{
    return seq_avancer(&lecteur, &banque, &limites, m.etat == ETAT_ARRET_CONTROLE, consigne, &pince);
}

/* --- Banque ------------------------------------------------------------------------------ */

static void test_banque_vide(void)
{
    for (uint8_t s = 0U; s < SEQ_NB_SEQUENCES; s++)
    {
        TEST_ASSERT_EQUAL_UINT8(0U, banque.sequences[s].n);
    }
    TEST_ASSERT_EQUAL_UINT8(0U, seq_non_vides(&banque));
    TEST_ASSERT_EQUAL_UINT(12U, sizeof(seq_point_t)); /* 4 × 32 × 12 octets en data flash (EF-14) */
}

static void test_ajouter_puis_vider(void)
{
    remplir(2U, 3U);
    TEST_ASSERT_EQUAL_UINT8(3U, banque.sequences[2].n);
    for (unsigned i = 0U; i < 3U; i++)
    {
        TEST_ASSERT_EQUAL_INT16_ARRAY(points[i].angles, banque.sequences[2].points[i].angles, N);
        TEST_ASSERT_EQUAL_INT16(points[i].pince, banque.sequences[2].points[i].pince);
    }
    TEST_ASSERT_EQUAL_HEX8(0x04U, seq_non_vides(&banque));
    remplir(0U, 1U);
    remplir(3U, 1U);
    TEST_ASSERT_EQUAL_HEX8(0x0DU, seq_non_vides(&banque));

    TEST_ASSERT_EQUAL(STATUT_OK, seq_vider(&banque, 2U));
    TEST_ASSERT_EQUAL_UINT8(0U, banque.sequences[2].n);
    TEST_ASSERT_EQUAL_UINT8(1U, banque.sequences[0].n);
    TEST_ASSERT_EQUAL_HEX8(0x09U, seq_non_vides(&banque));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_vider(&banque, SEQ_NB_SEQUENCES));
}

static void test_sequence_pleine(void)
{
    for (unsigned i = 0U; i < SEQ_NB_POINTS; i++)
    {
        const int16_t a[N] = {(int16_t)(10 * (int)i), 0, 0, 0, 0};
        TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&banque, 1U, &butees, a, (int16_t)i));
    }
    TEST_ASSERT_EQUAL_UINT8(SEQ_NB_POINTS, banque.sequences[1].n);
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_ajouter(&banque, 1U, &butees, repos, 0));
    TEST_ASSERT_EQUAL_UINT8(SEQ_NB_POINTS, banque.sequences[1].n);
    TEST_ASSERT_EQUAL_INT16(310, banque.sequences[1].points[31].angles[0]);
    /* Les autres séquences restent libres. */
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&banque, 0U, &butees, repos, 0));
}

static void test_ajouter_refuse_hors_limites(void)
{
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_ajouter(&banque, SEQ_NB_SEQUENCES, &butees, repos, 0));
    for (unsigned j = 0U; j < N; j++)
    {
        int16_t a[N];
        memcpy(a, repos, sizeof a);
        a[j] = (int16_t)(butees.min[j] - 1);
        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_ajouter(&banque, 0U, &butees, a, 0));
        a[j] = (int16_t)(butees.max[j] + 1);
        TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_ajouter(&banque, 0U, &butees, a, 0));
    }
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_ajouter(&banque, 0U, &butees, repos, -1));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_ajouter(&banque, 0U, &butees, repos, SEQ_PINCE_MAX + 1));
    TEST_ASSERT_EQUAL_UINT8(0U, banque.sequences[0].n);

    /* Les bornes elles-mêmes sont acceptées. */
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&banque, 0U, &butees, butees.min, 0));
    TEST_ASSERT_EQUAL(STATUT_OK, seq_ajouter(&banque, 0U, &butees, butees.max, SEQ_PINCE_MAX));
    TEST_ASSERT_EQUAL_UINT8(2U, banque.sequences[0].n);
}

/* --- Rejeu : refus ----------------------------------------------------------------------- */

static void test_rejouer_refus(void)
{
    remplir(1U, 2U);
    const traj_limites_t nulles = {0U, 200U};

    /* 1. Valeurs, avant l'état. */
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 1U, true));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES, seq_rejouer(&lecteur, &m, &banque, SEQ_NB_SEQUENCES, false,
                                                        SOURCE_LIAISON, &limites, consigne));
    /* 2. État. */
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT,
                      seq_rejouer(&lecteur, &m, &banque, 1U, false, SOURCE_LIAISON, &limites, consigne));
    TEST_ASSERT_EQUAL(ETAT_RELACHE, m.etat);

    /* 3. Séquence vide, puis limites nulles : la machine reste en MAINTIEN. */
    TEST_ASSERT_EQUAL(STATUT_OK, me_set_mode(&m, 2U, true));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT,
                      seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    TEST_ASSERT_EQUAL(STATUT_HORS_LIMITES,
                      seq_rejouer(&lecteur, &m, &banque, 1U, false, SOURCE_LIAISON, &nulles, consigne));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
    TEST_ASSERT_FALSE(lecteur.actif);
    TEST_ASSERT_EQUAL_UINT8(SEQ_AUCUN_POINT, seq_point_courant(&lecteur));

    /* Accepté : MOUVEMENT, source enregistrée ; un second rejeu est refusé. */
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 1U, false, SOURCE_CONSOLE, &limites, consigne));
    TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
    TEST_ASSERT_EQUAL(SOURCE_CONSOLE, m.source);
    TEST_ASSERT_TRUE(lecteur.actif);
    TEST_ASSERT_EQUAL_UINT8(0U, seq_point_courant(&lecteur));
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT,
                      seq_rejouer(&lecteur, &m, &banque, 1U, true, SOURCE_LIAISON, &limites, consigne));
}

/* --- Rejeu : déroulement ----------------------------------------------------------------- */

static void test_rejeu_une_fois(void)
{
    remplir(3U, 3U);
    const unsigned total = reference(0U, repos, 3U, &limites, pince);
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 3U, false, SOURCE_LIAISON, &limites, consigne));

    for (unsigned k = 0U; k < total; k++)
    {
        const bool fini = cycle();
        TEST_ASSERT_EQUAL_INT16_ARRAY(attendu[k], consigne, N);
        TEST_ASSERT_EQUAL_INT16(attendu_pince[k], pince);
        TEST_ASSERT_EQUAL(k == (total - 1U), fini);
        if (!fini)
        {
            TEST_ASSERT_EQUAL_UINT8(attendu_point[k], seq_point_courant(&lecteur));
            TEST_ASSERT_EQUAL(ETAT_MOUVEMENT, m.etat);
        }
    }
    TEST_ASSERT_FALSE(lecteur.actif);
    TEST_ASSERT_EQUAL_UINT8(SEQ_AUCUN_POINT, seq_point_courant(&lecteur));
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);

    /* Une fois fini, plus rien ne bouge. */
    const int16_t avant = consigne[0];
    TEST_ASSERT_TRUE(cycle());
    TEST_ASSERT_EQUAL_INT16(avant, consigne[0]);
}

static void test_pause_de_200_ms_sur_chaque_point(void)
{
    remplir(0U, 2U);
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    unsigned en_pause[2] = {0U, 0U};
    bool fini = false;
    for (unsigned k = 0U; !fini; k++)
    {
        TEST_ASSERT_TRUE(k < MAX_CYCLE);
        const bool pause_avant = lecteur.actif && (lecteur.phase == SEQ_PHASE_PAUSE);
        const uint8_t p = lecteur.point;
        fini = cycle();
        if (pause_avant)
        {
            en_pause[p]++;
            TEST_ASSERT_EQUAL_INT16_ARRAY(points[p].angles, consigne, N);
        }
    }
    TEST_ASSERT_EQUAL_UINT(SEQ_PAUSE_CYCLES, en_pause[0]);
    TEST_ASSERT_EQUAL_UINT(SEQ_PAUSE_CYCLES, en_pause[1]);
}

static void test_depart_deja_sur_le_premier_point(void)
{
    remplir(0U, 2U);
    memcpy(consigne, points[0].angles, sizeof consigne);
    const unsigned total = reference(0U, points[0].angles, 2U, &limites, pince);
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    /* Arrivée dès le premier cycle : la pince change tout de suite. */
    TEST_ASSERT_FALSE(cycle());
    TEST_ASSERT_EQUAL_INT16(points[0].pince, pince);
    for (unsigned k = 1U; k < total; k++)
    {
        TEST_ASSERT_EQUAL(k == (total - 1U), cycle());
        TEST_ASSERT_EQUAL_INT16_ARRAY(attendu[k], consigne, N);
    }
}

static void test_rejeu_en_boucle(void)
{
    remplir(2U, 2U);
    /* Premier tour depuis le repos, puis tours depuis le dernier point. */
    unsigned total = reference(0U, repos, 2U, &limites, pince);
    const unsigned tour = reference(total, points[1].angles, 2U, &limites, points[1].pince);
    (void)reference(total + tour, points[1].angles, 2U, &limites, points[1].pince);
    total += 2U * tour;

    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 2U, true, SOURCE_LIAISON, &limites, consigne));
    for (unsigned k = 0U; k < total; k++)
    {
        TEST_ASSERT_FALSE(cycle());
        TEST_ASSERT_EQUAL_INT16_ARRAY(attendu[k], consigne, N);
        TEST_ASSERT_EQUAL_INT16(attendu_pince[k], pince);
        TEST_ASSERT_EQUAL_UINT8(attendu_point[k], seq_point_courant(&lecteur));
    }
    TEST_ASSERT_TRUE(lecteur.actif);

    /* Jusqu'au STOP. */
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));
    unsigned n = 1U;
    while (!cycle())
    {
        n++;
        TEST_ASSERT_TRUE(n < MAX_CYCLE);
    }
    TEST_ASSERT_FALSE(lecteur.actif);
}

/* STOP en route : décélération sur le chemin, sans atteindre le point. */
static void test_arret_pendant_un_trajet(void)
{
    remplir(0U, 2U);
    const unsigned total = reference(0U, repos, 1U, &limites, pince);
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    const unsigned avant_stop = (total - SEQ_PAUSE_CYCLES) / 2U;
    for (unsigned k = 0U; k < avant_stop; k++)
    {
        TEST_ASSERT_FALSE(cycle());
    }
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));

    /* Même arrêt que la trajectoire seule. */
    traj_t ref;
    int16_t c_ref[N];
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&ref, repos, points[0].angles, 0U, &limites));
    for (unsigned k = 0U; k < avant_stop; k++)
    {
        (void)traj_avancer(&ref, c_ref);
    }
    traj_arreter(&ref);
    unsigned n = 0U;
    bool fini = false;
    while (!fini)
    {
        n++;
        TEST_ASSERT_TRUE(n < MAX_CYCLE);
        fini = cycle();
        TEST_ASSERT_EQUAL(fini, traj_avancer(&ref, c_ref));
        TEST_ASSERT_EQUAL_INT16_ARRAY(c_ref, consigne, N);
    }
    TEST_ASSERT_TRUE(n > 10U); /* une vraie décélération, pas un arrêt sec */
    TEST_ASSERT_FALSE(lecteur.actif);
    TEST_ASSERT_EQUAL_INT16(300, pince); /* jamais arrivé : la pince n'a pas bougé */
    for (unsigned j = 0U; j < N; j++)
    {
        TEST_ASSERT_NOT_EQUAL(points[0].angles[j], consigne[j]);
    }
    me_arret_atteint(&m);
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);
}

/* STOP pendant une pause : le bras est déjà arrêté, fin au cycle même. */
static void test_arret_pendant_une_pause(void)
{
    remplir(0U, 2U);
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    unsigned n = 0U;
    while (lecteur.phase != SEQ_PHASE_PAUSE)
    {
        TEST_ASSERT_FALSE(cycle());
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    TEST_ASSERT_FALSE(cycle());
    TEST_ASSERT_EQUAL(STATUT_OK, me_stop(&m));
    TEST_ASSERT_TRUE(cycle());
    TEST_ASSERT_EQUAL_INT16_ARRAY(points[0].angles, consigne, N);
    TEST_ASSERT_EQUAL_INT16(points[0].pince, pince);
    TEST_ASSERT_FALSE(lecteur.actif);
}

/* De nouveaux params s'appliquent au trajet suivant, pas au trajet en cours. */
static void test_limites_relues_a_chaque_trajet(void)
{
    remplir(0U, 2U);
    const traj_limites_t lentes = {150U, 50U};
    unsigned premier = reference(0U, repos, 1U, &limites, pince);
    /* Second trajet avec les limites lentes. */
    traj_t ref;
    TEST_ASSERT_EQUAL(STATUT_OK, traj_preparer(&ref, points[0].angles, points[1].angles, 0U, &lentes));
    unsigned second = 1U;
    int16_t c_ref[N];
    while (!traj_avancer(&ref, c_ref))
    {
        second++;
    }

    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    for (unsigned k = 0U; k < (premier - 1U); k++)
    {
        TEST_ASSERT_FALSE(cycle()); /* dernier cycle de pause pas encore joué */
    }
    unsigned n = 0U;
    while (!seq_avancer(&lecteur, &banque, &lentes, false, consigne, &pince))
    {
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    /* Le dernier cycle de pause prépare le trajet suivant, puis trajet et pause. */
    TEST_ASSERT_EQUAL_UINT(1U + second + SEQ_PAUSE_CYCLES, n + 1U);
}

/* Séquence vidée pendant le rejeu (refusé par le dispatcher, mais sans danger) : fin propre. */
static void test_sequence_videe_pendant_le_rejeu(void)
{
    remplir(0U, 3U);
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, true, SOURCE_LIAISON, &limites, consigne));
    unsigned n = 0U;
    while (lecteur.phase != SEQ_PHASE_PAUSE)
    {
        TEST_ASSERT_FALSE(cycle());
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    TEST_ASSERT_EQUAL(STATUT_OK, seq_vider(&banque, 0U));
    n = 0U;
    while (!cycle())
    {
        TEST_ASSERT_TRUE(++n <= SEQ_PAUSE_CYCLES);
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(points[0].angles, consigne, N);
    TEST_ASSERT_FALSE(lecteur.actif);
}

/* Limites devenues nulles (refusées par la liaison) : le rejeu s'arrête au point atteint. */
static void test_limites_nulles_en_route(void)
{
    remplir(0U, 2U);
    const traj_limites_t nulles = {0U, 0U};
    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    unsigned n = 0U;
    while (!seq_avancer(&lecteur, &banque, &nulles, false, consigne, &pince))
    {
        TEST_ASSERT_TRUE(++n < MAX_CYCLE);
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(points[0].angles, consigne, N);
    TEST_ASSERT_FALSE(lecteur.actif);
}

static void test_sans_rejeu(void)
{
    const int16_t avant[N] = {1, 2, 3, 4, 5};
    memcpy(consigne, avant, sizeof consigne);
    TEST_ASSERT_TRUE(cycle());
    TEST_ASSERT_EQUAL_INT16_ARRAY(avant, consigne, N);
    TEST_ASSERT_EQUAL_INT16(300, pince);
}

static void test_pointeurs_nuls(void)
{
    remplir(0U, 1U);
    seq_banque_init(NULL);
    seq_lecteur_init(NULL);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, seq_vider(NULL, 0U));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, seq_ajouter(NULL, 0U, &butees, repos, 0));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, seq_ajouter(&banque, 0U, NULL, repos, 0));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, seq_ajouter(&banque, 0U, &butees, NULL, 0));
    TEST_ASSERT_EQUAL_UINT8(0U, seq_non_vides(NULL));
    TEST_ASSERT_EQUAL_UINT8(SEQ_AUCUN_POINT, seq_point_courant(NULL));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      seq_rejouer(NULL, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      seq_rejouer(&lecteur, NULL, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      seq_rejouer(&lecteur, &m, NULL, 0U, false, SOURCE_LIAISON, &limites, consigne));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, NULL, consigne));
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE,
                      seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, NULL));
    TEST_ASSERT_EQUAL(ETAT_MAINTIEN, m.etat);

    TEST_ASSERT_EQUAL(STATUT_OK, seq_rejouer(&lecteur, &m, &banque, 0U, false, SOURCE_LIAISON, &limites, consigne));
    TEST_ASSERT_TRUE(seq_avancer(NULL, &banque, &limites, false, consigne, &pince));
    TEST_ASSERT_TRUE(seq_avancer(&lecteur, NULL, &limites, false, consigne, &pince));
    TEST_ASSERT_TRUE(seq_avancer(&lecteur, &banque, NULL, false, consigne, &pince));
    TEST_ASSERT_TRUE(seq_avancer(&lecteur, &banque, &limites, false, NULL, &pince));
    TEST_ASSERT_TRUE(seq_avancer(&lecteur, &banque, &limites, false, consigne, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_banque_vide);
    RUN_TEST(test_ajouter_puis_vider);
    RUN_TEST(test_sequence_pleine);
    RUN_TEST(test_ajouter_refuse_hors_limites);
    RUN_TEST(test_rejouer_refus);
    RUN_TEST(test_rejeu_une_fois);
    RUN_TEST(test_pause_de_200_ms_sur_chaque_point);
    RUN_TEST(test_depart_deja_sur_le_premier_point);
    RUN_TEST(test_rejeu_en_boucle);
    RUN_TEST(test_arret_pendant_un_trajet);
    RUN_TEST(test_arret_pendant_une_pause);
    RUN_TEST(test_limites_relues_a_chaque_trajet);
    RUN_TEST(test_sequence_videe_pendant_le_rejeu);
    RUN_TEST(test_limites_nulles_en_route);
    RUN_TEST(test_sans_rejeu);
    RUN_TEST(test_pointeurs_nuls);
    return UNITY_END();
}
