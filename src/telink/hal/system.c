#include "hal/system.h"
#pragma pack(push, 1)
#include "tl_common.h"
#include "zb_api.h"
#pragma pack(pop)
#include "telink_size_t_hack.h"
#include "device_config/reset.h"
#include "telink_zigbee_hal.h"
#include <stdbool.h>
#include <stdint.h>

void hal_system_reset(void) {
    // Telink 8258 system reset
    mcu_reset();
    while (1) {
    }
}

void hal_factory_reset(void) {
    zb_factoryReset();
    telink_zigbee_hal_reset_steering_state();
    schedule_reboot(250);
}
