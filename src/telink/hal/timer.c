#include "hal/timer.h"
#pragma pack(push, 1)
#include "tl_common.h"
#pragma pack(pop)
#include <stdint.h>

static uint32_t last_ticks = 0;
static uint32_t rem_ticks  = 0;
static uint32_t total_ms   = 0;

uint32_t hal_millis() {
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

void telink_timer_add_32k_ticks(uint32_t ticks_32k) {
    u32 irq_state = irq_disable();

#if CLOCK_32K_EXT_CRYSTAL
    uint32_t sleep_ms = (ticks_32k / 4096) * 125;
    uint32_t rem_32k  = ticks_32k % 4096;
    uint32_t sleep_us = (((rem_32k * 125) % 4096) * 125) / 512;
    sleep_ms += (rem_32k * 125) / 4096;
    uint32_t rem_sys = sleep_us * (CLOCK_16M_SYS_TIMER_CLK_1MS / 1000);
#else
    uint32_t sleep_ms = ticks_32k / 32;
    uint32_t rem_sys  = (ticks_32k % 32) * (CLOCK_16M_SYS_TIMER_CLK_1MS / 32);
#endif

    rem_ticks += rem_sys;
    if (rem_ticks >= CLOCK_16M_SYS_TIMER_CLK_1MS) {
        rem_ticks -= CLOCK_16M_SYS_TIMER_CLK_1MS;
        sleep_ms++;
    }
    total_ms  += sleep_ms;
    last_ticks = clock_time();
    irq_restore(irq_state);
}
