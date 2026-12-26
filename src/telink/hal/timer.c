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

    uint32_t ms = elapsed / CLOCK_16M_SYS_TIMER_CLK_1MS;
    uint32_t rm = elapsed % CLOCK_16M_SYS_TIMER_CLK_1MS;

    rem_ticks += rm;
    if (rem_ticks >= CLOCK_16M_SYS_TIMER_CLK_1MS) {
        rem_ticks -= CLOCK_16M_SYS_TIMER_CLK_1MS;
        ms++;
    }
    total_ms += ms;
    irq_restore(irq_state);

    return total_ms;
}
