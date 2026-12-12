#ifndef CRITICAL_SECTION_H
#define CRITICAL_SECTION_H

#include "stm32f4xx_hal.h"

static inline uint32_t interrupt_lock(void)
{
    const uint32_t mask = __get_PRIMASK();
    __disable_irq();
    __DMB();
    return mask;
}

static inline void interrupt_unlock(uint32_t mask)
{
    __DMB();
    __set_PRIMASK(mask);
}

#endif
