/**
 * @file tirage.c
 * @brief Remplace libFuzzer là où il n'existe pas (GCC, Windows) : rejoue des fichiers, tire des entrées au hasard.
 *
 *   fuzz_x fichier...             rejoue ces entrées
 *   fuzz_x -tirages=N -graine=G   N entrées au hasard, toujours les mêmes pour une graine donnée
 *
 * Sans mesure de couverture, le hasard explore moins bien que libFuzzer. En cas d'échec, l'entrée fautive est
 * écrite dans « echec-<graine> », à rejouer.
 */
#include <signal.h>
#include <string.h>

#include "fuzz.h"

#define TAILLE_MAX 1024U

static uint8_t entree[TAILLE_MAX];
static size_t taille;
static uint32_t graine = 1U;
static uint32_t alea;

static uint32_t hasard(void)
{
    alea ^= alea << 13;
    alea ^= alea >> 17;
    alea ^= alea << 5;
    return alea;
}

static void garder(int signal_recu)
{
    char nom[40];
    (void)snprintf(nom, sizeof nom, "echec-%lu", (unsigned long)graine);
    FILE *f = fopen(nom, "wb");
    if (f != NULL)
    {
        (void)fwrite(entree, 1U, taille, f);
        (void)fclose(f);
        (void)fprintf(stderr, "Entree fautive (%lu octets) : %s\n", (unsigned long)taille, nom);
    }
    (void)signal(signal_recu, SIG_DFL);
    (void)raise(signal_recu);
}

/* Copie de la taille exacte : avec ASan, lire un octet de trop est détecté. */
static void lancer(void)
{
    uint8_t *copie = malloc((taille > 0U) ? taille : 1U);
    if (copie == NULL)
    {
        exit(2);
    }
    memcpy(copie, entree, taille);
    (void)LLVMFuzzerTestOneInput(copie, taille);
    free(copie);
}

static void tirer(void)
{
    taille = hasard() % (((hasard() & 3U) == 0U) ? 32U : (TAILLE_MAX + 1U));
    const uint32_t style = hasard() % 4U;
    for (size_t k = 0U; k < taille; k++)
    {
        uint32_t v = hasard() >> 8;
        if ((style == 1U) && ((v & 0x300U) != 0U))
        {
            v &= 7U; /* surtout de petites valeurs */
        }
        if ((style == 2U) && ((v & 0x700U) == 0U))
        {
            v = ((v & 1U) != 0U) ? 0xFFU : 0x00U; /* des extrêmes */
        }
        if ((style == 3U) && (k >= 8U) && ((v & 0x300U) != 0U))
        {
            v = entree[k - 8U]; /* des motifs qui se répètent */
        }
        entree[k] = (uint8_t)(v & 0xFFU);
    }
}

static int rejouer(const char *nom)
{
    FILE *f = fopen(nom, "rb");
    if (f == NULL)
    {
        (void)fprintf(stderr, "Fichier illisible : %s\n", nom);
        return 2;
    }
    taille = fread(entree, 1U, sizeof entree, f);
    (void)fclose(f);
    lancer();
    return 0;
}

int main(int argc, char **argv)
{
    unsigned long tirages = 0UL;
    (void)signal(SIGABRT, garder);
    (void)signal(SIGSEGV, garder);
    (void)signal(SIGILL, garder);
    (void)signal(SIGFPE, garder);
    for (int k = 1; k < argc; k++)
    {
        if (strncmp(argv[k], "-tirages=", 9U) == 0)
        {
            tirages = strtoul(&argv[k][9], NULL, 10);
        }
        else if (strncmp(argv[k], "-graine=", 8U) == 0)
        {
            graine = (uint32_t)strtoul(&argv[k][8], NULL, 10);
        }
        else if (rejouer(argv[k]) != 0)
        {
            return 2;
        }
        else
        {
            /* fichier rejoué sans problème */
        }
    }
    alea = (graine * 2654435761U) | 1U;
    for (unsigned long k = 0UL; k < tirages; k++)
    {
        tirer();
        lancer();
    }
    (void)printf("%lu tirages, graine %lu : aucune regle fausse\n", tirages, (unsigned long)graine);
    return 0;
}
