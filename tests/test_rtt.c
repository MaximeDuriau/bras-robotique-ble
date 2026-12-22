/**
 * @file test_rtt.c
 * @brief Tests de firmware/ra4e2/app/rtt.c. Le test joue le rôle de la sonde J-Link.
 */
#include <stddef.h>
#include <string.h>

#include "console.h"
#include "rtt.h"
#include "unity.h"

void setUp(void)
{
    rtt_init();
}

void tearDown(void) {}

/* La sonde lit tout ce qui attend dans le tampon montant. */
static size_t sonde_lire(char *vers)
{
    rtt_tampon_t *t = &g_rtt.montant;
    size_t n = 0U;
    while (t->lecture != t->ecriture)
    {
        vers[n++] = t->donnees[t->lecture];
        t->lecture = (t->lecture + 1U) % t->taille;
    }
    vers[n] = '\0';
    return n;
}

static void sonde_ecrire(const char *texte)
{
    rtt_tampon_t *t = &g_rtt.descendant;
    for (; *texte != '\0'; texte++)
    {
        t->donnees[t->ecriture] = *texte;
        t->ecriture = (t->ecriture + 1U) % t->taille;
    }
}

/* Le bloc a la forme que la sonde attend. */
static void test_bloc(void)
{
    static const char attendu[16] = "SEGGER RTT";
    TEST_ASSERT_EQUAL_MEMORY(attendu, g_rtt.identifiant, sizeof attendu);
    TEST_ASSERT_EQUAL_INT32(1, g_rtt.nb_montants);
    TEST_ASSERT_EQUAL_INT32(1, g_rtt.nb_descendants);
    TEST_ASSERT_EQUAL_UINT32(RTT_TAILLE_MONTANT, g_rtt.montant.taille);
    TEST_ASSERT_EQUAL_UINT32(RTT_TAILLE_DESCENDANT, g_rtt.descendant.taille);
    TEST_ASSERT_EQUAL_UINT32(0U, g_rtt.montant.mode);
    TEST_ASSERT_EQUAL_UINT32(0U, g_rtt.descendant.mode);
    TEST_ASSERT_EQUAL_STRING("console", g_rtt.montant.nom);
    TEST_ASSERT_TRUE(g_rtt.montant.donnees != g_rtt.descendant.donnees);
    /* Champs collés : 16 octets, 2 entiers, puis nom, données, 4 entiers par tampon. */
    TEST_ASSERT_EQUAL_UINT(24U, offsetof(rtt_bloc_t, montant));
    TEST_ASSERT_EQUAL_UINT(2U * sizeof(void *), offsetof(rtt_tampon_t, taille));
    TEST_ASSERT_EQUAL_UINT((2U * sizeof(void *)) + 16U, sizeof(rtt_tampon_t));
}

/* Plusieurs tours complets du tampon, sans rien perdre ni mélanger. */
static void test_ecrire(void)
{
    static const char texte[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    char lu[RTT_TAILLE_MONTANT];
    for (unsigned i = 0U; i < 200U; i++)
    {
        TEST_ASSERT_TRUE(rtt_ecrire(texte, strlen(texte)));
        TEST_ASSERT_EQUAL_UINT(strlen(texte), sonde_lire(lu));
        TEST_ASSERT_EQUAL_STRING(texte, lu);
    }
    TEST_ASSERT_TRUE(rtt_ecrire(texte, 0U));
    TEST_ASSERT_EQUAL_UINT(0U, sonde_lire(lu));
}

/* Personne ne lit : ce qui ne tient pas est jeté en entier, le reste est gardé. */
static void test_plein(void)
{
    static char bloc[RTT_TAILLE_MONTANT];
    static char lu[RTT_TAILLE_MONTANT];
    memset(bloc, 'a', sizeof bloc);
    TEST_ASSERT_TRUE(rtt_ecrire("xyz", 3U));
    (void)sonde_lire(lu); /* pour ne pas partir de zéro */
    TEST_ASSERT_FALSE(rtt_ecrire(bloc, RTT_TAILLE_MONTANT));
    TEST_ASSERT_TRUE(rtt_ecrire(bloc, RTT_TAILLE_MONTANT - 1U));
    TEST_ASSERT_FALSE(rtt_ecrire("b", 1U));
    TEST_ASSERT_EQUAL_UINT(RTT_TAILLE_MONTANT - 1U, sonde_lire(lu));
    TEST_ASSERT_EQUAL_MEMORY(bloc, lu, RTT_TAILLE_MONTANT - 1U);
    TEST_ASSERT_TRUE(rtt_ecrire("b", 1U));
}

static void test_lire(void)
{
    char car = '#';
    TEST_ASSERT_FALSE(rtt_lire(&car));
    for (unsigned i = 0U; i < 50U; i++)
    {
        sonde_ecrire("stop\n");
        for (const char *p = "stop\n"; *p != '\0'; p++)
        {
            TEST_ASSERT_TRUE(rtt_lire(&car));
            TEST_ASSERT_EQUAL_CHAR(*p, car);
        }
        TEST_ASSERT_FALSE(rtt_lire(&car));
    }
}

/* Des indices fous écrits par le PC ne font jamais sortir du tampon. */
static void test_indices_fous(void)
{
    char car = '#';
    g_rtt.montant.lecture = RTT_TAILLE_MONTANT;
    TEST_ASSERT_FALSE(rtt_ecrire("a", 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, g_rtt.montant.ecriture);
    g_rtt.descendant.ecriture = RTT_TAILLE_DESCENDANT;
    TEST_ASSERT_FALSE(rtt_lire(&car));
    TEST_ASSERT_EQUAL_CHAR('#', car);
}

static void test_pointeurs_nuls(void)
{
    TEST_ASSERT_FALSE(rtt_ecrire(NULL, 1U));
    sonde_ecrire("a");
    TEST_ASSERT_FALSE(rtt_lire(NULL));
    TEST_ASSERT_EQUAL_UINT32(0U, g_rtt.descendant.lecture);
}

static void test_l_aide_tient(void)
{
    TEST_ASSERT_TRUE(rtt_ecrire(con_aide(), strlen(con_aide())));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bloc);
    RUN_TEST(test_ecrire);
    RUN_TEST(test_plein);
    RUN_TEST(test_lire);
    RUN_TEST(test_indices_fous);
    RUN_TEST(test_pointeurs_nuls);
    RUN_TEST(test_l_aide_tient);
    return UNITY_END();
}
