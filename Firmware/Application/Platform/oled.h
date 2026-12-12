#ifndef OLED_H
#define OLED_H

#include "stm32f4xx_hal.h"
#include <stdbool.h>

void oled_init(I2C_HandleTypeDef *i2c);
/* Distance is in millimeters. Status describes proximity and sensor health. */
void oled_poll(uint32_t now_ms, bool distance_valid, uint16_t distance_mm,
               const char *status, bool motion_enabled);
void oled_done_irq(I2C_HandleTypeDef *i2c, bool success);

#endif
