/**
 * @file app.c
 * @brief Tâches FreeRTOS. Voir app.h.
 *
 * Toute la logique est ailleurs (taches/, liaison/, safety/, robot/), testée sur PC. Ici :
 * le rythme, le verrou et les mesures de temps.
 *
 * Un seul mutex protège tout l'état partagé (doc 02 § 4.4) : une commande est donc validée
 * et installée d'un bloc. Le calcul long d'un mouvement se fait hors du verrou, sur une copie
 * (disp_photographier, disp_calculer, disp_installer). Le mutex a l'héritage de priorité : une
 * tâche lente qui le tient passe temporairement à la priorité de `commande`.
 *
 * La tâche console n'est pas surveillée par le watchdog : c'est un outil de mise au point.
 *
 * Provisoire : `commande` est cadencée par le tick FreeRTOS (1 ms). L'interruption GPT
 * viendra avec le vrai bus servos.
 */
#include "app.h"

#include <stdbool.h>
#include <string.h>

#include "FreeRTOS.h"
#include "bras_simule.h"
#include "bsp_api.h"
#include "cause_reset.h"
#include "commande.h"
#include "console.h"
#include "liaison_uart.h"
#include "rtt.h"
#include "scenario.h"
#include "semphr.h"
#include "serie.h"
#include "supervision.h"
#include "task.h"
#include "telemetrie.h"
#include "watchdog.h"

#if (configUSE_MUTEXES != 1)
#error "FSP : activer « Use Mutexes » dans FreeRTOS > General"
#endif

/* Priorités relatives de la doc 02 § 4.2, ramenées aux 5 niveaux de FSP (0 à 4). */
#define PRIO_COMMANDE    4U
#define PRIO_SUPERVISION 3U
#define PRIO_LIAISON     2U
#define PRIO_MESURES     1U
#define PRIO_CONSOLE     1U

#define PERIODE_COMMANDE_MS 10U
#define PERIODE_MESURES_MS  20U
#define DECALAGE_LIAISON_MS 9U /* pire cas : le calcul d'une ligne droite tombe sur le réveil de `commande` */
#define PILE_MOTS           384U
#define LED_VIE             0U /* LED1 : clignote à 1 Hz tant que la supervision tourne */
#define LED_DEFAUT          1U /* LED2 : allumée en DEFAUT */

volatile app_stats_t g_app_stats;

extern bsp_leds_t g_bsp_leds;

static SemaphoreHandle_t verrou;
static TaskHandle_t taches[APP_NB_TACHES]; /* commande, supervision, mesures, liaison, console */

/* --- État partagé, protégé par `verrou` --------------------------------------------------- */
static controleur_t controleur;
static commande_t commande;
static supervision_t supervision;
static bras_simule_t bras;
static cmd_sortie_t sortie;
static scenario_t scenario;
static bool demo_active;  /* le scénario pilote, sinon la console */
static bool bras_bloque;  /* demandé par la console */

/* À la tâche `liaison` ; la console lit seulement les compteurs. */
static serie_t serie;
static tele_t telemetrie;

/* --- Mesure du temps ---------------------------------------------------------------------- */

/*
 * Horloge en µs : le tick FreeRTOS, affiné par SysTick (il décompte de LOAD à 0 à chaque tick).
 * Pas le compteur DWT : il reste figé quand le débogueur se déconnecte.
 * À appeler depuis une tâche, interruptions permises. Reboucle toutes les 71 min : sans effet sur
 * une différence.
 */
static uint32_t horloge_us(void)
{
    TickType_t tick;
    uint32_t reste;
    do
    {
        tick = xTaskGetTickCount();
        reste = SysTick->VAL;
    } while (tick != xTaskGetTickCount()); /* un tick est passé entre les deux : on relit */
    const uint32_t ecoules = (SysTick->LOAD - reste) / (SystemCoreClock / 1000000U);
    return ((uint32_t)tick * portTICK_PERIOD_MS * 1000U) + ecoules;
}

static uint32_t us_depuis(uint32_t debut)
{
    return horloge_us() - debut;
}

static void retenir_max(volatile uint32_t *max, uint32_t valeur)
{
    if (valeur > *max)
    {
        *max = valeur;
    }
}

/* Tâche à bloquer, demandée par `geler` : essai du watchdog (ES-09). */
static volatile con_tache_t tache_gelee = CON_TACHE_AUCUNE;

/* Bloque pour de bon la tâche demandée, comme un vrai bug. Appelé sans le verrou. */
static void geler_si_demande(con_tache_t tache)
{
    while (tache_gelee == tache)
    {
        /* Seul le watchdog en sort. */
    }
}

static uint32_t maintenant_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void prendre(void)
{
    (void)xSemaphoreTake(verrou, portMAX_DELAY);
}

static void rendre(void)
{
    (void)xSemaphoreGive(verrou);
}

/* --- LED ---------------------------------------------------------------------------------- */

static void led(uint32_t n, bool allumee)
{
    if (n < g_bsp_leds.led_count)
    {
        R_BSP_PinAccessEnable();
        R_BSP_PinWrite((bsp_io_port_pin_t)g_bsp_leds.p_leds[n], allumee ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW);
        R_BSP_PinAccessDisable();
    }
}

/* --- Tâches ------------------------------------------------------------------------------- */

static void tache_commande(void *arg)
{
    (void)arg;
    TickType_t reveil = xTaskGetTickCount();
    uint32_t precedent = 0U;
    bool premier = true;
    for (;;)
    {
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(PERIODE_COMMANDE_MS));
        geler_si_demande(CON_TACHE_COMMANDE);
        const uint32_t debut = horloge_us();
        if (!premier)
        {
            const uint32_t periode = debut - precedent;
            retenir_max(&g_app_stats.periode_max_us, periode);
            if (periode < g_app_stats.periode_min_us)
            {
                g_app_stats.periode_min_us = periode;
            }
        }
        premier = false;
        precedent = debut;

        prendre();
        retenir_max(&g_app_stats.verrou_max_us, us_depuis(debut));
        cmd_mesures_t mesures;
        bras_lire(&bras, &mesures);
        cmd_cycle(&commande, &controleur, &mesures, &sortie);
        bras_appliquer(&bras, &sortie);
        sup_signaler_vivante(&supervision, SUP_TACHE_COMMANDE);
        rendre();

        g_app_stats.cycles++;
        retenir_max(&g_app_stats.commande_max_us, us_depuis(debut));
    }
}

static void tache_supervision(void *arg)
{
    (void)arg;
    TickType_t reveil = xTaskGetTickCount();
    uint32_t dernier_ms = maintenant_ms();
    uint32_t cycle = 0U;
    etat_t etat_precedent = ETAT_INIT;
    for (;;)
    {
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(SUP_PERIODE_MS));
        geler_si_demande(CON_TACHE_SUPERVISION);
        const uint32_t debut = horloge_us();
        const uint32_t t = maintenant_ms();

        prendre();
        sup_mesures_t mesures;
        (void)memcpy(mesures.ecart, sortie.ecart, sizeof mesures.ecart);
        bras_diagnostic(&bras, &mesures);
        const bool rafraichir = sup_cycle(&supervision, &controleur, &mesures, t);
        const etat_t etat = controleur.machine.etat;
        const uint16_t defauts = controleur.machine.defauts;
        rendre();

        if (rafraichir)
        {
            watchdog_rafraichir(); /* ES-09 */
            g_app_stats.watchdog_nb++;
            retenir_max(&g_app_stats.watchdog_ecart_max_ms, t - dernier_ms);
            dernier_ms = t;
        }
        if ((etat == ETAT_DEFAUT) && (etat_precedent != ETAT_DEFAUT) && ((defauts & DEFAUT_COLLISION) != 0U))
        {
            g_app_stats.collisions++;
        }
        etat_precedent = etat;
        g_app_stats.etat = (uint32_t)etat;
        g_app_stats.defauts = defauts;

        led(LED_VIE, (cycle % 50U) < 25U);
        led(LED_DEFAUT, etat == ETAT_DEFAUT);
        cycle++;
        retenir_max(&g_app_stats.supervision_max_us, us_depuis(debut));
    }
}

/* Lira la tension de l'alimentation (ADC). Pour l'instant, elle ne fait que se signaler. */
static void tache_mesures(void *arg)
{
    (void)arg;
    TickType_t reveil = xTaskGetTickCount();
    for (;;)
    {
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(PERIODE_MESURES_MS));
        geler_si_demande(CON_TACHE_MESURES);
        prendre();
        sup_signaler_vivante(&supervision, SUP_TACHE_MESURES);
        rendre();
    }
}

/* Les mesures utiles aux commandes. Verrou pris par l'appelant. */
static void lire_mesures(disp_mesures_t *mesures)
{
    (void)memcpy(mesures->angles, bras.angles, sizeof mesures->angles);
    mesures->pince = bras.pince;
    mesures->alimentation_presente = true;
}

/* Le faux bras n'a ni tension, ni charge, ni température : 0. Ses 6 servos répondent toujours. */
static void lire_telemesures(tele_mesures_t *mesures)
{
    (void)memset(mesures, 0, sizeof *mesures);
    (void)memcpy(mesures->angles, bras.angles, sizeof mesures->angles);
    mesures->pince = bras.pince;
    mesures->servos_ok = (uint8_t)((1U << TELE_NB_SERVOS) - 1U);
}

/* Recevra les trames de la WB09KE. Pour l'instant, le scénario joue le rôle du téléphone. */
/* Une commande, d'un bout à l'autre. Le mouvement est calculé hors du verrou. */
static void liaison_traiter(const paquet_t *paquet, disp_reponses_t *reponses)
{
    static disp_preparation_t preparation; /* static : allège la pile */
    disp_mesures_t mesures;
    const uint32_t debut = horloge_us();

    /* 1. Sous verrou : une copie de l'état. */
    prendre();
    uint32_t section = horloge_us();
    disp_photographier(&controleur, paquet, &preparation);
    const uint32_t duree_photo = us_depuis(section);
    rendre();

    /* 2. Sans verrou : jusqu'à 2,5 ms pour une ligne droite. */
    disp_calculer(&preparation);

    /* 3. Sous verrou : installation et réponses. */
    prendre();
    section = horloge_us();
    lire_mesures(&mesures);
    disp_installer(&controleur, paquet, &mesures, maintenant_ms(), &preparation, reponses);
    sup_signaler_vivante(&supervision, SUP_TACHE_LIAISON);
    const uint32_t duree_installation = us_depuis(section);
    rendre();
    retenir_max(&g_app_stats.liaison_verrou_max_us, duree_photo);
    retenir_max(&g_app_stats.liaison_verrou_max_us, duree_installation);
    retenir_max(&g_app_stats.liaison_max_us, us_depuis(debut));
}

/* Commandes venues du port série. Pendant la démo, elles sont lues mais ignorées, sans ACK. */
static void liaison_recevoir(disp_reponses_t *reponses)
{
    static bool reelle; /* la WB09KE a parlé : plus de battement simulé */
    paquet_t paquet;
    while (ser_recevoir(&serie, &paquet))
    {
        if (demo_active)
        {
            continue;
        }
        if (!reelle)
        {
            reelle = true;
            prendre();
            msg_derniere_init(&controleur.derniere); /* les SEQ d'avant n'étaient pas les siens */
            rendre();
        }
        liaison_traiter(&paquet, reponses);
        for (uint8_t i = 0U; i < reponses->n; i++)
        {
            (void)ser_emettre(&serie, &reponses->paquets[i]);
        }
        liaison_uart_envoyer(); /* l'ACK part tout de suite */
    }
}

/* Toutes les 50 ms : scénario ou battement simulé, puis télémétrie. */
static void liaison_periodique(disp_reponses_t *reponses)
{
    static tele_sortie_t a_envoyer;
    paquet_t paquet;

    prendre();
    const bool demo = demo_active;
    const bool simuler = demo || !serie.autre_vue;
    if (demo)
    {
        scn_cycle(&scenario, controleur.machine.etat, &paquet);
        bras.bloque = scn_bras_bloque(&scenario);
    }
    else
    {
        if (simuler)
        {
            scn_battement(&scenario, &paquet);
        }
        bras.bloque = bras_bloque;
    }
    rendre();
    if (simuler)
    {
        liaison_traiter(&paquet, reponses);
        scn_reponses(&scenario, reponses);
        g_app_stats.tours = scenario.tours;
        g_app_stats.refus = scenario.refus;
    }

    tele_mesures_t mesures;
    prendre();
    const uint32_t section = horloge_us();
    lire_telemesures(&mesures);
    tele_cycle(&telemetrie, &controleur, &mesures, maintenant_ms(), &a_envoyer);
    sup_signaler_vivante(&supervision, SUP_TACHE_LIAISON);
    const uint32_t duree = us_depuis(section);
    rendre();
    retenir_max(&g_app_stats.liaison_verrou_max_us, duree);
    for (uint8_t i = 0U; i < a_envoyer.n; i++)
    {
        (void)ser_emettre(&serie, &a_envoyer.paquets[i]);
    }
    liaison_uart_envoyer();
}

/* Réveillée par chaque trame reçue, et au moins toutes les 50 ms. */
static void tache_liaison(void *arg)
{
    (void)arg;
    static disp_reponses_t reponses;
    const bool ouvert = liaison_uart_ouvrir(&serie, xTaskGetCurrentTaskHandle());
    configASSERT(ouvert);
    (void)ouvert;
    TickType_t prochain = xTaskGetTickCount() + pdMS_TO_TICKS(DECALAGE_LIAISON_MS + SCN_PERIODE_MS);
    for (;;)
    {
        const int32_t reste = (int32_t)(prochain - xTaskGetTickCount());
        (void)ulTaskNotifyTake(pdTRUE, (reste > 0) ? (TickType_t)reste : 0U);
        geler_si_demande(CON_TACHE_LIAISON);
        liaison_recevoir(&reponses);
        if ((int32_t)(xTaskGetTickCount() - prochain) >= 0)
        {
            prochain += pdMS_TO_TICKS(SCN_PERIODE_MS);
            liaison_periodique(&reponses);
#if (INCLUDE_uxTaskGetStackHighWaterMark == 1)
            for (uint32_t i = 0U; i < APP_NB_TACHES; i++)
            {
                g_app_stats.pile_libre[i] = (uint32_t)uxTaskGetStackHighWaterMark(taches[i]);
            }
#endif
        }
    }
}

/* --- Console ------------------------------------------------------------------------------ */

static statut_t console_executer(const msg_commande_t *m, etat_t *etat)
{
    static disp_preparation_t preparation; /* static : allège la pile */
    disp_mesures_t mesures;

    /* Les mêmes trois temps que la liaison : le calcul se fait hors du verrou. */
    prendre();
    disp_preparer(&controleur, m, SOURCE_CONSOLE, &preparation);
    rendre();
    disp_calculer(&preparation);
    prendre();
    lire_mesures(&mesures);
    const statut_t statut =
        disp_executer(&controleur, m, SOURCE_CONSOLE, &mesures, maintenant_ms(), &preparation);
    *etat = controleur.machine.etat;
    rendre();
    return statut;
}

/* Lance ou arrête le scénario. Lancé seulement bras immobile et sans défaut. */
static statut_t console_demo(bool active, etat_t *etat)
{
    prendre();
    *etat = controleur.machine.etat;
    if (active && !demo_active)
    {
        if ((*etat != ETAT_RELACHE) && (*etat != ETAT_MAINTIEN))
        {
            rendre();
            return STATUT_REFUSE_ETAT;
        }
        scn_relancer(&scenario);
    }
    else if (!active && demo_active)
    {
        (void)me_stop(&controleur.machine);
    }
    else
    {
        /* Déjà fait. */
    }
    if (active != demo_active)
    {
        msg_derniere_init(&controleur.derniere); /* le scénario et la WB09KE ont chacun leurs SEQ */
    }
    demo_active = active;
    bras_bloque = false;
    rendre();
    return STATUT_OK;
}

static void console_etat(con_texte_t *texte)
{
    tele_mesures_t mesures;
    msg_telemetrie_articulaire_t articulaire;
    msg_telemetrie_pose_t pose;
    prendre();
    lire_telemesures(&mesures);
    tele_articulaire(&controleur, &mesures, maintenant_ms(), &articulaire);
    tele_pose(&controleur, &mesures, maintenant_ms(), &pose);
    rendre();
    con_ajouter_etat(texte, &articulaire, &pose);
}

static void console_stat(con_texte_t *texte, const char *nom, uint32_t valeur, const char *unite)
{
    con_ajouter(texte, nom);
    con_ajouter_entier(texte, (int32_t)valeur);
    con_ajouter(texte, unite);
}

static void console_stats(con_texte_t *texte)
{
    console_stat(texte, "cycles            ", g_app_stats.cycles, "\n");
    console_stat(texte, "période           ", g_app_stats.periode_min_us, " à ");
    console_stat(texte, "", g_app_stats.periode_max_us, " us   (10000 +- 100)\n");
    console_stat(texte, "commande          ", g_app_stats.commande_max_us, " us\n");
    console_stat(texte, "attente du verrou ", g_app_stats.verrou_max_us, " us   (< 100)\n");
    console_stat(texte, "verrou, liaison   ", g_app_stats.liaison_verrou_max_us, " us   (< 100)\n");
    console_stat(texte, "ligne droite      ", g_app_stats.liaison_max_us, " us\n");
    console_stat(texte, "cinématique inv.  ", g_app_stats.ik_max_us, " us   (< 200)\n");
    console_stat(texte, "watchdog, écart   ", g_app_stats.watchdog_ecart_max_ms, " ms   (<= 60, redémarre à ");
    console_stat(texte, "", WATCHDOG_DELAI_MS, ")\ndernier démarrage ");
    con_ajouter_cause_reset(texte, (uint8_t)g_app_stats.cause_reset);
    con_ajouter(texte, "\n");
    console_stat(texte, "démo              ", g_app_stats.tours, " tours, ");
    console_stat(texte, "", g_app_stats.refus, " refus\n");
    console_stat(texte, "collisions        ", g_app_stats.collisions, "\npiles libres      ");
    for (uint32_t i = 0U; i < APP_NB_TACHES; i++)
    {
        console_stat(texte, "", g_app_stats.pile_libre[i], " ");
    }
    con_ajouter(texte, "mots   (> 50)\n");
}

static void console_ordre(console_t *con, const con_ordre_t *ordre, con_texte_t *texte)
{
    etat_t etat = ETAT_INIT;
    statut_t statut;
    const bool pilote = (ordre->type == CON_COMMANDE) || (ordre->type == CON_JOG) || (ordre->type == CON_BLOQUER);
    if (pilote && demo_active) /* seule cette tâche change demo_active */
    {
        if (ordre->commande.type != MSG_STOP)
        {
            con_ajouter(texte, "refus : démo en cours (tape « demo off » ou « stop »)\n");
            return;
        }
        (void)console_demo(false, &etat);
    }
    switch (ordre->type)
    {
    case CON_COMMANDE:
        con_jog_abandonner(con);
        statut = console_executer(&ordre->commande, &etat);
        con_ajouter_resultat(texte, statut, etat);
        break;
    case CON_JOG:
        con_jog_abandonner(con);
        statut = console_executer(&ordre->commande, &etat); /* réponse tout de suite, puis renouvelé */
        if (statut == STATUT_OK)
        {
            con_jog_demarrer(con, ordre, maintenant_ms());
        }
        con_ajouter_resultat(texte, statut, etat);
        break;
    case CON_DEMO:
        con_jog_abandonner(con);
        statut = console_demo(ordre->actif, &etat);
        con_ajouter_resultat(texte, statut, etat);
        break;
    case CON_BLOQUER:
        prendre();
        bras_bloque = ordre->actif;
        rendre();
        con_ajouter(texte, "ok\n");
        break;
    case CON_GELER:
        con_ajouter(texte, "tâche bloquée : la carte doit redémarrer dans ");
        con_ajouter_entier(texte, (int32_t)WATCHDOG_DELAI_MS);
        con_ajouter(texte, " ms environ\n");
        break;
    case CON_ETAT:
        console_etat(texte);
        break;
    case CON_STATS:
        console_stats(texte);
        break;
    case CON_LIAISON:
        con_ajouter_liaison(texte, &serie);
        break;
    case CON_AIDE:
        con_ajouter(texte, con_aide());
        break;
    case CON_PING:
        con_ajouter(texte, "pong\n");
        break;
    case CON_ERREUR:
        con_ajouter(texte, ordre->erreur);
        con_ajouter(texte, "\n");
        break;
    case CON_RIEN:
    default:
        break;
    }
}

static void tache_console(void *arg)
{
    (void)arg;
    static console_t con; /* static : allège la pile */
    static char tampon[RTT_TAILLE_MONTANT - 1U];
    con_ordre_t ordre;
    con_texte_t texte;
    msg_commande_t jog;
    con_init(&con);
    con_texte_init(&texte, tampon, sizeof tampon);
    con_ajouter(&texte, "\nBras robotique, faux bras. Tape « aide ».\nDernier démarrage : ");
    con_ajouter_cause_reset(&texte, (uint8_t)g_app_stats.cause_reset);
    con_ajouter(&texte, "\n");
    con_tache_t a_geler = CON_TACHE_AUCUNE;
    TickType_t reveil = xTaskGetTickCount();
    for (;;)
    {
        (void)rtt_ecrire(tampon, texte.n); /* personne n'écoute : jeté */
        tache_gelee = a_geler;             /* après la réponse : la console peut ne plus tourner ensuite */
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(CON_PERIODE_MS));
        con_texte_init(&texte, tampon, sizeof tampon);

        /* Une ligne par cycle au plus : les suivantes attendent dans le tampon. */
        char car;
        while (rtt_lire(&car))
        {
            if (con_caractere(&con, car))
            {
                con_lire(&con, &ordre);
                console_ordre(&con, &ordre, &texte);
                if (ordre.type == CON_GELER)
                {
                    a_geler = ordre.tache;
                }
                break;
            }
        }

        etat_t etat;
        if (con_jog_suivant(&con, maintenant_ms(), &jog) && (console_executer(&jog, &etat) != STATUT_OK))
        {
            con_jog_abandonner(&con); /* défaut, ou butée : l'état affiché dit pourquoi */
        }

        prendre();
        etat = controleur.machine.etat;
        const uint16_t defauts = controleur.machine.defauts;
        rendre();
        con_ajouter_changement(&con, &texte, etat, defauts);
    }
}

/* --- Démarrage ---------------------------------------------------------------------------- */

/* EP-05 : cinématique inverse sur 27 poses atteignables, sans interruption. */
static void mesurer_ik(const disp_config_t *config)
{
    for (int16_t a = -1; a <= 1; a++)
    {
        for (int16_t b = 0; b <= 2; b++)
        {
            for (int16_t d = 0; d <= 2; d++)
            {
                const int16_t q[CINE_NB_ARTICULATIONS] = {(int16_t)(a * 400), (int16_t)(200 + (b * 200)),
                                                          (int16_t)(-1200 + (d * 250)), 200, 300};
                float rad[CINE_NB_ARTICULATIONS];
                for (uint8_t j = 0U; j < CINE_NB_ARTICULATIONS; j++)
                {
                    rad[j] = cine_rad(q[j]);
                }
                cine_pose_t pose;
                int16_t angles[CINE_NB_ARTICULATIONS];
                cine_directe(config->geo, rad, &pose);
                taskENTER_CRITICAL(); /* le tick n'avance plus : SysTick seul, exact jusqu'à 1 ms */
                const uint32_t debut = SysTick->VAL;
                const statut_t s = cine_inverse_butees(config->geo, config->butees, &pose, q[0], angles);
                const uint32_t fin = SysTick->VAL;
                taskEXIT_CRITICAL();
                const uint32_t periode = SysTick->LOAD + 1U;
                const uint32_t duree = (((debut + periode) - fin) % periode) / (SystemCoreClock / 1000000U);
                retenir_max(&g_app_stats.ik_max_us, duree);
                if (s != STATUT_OK)
                {
                    g_app_stats.ik_echecs++;
                }
            }
        }
    }
}

void app_demarrer(void)
{
    static StaticSemaphore_t verrou_memoire;
    static StaticTask_t tcb[APP_NB_TACHES];
    static StackType_t piles[APP_NB_TACHES][PILE_MOTS] BSP_ALIGN_VARIABLE(BSP_STACK_ALIGNMENT);
    static disp_config_t config;

    rtt_init();
    g_app_stats.periode_min_us = UINT32_MAX;

    bras_config(&config);
    config.info.cause_reset = watchdog_cause_reset();
    g_app_stats.cause_reset = config.info.cause_reset;
    bras_init(&bras);
    /* Hors de l'assert : il peut être désactivé (NDEBUG), pas l'initialisation. */
    statut_t statut = disp_init(&controleur, &config);
    if (statut == STATUT_OK)
    {
        statut = me_fin_init(&controleur.machine, 0U);
    }
    configASSERT(statut == STATUT_OK);
    if (config.info.cause_reset == CAUSE_WATCHDOG)
    {
        me_signaler(&controleur.machine, DEFAUT_RESET_WATCHDOG); /* effacé par `acquitter` */
    }
    cmd_init(&commande);
    sup_init(&supervision);
    scn_init(&scenario);
    ser_init(&serie, SER_RA4E2);
    tele_init(&telemetrie);
    mesurer_ik(&config);

    verrou = xSemaphoreCreateMutexStatic(&verrou_memoire);

    watchdog_demarrer(); /* le premier rafraîchissement vient environ 60 ms après le départ des tâches */

    /* Ordonnanceur suspendu : les tâches partent ensemble. */
    vTaskSuspendAll();
    taches[0] = xTaskCreateStatic(tache_commande, "commande", PILE_MOTS, NULL, PRIO_COMMANDE, piles[0], &tcb[0]);
    taches[1] =
        xTaskCreateStatic(tache_supervision, "supervision", PILE_MOTS, NULL, PRIO_SUPERVISION, piles[1], &tcb[1]);
    taches[2] = xTaskCreateStatic(tache_mesures, "mesures", PILE_MOTS, NULL, PRIO_MESURES, piles[2], &tcb[2]);
    taches[3] = xTaskCreateStatic(tache_liaison, "liaison", PILE_MOTS, NULL, PRIO_LIAISON, piles[3], &tcb[3]);
    taches[4] = xTaskCreateStatic(tache_console, "console", PILE_MOTS, NULL, PRIO_CONSOLE, piles[4], &tcb[4]);
    (void)xTaskResumeAll();
}
