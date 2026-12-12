#ifndef CONTROLLER_TEST_HAL_H
#define CONTROLLER_TEST_HAL_H

#include <stdint.h>

typedef struct {
    uint32_t Channel;
    uint32_t counter;
    uint32_t reload;
    uint32_t flags;
    uint32_t interrupts;
    uint32_t capture[2];
} TIM_HandleTypeDef;

typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;

#define TIM_CHANNEL_1 0u
#define TIM_CHANNEL_2 4u
#define HAL_TIM_ACTIVE_CHANNEL_1 1u
#define HAL_TIM_ACTIVE_CHANNEL_2 2u
#define TIM_FLAG_UPDATE 1u
#define TIM_FLAG_CC1 2u
#define TIM_FLAG_CC2 4u
#define TIM_FLAG_CC1OF 512u
#define TIM_FLAG_CC2OF 1024u
#define TIM_IT_UPDATE 1u

#define __HAL_TIM_GET_COUNTER(timer) ((timer)->counter)
#define __HAL_TIM_SET_COUNTER(timer, value) ((timer)->counter = (value))
#define __HAL_TIM_GET_AUTORELOAD(timer) ((timer)->reload)
#define __HAL_TIM_GET_FLAG(timer, mask) (((timer)->flags & (uint32_t)(mask)) != 0u)
#define __HAL_TIM_CLEAR_FLAG(timer, mask) ((timer)->flags &= ~(uint32_t)(mask))
#define __HAL_TIM_ENABLE_IT(timer, mask) ((timer)->interrupts |= (uint32_t)(mask))

uint32_t HAL_GetTick(void);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __DMB(void);
void __set_PRIMASK(uint32_t value);
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *timer, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel);
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *timer, uint32_t channel);

typedef struct { uint16_t pins; } GPIO_TypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint8_t instance; } I2C_HandleTypeDef, IWDG_HandleTypeDef;

extern GPIO_TypeDef mock_gpio_a, mock_gpio_b, mock_gpio_c;
#define GPIOA (&mock_gpio_a)
#define GPIOB (&mock_gpio_b)
#define GPIOC (&mock_gpio_c)
#define GPIO_PIN_5 (1u << 5u)
#define GPIO_PIN_6 (1u << 6u)
#define GPIO_PIN_7 (1u << 7u)
#define GPIO_PIN_10 (1u << 10u)
#define GPIO_PIN_13 (1u << 13u)
#define RCC_FLAG_IWDGRST 1u
#define __HAL_RCC_GET_FLAG(flag) ((void)(flag), 0u)
#define __HAL_RCC_CLEAR_RESET_FLAGS() ((void)0)
#define __WFI() ((void)0)

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState value);
HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *device);
void HAL_GPIO_EXTI_Callback(uint16_t pin);
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer);
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *timer);

#endif
