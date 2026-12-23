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
 * La data flash s'écrit aussi hors du verrou, dans la tâche qui a reçu la commande (sauvegarder) : l'ACK
 * attend le vrai résultat. `verrou_memoire` empêche deux écritures à la fois.
 *
 * La tâche console n'est pas surveillée par le watchdog : c'est un outil de mise au point.
 *
 * Le bus des servos appartient à la tâche `commande`, hors du verrou : un échange dure environ
 * 2 ms. Avec le faux bras (choix_bras.h), le bus est libre et la console peut l'essayer.
 *
 * `commande` est réveillée par un timer matériel (cadence.h), les autres tâches par le tick de FreeRTOS.
 */
#include "app.h"

#include <stdbool.h>
#include <string.h>

#include "FreeRTOS.h"
#include "bras_servos.h"
#include "bras_simule.h"
#include "bsp_api.h"
#include "bus_sci.h"
#include "cadence.h"
#include "cause_reset.h"
#include "choix_bras.h"
#include "commande.h"
#include "console.h"
#include "flash_donnees.h"
#include "horloge.h"
#include "liaison_uart.h"
#include "rtt.h"
#include "scenario.h"
#include "semphr.h"
#include "serie.h"
#include "stockage.h"
#include "supervision.h"
#include "task.h"
#include "telemetrie.h"
#include "tension.h"
#include "tension_adc.h"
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

#define PERIODE_MESURES_MS  20U
#define DECALAGE_LIAISON_MS 9U /* pire cas : le calcul d'une ligne droite tombe sur le réveil de `commande` */
#define PILE_MOTS           384U
#define BOUCLE_TRAMES       50U /* `bus boucle` */
#define LED_VIE             0U /* LED1 : clignote à 1 Hz tant que la supervision tourne */
#define LED_DEFAUT          1U /* LED2 : allumée en DEFAUT */

volatile app_stats_t g_app_stats;

#if BRAS_REEL
#define BRAS_NOM "vrais servos"
#else
#define BRAS_NOM "faux bras"
#endif

extern bsp_leds_t g_bsp_leds;

static SemaphoreHandle_t verrou;
static SemaphoreHandle_t verrou_memoire; /* data flash : une écriture à la fois. Jamais pris avec `verrou` */
static TaskHandle_t taches[APP_NB_TACHES]; /* commande, supervision, mesures, liaison, console */

/* --- État partagé, protégé par `verrou` --------------------------------------------------- */
static controleur_t controleur;
static commande_t commande;
static supervision_t supervision;
static bras_simule_t bras;       /* faux bras seulement */
static cmd_mesures_t positions;  /* du bras choisi, à jour à chaque cycle */
static sup_mesures_t diagnostic; /* idem ; l'écart n'est pas rempli */
static tension_t tension;        /* alimentation des servos, lue sur A0 */
static bool tension_surveillee = (BRAS_REEL != 0); /* faux bras : A0 est souvent en l'air, `tension on` */
static bool servos_repondent;
static bool couple_possible;     /* MAINTIEN permis : toujours avec le faux bras, sinon bsv_pret() */
static cmd_sortie_t sortie;
static scenario_t scenario;
static bool demo_active;  /* le scénario pilote, sinon la console */
static bool bras_bloque;  /* demandé par la console */

/* À la tâche `commande` avec les vrais servos ; sinon son bus sert aux essais de la console. */
static bras_servos_t servos;
static uint8_t servos_trouves;

/* Protégé par `verrou_memoire`. */
static sto_t stockage;
static bool ecrit_pour_liaison;

/* À la tâche `liaison` ; la console lit seulement les compteurs. */
static serie_t serie;
static tele_t telemetrie;

/* --- Mesure du temps ---------------------------------------------------------------------- */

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

/* Tension pour les défauts et la télémétrie. Verrou pris par l'appelant. */
static uint16_t tension_alimentation(void)
{
    return tension_surveillee ? tension_recouper(tension_filtree(&tension), diagnostic.tension_mv, servos_repondent)
                              : diagnostic.tension_mv;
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
    const bool lancee = cadence_demarrer();
    configASSERT(lancee);
    (void)lancee; /* sinon aucun réveil : le watchdog redémarre la carte */
    uint32_t precedent = 0U;
    bool premier = true;
    for (;;)
    {
        /* Un cycle en retard est sauté, pas rattrapé : le bras n'accélère jamais pour compenser. */
        const uint32_t reveils = cadence_attendre();
        const uint32_t debut = horloge_us();
        retenir_max(&g_app_stats.reveil_max_us, cadence_retard_us());
        g_app_stats.cycles_sautes += reveils - 1U;
        geler_si_demande(CON_TACHE_COMMANDE);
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

        cmd_mesures_t mesures;
#if BRAS_REEL
        bsv_lire(&servos, &mesures);
        const uint32_t duree_lecture = us_depuis(debut);
#endif
        const uint32_t attente = horloge_us();
        prendre();
        retenir_max(&g_app_stats.verrou_max_us, us_depuis(attente));
#if !BRAS_REEL
        bras_lire(&bras, &mesures);
#endif
        cmd_cycle(&commande, &controleur, &mesures, &sortie);
#if BRAS_REEL
        const cmd_sortie_t a_ecrire = sortie;
        positions = mesures;
        bsv_diagnostic(&servos, &diagnostic);
        servos_repondent = bsv_repondent(&servos);
        couple_possible = bsv_pret(&servos);
#else
        bras_appliquer(&bras, &sortie);
        bras_lire(&bras, &positions);
        bras_diagnostic(&bras, &diagnostic);
#endif
        sup_signaler_vivante(&supervision, SUP_TACHE_COMMANDE);
        rendre();
#if BRAS_REEL
        const uint32_t ecriture = horloge_us();
        bsv_appliquer(&servos, &a_ecrire);
        bsv_diagnostiquer(&servos);
        retenir_max(&g_app_stats.bus_max_us, duree_lecture + us_depuis(ecriture));
#endif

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
        sup_mesures_t mesures = diagnostic;
        (void)memcpy(mesures.ecart, sortie.ecart, sizeof mesures.ecart);
        mesures.tension_mv = tension_alimentation();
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

/* Verrou pris, ou avant le départ des tâches. */
static void ajouter_mesure(bool lue, uint16_t brut)
{
    if (lue)
    {
        tension_ajouter(&tension, brut);
    }
    else
    {
        tension_echec(&tension);
    }
}

/* Tension de l'alimentation des servos : détecte l'arrêt d'urgence (ES-10). */
static void tache_mesures(void *arg)
{
    (void)arg;
    TickType_t reveil = xTaskGetTickCount();
    for (;;)
    {
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(PERIODE_MESURES_MS));
        geler_si_demande(CON_TACHE_MESURES);
        uint16_t brut = 0U;
        const bool lue = tension_adc_lire(&brut);
        prendre();
        ajouter_mesure(lue, brut);
        sup_signaler_vivante(&supervision, SUP_TACHE_MESURES);
        rendre();
    }
}

/* Les mesures utiles aux commandes. Verrou pris par l'appelant. */
static void lire_mesures(disp_mesures_t *mesures)
{
    (void)memcpy(mesures->angles, positions.angles, sizeof mesures->angles);
    mesures->pince = positions.pince;
    mesures->alimentation_presente = couple_possible && (tension_alimentation() >= DEFAUTS_TENSION_AU_MV);
}

/*
 * Le faux bras n'a ni charge, ni température, ni tension (sauf avec `tension on`) : 0.
 * Ses 6 servos répondent toujours. Verrou pris.
 */
static void lire_telemesures(tele_mesures_t *mesures)
{
    (void)memset(mesures, 0, sizeof *mesures);
    (void)memcpy(mesures->angles, positions.angles, sizeof mesures->angles);
    mesures->pince = positions.pince;
    if (tension_surveillee)
    {
        mesures->tension_mv = tension_alimentation();
    }
#if BRAS_REEL
    (void)memcpy(mesures->temperature, diagnostic.temperature, sizeof mesures->temperature);
    (void)memcpy(mesures->charge, diagnostic.charge, sizeof mesures->charge);
    mesures->servos_ok = (uint8_t)(BRAS_SERVOS_PRESENTS & (uint8_t)~diagnostic.servos_muets);
#else
    mesures->servos_ok = (uint8_t)((1U << TELE_NB_SERVOS) - 1U);
#endif
}

/* --- Data flash (EF-14) --------------------------------------------------------------------- */

/*
 * Une écriture dure plus longtemps que la période de la liaison, et `memoire effacer` plus longtemps
 * que le watchdog : sans ce signe de vie, la carte redémarrerait. Il ne cache pas un blocage, car
 * chaque opération a son propre délai dans le pilote.
 */
static void liaison_vivante(void)
{
    prendre();
    sup_signaler_vivante(&supervision, SUP_TACHE_LIAISON);
    rendre();
}

/* Après chaque opération sur un bloc : `mesures` et la console peuvent tourner. */
static void pause_memoire(void *ctx)
{
    (void)ctx;
    vTaskDelay(1U);
    if (ecrit_pour_liaison)
    {
        liaison_vivante();
    }
}

/* Écrit la sauvegarde demandée, s'il y en a une. Sans verrou : le cycle de commande continue. */
static void sauvegarder(disp_preparation_t *preparation, bool liaison)
{
    if (!preparation->utile || !preparation->a_ecrire)
    {
        return;
    }
    const uint32_t debut = horloge_us();
    while (xSemaphoreTake(verrou_memoire, pdMS_TO_TICKS(SUP_PERIODE_MS)) != pdTRUE)
    {
        if (liaison)
        {
            liaison_vivante(); /* la console écrit ou efface */
        }
    }
    ecrit_pour_liaison = liaison;
    sto_executer(&stockage, preparation);
    (void)xSemaphoreGive(verrou_memoire);
    retenir_max(&g_app_stats.memoire_max_us, us_depuis(debut));
}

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

    /* 2. Sans verrou : jusqu'à 2,5 ms pour une ligne droite, quelques dizaines de ms pour une sauvegarde. */
    disp_calculer(&preparation);
    sauvegarder(&preparation, true);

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
    sauvegarder(&preparation, false);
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
    console_stat(texte, "réveil par le GPT ", g_app_stats.reveil_max_us, " us   (< 100)\n");
    console_stat(texte, "cycles sautés     ", g_app_stats.cycles_sautes, "\n");
    console_stat(texte, "commande          ", g_app_stats.commande_max_us, " us\n");
#if BRAS_REEL
    console_stat(texte, "bus des servos    ", g_app_stats.bus_max_us, " us   (< 3000)\n");
#endif
    console_stat(texte, "attente du verrou ", g_app_stats.verrou_max_us, " us   (< 100)\n");
    console_stat(texte, "verrou, liaison   ", g_app_stats.liaison_verrou_max_us, " us   (< 100)\n");
    console_stat(texte, "ligne droite      ", g_app_stats.liaison_max_us, " us\n");
    console_stat(texte, "cinématique inv.  ", g_app_stats.ik_max_us, " us   (< 200)\n");
    console_stat(texte, "sauvegarde        ", g_app_stats.memoire_max_us, " us   (< 100000)\n");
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

/* Le bus n'est essayé ici qu'avec le faux bras : sinon il appartient à la tâche `commande`. */
static void console_bus(con_texte_t *texte)
{
#if !BRAS_REEL
    const servo_bus_config_t config = {bus_sci_io(), BUS_SCI_DELAI_US, false, 0U};
    (void)servo_bus_init(&servos.bus, &config);
    (void)servo_bus_detect_echo(&servos.bus);
    (void)servo_bus_detect(&servos.bus, &servos_trouves);
#endif
    con_ajouter_bus(texte, &servos.bus, servos_trouves, bus_sci_erreurs());
}

static void console_bus_boucle(con_texte_t *texte)
{
#if BRAS_REEL
    con_ajouter(texte, "refus : seulement avec le faux bras (choix_bras.h)\n");
#else
    const servo_bus_config_t config = {bus_sci_io(), BUS_SCI_DELAI_US, false, 0U};
    (void)servo_bus_init(&servos.bus, &config);
    const uint32_t debut = horloge_us();
    const uint32_t intactes = servo_bus_loopback(&servos.bus, BOUCLE_TRAMES);
    con_ajouter_boucle(texte, intactes, BOUCLE_TRAMES, us_depuis(debut));
#endif
}

static void console_tension(con_texte_t *texte)
{
    prendre();
    const tension_t copie = tension;
    const bool surveillee = tension_surveillee;
    rendre();
    con_ajouter_tension(texte, &copie, surveillee);
}

static void console_memoire(con_texte_t *texte, bool effacer)
{
    bool ok = true;
    if (effacer)
    {
        prendre();
        const etat_t etat = controleur.machine.etat;
        const statut_t statut = me_autoriser(&controleur.machine, ME_CMD_SAUVER);
        rendre();
        if (statut != STATUT_OK)
        {
            con_ajouter_resultat(texte, statut, etat);
            return;
        }
    }
    (void)xSemaphoreTake(verrou_memoire, portMAX_DELAY);
    if (effacer)
    {
        ecrit_pour_liaison = false;
        ok = sto_effacer(&stockage);
    }
    con_ajouter_memoire(texte, stockage.fiches, g_app_stats.memoire_max_us);
    (void)xSemaphoreGive(verrou_memoire);
    if (effacer)
    {
        con_ajouter(texte, ok ? "effacé : redémarre la carte pour retrouver les valeurs par défaut\n"
                              : "échec : la mémoire n'est pas toute effacée\n");
    }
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
        if (BRAS_REEL != 0) /* le scénario enchaîne des mouvements sans regarder autour de lui */
        {
            con_ajouter(texte, "refus : seulement avec le faux bras\n");
            break;
        }
        con_jog_abandonner(con);
        statut = console_demo(ordre->actif, &etat);
        con_ajouter_resultat(texte, statut, etat);
        break;
    case CON_BLOQUER:
        if (BRAS_REEL != 0)
        {
            con_ajouter(texte, "refus : seulement avec le faux bras\n");
            break;
        }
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
    case CON_BUS:
        console_bus(texte);
        break;
    case CON_BUS_BOUCLE:
        console_bus_boucle(texte);
        break;
    case CON_TENSION_ACTIVE:
        if (BRAS_REEL != 0)
        {
            con_ajouter(texte, "refus : toujours surveillée avec les vrais servos\n");
            break;
        }
        prendre();
        tension_surveillee = ordre->actif;
        rendre();
        con_ajouter(texte, "ok\n");
        break;
    case CON_MEMOIRE:
        console_memoire(texte, false);
        break;
    case CON_MEMOIRE_EFFACER:
        console_memoire(texte, true);
        break;
    case CON_TENSION:
        console_tension(texte);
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
    con_ajouter(&texte, "\nBras robotique, " BRAS_NOM ". Tape « aide ».\nDernier démarrage : ");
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

/* Prépare le bras choisi. Rend les défauts vus au démarrage. */
static uint16_t demarrer_bras(disp_config_t *config)
{
    uint16_t causes = 0U;
    const bool ouvert = bus_sci_ouvrir();
    configASSERT(ouvert);
    const bool adc_ouvert = tension_adc_ouvrir();
    configASSERT(adc_ouvert);
    (void)adc_ouvert; /* fermé, chaque lecture échoue : la tension est déclarée absente */
    tension_init(&tension);
    for (uint32_t i = 0U; i < TENSION_NB; i++)
    {
        uint16_t brut = 0U;
        const bool lue = tension_adc_lire(&brut);
        ajouter_mesure(lue, brut);
    }
#if BRAS_REEL
    bsv_config_t c = {.io = bus_sci_io(),
                      .delai_us = BUS_SCI_DELAI_US,
                      .presents = BRAS_SERVOS_PRESENTS,
                      .sens = BRAS_SENS,
                      .pince = {BRAS_PINCE_PAS_FERMEE, BRAS_PINCE_PAS_OUVERTE},
                      .calibre = (BRAS_CALIBRE != 0)};
    (void)memcpy(c.repos, config->repos, sizeof c.repos);
    if (!ouvert || !bsv_demarrer(&servos, &c, &servos_trouves))
    {
        causes = DEFAUT_SERVO_MUET;
    }
    config->info.servos_detectes = servos_trouves;
    positions = servos.positions;
    bsv_diagnostic(&servos, &diagnostic);
    servos_repondent = bsv_repondent(&servos);
    config->info.tension_servos = tension_alimentation();
    couple_possible = bsv_pret(&servos);
#else
    (void)ouvert;
    (void)config;
    bras_init(&bras);
    bras_lire(&bras, &positions);
    bras_diagnostic(&bras, &diagnostic);
    couple_possible = true;
#endif
    return causes;
}

/* Réglages gardés, sinon ceux par défaut. Avant disp_init(). */
static void relire_params(disp_config_t *config)
{
    static const sto_memoire_t acces = {.effacer = flash_donnees_effacer,
                                        .ecrire = flash_donnees_ecrire,
                                        .lire = flash_donnees_lire,
                                        .pause = pause_memoire};
    const bool ouverte = flash_donnees_ouvrir();
    configASSERT(ouverte);
    (void)ouverte; /* fermée, chaque écriture échoue et le dit ; la lecture marche */
    sto_init(&stockage, &acces);
    (void)sto_lire_params(&stockage, &config->params);
}

static void relire_sequences(const disp_config_t *config)
{
    for (uint8_t i = 0U; i < SEQ_NB_SEQUENCES; i++)
    {
        (void)sto_lire_sequence(&stockage, i, config->butees, &controleur.sequences);
    }
    disp_sequences_relues(&controleur);
}

void app_demarrer(void)
{
    static StaticSemaphore_t memoire_verrou;
    static StaticSemaphore_t memoire_verrou_flash;
    static StaticTask_t tcb[APP_NB_TACHES];
    static StackType_t piles[APP_NB_TACHES][PILE_MOTS] BSP_ALIGN_VARIABLE(BSP_STACK_ALIGNMENT);
    static disp_config_t config;

    rtt_init();
    g_app_stats.periode_min_us = UINT32_MAX;

    bras_config(&config);
    config.info.cause_reset = watchdog_cause_reset();
    g_app_stats.cause_reset = config.info.cause_reset;
    const uint16_t causes = demarrer_bras(&config);
    relire_params(&config);
    /* Hors de l'assert : il peut être désactivé (NDEBUG), pas l'initialisation. */
    statut_t statut = disp_init(&controleur, &config);
    if (statut == STATUT_OK)
    {
        relire_sequences(&config);
        statut = me_fin_init(&controleur.machine, causes);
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

    verrou = xSemaphoreCreateMutexStatic(&memoire_verrou);
    verrou_memoire = xSemaphoreCreateMutexStatic(&memoire_verrou_flash);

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
