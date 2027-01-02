/**
 * @file fuzz_servos.c
 * @brief Bus des servos : réponses fausses, coupées, en retard ou absentes (ra4e2/servo et taches/bras_servos).
 *
 * Règles :
 *  - une position n'est retenue que si une réponse valide de ce servo l'a vraiment apportée ;
 *  - angles et pince restent dans la plage des servos ;
 *  - le couple n'est allumé que sur demande, calibrage fait, et sur la position mesurée ;
 *  - il n'est confirmé que par l'acquittement de ce servo, pas d'un autre ;
 *  - seuls le couple et les consignes sont écrits : jamais l'EEPROM ni un autre registre.
 */
#include <string.h>

#include "bras_servos.h"
#include "feetech_frame.h"
#include "fuzz.h"
#include "sts3215_registres.h"

#define NB       SERVO_BUS_NB_SERVOS
#define LIGNE    256U
#define MILIEU   2048U
#define ENTETE   0xFFU
#define I_READ   0x02U
#define I_WRITE  0x03U
#define I_SYNC_R 0x82U
#define I_SYNC_W 0x83U

static bras_servos_t b;
static entree_t *source;
static uint16_t vrai[NB]; /* positions des servos simulés, en pas */
static bool sain;         /* les servos répondent correctement */
static bool demande;      /* couple demandé par l'appel en cours */
static uint8_t ligne[LIGNE]; /* octets arrivés depuis la dernière émission */
static size_t n_ligne;
static size_t lu;
static uint16_t recu[NB]; /* dernière position valide vue sur la ligne */
static bool deja_recu[NB];
static uint8_t en_attente;  /* servo à qui on vient d'écrire, 0 sinon */
static uint8_t acquittes;   /* servos qui ont vraiment acquitté une écriture */

static uint8_t somme(const uint8_t *o, size_t n)
{
    unsigned total = 0U;
    for (size_t k = 0U; k < n; k++)
    {
        total += o[k];
    }
    return (uint8_t)(~total & 0xFFU);
}

static void arriver(uint8_t o)
{
    if (n_ligne < LIGNE)
    {
        ligne[n_ligne] = o;
        n_ligne++;
    }
}

/* Réponse d'un servo, intacte ou non selon l'entrée. */
static void repondre(uint8_t id, uint8_t adresse, uint8_t n)
{
    uint8_t r[6U + SERVO_BUS_MAX_DATA];
    const size_t total = 6U + (size_t)n;
    memset(r, 0, sizeof r);
    r[0] = ENTETE;
    r[1] = ENTETE;
    r[2] = id;
    r[3] = (uint8_t)(n + 2U);
    if ((adresse == STS_REG_PRESENT_POSITION) && (n == 2U))
    {
        r[5] = (uint8_t)(vrai[id - 1U] & 0xFFU);
        r[6] = (uint8_t)(vrai[id - 1U] >> 8);
    }
    const uint8_t panne = sain ? 0U : octet(source);
    if ((panne & 0x80U) != 0U)
    {
        r[4] = octet(source); /* octet d'erreur du servo */
        for (size_t k = 0U; (k < n) && (adresse != STS_REG_PRESENT_POSITION); k++)
        {
            r[5U + k] = octet(source);
        }
    }
    r[total - 1U] = somme(&r[2], total - 3U);
    switch (panne & 7U)
    {
    case 1U: /* muet */
        return;
    case 2U: /* un octet abîmé */
        r[octet(source) % total] ^= (uint8_t)(octet(source) | 1U);
        break;
    case 3U: /* coupée */
        for (size_t k = 0U; k < (octet(source) % total); k++)
        {
            arriver(r[k]);
        }
        return;
    case 4U: /* parasites avant */
        for (uint8_t k = octet(source) % 12U; k > 0U; k--)
        {
            arriver(octet(source));
        }
        break;
    case 5U: /* un autre servo répond */
        r[2] = octet(source) & 7U;
        r[total - 1U] = somme(&r[2], total - 3U);
        break;
    case 6U: /* un ou deux octets de moins, mais une trame cohérente */
    {
        const size_t moins = 1U + (octet(source) & 1U);
        if ((size_t)n >= moins)
        {
            r[3] = (uint8_t)(r[3] - moins);
            r[total - 1U - moins] = somme(&r[2], total - 3U - moins);
        }
        break; /* les octets en trop suivent */
    }
    default:
        break;
    }
    for (size_t k = 0U; k < total; k++)
    {
        arriver(r[k]);
    }
}

/* Fin d'une écriture : une réponse valide et sans paramètre du bon servo est-elle arrivée ? */
static void noter_acquittement(void)
{
    for (size_t k = 0U; (en_attente != 0U) && ((k + 6U) <= n_ligne); k++)
    {
        const uint8_t *r = &ligne[k];
        if ((r[0] == ENTETE) && (r[1] == ENTETE) && (r[2] == en_attente) && (r[3] == 2U) && (r[5] == somme(&r[2], 3U)))
        {
            acquittes = (uint8_t)(acquittes | SERVO_BUS_BIT(en_attente));
        }
    }
    en_attente = 0U;
}

static void verifier_allumage(uint8_t id, const uint8_t *donnees)
{
    VERIFIER(demande && b.config.calibre);
    VERIFIER((id >= 1U) && (id <= NB) && deja_recu[id - 1U]);
    VERIFIER((uint16_t)(donnees[2] | (uint16_t)((uint16_t)donnees[3] << 8)) == recu[id - 1U]);
}

static void verifier_consigne(const uint8_t *donnees)
{
    VERIFIER((uint16_t)(donnees[0] | (uint16_t)((uint16_t)donnees[1] << 8)) <= SERVO_CONV_PAS_MAX);
    VERIFIER((uint16_t)(donnees[6] | (uint16_t)((uint16_t)donnees[7] << 8)) <= 1000U);
}

static bool emettre(void *ctx, const uint8_t *o, size_t n)
{
    (void)ctx;
    noter_acquittement();
    n_ligne = 0U;
    lu = 0U;
    VERIFIER((n >= 6U) && (n <= SERVO_BUS_FRAME_MAX));
    VERIFIER((o[0] == ENTETE) && (o[1] == ENTETE) && ((size_t)o[3] == (n - 4U)) && (o[n - 1U] == somme(&o[2], n - 3U)));
    const uint8_t panne = sain ? 0U : octet(source);
    if ((panne & 0x0FU) == 1U)
    {
        return false;
    }
    if ((panne & 0xF0U) == 0x10U)
    {
        for (size_t k = 0U; k < n; k++) /* écho, parfois abîmé */
        {
            arriver((((panne & 8U) != 0U) && (k == (n - 1U))) ? (uint8_t)~o[k] : o[k]);
        }
    }
    const uint8_t id = o[2];
    switch (o[4])
    {
    case I_SYNC_W:
        VERIFIER((o[5] == STS_REG_TORQUE_ENABLE) || (o[5] == STS_REG_GOAL_POSITION));
        for (size_t k = 7U; (k + 1U) < n; k += (size_t)o[6] + 1U)
        {
            if (o[5] == STS_REG_TORQUE_ENABLE)
            {
                VERIFIER(o[k + 1U] == 0U); /* couper : toujours permis ; allumer : jamais sans acquittement */
            }
            else
            {
                VERIFIER(o[6] == 8U);
                verifier_consigne(&o[k + 1U]);
            }
        }
        break;
    case I_WRITE:
        VERIFIER((o[5] == STS_REG_TORQUE_ENABLE) && (n == 11U) && (o[6] == 1U));
        verifier_allumage(id, &o[6]);
        en_attente = id;
        repondre(id, o[5], 0U);
        break;
    case I_SYNC_R:
        for (size_t k = 7U; (k + 1U) < n; k++)
        {
            repondre(o[k], o[5], o[6]);
        }
        break;
    case I_READ:
        repondre(id, o[5], o[6]);
        break;
    default: /* PING */
        repondre(id, 0U, 0U);
        break;
    }
    return true;
}

static size_t recevoir(void *ctx, uint8_t *dst, size_t n, uint32_t delai)
{
    (void)ctx;
    (void)delai;
    /* Le tampon est au milieu d'une structure : ASan ne verrait pas un débordement à l'intérieur. */
    VERIFIER((dst >= b.bus.rx) && ((dst + n) <= (b.bus.rx + sizeof b.bus.rx)));
    size_t k = 0U;
    for (; (k < n) && (lu < n_ligne); k++)
    {
        dst[k] = ligne[lu];
        lu++;
    }
    return k;
}

static void jeter(void *ctx)
{
    (void)ctx;
    lu = n_ligne;
}

/* Une réponse valide de `id`, avec cette position, est-elle arrivée depuis la dernière émission ? */
static bool arrivee(uint8_t id, uint16_t pas)
{
    for (size_t k = 0U; (k + 8U) <= n_ligne; k++)
    {
        const uint8_t *r = &ligne[k];
        if ((r[0] == ENTETE) && (r[1] == ENTETE) && (r[2] == id) && (r[3] == 4U) && (r[7] == somme(&r[2], 5U)) &&
            ((uint16_t)(r[5] | (uint16_t)((uint16_t)r[6] << 8)) == pas))
        {
            return true;
        }
    }
    return false;
}

static void lire(cmd_mesures_t *mes)
{
    uint16_t pas[NB];
    const uint8_t lus = b.lus;
    cmd_mesures_t avant = b.positions;
    memcpy(pas, b.pas, sizeof pas);
    bsv_lire(&b, mes);
    for (uint8_t id = 1U; id <= NB; id++)
    {
        const uint8_t i = (uint8_t)(id - 1U);
        const bool nouveau = (b.pas[i] != pas[i]) || (((b.lus ^ lus) & SERVO_BUS_BIT(id)) != 0U);
        const int16_t valeur = (id == NB) ? mes->pince : mes->angles[i];
        const int16_t ancienne = (id == NB) ? avant.pince : avant.angles[i];
        VERIFIER((valeur == ancienne) || nouveau);
        if (nouveau)
        {
            VERIFIER((b.config.presents & SERVO_BUS_BIT(id)) != 0U);
            VERIFIER(b.pas[i] <= SERVO_CONV_PAS_MAX);
            VERIFIER(arrivee(id, b.pas[i]));
            recu[i] = b.pas[i];
            deja_recu[i] = true;
        }
        if ((b.config.presents & SERVO_BUS_BIT(id)) == 0U)
        {
            continue; /* un servo absent recopie la consigne, que fuzz_commandes vérifie */
        }
        if (id < NB)
        {
            VERIFIER((valeur >= -1800) && (valeur <= 1800));
        }
        else
        {
            VERIFIER((valeur >= 0) && (valeur <= SERVO_CONV_PINCE_MAX));
        }
    }
}

static void demarrer(entree_t *e)
{
    const uint8_t choix = octet(e);
    bsv_config_t config;
    cmd_mesures_t mes;
    uint8_t trouves = 0U;
    memset(&config, 0, sizeof config);
    config.io.send = emettre;
    config.io.receive = recevoir;
    config.io.flush = jeter;
    config.delai_us = 1000U;
    config.presents = ((choix & 1U) != 0U) ? SERVO_BUS_ALL_MASK : (uint8_t)(octet(e) & SERVO_BUS_ALL_MASK);
    config.calibre = (choix & 6U) != 0U;
    for (size_t j = 0U; j < CMD_NB_ARTICULATIONS; j++)
    {
        config.sens[j] = (((choix >> 3) >> j) & 1U) != 0U ? SERVO_SENS_INVERSE : SERVO_SENS_DIRECT;
    }
    config.pince.pas_fermee = 2000U;
    config.pince.pas_ouverte = 3000U;
    demande = false;
    memset(deja_recu, 0, sizeof deja_recu);
    memset(&b, 0, sizeof b);
    (void)bsv_demarrer(&b, &config, &trouves);
    VERIFIER((trouves & (uint8_t)~SERVO_BUS_ALL_MASK) == 0U);
    VERIFIER(b.couple == 0U);
    for (size_t i = 0U; i < NB; i++) /* positions lues pendant le démarrage */
    {
        if ((b.lus & SERVO_BUS_BIT(i + 1U)) != 0U)
        {
            VERIFIER(b.pas[i] <= SERVO_CONV_PAS_MAX);
            recu[i] = b.pas[i];
            deja_recu[i] = true;
        }
    }
    lire(&mes);
}

int LLVMFuzzerTestOneInput(const uint8_t *donnees, size_t taille)
{
    entree_t e = {donnees, taille, 0U};
    cmd_mesures_t mes;
    cmd_sortie_t sortie;
    sup_mesures_t diag;
    uint8_t deja;
    source = &e;
    en_attente = 0U;
    for (size_t i = 0U; i < NB; i++)
    {
        vrai[i] = (i == (NB - 1U)) ? 2000U : MILIEU;
    }
    sain = (octet(&e) & 1U) != 0U;
    demarrer(&e);
    memset(&sortie, 0, sizeof sortie);
    sortie.couple_max = CMD_COUPLE_PLEIN;
    sortie.couple_max_pince = 50U;

    while (!fini(&e))
    {
        const uint8_t action = octet(&e);
        sain = (action & 8U) != 0U;
        switch (action & 7U)
        {
        case 0U:
            vrai[(action >> 4) % NB] = mot(&e); /* parfois hors de 0..4095 */
            break;
        case 1U:
            vrai[(action >> 4) % NB] = mot(&e) & 0x0FFFU;
            break;
        case 2U:
            sortie.couple = !sortie.couple;
            break;
        case 3U: /* consignes, parfois impossibles */
            for (size_t j = 0U; j < CMD_NB_ARTICULATIONS; j++)
            {
                sortie.angles[j] = ((action & 0x80U) != 0U) ? (int16_t)mot(&e) : (int16_t)entre(&e, -1799, 1799);
            }
            sortie.pince = (int16_t)entre(&e, -10, 1010);
            break;
        case 4U:
            bsv_diagnostiquer(&b);
            break;
        case 5U:
            servo_bus_reset_faults(&b.bus);
            break;
        default: /* un cycle complet de la tâche commande */
            lire(&mes);
            demande = sortie.couple;
            deja = b.couple;
            acquittes = 0U;
            bsv_appliquer(&b, &sortie);
            noter_acquittement();
            VERIFIER((b.couple & (uint8_t)~(deja | acquittes)) == 0U);
            VERIFIER(sortie.couple || (b.couple == 0U));
            VERIFIER((b.couple & (uint8_t)~b.config.presents) == 0U);
            demande = false;
            bsv_diagnostiquer(&b);
            break;
        }
        memset(&diag, 0, sizeof diag);
        bsv_diagnostic(&b, &diag);
        VERIFIER((diag.servos_muets & (uint8_t)~b.config.presents) == 0U);
        VERIFIER((diag.servos_en_erreur & (uint8_t)~b.config.presents) == 0U);
    }
    return 0;
}
