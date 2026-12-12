#ifndef ROBOTIC_SAFETY_APP_H
#define ROBOTIC_SAFETY_APP_H

#include "stm32f4xx_hal.h"

void app_init(TIM_HandleTypeDef *echo, TIM_HandleTypeDef *trigger,
              I2C_HandleTypeDef *display, IWDG_HandleTypeDef *watchdog);
void app_poll(void);

#endif
