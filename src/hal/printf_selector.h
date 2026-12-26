#ifndef HAL_PRINTF_H
#define HAL_PRINTF_H

#ifdef HAL_TELINK

#if defined(UART_PRINTF_MODE) && (UART_PRINTF_MODE != 0)
extern int tl_printf(const char *format, ...);

#define printf    tl_printf
#else
#define printf(...)    ((void)0)
#endif

#elif defined(HAL_SILABS)

#include "stdio.h"

#else
#include <stdio.h>
#endif

#endif
