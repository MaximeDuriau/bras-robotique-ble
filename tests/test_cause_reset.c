/**
 * @file test_cause_reset.c
 * @brief Tests de firmware/ra4e2/safety/cause_reset.c (ES-09).
 */
#include "cause_reset.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void test_causes(void)
{
    static const struct
    {
        uint8_t rstsr0;
        uint16_t rstsr1;
        uint8_t rstsr2;
        uint8_t cause;
        const char *cas;
    } CAS[] = {
        {0x01U, 0x0000U, 0U, CAUSE_ALIMENTATION, "mise sous tension"},
        {0x01U, 0x0007U, 1U, CAUSE_ALIMENTATION, "la mise sous tension passe avant tout"},
        {0x00U, 0x0002U, 1U, CAUSE_WATCHDOG, "WDT"},
        {0x00U, 0x0001U, 1U, CAUSE_WATCHDOG, "IWDT"},
        {0x00U, 0x0006U, 1U, CAUSE_WATCHDOG, "le watchdog passe avant le logiciel"},
        {0x00U, 0x0004U, 1U, CAUSE_LOGICIEL, "logiciel"},
        {0x00U, 0x0004U, 0U, CAUSE_LOGICIEL, "logiciel, sans la marque"},
        {0x00U, 0x0000U, 1U, CAUSE_BROCHE, "bouton reset"},
        {0x00U, 0x0000U, 0U, CAUSE_INCONNUE, "rien, sans la marque de notre programme"},
        {0x02U, 0x0000U, 1U, CAUSE_INCONNUE, "baisse de tension"},
        {0x00U, 0x0100U, 1U, CAUSE_INCONNUE, "parité de la RAM"},
    };
    for (size_t i = 0U; i < (sizeof CAS / sizeof CAS[0]); i++)
    {
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(CAS[i].cause, cause_reset(CAS[i].rstsr0, CAS[i].rstsr1, CAS[i].rstsr2),
                                        CAS[i].cas);
    }
}

/* Codes fixés par le protocole (doc 03 § 5.3, `cause_reset`). */
static void test_codes_du_protocole(void)
{
    TEST_ASSERT_EQUAL_UINT8(0U, CAUSE_ALIMENTATION);
    TEST_ASSERT_EQUAL_UINT8(1U, CAUSE_WATCHDOG);
    TEST_ASSERT_EQUAL_UINT8(2U, CAUSE_LOGICIEL);
    TEST_ASSERT_EQUAL_UINT8(3U, CAUSE_BROCHE);
    TEST_ASSERT_EQUAL_UINT8(255U, CAUSE_INCONNUE);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_causes);
    RUN_TEST(test_codes_du_protocole);
    return UNITY_END();
}
