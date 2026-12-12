#ifndef ULTRASONIC_H
#define ULTRASONIC_H

#include "stm32f4xx_hal.h"
#include <stdbool.h>

typedef enum {
    RANGE_PENDING,
    RANGE_VALID,
    RANGE_INVALID
} RangeReading;

bool ultrasonic_start(TIM_HandleTypeDef *echo, TIM_HandleTypeDef *trigger);
RangeReading ultrasonic_poll(uint16_t *distance_mm);
void ultrasonic_capture_irq(TIM_HandleTypeDef *timer);
void ultrasonic_trigger_irq(TIM_HandleTypeDef *timer);

#endif
