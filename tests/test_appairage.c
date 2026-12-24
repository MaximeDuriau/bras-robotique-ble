/**
 * @file test_appairage.c
 * @brief Tests de firmware/wb09ke/passerelle/appairage et appui, et des textes de l'appairage.
 */
#include <string.h>

#include "affichage.h"
#include "appairage.h"
#include "appui.h"
#include "unity.h"

static appairage_t a;
static appui_t b;
static uint32_t t;

void setUp(void)
{
    memset(&a, 0xFF, sizeof a);
    apr_init(&a);
    memset(&b, 0, sizeof b);
    t = UINT32_MAX - 5000U; /* l'horloge reboucle pendant les tests */
}

void tearDown(void)
{
}

static void attendre_nouvelle(apr_nouvelle_t n)
{
    TEST_ASSERT_EQUAL(n, apr_nouvelle(&a));
}

/* Avance d'une ms à la fois. @return nombre de déconnexions demandées. */
static unsigned passer(uint32_t ms)
{
    unsigned n = 0U;
    for (uint32_t i = 0U; i < ms; i++)
    {
        t++;
        n += apr_cycle(&a, t) ? 1U : 0U;
    }
    return n;
}

static void test_au_depart_tout_est_refuse(void)
{
    TEST_ASSERT_FALSE(apr_demande(&a, t)); /* personne de connecté */
    attendre_nouvelle(APR_RIEN);
    apr_connexion(&a, true, t);
    TEST_ASSERT_FALSE(apr_demande(&a, t));
    TEST_ASSERT_FALSE(a.en_cours);
    attendre_nouvelle(APR_REFUSEE);
    attendre_nouvelle(APR_RIEN);
    TEST_ASSERT_FALSE(apr_tirer(&a, 123456U)); /* pas de code sans demande acceptée */
    attendre_nouvelle(APR_RIEN);
}

static void test_appairage_complet(void)
{
    apr_ouvrir(&a, t);
    TEST_ASSERT_TRUE(a.fenetre);
    attendre_nouvelle(APR_OUVERTE);
    passer(5000U);
    apr_connexion(&a, true, t);
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_TRUE(a.en_cours);
    TEST_ASSERT_TRUE(apr_tirer(&a, 7001234U));
    TEST_ASSERT_EQUAL_UINT32(1234U, a.code);
    attendre_nouvelle(APR_CODE);
    TEST_ASSERT_FALSE(a.securise); /* pas avant que la pile le dise */
    apr_fin(&a, true, t);
    TEST_ASSERT_FALSE(a.en_cours);
    TEST_ASSERT_FALSE(a.fenetre); /* un seul appareil par appui long */
    TEST_ASSERT_EQUAL_UINT32(0U, a.code);
    attendre_nouvelle(APR_REUSSIE);
    apr_securiser(&a);
    TEST_ASSERT_TRUE(a.securise);
    TEST_ASSERT_EQUAL_UINT(0U, passer(60000U)); /* jamais déconnecté, rien à dire */
    attendre_nouvelle(APR_RIEN);
    TEST_ASSERT_FALSE(apr_demande(&a, t)); /* même pour un appareil connu */
    attendre_nouvelle(APR_REFUSEE);
}

static void test_duree_de_la_fenetre(void)
{
    apr_ouvrir(&a, t);
    attendre_nouvelle(APR_OUVERTE);
    passer(APR_FENETRE_MS - 1U);
    TEST_ASSERT_TRUE(a.fenetre);
    attendre_nouvelle(APR_RIEN);
    passer(1U);
    TEST_ASSERT_FALSE(a.fenetre);
    attendre_nouvelle(APR_EXPIREE);
    passer(APR_FENETRE_MS);
    attendre_nouvelle(APR_RIEN); /* annoncé une seule fois */
}

/* La demande peut arriver avant le apr_cycle() qui referme la fenêtre. */
static void test_demande_a_la_limite(void)
{
    apr_connexion(&a, true, t);
    apr_ouvrir(&a, t);
    TEST_ASSERT_TRUE(apr_demande(&a, t + APR_FENETRE_MS - 1U));
    apr_fin(&a, false, t);
    TEST_ASSERT_FALSE(apr_demande(&a, t + APR_FENETRE_MS));
}

static void test_un_deuxieme_appui_prolonge(void)
{
    apr_ouvrir(&a, t);
    passer(20000U);
    apr_ouvrir(&a, t);
    passer(APR_FENETRE_MS - 1U);
    TEST_ASSERT_TRUE(a.fenetre);
    passer(1U);
    TEST_ASSERT_FALSE(a.fenetre);
}

/* Taper le code peut durer plus que la fenêtre : seul le début compte. */
static void test_la_fenetre_se_ferme_pendant_la_saisie(void)
{
    apr_connexion(&a, true, t);
    apr_ouvrir(&a, t);
    attendre_nouvelle(APR_OUVERTE);
    passer(APR_FENETRE_MS - 10U);
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_EQUAL_UINT(0U, passer(25000U));
    TEST_ASSERT_FALSE(a.fenetre);
    attendre_nouvelle(APR_RIEN);
    apr_fin(&a, false, t);
    attendre_nouvelle(APR_ECHOUEE);
    TEST_ASSERT_FALSE(apr_demande(&a, t));
    attendre_nouvelle(APR_REFUSEE);
    TEST_ASSERT_EQUAL_UINT(0U, passer(APR_SURSIS_MS - 1U)); /* le sursis repart de l'échec */
    TEST_ASSERT_EQUAL_UINT(1U, passer(1U));
}

static void test_mauvais_code_puis_nouvel_essai(void)
{
    apr_connexion(&a, true, t);
    apr_ouvrir(&a, t);
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_TRUE(apr_tirer(&a, 111111U));
    apr_fin(&a, false, t);
    TEST_ASSERT_TRUE(a.fenetre);
    TEST_ASSERT_EQUAL_UINT32(0U, a.code);
    TEST_ASSERT_FALSE(apr_tirer(&a, 111111U)); /* l'ancien essai est fini */
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_TRUE(apr_tirer(&a, 222222U));
    TEST_ASSERT_EQUAL_UINT32(222222U, a.code);
    attendre_nouvelle(APR_OUVERTE);
    attendre_nouvelle(APR_CODE);
    attendre_nouvelle(APR_ECHOUEE);
    attendre_nouvelle(APR_CODE);
    attendre_nouvelle(APR_RIEN);
}

static void test_client_parti_pendant_l_appairage(void)
{
    apr_connexion(&a, true, t);
    apr_ouvrir(&a, t);
    attendre_nouvelle(APR_OUVERTE);
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_TRUE(apr_tirer(&a, 5U));
    attendre_nouvelle(APR_CODE);
    apr_connexion(&a, false, t);
    TEST_ASSERT_FALSE(a.en_cours);
    TEST_ASSERT_EQUAL_UINT32(0U, a.code);
    attendre_nouvelle(APR_ECHOUEE);
    apr_fin(&a, false, t); /* la pile l'annonce aussi : pas deux fois */
    attendre_nouvelle(APR_RIEN);
}

/* La sécurité appartient à une connexion, pas à la carte. */
static void test_securise_oublie_a_la_deconnexion(void)
{
    apr_securiser(&a);
    TEST_ASSERT_FALSE(a.securise); /* personne */
    apr_connexion(&a, true, t);
    apr_securiser(&a);
    apr_connexion(&a, false, t);
    TEST_ASSERT_FALSE(a.securise);
    apr_connexion(&a, true, t);
    TEST_ASSERT_FALSE(a.securise);
}

static void test_client_non_autorise_deconnecte(void)
{
    TEST_ASSERT_EQUAL_UINT(0U, passer(APR_SURSIS_MS * 2U)); /* personne à déconnecter */
    apr_connexion(&a, true, t);
    TEST_ASSERT_EQUAL_UINT(0U, passer(APR_SURSIS_MS - 1U));
    attendre_nouvelle(APR_RIEN);
    TEST_ASSERT_EQUAL_UINT(1U, passer(1U));
    attendre_nouvelle(APR_EXPULSE);
    TEST_ASSERT_EQUAL_UINT(0U, passer(APR_SURSIS_MS * 2U)); /* demandé une seule fois */
    apr_connexion(&a, false, t);
    apr_connexion(&a, true, t);
    TEST_ASSERT_EQUAL_UINT(1U, passer(APR_SURSIS_MS)); /* le suivant aussi */
}

static void test_pas_deconnecte_pendant_la_fenetre(void)
{
    apr_connexion(&a, true, t);
    passer(5000U);
    apr_ouvrir(&a, t);
    TEST_ASSERT_EQUAL_UINT(0U, passer(APR_FENETRE_MS + APR_SURSIS_MS - 1U));
    TEST_ASSERT_EQUAL_UINT(1U, passer(1U));
}

static void test_fermer(void)
{
    apr_ouvrir(&a, t);
    attendre_nouvelle(APR_OUVERTE);
    apr_fermer(&a, t);
    TEST_ASSERT_FALSE(a.fenetre);
    attendre_nouvelle(APR_RIEN);
    apr_connexion(&a, true, t);
    TEST_ASSERT_FALSE(apr_demande(&a, t)); /* fermée avant ses 30 s : fermée quand même */
    passer(APR_SURSIS_MS - 1U);
    apr_fermer(&a, t); /* déjà fermée : ne redonne pas de sursis */
    TEST_ASSERT_EQUAL_UINT(1U, passer(1U));
}

static void test_cle_perdue(void)
{
    apr_cle_perdue(&a);
    attendre_nouvelle(APR_RIEN);
    apr_connexion(&a, true, t);
    apr_cle_perdue(&a);
    attendre_nouvelle(APR_CLE_PERDUE);
    TEST_ASSERT_FALSE(a.securise);
}

static void test_tirage(void)
{
    apr_connexion(&a, true, t);
    apr_ouvrir(&a, t);
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_TRUE(apr_tirer(&a, 0U));
    TEST_ASSERT_EQUAL_UINT32(0U, a.code);
    TEST_ASSERT_TRUE(apr_tirer(&a, 999999U));
    TEST_ASSERT_EQUAL_UINT32(999999U, a.code);
    TEST_ASSERT_TRUE(apr_tirer(&a, 1000000U));
    TEST_ASSERT_EQUAL_UINT32(0U, a.code);
    TEST_ASSERT_TRUE(apr_tirer(&a, 4293999999U));
    TEST_ASSERT_EQUAL_UINT32(999999U, a.code);
    TEST_ASSERT_FALSE(apr_tirer(&a, 4294000000U));
    TEST_ASSERT_FALSE(apr_tirer(&a, UINT32_MAX));
    TEST_ASSERT_EQUAL_UINT32(999999U, a.code);
}

/* File pleine : la dernière nouvelle est toujours gardée. */
static void test_file_pleine(void)
{
    apr_ouvrir(&a, t);
    apr_connexion(&a, true, t);
    for (unsigned i = 0U; i < APR_FILE_MAX; i++)
    {
        apr_cle_perdue(&a);
    }
    TEST_ASSERT_TRUE(apr_demande(&a, t));
    TEST_ASSERT_TRUE(apr_tirer(&a, 42U));
    for (unsigned i = 0U; i < (APR_FILE_MAX - 1U); i++)
    {
        attendre_nouvelle(APR_CLE_PERDUE);
    }
    attendre_nouvelle(APR_CODE);
    attendre_nouvelle(APR_RIEN);
}

static void test_pointeurs_nuls(void)
{
    apr_init(NULL);
    apr_ouvrir(NULL, t);
    apr_fermer(NULL, t);
    apr_connexion(NULL, true, t);
    TEST_ASSERT_FALSE(apr_demande(NULL, t));
    TEST_ASSERT_FALSE(apr_tirer(NULL, 1U));
    apr_fin(NULL, true, t);
    apr_cle_perdue(NULL);
    apr_securiser(NULL);
    TEST_ASSERT_FALSE(apr_cycle(NULL, t));
    TEST_ASSERT_EQUAL(APR_RIEN, apr_nouvelle(NULL));
    TEST_ASSERT_EQUAL(APU_RIEN, apu_cycle(NULL, true, t));
}

static void test_textes(void)
{
    char ligne[AFF_LIGNE_MAX];
    aff_appairage(ligne, sizeof ligne, APR_CODE, 1234U);
    TEST_ASSERT_EQUAL_STRING("\r\n    CODE À TAPER : 001 234\r\n\r\n", ligne);
    aff_appairage(ligne, sizeof ligne, APR_CODE, 999999U);
    TEST_ASSERT_NOT_NULL(strstr(ligne, ": 999 999\r\n"));
    static const struct
    {
        apr_nouvelle_t n;
        const char *texte;
    } CAS[] = {{APR_OUVERTE, "ouvert"},        {APR_EXPIREE, "fermé"},     {APR_REFUSEE, "refusé"},
               {APR_REUSSIE, "réussi"},        {APR_ECHOUEE, "échoué"},    {APR_CLE_PERDUE, "plus autorisé"},
               {APR_EXPULSE, "non autorisé, déconnecté"}, {APR_RIEN, "?"}, {(apr_nouvelle_t)(APR_EXPULSE + 1), "?"}};
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        aff_appairage(ligne, sizeof ligne, CAS[i].n, 123456U);
        TEST_ASSERT_EQUAL_STRING_LEN("Appairage : ", ligne, 12U);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(ligne, CAS[i].texte), ligne);
        TEST_ASSERT_NULL(strstr(ligne, "123")); /* le code n'apparaît que quand il faut */
        TEST_ASSERT_EQUAL_STRING("\r\n", &ligne[strlen(ligne) - 2U]);
    }
    memset(ligne, 0x55, sizeof ligne);
    aff_appairage(ligne, 5U, APR_REUSSIE, 0U);
    TEST_ASSERT_EQUAL_STRING("Appa", ligne);
    TEST_ASSERT_EQUAL_HEX8(0x55, ligne[5]);
    aff_appairage(ligne, 0U, APR_REUSSIE, 0U);
    TEST_ASSERT_EQUAL_STRING("Appa", ligne);
    aff_appairage(NULL, sizeof ligne, APR_REUSSIE, 0U);
}

/* --- Appuis sur le bouton --- */

static unsigned n_court;
static unsigned n_long;
static unsigned n_tres_long;

static void tenir(bool lu, uint32_t ms)
{
    for (uint32_t i = 0U; i < ms; i++)
    {
        const apu_type_t r = apu_cycle(&b, lu, t);
        n_court += (r == APU_COURT) ? 1U : 0U;
        n_long += (r == APU_LONG) ? 1U : 0U;
        n_tres_long += (r == APU_TRES_LONG) ? 1U : 0U;
        t++;
    }
}

static void verifier_appuis(unsigned court, unsigned lng, unsigned tres_long)
{
    TEST_ASSERT_EQUAL_UINT(court, n_court);
    TEST_ASSERT_EQUAL_UINT(lng, n_long);
    TEST_ASSERT_EQUAL_UINT(tres_long, n_tres_long);
}

static void test_appui_court(void)
{
    n_court = n_long = n_tres_long = 0U;
    tenir(false, 100U);
    tenir(true, 200U);
    verifier_appuis(0U, 0U, 0U); /* pas avant de relâcher : l'appui peut devenir long */
    tenir(false, APU_REBOND_MS);
    verifier_appuis(0U, 0U, 0U);
    tenir(false, 1U);
    verifier_appuis(1U, 0U, 0U);
    tenir(false, 20000U);
    verifier_appuis(1U, 0U, 0U);
}

static void test_rebonds(void)
{
    n_court = n_long = n_tres_long = 0U;
    for (unsigned i = 0U; i < 50U; i++)
    {
        tenir(true, APU_REBOND_MS - 1U);
        tenir(false, 3U);
    }
    tenir(false, 100U);
    verifier_appuis(0U, 0U, 0U);
    tenir(true, 100U);
    tenir(false, APU_REBOND_MS - 1U); /* mauvais contact pendant l'appui */
    tenir(true, 100U);
    tenir(false, 100U);
    verifier_appuis(1U, 0U, 0U);
}

static void test_appui_long(void)
{
    n_court = n_long = n_tres_long = 0U;
    tenir(true, APU_LONG_MS);
    verifier_appuis(0U, 0U, 0U);
    tenir(true, 1U);
    verifier_appuis(0U, 1U, 0U);
    tenir(true, APU_TRES_LONG_MS - APU_LONG_MS - 1U);
    verifier_appuis(0U, 1U, 0U);
    tenir(false, 100U);
    verifier_appuis(0U, 1U, 0U); /* la pince ne bouge pas */
    tenir(true, 100U);
    tenir(false, 100U);
    verifier_appuis(1U, 1U, 0U); /* l'appui suivant est normal */
}

static void test_appui_tres_long(void)
{
    n_court = n_long = n_tres_long = 0U;
    tenir(true, APU_TRES_LONG_MS);
    verifier_appuis(0U, 1U, 0U);
    tenir(true, 1U);
    verifier_appuis(0U, 1U, 1U);
    tenir(true, 60000U);
    tenir(false, 100U);
    verifier_appuis(0U, 1U, 1U);
}

/* Relâché juste avant 2 s : le délai anti-rebond ne doit pas en faire un appui long. */
static void test_relache_juste_avant(void)
{
    n_court = n_long = n_tres_long = 0U;
    tenir(true, APU_LONG_MS - 5U);
    tenir(false, 100U);
    verifier_appuis(1U, 0U, 0U);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_au_depart_tout_est_refuse);
    RUN_TEST(test_appairage_complet);
    RUN_TEST(test_duree_de_la_fenetre);
    RUN_TEST(test_demande_a_la_limite);
    RUN_TEST(test_un_deuxieme_appui_prolonge);
    RUN_TEST(test_la_fenetre_se_ferme_pendant_la_saisie);
    RUN_TEST(test_mauvais_code_puis_nouvel_essai);
    RUN_TEST(test_client_parti_pendant_l_appairage);
    RUN_TEST(test_securise_oublie_a_la_deconnexion);
    RUN_TEST(test_client_non_autorise_deconnecte);
    RUN_TEST(test_pas_deconnecte_pendant_la_fenetre);
    RUN_TEST(test_fermer);
    RUN_TEST(test_cle_perdue);
    RUN_TEST(test_tirage);
    RUN_TEST(test_file_pleine);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_textes);
    RUN_TEST(test_appui_court);
    RUN_TEST(test_rebonds);
    RUN_TEST(test_appui_long);
    RUN_TEST(test_appui_tres_long);
    RUN_TEST(test_relache_juste_avant);
    return UNITY_END();
}
