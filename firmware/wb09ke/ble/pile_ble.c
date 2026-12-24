/**
 * @file pile_ble.c
 * @brief Service « Robot Arm » sur la pile Bluetooth de ST. Voir pile_ble.h.
 */
#include "pile_ble.h"

#include "app_conf.h"
#include "ble.h"
#include "ble_evt.h"
#include "blenvm.h"
#include "bleplat.h"
#include "compiler.h"
#include "gap_profile.h"
#include "gatt_profile.h"
#include "hw_rng.h"
#include "main.h"
#include "nvm_db.h"
#include "pka_manager.h"
#include "radio.h"

/* Doc 04 § 1. Advertising × 0,625 ms, connexion × 1,25 ms, coupure × 10 ms. */
#define ADV_RAPIDE        160U /* 100 ms */
#define ADV_LENT          1600U /* 1 s */
#define ADV_RAPIDE_MS     30000U
#define ADV_REESSAI_MS    1000U
#define CONN_INTERVAL_MIN 24U  /* 30 ms */
#define CONN_INTERVAL_MAX 40U  /* 50 ms */
#define CONN_COUPURE      100U /* 1 s */
#define CONN_ATTENTE_MS   3000U /* laisser le client découvrir le service avant de négocier */

#define SANS_CONNEXION 0xFFFFU

#define CLE_ABSENTE_ICI 0x03U /* aci_gap_pairing_complete_event : LTK missing on local device */

enum
{
    ETAPE_MODULES = 1,
    ETAPE_PILE,
    ETAPE_PUISSANCE,
    ETAPE_GATT,
    ETAPE_GAP,
    ETAPE_NOM,
    ETAPE_SERVICE,
    ETAPE_ADVERTISING,
    ETAPE_SECURITE
};

/* --- Table du service (doc 04 § 2) ----------------------------------------------------------- */

/* b485nnnn-9364-481c-8e1a-136089e05923, octet de poids faible d'abord. */
#define UUID_OCTETS(n) \
    0x23, 0x59, 0xe0, 0x89, 0x60, 0x13, 0x1a, 0x8e, 0x1c, 0x48, 0x64, 0x93, (n), 0x00, 0x85, 0xb4
#define UUID_SERVICE UUID_OCTETS(0x01)

/* Nom lisible de chaque caractéristique, affiché par nRF Connect. */
#define NOM(id, texte)                                                                             \
    static const uint8_t nom_##id[] = texte;                                                       \
    static const ble_gatt_val_buffer_def_t val_nom_##id = {                                        \
        .val_len = sizeof(nom_##id) - 1U, .buffer_len = sizeof(nom_##id) - 1U, .buffer_p = (uint8_t *)nom_##id}

#define DESCR_NOM(id)                                                                              \
    {                                                                                              \
        .properties = BLE_GATT_SRV_DESCR_PROP_READ, .permissions = BLE_GATT_SRV_PERM_NONE,         \
        .min_key_size = BLE_GATT_SRV_MIN_ENCRY_KEY_SIZE,                                           \
        .uuid = BLE_UUID_INIT_16(BLE_GATT_SRV_CHAR_USER_DESCR_TYPE_UUID),                          \
        .val_buffer_p = (ble_gatt_val_buffer_def_t *)&val_nom_##id                                 \
    }

#define DESCRS(id, texte)                                                                          \
    NOM(id, texte);                                                                                \
    static ble_gatt_descr_def_t descrs_##id[] = {DESCR_NOM(id)}

/* Le CCCD d'abord : il est à la valeur + 1. */
#define DESCRS_NOTIFIEE(id, texte)                                                                 \
    NOM(id, texte);                                                                                \
    BLE_GATT_SRV_CCCD_BUFFER_DECLARE(id, CFG_BLE_NUM_RADIO_TASKS, BLE_GATT_SRV_OP_MODIFIED_EVT_ENABLE_FLAG); \
    static ble_gatt_descr_def_t descrs_##id[] = {                                                  \
        {BLE_GATT_SRV_CCCD_DEF_STR_FIELDS(id, CFG_BLE_NUM_RADIO_TASKS, BLE_GATT_SRV_CCCD_PERM_DEFAULT)}, \
        DESCR_NOM(id)}

/* Écrire exige un appareil appairé avec le code, clé de 128 bits (ESB-01). Lire reste ouvert.
 * Sans tampon : la pile nous demande chaque valeur et nous confie chaque écriture. */
#define CARAC(id, numero, props)                                                                   \
    {                                                                                              \
        .properties = (props),                                                                     \
        .permissions = (((props) & (ECRIRE | SANS_REP)) != 0U) ? BLE_GATT_SRV_PERM_AUTHEN_WRITE : BLE_GATT_SRV_PERM_NONE, \
        .min_key_size = CFG_ENCRYPTION_KEY_SIZE_MIN, .uuid = BLE_UUID_INIT_128(UUID_OCTETS(numero)), \
        .descrs = {.descr_count = sizeof(descrs_##id) / sizeof(descrs_##id[0]), .descrs_p = descrs_##id} \
    }

#define LIRE     BLE_GATT_SRV_CHAR_PROP_READ
#define ECRIRE   BLE_GATT_SRV_CHAR_PROP_WRITE
#define SANS_REP BLE_GATT_SRV_CHAR_PROP_WRITE_NO_RESP
#define NOTIFIER BLE_GATT_SRV_CHAR_PROP_NOTIFY

DESCRS(mode, "Mode");
DESCRS(pince, "Pince");
DESCRS(articulaire, "Mouvement articulaire");
DESCRS(cartesien, "Mouvement cartésien");
DESCRS(jog, "Jog");
DESCRS(commande, "Commande système");
DESCRS(sequence, "Séquence");
DESCRS_NOTIFIEE(tele_articulaire, "Télémétrie articulaire");
DESCRS_NOTIFIEE(tele_pose, "Télémétrie pose");
DESCRS(parametres, "Paramètres");
DESCRS_NOTIFIEE(statut, "Statut passerelle");
DESCRS(informations, "Informations");

/* Dans l'ordre de srv_carac_t. */
static const ble_gatt_chr_def_t caracs[SRV_NB] = {
    [SRV_MODE] = CARAC(mode, 0x02, ECRIRE),
    [SRV_PINCE] = CARAC(pince, 0x03, LIRE | ECRIRE),
    [SRV_MVT_ARTICULAIRE] = CARAC(articulaire, 0x04, ECRIRE),
    [SRV_MVT_CARTESIEN] = CARAC(cartesien, 0x05, ECRIRE),
    [SRV_JOG] = CARAC(jog, 0x06, SANS_REP),
    [SRV_COMMANDE] = CARAC(commande, 0x07, ECRIRE),
    [SRV_SEQUENCE] = CARAC(sequence, 0x08, ECRIRE),
    [SRV_TELE_ARTICULAIRE] = CARAC(tele_articulaire, 0x09, NOTIFIER),
    [SRV_TELE_POSE] = CARAC(tele_pose, 0x0a, NOTIFIER),
    [SRV_PARAMETRES] = CARAC(parametres, 0x0b, LIRE | ECRIRE),
    [SRV_STATUT] = CARAC(statut, 0x0c, LIRE | NOTIFIER),
    [SRV_INFORMATIONS] = CARAC(informations, 0x0d, LIRE),
};

static const ble_gatt_srv_def_t service_bras = {
    .type = BLE_GATT_SRV_PRIMARY_SRV_TYPE,
    .uuid = BLE_UUID_INIT_128(UUID_SERVICE),
    .chrs = {.chrs_p = (ble_gatt_chr_def_t *)caracs, .chr_count = SRV_NB},
};

/* --- État ------------------------------------------------------------------------------------ */

NO_INIT(static uint32_t memoire_pile[BLE_DYN_ALLOC_SIZE >> 2]);

static service_t *srv;
static ble_etat_t etat;
static appairage_t appairage;
static uint16_t poignees[SRV_NB]; /* de la valeur ; le CCCD est à + 1 */
static uint16_t connexion = SANS_CONNEXION;
static uint32_t t_connexion;
static bool negocie;

static enum { ADV_ARRETE, ADV_EN_RAPIDE, ADV_EN_LENT } adv;
static uint32_t t_adv;

/* La pile garde ces deux adresses : ne pas les mettre sur la pile d'appels. */
static uint8_t donnees_adv[] = {
    2, AD_TYPE_FLAGS, FLAG_BIT_LE_GENERAL_DISCOVERABLE_MODE | FLAG_BIT_BR_EDR_NOT_SUPPORTED,
    17, AD_TYPE_128_BIT_SERV_UUID_CMPLT_LIST, UUID_SERVICE};
static uint8_t donnees_scan[] = {8, AD_TYPE_COMPLETE_LOCAL_NAME, 'A', 'r', 'm', 'C', 't', 'r', 'l'};
_Static_assert(sizeof(donnees_scan) == sizeof(PILE_BLE_NOM) + 1U, "nom de la réponse au scan");

static bool ok(tBleStatus code, uint8_t etape)
{
    if (code == BLE_STATUS_SUCCESS)
    {
        return true;
    }
    if ((etat.erreur != code) || (etat.etape != etape))
    {
        etat.erreur = code;
        etat.etape = etape;
        etat.changements++;
    }
    return false;
}

/* --- Démarrage ------------------------------------------------------------------------------- */

static bool demarrer_pile(void)
{
    static const BLE_STACK_InitTypeDef REGLAGES = {
        .BLEStartRamAddress = (uint8_t *)memoire_pile,
        .TotalBufferSize = BLE_DYN_ALLOC_SIZE,
        .NumAttrRecords = CFG_BLE_NUM_GATT_ATTRIBUTES,
        .MaxNumOfClientProcs = CFG_BLE_NUM_OF_CONCURRENT_GATT_CLIENT_PROC,
        .NumOfRadioTasks = CFG_BLE_NUM_RADIO_TASKS,
        .NumOfEATTChannels = CFG_BLE_NUM_EATT_CHANNELS,
        .NumBlockCount = CFG_BLE_MBLOCKS_COUNT,
        .ATT_MTU = CFG_BLE_ATT_MTU_MAX,
        .MaxConnEventLength = CFG_BLE_CONN_EVENT_LENGTH_MAX,
        .SleepClockAccuracy = CFG_BLE_SLEEP_CLOCK_ACCURACY,
        .NumOfAdvDataSet = CFG_BLE_NUM_ADV_SETS,
        .NumOfSubeventsPAwR = CFG_BLE_NUM_PAWR_SUBEVENTS,
        .MaxPAwRSubeventDataCount = CFG_BLE_PAWR_SUBEVENT_DATA_COUNT_MAX,
        .NumOfAuxScanSlots = CFG_BLE_NUM_AUX_SCAN_SLOTS,
        .FilterAcceptListSizeLog2 = CFG_BLE_FILTER_ACCEPT_LIST_SIZE_LOG2,
        .L2CAP_MPS = CFG_BLE_COC_MPS_MAX,
        .L2CAP_NumChannels = CFG_BLE_COC_NBR_MAX,
        .NumOfSyncSlots = CFG_BLE_NUM_SYNC_SLOTS,
        .CTE_MaxNumAntennaIDs = CFG_BLE_NUM_CTE_ANTENNA_IDS_MAX,
        .CTE_MaxNumIQSamples = CFG_BLE_NUM_CTE_IQ_SAMPLES_MAX,
        .NumOfSyncBIG = CFG_BLE_NUM_SYNC_BIG_MAX,
        .NumOfBrcBIG = CFG_BLE_NUM_BRC_BIG_MAX,
        .NumOfSyncBIS = CFG_BLE_NUM_SYNC_BIS_MAX,
        .NumOfBrcBIS = CFG_BLE_NUM_BRC_BIS_MAX,
        .NumOfCIG = CFG_BLE_NUM_CIG_MAX,
        .NumOfCIS = CFG_BLE_NUM_CIS_MAX,
        .isr0_fifo_size = CFG_BLE_ISR0_FIFO_SIZE,
        .isr1_fifo_size = CFG_BLE_ISR1_FIFO_SIZE,
        .user_fifo_size = CFG_BLE_USER_FIFO_SIZE};
    BLE_STACK_InitTypeDef reglages = REGLAGES;
    return ok(BLE_STACK_Init(&reglages), ETAPE_PILE);
}

static bool demarrer_profils(void)
{
    static uint8_t nom[] = PILE_BLE_NOM;
    uint16_t p1;
    uint16_t p2;
    uint16_t p3;
    return ok(aci_hal_set_tx_power_level(0, CFG_TX_POWER), ETAPE_PUISSANCE) &&
           ok(aci_gatt_srv_profile_init(GATT_INIT_SERVICE_CHANGED_BIT, &p1), ETAPE_GATT) &&
           ok(aci_gap_init(0, CFG_BD_ADDRESS_TYPE), ETAPE_GAP) &&
           ok(aci_gap_profile_init(GAP_PERIPHERAL_ROLE, 0, &p1, &p2, &p3), ETAPE_GAP) &&
           ok(Gap_profile_set_dev_name(0, sizeof(nom) - 1U, nom), ETAPE_NOM);
}

/* La pile nous demande notre accord pour chaque appairage, même d'un appareil connu (ESB-02). */
static bool demarrer_securite(void)
{
    return ok(aci_gap_set_io_capability(CFG_IO_CAPABILITY), ETAPE_SECURITE) &&
           ok(aci_gap_set_security_requirements(CFG_BONDING_MODE, CFG_MITM_PROTECTION, CFG_SC_SUPPORT,
                                                CFG_KEYPRESS_NOTIFICATION_SUPPORT, CFG_ENCRYPTION_KEY_SIZE_MIN,
                                                CFG_ENCRYPTION_KEY_SIZE_MAX, GAP_PAIRING_RESP_FOR_ALL),
              ETAPE_SECURITE);
}

static BLEEVT_EvtAckStatus_t evenement_gatt(aci_blecore_event *evt);

bool pile_ble_demarrer(service_t *service)
{
    srv = service;
    if (srv == NULL)
    {
        return false;
    }
    apr_init(&appairage);
    radio_demarrer();
    BLENVM_Init();
    if (PKAMGR_Init() == PKAMGR_ERROR)
    {
        return ok(BLE_STATUS_FAILED, ETAPE_MODULES);
    }
    if (!demarrer_pile() || !demarrer_profils() || !demarrer_securite())
    {
        return false;
    }
    if (BLEEVT_RegisterGattEvtHandler(evenement_gatt) != 0)
    {
        return ok(BLE_STATUS_FAILED, ETAPE_SERVICE);
    }
    if (!ok(aci_gatt_srv_add_service((ble_gatt_srv_def_t *)&service_bras), ETAPE_SERVICE))
    {
        return false;
    }
    for (size_t i = 0U; i < (size_t)SRV_NB; i++)
    {
        poignees[i] = (uint16_t)(aci_gatt_srv_get_char_decl_handle((ble_gatt_chr_def_t *)&caracs[i]) + 1U);
    }
    return true;
}

/* --- Visibilité ------------------------------------------------------------------------------ */

static bool diffuser(uint16_t intervalle)
{
    Advertising_Set_Parameters_t jeu = {0};
    return ok(aci_gap_set_advertising_configuration(
                  0, GAP_MODE_GENERAL_DISCOVERABLE,
                  HCI_ADV_EVENT_PROP_LEGACY | HCI_ADV_EVENT_PROP_CONNECTABLE | HCI_ADV_EVENT_PROP_SCANNABLE, intervalle,
                  intervalle, HCI_ADV_CH_ALL, 0, NULL, HCI_ADV_FILTER_NONE, 0, HCI_PHY_LE_1M, 0, HCI_PHY_LE_1M, 0, 0),
              ETAPE_ADVERTISING) &&
           ok(aci_gap_set_advertising_data(0, ADV_COMPLETE_DATA, sizeof donnees_adv, donnees_adv), ETAPE_ADVERTISING) &&
           ok(aci_gap_set_scan_response_data(0, sizeof donnees_scan, donnees_scan), ETAPE_ADVERTISING) &&
           ok(aci_gap_set_advertising_enable(ENABLE, 1, &jeu), ETAPE_ADVERTISING);
}

/* Rapide pendant 30 s, puis lent. Jamais pendant une connexion : un seul client à la fois. */
static void gerer_visibilite(uint32_t maintenant)
{
    static bool essaye;
    if (connexion != SANS_CONNEXION)
    {
        adv = ADV_ARRETE; /* la pile arrête d'elle-même à la connexion */
        essaye = false;
        return;
    }
    if (adv == ADV_ARRETE)
    {
        if (!essaye || ((maintenant - t_adv) >= ADV_REESSAI_MS))
        {
            essaye = true;
            t_adv = maintenant;
            adv = diffuser(ADV_RAPIDE) ? ADV_EN_RAPIDE : ADV_ARRETE;
        }
    }
    else if ((adv == ADV_EN_RAPIDE) && ((maintenant - t_adv) >= ADV_RAPIDE_MS))
    {
        /* Un client peut arriver juste avant l'arrêt : sa connexion attend alors dans la pile. */
        (void)aci_gap_set_advertising_enable(DISABLE, 0, NULL);
        t_adv = maintenant;
        adv = diffuser(ADV_LENT) ? ADV_EN_LENT : ADV_ARRETE;
    }
    else
    {
        /* rien à changer */
    }
}

/* --- Connexion ------------------------------------------------------------------------------- */

static void connecte(uint8_t statut, uint16_t poignee, uint16_t intervalle, uint16_t coupure)
{
    if (statut != BLE_STATUS_SUCCESS)
    {
        return;
    }
    if (connexion != SANS_CONNEXION)
    {
        (void)aci_gap_terminate(poignee, BLE_ERROR_TERMINATED_REMOTE_USER); /* un seul client à la fois */
        return;
    }
    /* Déjà arrêté par la pile, sauf si le passage en lent est tombé au même moment. */
    (void)aci_gap_set_advertising_enable(DISABLE, 0, NULL);
    connexion = poignee;
    t_connexion = HAL_GetTick();
    apr_connexion(&appairage, true, t_connexion);
    negocie = false;
    etat.connecte = true;
    etat.refuse = false;
    etat.intervalle = intervalle;
    etat.coupure = coupure;
    etat.changements++;
    srv_connexion(srv, true);
}

static void deconnecte(uint16_t poignee, uint8_t raison)
{
    if (poignee != connexion)
    {
        return;
    }
    connexion = SANS_CONNEXION;
    etat.connecte = false;
    etat.raison = raison;
    apr_connexion(&appairage, false, HAL_GetTick());
    etat.changements++;
    srv_connexion(srv, false);
}

static bool reglages_obtenus(void)
{
    return (etat.coupure == CONN_COUPURE) && (etat.intervalle >= CONN_INTERVAL_MIN) &&
           (etat.intervalle <= CONN_INTERVAL_MAX);
}

/* Une coupure détectée en 1 s arrête le bras plus tôt (ES-03). Le client peut refuser. */
static void negocier(uint32_t maintenant)
{
    if ((connexion == SANS_CONNEXION) || negocie || ((maintenant - t_connexion) < CONN_ATTENTE_MS))
    {
        return;
    }
    negocie = true;
    if (!reglages_obtenus())
    {
        (void)aci_l2cap_connection_parameter_update_req(connexion, CONN_INTERVAL_MIN, CONN_INTERVAL_MAX, 0, CONN_COUPURE);
    }
}

/* --- Appairage ------------------------------------------------------------------------------- */

/* Niveau 4 : LE Secure Connections, code vérifié, clé de 128 bits. */
static bool liaison_securisee(void)
{
    uint8_t mode;
    uint8_t niveau;
    if (!appairage.securise && (connexion != SANS_CONNEXION) &&
        (aci_gap_get_security_level(connexion, &mode, &niveau) == BLE_STATUS_SUCCESS) &&
        (niveau == GAP_SECURITY_LEVEL_4))
    {
        apr_securiser(&appairage);
    }
    return appairage.securise;
}

static void donner_code(uint16_t poignee)
{
    uint32_t alea = 0U;
    for (unsigned essai = 0U; essai < 4U; essai++)
    {
        if ((HW_RNG_GetRandom32(&alea) == HW_RNG_SUCCESS) && apr_tirer(&appairage, alea))
        {
            (void)ok(aci_gap_passkey_resp(poignee, appairage.code), ETAPE_SECURITE);
            return;
        }
    }
    (void)aci_gap_terminate(poignee, BLE_ERROR_TERMINATED_REMOTE_USER); /* pas de hasard, pas de code */
}

static void evenement_appairage(const aci_blecore_event *evt)
{
    const void *donnees = evt->data;
    switch (evt->ecode)
    {
    case ACI_GAP_PAIRING_VSEVT_CODE:
    {
        const aci_gap_pairing_event_rp0 *e = donnees;
        const bool accepte = (e->Connection_Handle == connexion) && apr_demande(&appairage, HAL_GetTick());
        (void)ok(aci_gap_pairing_resp(e->Connection_Handle, accepte ? 1U : 0U), ETAPE_SECURITE);
        break;
    }
    case ACI_GAP_PASSKEY_REQ_VSEVT_CODE:
        donner_code(((const aci_gap_passkey_req_event_rp0 *)donnees)->Connection_Handle);
        break;
    case ACI_GAP_PAIRING_COMPLETE_VSEVT_CODE:
    {
        const aci_gap_pairing_complete_event_rp0 *e = donnees;
        if (e->Connection_Handle != connexion)
        {
            break;
        }
        if (e->Status == CLE_ABSENTE_ICI)
        {
            apr_cle_perdue(&appairage);
        }
        apr_fin(&appairage, e->Status == BLE_STATUS_SUCCESS, HAL_GetTick());
        break;
    }
    default:
        break;
    }
}

/* Un client qui ne sécurise pas la liaison ne garde pas la seule place. */
static void surveiller_securite(uint32_t maintenant)
{
    (void)liaison_securisee();
    if (apr_cycle(&appairage, maintenant))
    {
        (void)aci_gap_terminate(connexion, BLE_ERROR_TERMINATED_REMOTE_USER);
    }
}

void pile_ble_ouvrir_appairage(void)
{
    apr_ouvrir(&appairage, HAL_GetTick());
}

bool pile_ble_oublier(void)
{
    apr_fermer(&appairage, HAL_GetTick());
    const bool fait = ok(aci_gap_clear_security_db(), ETAPE_SECURITE);
    if (connexion != SANS_CONNEXION)
    {
        (void)aci_gap_terminate(connexion, BLE_ERROR_TERMINATED_REMOTE_USER); /* sinon il resterait autorisé */
    }
    return fait;
}

appairage_t *pile_ble_appairage(void)
{
    return &appairage;
}

/* --- Événements ------------------------------------------------------------------------------ */

/* @return SRV_NB si l'attribut n'est pas la valeur d'une de nos caractéristiques. */
static srv_carac_t trouver(uint16_t poignee)
{
    srv_carac_t c = SRV_MODE;
    while ((c < SRV_NB) && (poignees[c] != poignee))
    {
        c++;
    }
    return c;
}

static BLEEVT_EvtAckStatus_t lecture(const aci_gatt_srv_read_event_rp0 *e)
{
    uint8_t valeur[SRV_VALEUR_MAX];
    size_t n;
    const srv_carac_t c = trouver(e->Attribute_Handle);
    if (c == SRV_NB)
    {
        return BLEEVT_NoAck;
    }
    uint8_t code = (uint8_t)srv_lire(srv, c, valeur, &n);
    const size_t debut = e->Data_Offset;
    if ((code == (uint8_t)SRV_OK) && (debut > n))
    {
        code = BLE_ATT_ERR_INVALID_OFFSET;
    }
    const bool bon = (code == (uint8_t)SRV_OK);
    (void)aci_gatt_srv_resp(e->Connection_Handle, e->CID, e->Attribute_Handle, code, bon ? (uint16_t)(n - debut) : 0U,
                            bon ? &valeur[debut] : NULL);
    return BLEEVT_Ack;
}

static BLEEVT_EvtAckStatus_t ecriture(const aci_gatt_srv_write_event_rp0 *e)
{
    const srv_carac_t c = trouver(e->Attribute_Handle);
    if (c == SRV_NB)
    {
        return BLEEVT_NoAck;
    }
    /* La pile a déjà vérifié la permission de l'attribut : deuxième barrière avant le bras. */
    const uint8_t code = liaison_securisee() ? (uint8_t)srv_ecrire(srv, c, e->Data, e->Data_Length)
                                             : (uint8_t)BLE_ATT_ERR_INSUFF_AUTHENTICATION;
    if (e->Resp_Needed == 1U)
    {
        (void)aci_gatt_srv_resp(e->Connection_Handle, e->CID, e->Attribute_Handle, code, 0, NULL);
    }
    return BLEEVT_Ack;
}

static BLEEVT_EvtAckStatus_t abonnement(const aci_gatt_srv_attribute_modified_event_rp0 *e)
{
    const srv_carac_t c = trouver((uint16_t)(e->Attr_Handle - 1U));
    if ((c == SRV_NB) || ((caracs[c].properties & NOTIFIER) == 0U) || (e->Attr_Data_Length == 0U))
    {
        return BLEEVT_NoAck;
    }
    srv_abonner(srv, c, (e->Attr_Data[0] & BLE_GATT_SRV_CCCD_NOTIFICATION) != 0U);
    return BLEEVT_Ack;
}

static BLEEVT_EvtAckStatus_t evenement_gatt(aci_blecore_event *evt)
{
    const void *donnees = evt->data;
    switch (evt->ecode)
    {
    case ACI_GATT_SRV_READ_VSEVT_CODE:
        return lecture(donnees);
    case ACI_GATT_SRV_WRITE_VSEVT_CODE:
        return ecriture(donnees);
    case ACI_GATT_SRV_ATTRIBUTE_MODIFIED_VSEVT_CODE:
        return abonnement(donnees);
    case ACI_ATT_SRV_PREPARE_WRITE_REQ_VSEVT_CODE:
    {
        /* Écritures en plusieurs morceaux : inutiles ici, aucune valeur ne dépasse 20 octets. */
        const aci_att_srv_prepare_write_req_event_rp0 *e = donnees;
        (void)aci_gatt_srv_resp(e->Connection_Handle, e->CID, e->Attribute_Handle, BLE_ATT_ERR_REQ_NOT_SUPP, 0, NULL);
        return BLEEVT_Ack;
    }
    case ACI_ATT_SRV_EXEC_WRITE_REQ_VSEVT_CODE:
    {
        const aci_att_srv_exec_write_req_event_rp0 *e = donnees;
        (void)aci_gatt_srv_resp(e->Connection_Handle, e->CID, 0, BLE_ATT_ERR_NONE, 0, NULL);
        return BLEEVT_Ack;
    }
    default:
        return BLEEVT_NoAck;
    }
}

static void evenement_le(const hci_le_meta_event *evt)
{
    const void *donnees = evt->data;
    switch (evt->subevent)
    {
    case HCI_LE_CONNECTION_COMPLETE_SUBEVT_CODE:
    {
        const hci_le_connection_complete_event_rp0 *e = donnees;
        connecte(e->Status, e->Connection_Handle, e->Connection_Interval, e->Supervision_Timeout);
        break;
    }
    case HCI_LE_ENHANCED_CONNECTION_COMPLETE_SUBEVT_CODE:
    {
        const hci_le_enhanced_connection_complete_event_rp0 *e = donnees;
        connecte(e->Status, e->Connection_Handle, e->Connection_Interval, e->Supervision_Timeout);
        break;
    }
    case HCI_LE_CONNECTION_UPDATE_COMPLETE_SUBEVT_CODE:
    {
        const hci_le_connection_update_complete_event_rp0 *e = donnees;
        if ((e->Status == BLE_STATUS_SUCCESS) && (e->Connection_Handle == connexion))
        {
            etat.intervalle = e->Connection_Interval;
            etat.coupure = e->Supervision_Timeout;
            if (reglages_obtenus())
            {
                etat.refuse = false; /* Windows refuse d'abord, puis les applique quand même */
            }
            etat.changements++;
        }
        break;
    }
    default:
        break;
    }
}

/* Appelée par ble_evt.c pour tout ce que evenement_gatt() n'a pas pris. */
void BLEEVT_App_Notification(const hci_pckt *paquet)
{
    if ((paquet->type != HCI_EVENT_PKT_TYPE) && (paquet->type != HCI_EVENT_EXT_PKT_TYPE))
    {
        return;
    }
    const hci_event_pckt *evt = (const hci_event_pckt *)paquet->data;
    const void *donnees = (paquet->type == HCI_EVENT_PKT_TYPE)
                              ? (const void *)evt->data
                              : (const void *)((const hci_event_ext_pckt *)paquet->data)->data;
    switch (evt->evt) /* même place dans les deux formats */
    {
    case HCI_DISCONNECTION_COMPLETE_EVT_CODE:
    {
        const hci_disconnection_complete_event_rp0 *e = donnees;
        deconnecte(e->Connection_Handle, e->Reason);
        break;
    }
    case HCI_LE_META_EVT_CODE:
        evenement_le(donnees);
        break;
    case HCI_VENDOR_EVT_CODE:
    {
        const aci_blecore_event *b = donnees;
        if (b->ecode == ACI_L2CAP_CONNECTION_UPDATE_RESP_VSEVT_CODE)
        {
            const aci_l2cap_connection_update_resp_event_rp0 *e = (const void *)b->data;
            if (e->Result != 0U)
            {
                etat.refuse = true;
                etat.changements++;
            }
        }
        else
        {
            evenement_appairage(b);
        }
        break;
    }
    case HCI_HARDWARE_ERROR_EVT_CODE:
        /* La radio est perdue : repartir de zéro. La RA4E2 arrête le bras en 300 ms (ES-02). */
        NVIC_SystemReset();
        break;
    default:
        break;
    }
}

/* --- Boucle ---------------------------------------------------------------------------------- */

static void notifier(void)
{
    uint8_t valeur[SRV_VALEUR_MAX];
    srv_carac_t c;
    size_t n;
    while ((connexion != SANS_CONNEXION) && srv_notification(srv, &c, valeur, &n))
    {
        if (aci_gatt_srv_notify(connexion, BLE_GATT_UNENHANCED_ATT_L2CAP_CID, poignees[c], GATT_NOTIFICATION, (uint16_t)n,
                                valeur) != BLE_STATUS_SUCCESS)
        {
            break; /* plus de place : elle reste due, on réessaie au tour suivant */
        }
        srv_notifiee(srv, c);
    }
}

void pile_ble_cycle(uint32_t maintenant_ms)
{
    HAL_RADIO_TIMER_Tick();
    BLE_STACK_Tick();
    NVMDB_Tick();
    surveiller_securite(HAL_GetTick());
    notifier();
    negocier(HAL_GetTick()); /* pas maintenant_ms : t_connexion peut être plus récent */
    gerer_visibilite(maintenant_ms);
}

const ble_etat_t *pile_ble_etat(void)
{
    return &etat;
}

bool pile_ble_peut_dormir(void)
{
    return BLE_STACK_SleepCheck() != (uint8_t)POWER_SAVE_LEVEL_RUNNING;
}
