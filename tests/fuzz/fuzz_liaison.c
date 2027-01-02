/**
 * @file fuzz_liaison.c
 * @brief Liaison entre les cartes : octets quelconques, trames abîmées ou coupées (common/).
 *
 * Règles :
 *  - un message reçu correspond exactement aux octets arrivés depuis le dernier 0x00 ;
 *  - il va dans le bon sens, et un décodage accepté redonne les mêmes octets ;
 *  - une trame intacte après un 0x00 est toujours reçue, quoi qu'il soit arrivé avant ;
 *  - ce qui est émis arrive en entier et dans l'ordre de l'autre côté.
 */
#include <string.h>

#include "fuzz.h"
#include "messages.h"
#include "serie.h"

#define FILE_MAX 64U

static serie_t s;
static serie_t autre;
static ser_cote_t cote;
static uint8_t ligne[TRAME_LIGNE_MAX + 1U]; /* octets depuis le dernier 0x00 */
static size_t n_ligne;
static paquet_t dernier;
static unsigned recus;

static paquet_t file[FILE_MAX]; /* messages émis, pas encore arrivés */
static size_t n_file;

static bool pareils(const paquet_t *a, const paquet_t *b)
{
    return (a->type == b->type) && (a->seq == b->seq) && (a->len == b->len) &&
           (memcmp(a->payload, b->payload, a->len) == 0);
}

static void verifier_messages(const paquet_t *p)
{
    msg_commande_t cmd;
    msg_reponse_t rep;
    paquet_t retour;
    memset(&retour, 0, sizeof retour);
    if (msg_decoder_commande(p, &cmd) == STATUT_OK)
    {
        VERIFIER(msg_encoder_commande(&cmd, &retour) == STATUT_OK);
        VERIFIER(pareils(p, &retour));
    }
    if (msg_decoder_reponse(p, &rep) == STATUT_OK)
    {
        VERIFIER(msg_encoder_reponse(&rep, &retour) == STATUT_OK);
        VERIFIER(pareils(p, &retour));
    }
}

static void verifier_recu(const paquet_t *p)
{
    VERIFIER(p->len <= TRAME_PAYLOAD_MAX);
    VERIFIER((p->type >= 0x80U) == (cote == SER_WB09KE));
    verifier_messages(p);
    dernier = *p;
    recus++;
}

/* Un octet arrive, et la tâche le traite aussitôt. */
static void arriver(uint8_t o)
{
    paquet_t p;
    if (n_ligne < sizeof ligne)
    {
        ligne[n_ligne] = o;
        n_ligne++;
    }
    VERIFIER(ser_octet_recu(&s, o) == (o == 0U));
    if (ser_recevoir(&s, &p))
    {
        uint8_t attendu[TRAME_LIGNE_MAX];
        VERIFIER(o == 0U);
        const size_t n = trame_encoder(&p, attendu, sizeof attendu);
        VERIFIER((n == n_ligne) && (memcmp(attendu, ligne, n) == 0));
        verifier_recu(&p);
        VERIFIER(!ser_recevoir(&s, &p));
    }
    if (o == 0U)
    {
        n_ligne = 0U;
    }
}

static paquet_t tirer_paquet(entree_t *e, bool vers_nous)
{
    paquet_t p;
    memset(&p, 0, sizeof p);
    p.type = octet(e);
    if (vers_nous)
    {
        p.type = (cote == SER_WB09KE) ? (uint8_t)(p.type | 0x80U) : (uint8_t)(p.type & 0x7FU);
    }
    p.seq = octet(e);
    p.len = (uint8_t)(octet(e) % (TRAME_PAYLOAD_MAX + 1U));
    remplir(e, p.payload, p.len);
    return p;
}

/* Trame intacte après un 0x00 : elle doit arriver. */
static void trame_intacte(const paquet_t *p)
{
    uint8_t t[TRAME_LIGNE_MAX];
    const size_t n = trame_encoder(p, t, sizeof t);
    VERIFIER((n > 0U) && (n <= sizeof t));
    arriver(0U);
    const unsigned avant = recus;
    for (size_t k = 0U; k < n; k++)
    {
        VERIFIER((t[k] == 0U) == (k == (n - 1U)));
        arriver(t[k]);
    }
    const bool bon_sens = (p->type >= 0x80U) == (cote == SER_WB09KE);
    VERIFIER(recus == (avant + (bon_sens ? 1U : 0U)));
    VERIFIER(!bon_sens || pareils(p, &dernier));
}

static void trame_abimee(entree_t *e)
{
    uint8_t t[TRAME_LIGNE_MAX];
    const paquet_t p = tirer_paquet(e, true);
    const size_t n = trame_encoder(&p, t, sizeof t);
    const size_t ou = octet(e) % n;
    const uint8_t quoi = octet(e);
    for (size_t k = 0U; k < n; k++)
    {
        if (k != ou)
        {
            arriver(t[k]);
        }
        else if ((quoi & 1U) != 0U)
        {
            arriver((uint8_t)(t[k] ^ (quoi | 1U)));
        }
        else
        {
            /* octet perdu */
        }
    }
}

/* Une rafale sans que la tâche ne lise : le tampon peut déborder. */
static void rafale(entree_t *e)
{
    const size_t n = (size_t)mot(e) % 600U;
    const uint8_t motif = octet(e);
    paquet_t p;
    for (size_t k = 0U; k < n; k++)
    {
        (void)ser_octet_recu(&s, (k % 50U) == 49U ? 0U : (uint8_t)(motif + k));
    }
    for (size_t k = 0U; ser_recevoir(&s, &p); k++)
    {
        VERIFIER(k < SER_TAILLE);
        verifier_recu(&p);
    }
    n_ligne = 0U;
    /* remet les deux vues d'accord : tout ce qui traînait est jeté */
    (void)ser_octet_recu(&s, 0U);
    while (ser_recevoir(&s, &p))
    {
        verifier_recu(&p);
    }
}

static void emettre(entree_t *e)
{
    paquet_t p = tirer_paquet(e, true);
    p.type ^= 0x80U; /* notre sens */
    if (ser_emettre(&s, &p))
    {
        VERIFIER(n_file < FILE_MAX);
        file[n_file] = p;
        n_file++;
    }
}

static void transporter(size_t n)
{
    const uint8_t *bloc;
    paquet_t p;
    while (n > 0U)
    {
        const size_t dispo = ser_bloc(&s, &bloc);
        VERIFIER(dispo <= SER_TAILLE);
        if (dispo == 0U)
        {
            return;
        }
        const size_t k = (dispo < n) ? dispo : n;
        for (size_t i = 0U; i < k; i++)
        {
            (void)ser_octet_recu(&autre, bloc[i]);
        }
        ser_bloc_envoye(&s, k);
        n -= k;
        while (ser_recevoir(&autre, &p))
        {
            VERIFIER((n_file > 0U) && pareils(&p, &file[0]));
            n_file--;
            memmove(&file[0], &file[1], n_file * sizeof file[0]);
        }
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *donnees, size_t taille)
{
    entree_t e = {donnees, taille, 0U};
    cote = ((octet(&e) & 1U) != 0U) ? SER_WB09KE : SER_RA4E2;
    ser_init(&s, cote);
    ser_init(&autre, (cote == SER_RA4E2) ? SER_WB09KE : SER_RA4E2);
    n_ligne = 0U;
    n_file = 0U;
    recus = 0U;

    while (!fini(&e))
    {
        const uint8_t action = octet(&e);
        switch (action & 7U)
        {
        case 0U:
        case 1U:
            for (uint8_t k = 0U; k <= (action >> 3); k++)
            {
                arriver(octet(&e));
            }
            break;
        case 2U:
        {
            const paquet_t p = tirer_paquet(&e, (action & 8U) != 0U);
            trame_intacte(&p);
            break;
        }
        case 3U:
        case 4U:
            trame_abimee(&e);
            break;
        case 5U:
            rafale(&e);
            break;
        case 6U:
            emettre(&e);
            break;
        default:
            transporter((size_t)(action >> 3) + 1U);
            break;
        }
    }

    const paquet_t fin = {(cote == SER_WB09KE) ? 0x81U : 0x15U, 7U, 2U, {0U, 0xFFU}};
    trame_intacte(&fin);
    transporter(2U * SER_TAILLE);
    VERIFIER(n_file == 0U);
    return 0;
}
