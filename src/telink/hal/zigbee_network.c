#pragma pack(push, 1)
#include "tl_common.h"
#include "zb_api.h"
#include "zcl_include.h"
#pragma pack(pop)

#include "ota.h"

#include "telink_size_t_hack.h"

#include "hal/system.h"
#include "hal/tasks.h"
#include "hal/zigbee.h"
#include "telink_zigbee_hal.h"
#include "version_cfg.h"
#include "zigbee/basic_cluster.h"

// Forward definitions
void bdb_init_callback(u8 status, u8 joinedNetwork);
void bdb_commissioning_callback(u8 status, void *arg);
void bdb_identify_callback(u8 endpoint, u16 srcAddr, u16 identifyTime);

void zdo_leave_indication_callback(nlme_leave_ind_t *pLeaveInd);
void zdo_leave_confirmation_callback(nlme_leave_cnf_t *pLeaveCnf);
void zdo_nwk_status_ind_callback(zdo_nwk_status_ind_t *pNwkStatusInd);

// Network status tracking
static hal_network_status_change_callback_t network_status_change_callback =
    NULL;
static bool       steeringInProgress    = 0;
static bool       steeringBackoffActive = 0;
static bool       parentLost            = 0;
static bool       rejoinSecMode         = REJOIN_SECURITY;
static uint8_t    rejoinAttemptCount    = 0;
static hal_task_t steeringBackoffTask;
static hal_task_t steeringWatchdogTask;

static void steering_backoff_done_cb(void *arg) {
    (void)arg;
    steeringBackoffActive = 0;
}

static void start_steering_backoff(uint32_t delay_ms) {
    steeringBackoffActive = 1;
    if (steeringBackoffTask.handler == NULL) {
        steeringBackoffTask.handler = steering_backoff_done_cb;
        steeringBackoffTask.arg     = NULL;
        hal_tasks_init(&steeringBackoffTask);
    }
    hal_tasks_schedule(&steeringBackoffTask, delay_ms);
}

static void steering_watchdog_cb(void *arg) {
    (void)arg;
    if ((!zb_isDeviceJoinedNwk() || parentLost) && steeringInProgress) {
        steeringInProgress = 0;
        start_steering_backoff(2000);
    }
}

static void start_steering_watchdog(uint32_t delay_ms) {
    if (steeringWatchdogTask.handler == NULL) {
        steeringWatchdogTask.handler = steering_watchdog_cb;
        steeringWatchdogTask.arg     = NULL;
        hal_tasks_init(&steeringWatchdogTask);
    }
    hal_tasks_schedule(&steeringWatchdogTask, delay_ms);
}

void telink_zigbee_hal_reset_steering_state(void) {
    steeringInProgress    = 0;
    steeringBackoffActive = 0;
    if (steeringBackoffTask.handler != NULL) {
        hal_tasks_unschedule(&steeringBackoffTask);
    }
    if (steeringWatchdogTask.handler != NULL) {
        hal_tasks_unschedule(&steeringWatchdogTask);
    }
}

// Telink ZDO callbacks
zdo_appIndCb_t zdo_callbacks = {
    bdb_zdoStartDevCnf,              // start device cnf cb
    NULL,                            // reset cnf cb
    NULL,                            // device announce indication cb
    zdo_leave_indication_callback,   // leave ind cb
    zdo_leave_confirmation_callback, // leave cnf cb
    NULL,                            // nwk update ind cb
    NULL,                            // permit join ind cb
    NULL,                            // nlme sync cnf cb
    NULL,                            // tc join ind cb
    NULL,                            // tc detects that the frame counter is near limit
    zdo_nwk_status_ind_callback,     // nwk status ind cb
};

// Telink BDB storage
static bdb_commissionSetting_t bdb_commission_setting = {
    .linkKey.tcLinkKey.keyType = SS_GLOBAL_LINK_KEY,
    .linkKey.tcLinkKey.key     = (u8 *)tcLinkKeyCentralDefault,

    .linkKey.distributeLinkKey.keyType = MASTER_KEY,
    .linkKey.distributeLinkKey.key     = (u8 *)linkKeyDistributedMaster,

    .linkKey.touchLinkKey.keyType = MASTER_KEY,
    .linkKey.touchLinkKey.key     = (u8 *)touchLinkKeyMaster,

    .touchlinkEnable       =                              0,
    .touchlinkChannel      = DEFAULT_CHANNEL,
    .touchlinkLqiThreshold =                           0xA0,
};

static bdb_appCb_t device_bdb_cb = {
    bdb_init_callback,
    bdb_commissioning_callback,
    bdb_identify_callback,
    NULL,
};

static void notify_about_network_status_change() {
    if (network_status_change_callback != NULL) {
        network_status_change_callback(hal_zigbee_get_network_status());
    }
}

static void start_direct_rejoin(bool security_mode, bool all_channels) {
    u32 mask = zb_apsChannelMaskGet();

    if (mask == 0 || all_channels) {
        mask = BDBC_TL_PRIMARY_CHANNEL_SET | BDBC_TL_SECONDARY_CHANNEL_SET;
    }
    zb_rejoinSecModeSet(security_mode);
    u8 st = zb_rejoinReq(mask, g_bdbAttrs.scanDuration);
    if (st == RET_OK) {
        steeringInProgress = 1;
        start_steering_watchdog(15000);
    } else {
        steeringInProgress = 0;
        start_steering_backoff(3000);
    }
}

void zdo_nwk_status_ind_callback(zdo_nwk_status_ind_t *pNwkStatusInd) {
    if (pNwkStatusInd == NULL) {
        return;
    }
    if (pNwkStatusInd->status == NWK_COMMAND_STATUS_BAD_KEY_SEQUENCE_NUMBER &&
        !zb_isDeviceFactoryNew()) {
        parentLost = 1;
        telink_zigbee_hal_reset_steering_state();
        start_direct_rejoin(REJOIN_INSECURITY, false);
        notify_about_network_status_change();
    }
}

void zdo_leave_indication_callback(nlme_leave_ind_t *pLeaveInd) {
    if (!zb_isDeviceJoinedNwk()) {
        parentLost         = 0;
        rejoinAttemptCount = 0;
        rejoinSecMode      = REJOIN_SECURITY;
        steeringInProgress = 0;
        start_steering_backoff(500);
        notify_about_network_status_change();
        if (pLeaveInd != NULL && !pLeaveInd->rejoin) {
            hal_factory_reset();
        }
    }
}

void zdo_leave_confirmation_callback(nlme_leave_cnf_t *pLeaveCnf) {
    (void)pLeaveCnf;
    if (!zb_isDeviceJoinedNwk()) {
        parentLost         = 0;
        rejoinAttemptCount = 0;
        rejoinSecMode      = REJOIN_SECURITY;
        steeringInProgress = 0;
        start_steering_backoff(500);
    }
    notify_about_network_status_change();
}

void bdb_init_callback(u8 status, u8 joinedNetwork) {
    if (status == BDB_INIT_STATUS_SUCCESS) {
        parentLost         = 0;
        rejoinAttemptCount = 0;
        rejoinSecMode      = REJOIN_SECURITY;
        if (joinedNetwork) {
            ota_queryStart(OTA_QUERY_INTERVAL);
      #ifdef ZB_ED_ROLE
            zb_setPollRate(POLL_RATE);
      #endif
        } else {
      #ifdef END_DEVICE
            start_steering_backoff(1500);
      #endif
        }
    } else {
        if (joinedNetwork) {
            parentLost    = 1;
            rejoinSecMode = REJOIN_SECURITY;
            start_direct_rejoin(REJOIN_SECURITY, false);
        }
    }
    notify_about_network_status_change();
}

void bdb_commissioning_callback(u8 status, void *arg) {
    printf("BDB commissioning callback, status: %d\r\n", status);
    switch (status) {
    case BDB_COMMISSION_STA_SUCCESS:
        ota_queryStart(OTA_QUERY_INTERVAL);
#ifdef ZB_ED_ROLE
        // Need set poll rate manually,
        // to avoid bugs related to no poll task
        // after fast re-connect.
        zb_setPollRate(POLL_RATE);
        printf("Set poll rate to %d\r\n", POLL_RATE);
#endif
        parentLost         = 0;
        rejoinAttemptCount = 0;
        rejoinSecMode      = REJOIN_SECURITY;
        telink_zigbee_hal_reset_steering_state();
        break;
    case BDB_COMMISSION_STA_IN_PROGRESS:
        break;
    case BDB_COMMISSION_STA_PARENT_LOST:
        if (!zb_isDeviceFactoryNew()) {
            parentLost = 1;
            telink_zigbee_hal_reset_steering_state();
            // Follow Telink sampleSwitch: attempt immediate secure rejoin first;
            // if parent is still down, REJOIN_FAILURE backs off cleanly.
            rejoinSecMode = REJOIN_INSECURITY;
            start_direct_rejoin(REJOIN_SECURITY, false);
        }
        break;
    case BDB_COMMISSION_STA_NO_SCAN_RESPONSE:
    case BDB_COMMISSION_STA_REJOIN_FAILURE:
        if (!zb_isDeviceFactoryNew()) {
            parentLost = 1;
        }
        telink_zigbee_hal_reset_steering_state();
        start_steering_backoff(5000);
        break;
    case BDB_COMMISSION_STA_NOT_AA_CAPABLE:
    case BDB_COMMISSION_STA_NO_NETWORK:
    case BDB_COMMISSION_STA_TCLK_EX_FAILURE:
    case BDB_COMMISSION_STA_TARGET_FAILURE:
    case BDB_COMMISSION_STA_FORMATION_FAILURE:
    case BDB_COMMISSION_STA_NO_IDENTIFY_QUERY_RESPONSE:
    case BDB_COMMISSION_STA_BINDING_TABLE_FULL:
    case BDB_COMMISSION_STA_NOT_PERMITTED:
    default:
        if (!zb_isDeviceFactoryNew()) {
            parentLost = 1;
        }
        telink_zigbee_hal_reset_steering_state();
        start_steering_backoff(zb_isDeviceFactoryNew() ? 2000 : 5000);
        break;
    }
    notify_about_network_status_change();
}

void bdb_identify_callback(u8 endpoint, u16 srcAddr, u16 identifyTime) {
    (void)endpoint;
    (void)srcAddr;
    identify_cluster_trigger(identifyTime);
}

hal_zigbee_network_status_t hal_zigbee_get_network_status(void) {
    if (zb_isDeviceJoinedNwk() && !parentLost) {
        return HAL_ZIGBEE_NETWORK_JOINED;
    }
    if (steeringInProgress) {
        return HAL_ZIGBEE_NETWORK_JOINING;
    }
    return HAL_ZIGBEE_NETWORK_NOT_JOINED;
}

void hal_register_on_network_status_change_callback(
    hal_network_status_change_callback_t callback) {
    network_status_change_callback = callback;
    notify_about_network_status_change();
}

void hal_zigbee_leave_network(void) {
    nlme_leave_req_t leaveReq;

    TL_SETSTRUCTCONTENT(leaveReq, 0);
    leaveReq.removeChildren = 1;
    leaveReq.rejoin         = 0;
    zb_nlmeLeaveReq(&leaveReq);
    notify_about_network_status_change();
}

void hal_zigbee_start_network_steering(void) {
    if (steeringBackoffActive) {
        return;
    }
    if (!zb_isDeviceFactoryNew()) {
        printf("Starting network rejoin (sec=%d, attempt=%d)\r\n",
               rejoinSecMode, rejoinAttemptCount);
        bool mode         = rejoinSecMode;
        bool all_channels = ((rejoinAttemptCount & 0x03) == 0x03);
        rejoinSecMode = (rejoinSecMode == REJOIN_SECURITY) ? REJOIN_INSECURITY
                                                           : REJOIN_SECURITY;
        rejoinAttemptCount++;
        start_direct_rejoin(mode, all_channels);
        return;
    }
    printf("Starting network steering\r\n");
    g_bdbAttrs.primaryChannelSet   = BDBC_TL_PRIMARY_CHANNEL_SET;
    g_bdbAttrs.secondaryChannelSet = BDBC_TL_SECONDARY_CHANNEL_SET;
    u8 res = bdb_networkSteerStart();
    if (res == 0) {
        steeringInProgress = 1;
        start_steering_watchdog(20000);
    } else {
        printf("Failed to start network steering, status: %d\r\n", res);
        steeringInProgress = 0;
        start_steering_backoff(1000);
    }
}

hal_zigbee_status_t hal_zigbee_send_announce(void) {
    if (zb_zdoSendDevAnnance() != RET_OK) {
        return HAL_ZIGBEE_ERR_SEND_FAILED;
    }
    return HAL_ZIGBEE_OK;
}

void hal_zigbee_set_poll_rate_ms(uint32_t poll_rate_ms) {
    zb_setPollRate(poll_rate_ms);
}

uint32_t hal_zigbee_get_poll_rate_ms(void) {
    return zb_getPollRate();
}

// Internal interface functions

void telink_zigbee_hal_network_init(void) {
    zb_init();
    zb_zdoCbRegister(&zdo_callbacks);
    af_powerDescPowerModeUpdate(POWER_MODE_RECEIVER_COMES_PERIODICALLY);
}

void telink_zigbee_hal_bdb_init(af_simple_descriptor_t *endpoint_descriptor) {
    // BDB init
    // TODO: Support from restore from deep sleep here
    bdb_init(endpoint_descriptor, &bdb_commission_setting, &device_bdb_cb, 1);
}
