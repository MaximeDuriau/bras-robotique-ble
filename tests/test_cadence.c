/**
 * @file test_cadence.c
 * @brief Tests de firmware/ra4e2/app/cadence.c, avec un faux FreeRTOS et un faux GPT (fakes/carte).
 */
#include <string.h>

#include "FreeRTOS.h"
#include "cadence.h"
#include "hal_data.h"
#include "horloge.h"
#include "unity.h"

gpt_instance_ctrl_t g_cadence_ctrl;
const timer_cfg_t g_cadence_cfg = {4U}; /* PCLKD / 16, comme sur la carte */

static int moi;
static uint32_t notifications; /* en attente */
static uint32_t us, compteur, depart_us;
static fsp_err_t ouverture, lancement;
static const char *suite; /* pendant que la tâche dort : 'g' = GPT, 'b' = bus des servos */
static uint32_t sommeils;

static void gpt(timer_event_t e)
{
    timer_callback_args_t a = {e};
    cadence_rappel(&a);
}

/* --- Faux FreeRTOS et faux FSP ------------------------------------------------------------ */

TaskHandle_t xTaskGetCurrentTaskHandle(void)
{
    return &moi;
}

void vTaskNotifyGiveFromISR(TaskHandle_t tache, BaseType_t *changer)
{
    TEST_ASSERT_EQUAL_PTR(&moi, tache);
    *changer = pdTRUE;
    notifications++;
}

uint32_t ulTaskNotifyTake(BaseType_t effacer, TickType_t delai)
{
    TEST_ASSERT_EQUAL(pdTRUE, effacer);
    TEST_ASSERT_EQUAL_UINT32(portMAX_DELAY, delai);
    if (notifications == 0U)
    {
        sommeils++;
        TEST_ASSERT_TRUE_MESSAGE(*suite != '\0', "la tâche dort pour toujours");
        if (*suite++ == 'g')
        {
            gpt(TIMER_EVENT_CYCLE_END);
        }
        else
        {
            notifications++;
        }
    }
    const uint32_t n = notifications;
    notifications = 0U;
    return n;
}

uint32_t horloge_us(void)
{
    return us;
}

fsp_err_t R_GPT_Open(gpt_instance_ctrl_t *ctrl, const timer_cfg_t *cfg)
{
    TEST_ASSERT_EQUAL_PTR(&g_cadence_ctrl, ctrl);
    TEST_ASSERT_EQUAL_PTR(&g_cadence_cfg, cfg);
    return ouverture;
}

fsp_err_t R_GPT_Start(gpt_instance_ctrl_t *ctrl)
{
    (void)ctrl;
    depart_us = us;
    return lancement;
}

fsp_err_t R_GPT_StatusGet(gpt_instance_ctrl_t *ctrl, timer_status_t *etat)
{
    (void)ctrl;
    etat->counter = compteur;
    return FSP_SUCCESS;
}

uint32_t R_FSP_SystemClockHzGet(int horloge)
{
    TEST_ASSERT_EQUAL(FSP_PRIV_CLOCK_PCLKD, horloge);
    return 100000000U;
}

void R_BSP_SoftwareDelay(uint32_t duree, uint32_t unite)
{
    TEST_ASSERT_EQUAL_UINT32(BSP_DELAY_UNITS_MICROSECONDS, unite);
    TEST_ASSERT_LESS_THAN_UINT32(1000U, duree);
    us += duree;
}

/* --- Tests -------------------------------------------------------------------------------- */

void setUp(void)
{
    notifications = 0U;
    sommeils = 0U;
    us = 12000U;
    ouverture = FSP_SUCCESS;
    lancement = FSP_SUCCESS;
    suite = "";
    TEST_ASSERT_TRUE(cadence_demarrer());
}

void tearDown(void) {}

static void test_un_top_un_cycle(void)
{
    suite = "ggg";
    for (int i = 0; i < 3; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(1U, cadence_attendre());
    }
    TEST_ASSERT_EQUAL_UINT32(3U, sommeils);
}

/* Le bus des servos réveille la même tâche : il ne doit jamais lancer un cycle. */
static void test_reveil_du_bus_ignore(void)
{
    notifications = 1U; /* reste d'un échange du cycle précédent */
    suite = "bbg";
    TEST_ASSERT_EQUAL_UINT32(1U, cadence_attendre());
    TEST_ASSERT_EQUAL_UINT32(3U, sommeils);
}

/* À l'inverse, le bus peut avaler la notification du GPT : le cycle n'est pas perdu. */
static void test_notification_avalee_par_le_bus(void)
{
    gpt(TIMER_EVENT_CYCLE_END);
    notifications = 0U;
    TEST_ASSERT_EQUAL_UINT32(1U, cadence_attendre());
    TEST_ASSERT_EQUAL_UINT32(0U, sommeils);
}

/* Trois tops pendant un cycle trop long : un seul réveil, et le compte des sauts est juste. */
static void test_cycles_sautes(void)
{
    gpt(TIMER_EVENT_CYCLE_END);
    gpt(TIMER_EVENT_CYCLE_END);
    gpt(TIMER_EVENT_CYCLE_END);
    TEST_ASSERT_EQUAL_UINT32(3U, cadence_attendre());
    suite = "g";
    TEST_ASSERT_EQUAL_UINT32(1U, cadence_attendre());
}

static void test_autre_evenement_ignore(void)
{
    gpt(TIMER_EVENT_CREST);
    TEST_ASSERT_EQUAL_UINT32(0U, notifications);
}

static void test_depart_a_mi_tick(void)
{
    static const uint32_t DEBUTS[] = {5000U, 5001U, 5499U, 5500U, 5501U, 5999U};
    for (size_t i = 0U; i < (sizeof DEBUTS / sizeof DEBUTS[0]); i++)
    {
        us = DEBUTS[i];
        TEST_ASSERT_TRUE(cadence_demarrer());
        TEST_ASSERT_EQUAL_UINT32(500U, depart_us % 1000U);
    }
}

static void test_refus_de_fsp(void)
{
    ouverture = 1;
    TEST_ASSERT_FALSE(cadence_demarrer());
    ouverture = FSP_SUCCESS;
    lancement = 1;
    TEST_ASSERT_FALSE(cadence_demarrer());
}

static void test_retard(void)
{
    compteur = 0U;
    TEST_ASSERT_EQUAL_UINT32(0U, cadence_retard_us());
    compteur = 25U; /* 6,25 pas par µs */
    TEST_ASSERT_EQUAL_UINT32(4U, cadence_retard_us());
    compteur = 62499U;
    TEST_ASSERT_EQUAL_UINT32(9999U, cadence_retard_us());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_un_top_un_cycle);
    RUN_TEST(test_reveil_du_bus_ignore);
    RUN_TEST(test_notification_avalee_par_le_bus);
    RUN_TEST(test_cycles_sautes);
    RUN_TEST(test_autre_evenement_ignore);
    RUN_TEST(test_depart_a_mi_tick);
    RUN_TEST(test_refus_de_fsp);
    RUN_TEST(test_retard);
    return UNITY_END();
}
