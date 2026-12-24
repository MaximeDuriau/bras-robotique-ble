/**
 * @file app.c
 * @brief Programme de la WB09KE. Voir app.h.
 */
#include "app.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "affichage.h"
#include "appui.h"
#include "liaison_uart.h"
#include "main.h"
#include "passerelle.h"
#include "pc.h"
#include "pile_ble.h"
#include "redemarrage.h"
#include "serie.h"
#include "service.h"
#include "sommeil.h"
#include "watchdog.h"

#define AFFICHAGE_MS  1000U
#define CLIGNOTE_MS   500U
#define CLIGNOTE_VITE_MS 100U /* appairage ouvert */
#define ANTI_REBOND_MS 30U

/* Codes d'état de la RA4E2 (doc 02 § 5). */
#define ETAT_RELACHE  1U
#define ETAT_MAINTIEN 2U
#define ETAT_DEFAUT   6U

#define PINCE_OUVERTE 1000

typedef struct
{
    Button_TypeDef bouton;
    bool brut;
    bool appuye;
    uint32_t t_change;
} bouton_t;

static serie_t serie;
static passerelle_t passerelle;
static service_t service;
static bool ble_pret;
static bouton_t boutons[] = {{B1, false, false, 0U}, {B3, false, false, 0U}}; /* agissent dès l'appui */
static appui_t appui_b2;
static appui_t appui_b3;

/* @return true une fois par appui, quand le contact est stable. */
static bool vient_d_etre_appuye(bouton_t *b, uint32_t maintenant)
{
    const bool lu = BSP_PB_GetState(b->bouton) != 0;
    if (lu != b->brut)
    {
        b->brut = lu;
        b->t_change = maintenant;
    }
    if ((b->brut == b->appuye) || ((maintenant - b->t_change) < ANTI_REBOND_MS))
    {
        return false;
    }
    b->appuye = b->brut;
    return b->appuye;
}

static void commande_du_bouton(Button_TypeDef bouton)
{
    msg_commande_t cmd;
    (void)memset(&cmd, 0, sizeof cmd);
    const uint8_t etat = passerelle.articulaire.etat;
    if (bouton == B3)
    {
        cmd.type = MSG_STOP;
    }
    else if (bouton == B2)
    {
        cmd.type = MSG_SET_GRIPPER;
        cmd.u.ouverture = (passerelle.articulaire.pince < (PINCE_OUVERTE / 2)) ? PINCE_OUVERTE : 0;
    }
    else if (etat == ETAT_DEFAUT)
    {
        cmd.type = MSG_ACK_FAULT;
    }
    else
    {
        cmd.type = MSG_SET_MODE;
        cmd.u.mode = (etat == ETAT_RELACHE) ? ETAT_MAINTIEN : ETAT_RELACHE;
    }
    if (!pas_commander(&passerelle, &cmd))
    {
        pc_ecrire("Commande refusée : RA4E2 injoignable ou file pleine\r\n");
    }
}

/* Court : la pince. 2 s : autoriser un nouvel appareil. 10 s : les oublier tous. */
static void gerer_b2(uint32_t maintenant)
{
    const apu_type_t appui = apu_cycle(&appui_b2, BSP_PB_GetState(B2) != 0, maintenant);
    if (appui == APU_COURT)
    {
        commande_du_bouton(B2);
    }
    else if (!ble_pret)
    {
        /* pas de Bluetooth, pas d'appairage */
    }
    else if (appui == APU_LONG)
    {
        pile_ble_ouvrir_appairage();
    }
    else if (appui == APU_TRES_LONG)
    {
        pc_ecrire(pile_ble_oublier() ? "Appairage : tous les appareils sont oubliés\r\n"
                                     : "Appairage : les appareils n'ont pas pu être oubliés\r\n");
    }
    else
    {
        /* bouton au repos, ou appui en cours */
    }
}

/* Essai du watchdog (ES-09) : B3 pendant 10 s bloque la boucle exprès. L'appui a déjà envoyé STOP. */
static void gerer_gel(uint32_t maintenant)
{
    if (apu_cycle(&appui_b3, BSP_PB_GetState(B3) != 0, maintenant) != APU_TRES_LONG)
    {
        return;
    }
    pc_ecrire("Essai du watchdog : programme bloqué, la carte doit redémarrer dans 1 s\r\n");
    for (;;)
    {
        pc_envoyer(); /* que le texte parte ; rien d'autre ne tourne */
    }
}

static void afficher_appairage(char *ligne, size_t taille)
{
    appairage_t *a = pile_ble_appairage();
    apr_nouvelle_t n;
    while ((n = apr_nouvelle(a)) != APR_RIEN)
    {
        aff_appairage(ligne, taille, n, a->code);
        pc_ecrire(ligne);
    }
}

static void afficher_ble(char *ligne, size_t taille)
{
    static uint32_t vus;
    static bool etait_connecte;
    const ble_etat_t *e = pile_ble_etat();
    if (e->changements == vus)
    {
        return;
    }
    vus = e->changements;
    if (e->connecte)
    {
        const unsigned intervalle = (unsigned)e->intervalle * 125U; /* centièmes de ms */
        (void)snprintf(ligne, taille, "Bluetooth : client connecté, échange toutes les %u.%02u ms, coupure vue en %u ms%s\r\n",
                       intervalle / 100U, intervalle % 100U, (unsigned)e->coupure * 10U,
                       e->refuse ? " (nos réglages refusés)" : "");
        pc_ecrire(ligne);
    }
    else if (etait_connecte)
    {
        (void)snprintf(ligne, taille, "Bluetooth : client parti (code 0x%02X), %lu notifications, %lu sautées\r\n",
                       (unsigned)e->raison, (unsigned long)service.notifiees, (unsigned long)service.sautees);
        pc_ecrire(ligne);
    }
    else
    {
        /* seule une erreur a changé */
    }
    etait_connecte = e->connecte;
    if (e->erreur != 0U)
    {
        (void)snprintf(ligne, taille, "Bluetooth : dernière erreur 0x%02X à l'étape %u\r\n", (unsigned)e->erreur,
                       (unsigned)e->etape);
        pc_ecrire(ligne);
    }
}

/* Windows peut garder la connexion après la fermeture de l'interface : le départ se voit ici d'abord. */
static void afficher_presence(void)
{
    static bool absent;
    const bool maintenant_absent = service.connecte && !service.present;
    if (maintenant_absent && !absent)
    {
        pc_ecrire(service.muet ? "Bluetooth : le client ne donne plus signe de vie, le bras s'arrête\r\n"
                               : "Bluetooth : le client n'écoute plus, le bras s'arrête\r\n");
    }
    absent = maintenant_absent;
}

static void afficher(uint32_t maintenant)
{
    static uint32_t t_clignote;
    static uint32_t t_etat;
    static char ligne[AFF_LIGNE_MAX];
    pas_resultat_t resultat;

    while (pas_resultat(&passerelle, &resultat))
    {
        aff_resultat(ligne, sizeof ligne, &resultat);
        pc_ecrire(ligne);
    }
    const appairage_t *apr = pile_ble_appairage();
    /* Pas de lignes d'état pendant un appairage : le code doit rester à l'écran. */
    if (!apr->fenetre && !apr->en_cours && ((maintenant - t_etat) >= AFFICHAGE_MS))
    {
        t_etat = maintenant;
        aff_etat(ligne, sizeof ligne, &passerelle, &serie, sommeil_eveille());
        pc_ecrire(ligne);
    }
    afficher_ble(ligne, sizeof ligne);
    afficher_appairage(ligne, sizeof ligne);
    afficher_presence();
    if (service.connecte && !apr->fenetre)
    {
        (void)BSP_LED_On(LED_BLUE);
    }
    else if ((maintenant - t_clignote) >= (apr->fenetre ? CLIGNOTE_VITE_MS : CLIGNOTE_MS))
    {
        t_clignote = maintenant;
        (void)BSP_LED_Toggle(LED_BLUE);
    }
    (void)(passerelle.joignable ? BSP_LED_On(LED_GREEN) : BSP_LED_Off(LED_GREEN));
    (void)((passerelle.joignable && (passerelle.articulaire.etat == ETAT_DEFAUT)) ? BSP_LED_On(LED_RED)
                                                                              : BSP_LED_Off(LED_RED));
}

void app_demarrer(void)
{
    ser_init(&serie, SER_WB09KE);
    pas_init(&passerelle);
    srv_init(&service, &passerelle);
    (void)HAL_UARTEx_EnableFifoMode(&hcom_uart[COM1]);
    pc_ecrire("\r\nPasserelle WB09KE. B1 : couple, B2 : pince (2 s : appairage), B3 : STOP\r\n");
    service.cause_reset = watchdog_cause();
    pc_ecrire("Dernier redémarrage : ");
    pc_ecrire(red_nom(service.cause_reset));
    pc_ecrire(watchdog_demarrer() ? "\r\n" : "\r\nWatchdog : il ne démarre pas\r\n");
    if (!liaison_uart_ouvrir(&serie))
    {
        Error_Handler();
    }
    /* Sans Bluetooth, la liaison avec la RA4E2 et les boutons continuent. */
    ble_pret = pile_ble_demarrer(&service);
    pc_ecrire(ble_pret ? "Bluetooth : prêt, nom " PILE_BLE_NOM "\r\n" : "Bluetooth : la pile n'a pas démarré\r\n");
    sommeil_demarrer();
}

static bool peut_dormir(void)
{
    return !ble_pret || pile_ble_peut_dormir();
}

void app_cycle(void)
{
    const uint32_t maintenant = HAL_GetTick();
    paquet_t paquet;
    while (ser_recevoir(&serie, &paquet))
    {
        pas_recu(&passerelle, &paquet, maintenant);
        srv_recu(&service, &paquet);
    }
    if (ble_pret)
    {
        pile_ble_cycle(maintenant);
        srv_cycle(&service, maintenant); /* avant pas_prochain() : le HEARTBEAT part dans ce tour */
    }
    for (size_t i = 0U; i < (sizeof boutons / sizeof boutons[0]); i++)
    {
        if (vient_d_etre_appuye(&boutons[i], maintenant))
        {
            commande_du_bouton(boutons[i].bouton);
        }
    }
    gerer_b2(maintenant);
    gerer_gel(maintenant);
    while (pas_prochain(&passerelle, maintenant, &paquet))
    {
        (void)ser_emettre(&serie, &paquet);
    }
    liaison_uart_envoyer();
    afficher(maintenant);
    pc_envoyer();
    watchdog_rafraichir();
    /* Réveil au plus tard 1 ms après : assez court pour les délais et les octets restants. */
    sommeil_dormir(peut_dormir);
}
