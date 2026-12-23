/**
 * @file test_stockage.c
 * @brief Tests de firmware/ra4e2/taches/stockage (EF-14), sur une fausse data flash qui peut perdre le courant.
 */
#include <string.h>

#include "crc16.h"
#include "stockage.h"
#include "unity.h"

#define TAILLE (STO_NB_BLOCS * STO_BLOC)
#define JAMAIS UINT32_MAX

static const butees_t butees = {{-1100, -900, -1600, -950, -1500}, {1100, 1500, 100, 950, 1500}};
static const msg_params_t A = {601U, 202U, 83U, 104U, 85U, 54U, 57U, 0U};
static const msg_params_t B = {300U, 500U, 40U, 260U, 70U, 45U, 30U, 0U};

/* --- Fausse data flash --------------------------------------------------------------------- */

static uint8_t flash[TAILLE];
static bool effacee[TAILLE]; /* écrire deux fois sans effacer est interdit */
static uint32_t operations;  /* effacements de bloc et écritures de 4 octets */
static uint32_t coupure;     /* le courant part à cette opération, à moitié faite */
static uint32_t panne;       /* cette opération, seule, échoue et le dit */
static uint32_t menteuse;    /* cette opération dit oui, mais un bit est faux ou rien n'est effacé */
static uint32_t boudeuse;    /* cette écriture est bonne, mais dit non */
static uint32_t pauses;
static uint32_t effacements[STO_NB_BLOCS];

static bool effacer(void *ctx, uint32_t bloc)
{
    TEST_ASSERT_EQUAL_PTR(flash, ctx);
    TEST_ASSERT_LESS_THAN_UINT32(STO_NB_BLOCS, bloc);
    const uint32_t op = operations++;
    if ((op > coupure) || (op == panne))
    {
        return false;
    }
    if (op == menteuse)
    {
        return true;
    }
    effacements[bloc]++;
    for (uint32_t i = 0U; i < STO_BLOC; i++)
    {
        const uint32_t a = (bloc * STO_BLOC) + i;
        if ((op == coupure) && ((i % 3U) != 0U))
        {
            continue; /* effacement partiel */
        }
        flash[a] = (uint8_t)((a * 37U) + 11U); /* zone effacée : contenu quelconque sur la RA4E2 */
        effacee[a] = true;
    }
    return op != coupure;
}

static bool ecrire(void *ctx, uint32_t adresse, const uint8_t *octets, uint32_t n)
{
    TEST_ASSERT_EQUAL_PTR(flash, ctx);
    TEST_ASSERT_EQUAL_UINT32(0U, adresse % 4U);
    TEST_ASSERT_EQUAL_UINT32(0U, n % 4U);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(TAILLE, adresse + n);
    for (uint32_t i = 0U; i < n; i += 4U)
    {
        const uint32_t op = operations++;
        if ((op > coupure) || (op == panne))
        {
            return false;
        }
        for (uint32_t j = 0U; j < 4U; j++)
        {
            const uint32_t a = adresse + i + j;
            TEST_ASSERT_TRUE_MESSAGE(effacee[a], "écrit sans effacer");
            effacee[a] = false;
            if ((op != coupure) || (j < 2U))
            {
                flash[a] = octets[i + j];
            }
        }
        if (op == menteuse)
        {
            flash[adresse + i] ^= 0x10U;
        }
        if ((op == coupure) || (op == boudeuse))
        {
            return false;
        }
    }
    return true;
}

static void lire(void *ctx, uint32_t adresse, uint8_t *octets, uint32_t n)
{
    TEST_ASSERT_EQUAL_PTR(flash, ctx);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(TAILLE, adresse + n);
    memcpy(octets, &flash[adresse], n);
}

static void une_pause(void *ctx)
{
    TEST_ASSERT_EQUAL_PTR(flash, ctx);
    pauses++;
}

/* --- Outils -------------------------------------------------------------------------------- */

static const sto_memoire_t MEMOIRE = {flash, effacer, ecrire, lire, une_pause};
static sto_t sto;
static seq_banque_t banque;

static void remise_sous_tension(void)
{
    coupure = JAMAIS;
    panne = JAMAIS;
    menteuse = JAMAIS;
    boudeuse = JAMAIS;
    operations = 0U;
    pauses = 0U;
    memset(&sto, 0xEE, sizeof sto);
    sto_init(&sto, &MEMOIRE);
    memset(&banque, 0xEE, sizeof banque);
}

void setUp(void)
{
    memset(flash, 0xFF, sizeof flash);
    memset(effacee, 1, sizeof effacee);
    memset(effacements, 0, sizeof effacements);
    remise_sous_tension();
}

void tearDown(void) {}

/* n points tous différents ; `graine` distingue deux séquences. */
static sequence_t modele(uint8_t n, int16_t graine)
{
    sequence_t s;
    memset(&s, 0, sizeof s);
    s.n = n;
    for (uint8_t i = 0U; i < n; i++)
    {
        for (uint8_t j = 0U; j < SEQ_NB_ARTICULATIONS; j++)
        {
            s.points[i].angles[j] = (int16_t)((graine + (i * 7) + j) * ((j == 2U) ? -1 : 1));
        }
        s.points[i].pince = (int16_t)(graine + (i * 20));
    }
    return s;
}

static void verifier_sequence(uint8_t numero, const sequence_t *attendue)
{
    TEST_ASSERT_EQUAL(STO_GARDEE, sto_lire_sequence(&sto, numero, &butees, &banque));
    const sequence_t *lue = &banque.sequences[numero];
    TEST_ASSERT_EQUAL_UINT8(attendue->n, lue->n);
    TEST_ASSERT_EQUAL_INT(0, memcmp(attendue->points, lue->points, attendue->n * sizeof(seq_point_t)));
    TEST_ASSERT_EQUAL_UINT8(attendue->n, sto.fiches[numero + 1U].points);
}

static void verifier_params(const msg_params_t *attendus)
{
    msg_params_t lus;
    memset(&lus, 0, sizeof lus);
    TEST_ASSERT_EQUAL(STO_GARDEE, sto_lire_params(&sto, &lus));
    TEST_ASSERT_EQUAL_MEMORY(attendus, &lus, sizeof lus);
}

/* --- Tests --------------------------------------------------------------------------------- */

static void test_rien_au_premier_demarrage(void)
{
    msg_params_t p = B;
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_params(&sto, &p));
    TEST_ASSERT_EQUAL_MEMORY(&B, &p, sizeof p); /* valeurs par défaut gardées */
    for (uint8_t i = 0U; i < SEQ_NB_SEQUENCES; i++)
    {
        TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, i, &butees, &banque));
        TEST_ASSERT_EQUAL_UINT8(0U, banque.sequences[i].n);
    }
    memset(flash, 0, sizeof flash); /* mémoire à 0 : pas une sauvegarde non plus */
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_params(&sto, &p));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 0U, &butees, &banque));
}

/* Tout plein : rien ne se chevauche, et tout survit à l'extinction. */
static void test_tout_garder(void)
{
    sequence_t s[SEQ_NB_SEQUENCES];
    for (uint8_t tour = 0U; tour < 3U; tour++) /* les deux copies servent */
    {
        TEST_ASSERT_TRUE(sto_ecrire_params(&sto, (tour == 1U) ? &B : &A));
        for (uint8_t i = 0U; i < SEQ_NB_SEQUENCES; i++)
        {
            s[i] = modele(SEQ_NB_POINTS, (int16_t)(1 + (100 * i) + (10 * tour)));
            TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, i, &s[i]));
            TEST_ASSERT_EQUAL_UINT32(tour + 1U, sto.fiches[i + 1U].numero);
            TEST_ASSERT_EQUAL_UINT8(SEQ_NB_POINTS, sto.fiches[i + 1U].points);
        }
        remise_sous_tension();
        verifier_params((tour == 1U) ? &B : &A);
        TEST_ASSERT_EQUAL_UINT32(tour + 1U, sto.fiches[0].numero);
        for (uint8_t i = 0U; i < SEQ_NB_SEQUENCES; i++)
        {
            verifier_sequence(i, &s[i]);
            TEST_ASSERT_EQUAL_UINT32(tour + 1U, sto.fiches[i + 1U].numero);
        }
    }
}

static void test_chaque_longueur(void)
{
    for (uint8_t n = 0U; n <= SEQ_NB_POINTS; n++)
    {
        const sequence_t s = modele(n, (int16_t)(n + 3));
        TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 1U, &s));
        verifier_sequence(1U, &s);
    }
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 0U, &butees, &banque));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 2U, &butees, &banque));
}

/*
 * Coupure à chaque opération : au redémarrage, l'ancienne version ou la nouvelle, jamais un mélange.
 * Seule la dernière opération peut déjà donner la nouvelle : elle porte la fin du CRC.
 */
static void test_coupure_a_chaque_instant(void)
{
    const sequence_t ancienne = modele(20U, 5);
    const sequence_t nouvelle = modele(SEQ_NB_POINTS, 205);
    bool finie = false;
    uint32_t essais = 0U;
    for (uint32_t c = 0U; !finie; c++)
    {
        setUp();
        TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
        TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 2U, &nouvelle));
        TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 2U, &ancienne));
        operations = 0U;
        coupure = c;
        finie = sto_ecrire_sequence(&sto, 2U, &nouvelle);
        remise_sous_tension();
        verifier_sequence(2U, (finie || (c == 106U)) ? &nouvelle : &ancienne);
        verifier_params(&A);
        TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 2U, &nouvelle)); /* et on peut recommencer */
        verifier_sequence(2U, &nouvelle);
        essais++;
    }
    TEST_ASSERT_EQUAL_UINT32(7U + 100U + 1U, essais); /* 7 blocs, 398 octets par 4, et une réussite */
}

static void test_coupure_pendant_les_params(void)
{
    bool finie = false;
    for (uint32_t c = 0U; !finie; c++)
    {
        setUp();
        TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
        operations = 0U;
        coupure = c;
        finie = sto_ecrire_params(&sto, &B);
        remise_sous_tension();
        verifier_params((finie || (c == 7U)) ? &B : &A); /* 1 effacement et 7 écritures */
    }
}

/* Panne sans coupure : annoncée, et la sauvegarde précédente reste utilisée. */
static void test_pannes(void)
{
    for (uint32_t p = 0U; p < 8U; p++) /* 1 effacement, 7 écritures */
    {
        setUp();
        TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
        operations = 0U;
        panne = p;
        TEST_ASSERT_FALSE(sto_ecrire_params(&sto, &B));
        TEST_ASSERT_EQUAL_UINT32(1U, sto.fiches[0].numero);
        verifier_params(&A);
        operations = 0U;
        panne = JAMAIS;
        menteuse = (p == 0U) ? 1U : p; /* la mémoire dit oui, la relecture dit non */
        TEST_ASSERT_FALSE(sto_ecrire_params(&sto, &B));
        verifier_params(&A);
    }
    /* Le pilote annonce un échec sur la dernière écriture : jamais transformé en succès. */
    menteuse = JAMAIS;
    operations = 0U;
    boudeuse = 7U;
    TEST_ASSERT_FALSE(sto_ecrire_params(&sto, &B));
}

/* Un seul bit faux, n'importe où dans la dernière copie : on reprend la précédente. */
static void test_chaque_bit_est_protege(void)
{
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A)); /* bloc 0 */
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &B)); /* bloc 1 */
    for (uint32_t bit = 0U; bit < (26U * 8U); bit++)
    {
        flash[STO_BLOC + (bit / 8U)] ^= (uint8_t)(1U << (bit % 8U));
        verifier_params(&A);
        flash[STO_BLOC + (bit / 8U)] ^= (uint8_t)(1U << (bit % 8U));
    }
    verifier_params(&B);
}

/* Le CRC de quelqu'un d'autre ne suffit pas : type, version et longueur comptent. */
static void test_entete(void)
{
    const uint8_t octets[] = {0U, 1U, 2U, 3U, 8U, 9U};
    for (size_t i = 0U; i < sizeof octets; i++)
    {
        setUp();
        TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
        flash[octets[i]]++;
        /* CRC refait, à la place prévue par la longueur annoncée. */
        const uint32_t n = 12U + flash[8] + ((uint32_t)flash[9] << 8);
        const uint16_t crc = crc16_compute(flash, n);
        flash[n] = (uint8_t)(crc & 0xFFU);
        flash[n + 1U] = (uint8_t)(crc >> 8);
        msg_params_t p = B;
        TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_params(&sto, &p));
        TEST_ASSERT_EQUAL_MEMORY(&B, &p, sizeof p);
    }
}

/* Longueurs absurdes d'une séquence : refusées sans lire hors de l'image. */
static void test_longueurs_absurdes(void)
{
    const uint16_t longueurs[] = {1U, 11U, 385U, 396U, 0xFFFCU, 0xFFFFU};
    const sequence_t s = modele(3U, 1);
    for (size_t i = 0U; i < (sizeof longueurs / sizeof longueurs[0]); i++)
    {
        TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 3U, &s));
        for (uint32_t copie = 0U; copie < 2U; copie++)
        {
            uint8_t *o = &flash[(2U + ((6U + copie) * STO_BLOCS_SEQUENCE)) * STO_BLOC];
            o[8] = (uint8_t)(longueurs[i] & 0xFFU);
            o[9] = (uint8_t)(longueurs[i] >> 8);
            if (longueurs[i] < 400U)
            {
                const uint16_t crc = crc16_compute(o, 12U + longueurs[i]);
                o[12U + longueurs[i]] = (uint8_t)(crc & 0xFFU);
                o[13U + longueurs[i]] = (uint8_t)(crc >> 8);
            }
        }
        TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 3U, &butees, &banque));
    }
}

/* Butées resserrées depuis : la séquence entière est ignorée, pas seulement le mauvais point. */
static void test_contenu_hors_limites(void)
{
    const sequence_t s = modele(4U, 100);
    TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 0U, &s));
    butees_t serrees = butees;
    serrees.max[0] = 115; /* les points 0 à 2 y sont, pas le 3 */
    TEST_ASSERT_EQUAL(STO_REFUSEE, sto_lire_sequence(&sto, 0U, &serrees, &banque));
    TEST_ASSERT_EQUAL_UINT8(0U, banque.sequences[0].n);
    TEST_ASSERT_EQUAL(STO_REFUSEE, sto.fiches[1].etat);

    msg_params_t mauvais = A;
    mauvais.v_max_articulaire = 0U;
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &mauvais));
    msg_params_t p = B;
    TEST_ASSERT_EQUAL(STO_REFUSEE, sto_lire_params(&sto, &p));
    TEST_ASSERT_EQUAL_MEMORY(&B, &p, sizeof p);
}

/* Les deux copies s'usent autant, et une pause suit chaque opération longue. */
static void test_usure_et_pauses(void)
{
    for (uint32_t i = 0U; i < 10U; i++)
    {
        TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
    }
    TEST_ASSERT_EQUAL_UINT32(5U, effacements[0]);
    TEST_ASSERT_EQUAL_UINT32(5U, effacements[1]);
    TEST_ASSERT_EQUAL_UINT32(20U, pauses);
    sto_memoire_t sans = MEMOIRE;
    sans.pause = NULL;
    sto_init(&sto, &sans);
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &B));
}

static void test_effacer(void)
{
    const sequence_t s = modele(6U, 9);
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
    TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 3U, &s));
    TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 3U, &s));
    pauses = 0U;
    TEST_ASSERT_TRUE(sto_effacer(&sto));
    TEST_ASSERT_EQUAL_UINT32(STO_NB_BLOCS, pauses);
    TEST_ASSERT_EQUAL(STO_VIDE, sto.fiches[0].etat);
    TEST_ASSERT_EQUAL(STO_VIDE, sto.fiches[4].etat);
    msg_params_t p;
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_params(&sto, &p));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 3U, &butees, &banque));

    /* Un bloc refuse : c'est dit, et l'affichage montre ce qui reste. */
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A));
    TEST_ASSERT_TRUE(sto_ecrire_sequence(&sto, 3U, &s));
    operations = 0U;
    panne = 0U;
    TEST_ASSERT_FALSE(sto_effacer(&sto));
    TEST_ASSERT_EQUAL(STO_GARDEE, sto.fiches[0].etat);
    TEST_ASSERT_EQUAL(STO_VIDE, sto.fiches[4].etat);
    operations = 0U;
    panne = 60U; /* un bloc inutilisé : signalé quand même */
    TEST_ASSERT_FALSE(sto_effacer(&sto));
    TEST_ASSERT_EQUAL(STO_VIDE, sto.fiches[0].etat);

    /* Un effacement annoncé réussi, mais pas fait : vu à la relecture. */
    panne = JAMAIS;
    TEST_ASSERT_TRUE(sto_ecrire_params(&sto, &A)); /* copie 0 : bloc 0 */
    operations = 0U;
    menteuse = 0U;
    TEST_ASSERT_FALSE(sto_effacer(&sto));
    TEST_ASSERT_EQUAL(STO_GARDEE, sto.fiches[0].etat);
}

/* De la commande au résultat, comme dans app.c. */
static void test_executer(void)
{
    static disp_preparation_t prep;
    memset(&prep, 0, sizeof prep);
    prep.commande.type = MSG_SAVE_PARAMS;
    prep.params = B;
    prep.statut = STATUT_REFUSE_ETAT;
    prep.utile = true;
    sto_executer(&sto, &prep); /* refusée : rien n'est écrit */
    TEST_ASSERT_EQUAL(STATUT_REFUSE_ETAT, prep.statut);
    prep.utile = false;
    prep.a_ecrire = true;
    sto_executer(&sto, &prep);
    TEST_ASSERT_EQUAL_UINT32(0U, operations);

    prep.utile = true;
    sto_executer(&sto, &prep);
    TEST_ASSERT_EQUAL(STATUT_OK, prep.statut);
    verifier_params(&B);

    prep.commande.type = MSG_SEQUENCE;
    prep.commande.u.sequence.action = DISP_SEQ_SAUVER;
    prep.commande.u.sequence.numero = 2U;
    prep.sequence = modele(5U, 50);
    sto_executer(&sto, &prep);
    TEST_ASSERT_EQUAL(STATUT_OK, prep.statut);
    verifier_sequence(2U, &prep.sequence);

    panne = operations;
    sto_executer(&sto, &prep);
    TEST_ASSERT_EQUAL(STATUT_ERREUR_INTERNE, prep.statut);
}

static void test_arguments(void)
{
    msg_params_t p = A;
    sequence_t s = modele(1U, 1);
    sto_init(NULL, &MEMOIRE);
    sto_init(&sto, NULL);
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_params(NULL, &p));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_params(&sto, NULL));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(NULL, 0U, &butees, &banque));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 0U, NULL, &banque));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 0U, &butees, NULL));
    TEST_ASSERT_EQUAL(STO_VIDE, sto_lire_sequence(&sto, 4U, &butees, &banque));
    TEST_ASSERT_FALSE(sto_ecrire_params(NULL, &p));
    TEST_ASSERT_FALSE(sto_ecrire_params(&sto, NULL));
    TEST_ASSERT_FALSE(sto_ecrire_sequence(NULL, 0U, &s));
    TEST_ASSERT_FALSE(sto_ecrire_sequence(&sto, 0U, NULL));
    TEST_ASSERT_FALSE(sto_ecrire_sequence(&sto, 4U, &s));
    s.n = SEQ_NB_POINTS + 1U;
    TEST_ASSERT_FALSE(sto_ecrire_sequence(&sto, 0U, &s));
    TEST_ASSERT_FALSE(sto_effacer(NULL));
    sto_executer(NULL, NULL);
    sto_executer(&sto, NULL);
    TEST_ASSERT_EQUAL_UINT32(0U, operations);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rien_au_premier_demarrage);
    RUN_TEST(test_tout_garder);
    RUN_TEST(test_chaque_longueur);
    RUN_TEST(test_coupure_a_chaque_instant);
    RUN_TEST(test_coupure_pendant_les_params);
    RUN_TEST(test_pannes);
    RUN_TEST(test_chaque_bit_est_protege);
    RUN_TEST(test_entete);
    RUN_TEST(test_longueurs_absurdes);
    RUN_TEST(test_contenu_hors_limites);
    RUN_TEST(test_usure_et_pauses);
    RUN_TEST(test_effacer);
    RUN_TEST(test_executer);
    RUN_TEST(test_arguments);
    return UNITY_END();
}
