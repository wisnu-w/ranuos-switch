#include "hal/timer.h"
#pragma pack(push, 1)
#include "tl_common.h"
#pragma pack(pop)
#include <stdint.h>

uint32_t hal_millis() {
    static uint32_t last_ticks = 0;
    static uint32_t rem_ticks  = 0;
    static uint32_t total_ms   = 0;

    u32      irq_state = irq_disable();
    uint32_t now_ticks = clock_time();
    uint32_t elapsed   = now_ticks - last_ticks;

    last_ticks = now_ticks;

    uint64_t sum = (uint64_t)rem_ticks + (uint64_t)elapsed;
    total_ms += (uint32_t)(sum / CLOCK_16M_SYS_TIMER_CLK_1MS);
    rem_ticks = (uint32_t)(sum % CLOCK_16M_SYS_TIMER_CLK_1MS);
    irq_restore(irq_state);

    return total_ms;
}
