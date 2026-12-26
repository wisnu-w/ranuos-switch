#include "basic_cluster.h"
#include "base_components/network_indicator.h"
#include "build_date.h"
#include "cluster_common.h"
#include "consts.h"
#include "device_config/config_nv.h"
#include "device_config/config_parser.h"
#include "device_config/device_params_nv.h"
#include "device_config/nvm_items.h"
#include "device_config/reset.h"
#include "hal/nvm.h"
#include "hal/tasks.h"
#include "relay_cluster.h"
#include "switch_cluster.h"
#include <stddef.h>

#ifdef HAL_SILABS
#include "silabs_config.h"
#endif

const uint8_t zclVersion   = 0x03;
const uint8_t appVersion   = 0x03;
const uint8_t stackVersion = 0x02;
const uint8_t hwVersion    = 0x00;

// Power source - set at runtime based on battery config
uint8_t powerSource = POWER_SOURCE_MAINS_1_PHASE; // 0x01 default

const uint16_t cluster_revision = 0x01;
DEF_STR(STRINGIFY_VALUE(VERSION_STR), swBuildId);
extern network_indicator_t   network_indicator;
static zigbee_basic_cluster *s_basic_cluster_ptr = NULL;
static uint8_t s_nv_dev_en_valid  = 0;
static uint8_t s_nv_dev_en_cached = 1;
static zigbee_identify_cluster *s_identify_ptr = NULL;

void basic_cluster_store_attrs_to_nv();
void basic_cluster_load_attrs_from_nv();
static void basic_cluster_store_device_enable_to_nv(void);
static void basic_cluster_load_device_enable_from_nv(void);

void basic_cluster_callback_attr_write_trampoline(uint16_t attribute_id) {
    if (attribute_id == ZCL_ATTR_BASIC_DEV_ENABLED) {
        basic_cluster_store_device_enable_to_nv();
        return;
    }
    basic_cluster_store_attrs_to_nv();
    if (attribute_id == ZCL_ATTR_BASIC_DEVICE_CONFIG) {
        device_config_str.data[device_config_str.size] =
            0;              // NULL terminate the string
        device_config_write_to_nv();
        schedule_reboot(0); // Use default delay
    }
    if (attribute_id == ZCL_ATTR_BASIC_STATUS_LED_STATE) {
        network_indicator_from_manual_state(&network_indicator);
    }
    if (attribute_id == ZCL_ATTR_BASIC_MULTI_PRESS_RESET_COUNT) {
        device_params_set_multi_press_reset_count(g_multi_press_reset_count);
    }
}

void basic_cluster_add_to_endpoint(zigbee_basic_cluster *cluster,
                                   hal_zigbee_endpoint *endpoint) {
    s_basic_cluster_ptr = cluster;
    // Set power source based on runtime battery configuration
    if (battery.pin != HAL_INVALID_PIN) {
        powerSource = POWER_SOURCE_BATTERY;
    }

    // Initialize build date buffer
    zb_build_date_init(ZB_BUILD_DATE_YYYYMMDD);

    // Fill Attrs

    SETUP_ATTR(0, ZCL_ATTR_BASIC_ZCL_VER, ZCL_DATA_TYPE_UINT8, ATTR_READONLY,
               zclVersion);

    SETUP_ATTR(1, ZCL_ATTR_BASIC_APP_VER, ZCL_DATA_TYPE_UINT8, ATTR_READONLY,
               appVersion);
    SETUP_ATTR(2, ZCL_ATTR_BASIC_STACK_VER, ZCL_DATA_TYPE_UINT8, ATTR_READONLY,
               stackVersion);
    SETUP_ATTR(3, ZCL_ATTR_BASIC_HW_VER, ZCL_DATA_TYPE_UINT8, ATTR_READONLY,
               hwVersion);
    SETUP_ATTR(4, ZCL_ATTR_BASIC_MFR_NAME, ZCL_DATA_TYPE_CHAR_STR, ATTR_READONLY,
               cluster->manuName);
    SETUP_ATTR(5, ZCL_ATTR_BASIC_MODEL_ID, ZCL_DATA_TYPE_CHAR_STR, ATTR_READONLY,
               cluster->modelId);
    SETUP_ATTR(6, ZCL_ATTR_BASIC_POWER_SOURCE, ZCL_DATA_TYPE_ENUM8, ATTR_READONLY,
               powerSource);
    SETUP_ATTR(7, ZCL_ATTR_BASIC_DEV_ENABLED, ZCL_DATA_TYPE_BOOLEAN,
               ATTR_WRITABLE, cluster->deviceEnable);
    SETUP_ATTR(8, ZCL_ATTR_BASIC_SW_BUILD_ID, ZCL_DATA_TYPE_CHAR_STR,
               ATTR_READONLY, swBuildId);
    SETUP_ATTR(9, ZCL_ATTR_BASIC_DATE_CODE, ZCL_DATA_TYPE_CHAR_STR, ATTR_READONLY,
               ZB_BUILD_DATE_YYYYMMDD);
    SETUP_ATTR(10, ZCL_ATTR_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16,
               ATTR_READONLY, cluster_revision);
    SETUP_ATTR(11, ZCL_ATTR_BASIC_DEVICE_CONFIG, ZCL_DATA_TYPE_LONG_CHAR_STR,
               ATTR_WRITABLE, device_config_str);
    SETUP_ATTR(12, ZCL_ATTR_BASIC_MULTI_PRESS_RESET_COUNT, ZCL_DATA_TYPE_UINT8,
               ATTR_WRITABLE, g_multi_press_reset_count);
    if (network_indicator.has_dedicated_led) {
        SETUP_ATTR(13, ZCL_ATTR_BASIC_STATUS_LED_STATE, ZCL_DATA_TYPE_BOOLEAN,
                   ATTR_WRITABLE, network_indicator.manual_state_when_connected);
    }

    endpoint->clusters[endpoint->cluster_count].cluster_id      = ZCL_CLUSTER_BASIC;
    endpoint->clusters[endpoint->cluster_count].attribute_count =
        network_indicator.has_dedicated_led ? 14 : 13;
    endpoint->clusters[endpoint->cluster_count].attributes = cluster->attr_infos;
    endpoint->clusters[endpoint->cluster_count].is_server  = 1;
    endpoint->cluster_count++;

    device_params_load_from_nv();
    basic_cluster_load_attrs_from_nv();
    basic_cluster_load_device_enable_from_nv();
    if (hal_zigbee_get_network_status() == HAL_ZIGBEE_NETWORK_JOINED &&
        network_indicator.has_dedicated_led) {
        network_indicator_from_manual_state(&network_indicator);
    }
}

typedef struct {
    uint8_t network_led_on;
} zigbee_basic_cluster_config;

static zigbee_basic_cluster_config nv_config_buffer;

void basic_cluster_store_attrs_to_nv() {
    nv_config_buffer.network_led_on =
        network_indicator.manual_state_when_connected;

    hal_nvm_write(NV_ITEM_BASIC_CLUSTER_DATA, sizeof(zigbee_basic_cluster_config),
                  (uint8_t *)&nv_config_buffer);
}

void basic_cluster_load_attrs_from_nv() {
    hal_nvm_status_t st = hal_nvm_read(NV_ITEM_BASIC_CLUSTER_DATA,
                                       sizeof(zigbee_basic_cluster_config),
                                       (uint8_t *)&nv_config_buffer);

    if (st != HAL_NVM_SUCCESS) {
        return;
    }
    network_indicator.manual_state_when_connected =
        nv_config_buffer.network_led_on;
}

static void basic_cluster_store_device_enable_to_nv(void) {
    if (s_basic_cluster_ptr == NULL) {
        return;
    }
    uint8_t val = s_basic_cluster_ptr->deviceEnable ? 1 : 0;
    s_basic_cluster_ptr->deviceEnable = val;
    if (s_nv_dev_en_valid && s_nv_dev_en_cached == val) {
        return;
    }
    if (hal_nvm_write(NV_ITEM_DEVICE_ENABLED, sizeof(val), &val) ==
        HAL_NVM_SUCCESS) {
        s_nv_dev_en_valid  = 1;
        s_nv_dev_en_cached = val;
    }
}

static void basic_cluster_load_device_enable_from_nv(void) {
    if (s_basic_cluster_ptr == NULL) {
        return;
    }
    uint8_t          val = 1;
    hal_nvm_status_t st  =
        hal_nvm_read(NV_ITEM_DEVICE_ENABLED, sizeof(val), &val);
    if (st == HAL_NVM_SUCCESS) {
        s_basic_cluster_ptr->deviceEnable = val ? 1 : 0;
        s_nv_dev_en_valid  = 1;
        s_nv_dev_en_cached = s_basic_cluster_ptr->deviceEnable;
    }
}

static void identify_restore_leds(void) {
    if (hal_zigbee_get_network_status() == HAL_ZIGBEE_NETWORK_JOINED) {
        network_indicator_connected(&network_indicator);
        update_switch_clusters();
        update_relay_clusters();
    } else {
        led_t **led = network_indicator.leds;
        while (*led != NULL && (led - network_indicator.leds) < 4) {
            (*led)->blink_times_left = 0;
            led++;
        }
        network_indicator_not_connected(&network_indicator);
    }
}

static void identify_tick_handler(void *arg) {
    zigbee_identify_cluster *cluster = (zigbee_identify_cluster *)arg;

    if (cluster == NULL || cluster->identify_time == 0) {
        identify_restore_leds();
        return;
    }
    cluster->identify_time--;
    if (cluster->identify_time == 0) {
        identify_restore_leds();
    } else {
        hal_tasks_schedule(&cluster->tick_task, 1000);
    }
}

void identify_cluster_trigger(uint16_t seconds) {
    if (s_identify_ptr == NULL) {
        return;
    }
    hal_tasks_unschedule(&s_identify_ptr->tick_task);
    s_identify_ptr->identify_time = seconds;
    if (seconds == 0) {
        identify_restore_leds();
        return;
    }
    uint16_t cycles = seconds > 10000 ? 0xFFFE : (uint16_t)(seconds * 3);
    if (cycles == 0) {
        cycles = 3;
    }
    led_t **led = network_indicator.leds;
    while (*led != NULL && (led - network_indicator.leds) < 4) {
        (*led)->blink_times_left = 0;
        led_blink(*led, 200, 200, cycles);
        led++;
    }
    hal_tasks_schedule(&s_identify_ptr->tick_task, 1000);
}

static hal_zigbee_cmd_result_t identify_cluster_cmd_cb(uint8_t endpoint,
                                                       uint16_t cluster_id,
                                                       uint8_t command_id,
                                                       void *cmd_payload,
                                                       uint16_t cmd_payload_len) {
    (void)endpoint;
    (void)cluster_id;
    switch (command_id) {
    case ZCL_CMD_IDENTIFY: {
        if (cmd_payload == NULL || cmd_payload_len < 2) {
            return HAL_ZIGBEE_MALFORMED_COMMAND;
        }
        const uint8_t *p    = (const uint8_t *)cmd_payload;
        uint16_t       secs = (uint16_t)p[0] | ((uint16_t)p[1] << 8);
        identify_cluster_trigger(secs);
        return HAL_ZIGBEE_CMD_PROCESSED;
    }
    case ZCL_CMD_TRIGGER_EFFECT: {
        if (cmd_payload == NULL || cmd_payload_len < 1) {
            return HAL_ZIGBEE_MALFORMED_COMMAND;
        }
        uint8_t effect = *(const uint8_t *)cmd_payload;
        identify_cluster_trigger(effect == 0xFF ? 0 : 3);
        return HAL_ZIGBEE_CMD_PROCESSED;
    }
    case ZCL_CMD_IDENTIFY_QUERY:
        return HAL_ZIGBEE_CMD_PROCESSED;

    default:
        return HAL_ZIGBEE_CMD_SKIPPED;
    }
}

void identify_cluster_callback_attr_write_trampoline(uint16_t attribute_id) {
    if (s_identify_ptr != NULL && attribute_id == ZCL_ATTR_IDENTIFY_TIME) {
        identify_cluster_trigger(s_identify_ptr->identify_time);
    }
}

void identify_cluster_add_to_endpoint(zigbee_identify_cluster *cluster,
                                      hal_zigbee_endpoint *endpoint) {
    s_identify_ptr             = cluster;
    cluster->identify_time     = 0;
    cluster->tick_task.handler = identify_tick_handler;
    cluster->tick_task.arg     = cluster;
    hal_tasks_init(&cluster->tick_task);

    SETUP_ATTR(0, ZCL_ATTR_IDENTIFY_TIME, ZCL_DATA_TYPE_UINT16, ATTR_WRITABLE,
               cluster->identify_time);
    SETUP_ATTR(1, ZCL_ATTR_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16,
               ATTR_READONLY, cluster_revision);

    endpoint->clusters[endpoint->cluster_count].cluster_id      = ZCL_CLUSTER_IDENTIFY;
    endpoint->clusters[endpoint->cluster_count].attribute_count = 2;
    endpoint->clusters[endpoint->cluster_count].attributes      = cluster->attr_infos;
    endpoint->clusters[endpoint->cluster_count].is_server       = 1;
    endpoint->clusters[endpoint->cluster_count].cmd_callback    = identify_cluster_cmd_cb;
    endpoint->cluster_count++;
}
