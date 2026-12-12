#include "app.h"
#include "main.h"
#include "oled.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expression); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

extern uint32_t tick_ms;
extern TIM_HandleTypeDef capture_timer, pulse_timer;
GPIO_TypeDef mock_gpio_a, mock_gpio_b, mock_gpio_c;
static I2C_HandleTypeDef display;
static IWDG_HandleTypeDef watchdog;
static const char *display_state;
static bool display_motion;
static bool echo_enabled = true;

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin)
{
    return (port->pins & pin) != 0u ? GPIO_PIN_SET : GPIO_PIN_RESET;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState value)
{
    if (value == GPIO_PIN_SET) {
        port->pins |= pin;
    } else {
        port->pins &= (uint16_t)~pin;
    }
}

HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *device)
{
    CHECK(device == &watchdog);
    return HAL_OK;
}

void oled_init(I2C_HandleTypeDef *device) { CHECK(device == &display); }

void oled_done_irq(I2C_HandleTypeDef *device, bool success)
{
    CHECK(device == &display);
    (void)success;
}

void oled_poll(uint32_t now, bool valid, uint16_t mm, const char *status, bool motion_enabled)
{
    CHECK(now == tick_ms && (!valid || mm == 515u));
    display_state = status;
    display_motion = motion_enabled;
}

static bool motion(void)
{
    return HAL_GPIO_ReadPin(MOTION_EN_GPIO_Port, MOTION_EN_Pin) == GPIO_PIN_SET;
}

static bool buzzer(void)
{
    return HAL_GPIO_ReadPin(BUZZER_GPIO_Port, BUZZER_Pin) == GPIO_PIN_SET;
}

static void button(bool pressed)
{
    HAL_GPIO_WritePin(ESTOP_BUTTON_GPIO_Port, ESTOP_BUTTON_Pin, pressed ? GPIO_PIN_RESET : GPIO_PIN_SET);
    HAL_GPIO_EXTI_Callback(ESTOP_BUTTON_Pin);
}

static void step(unsigned duration_ms)
{
    for (; duration_ms != 0u; --duration_ms) {
        ++tick_ms;
        capture_timer.counter = tick_ms * 1000u;
        /* A 3 ms echo every 70 ms is a steady target past the warning margin. */
        switch (tick_ms % 70u) {
        case 1u:
            pulse_timer.counter = 0u;
            HAL_TIM_PeriodElapsedCallback(&pulse_timer);
            break;
        case 2u:
            if (!echo_enabled) {
                break;
            }
            capture_timer.Channel = HAL_TIM_ACTIVE_CHANNEL_1;
            capture_timer.capture[0] = capture_timer.counter;
            HAL_TIM_IC_CaptureCallback(&capture_timer);
            break;
        case 5u:
            if (!echo_enabled) {
                break;
            }
            capture_timer.Channel = HAL_TIM_ACTIVE_CHANNEL_2;
            capture_timer.capture[1] = capture_timer.counter;
            HAL_TIM_IC_CaptureCallback(&capture_timer);
            break;
        default:
            break;
        }
        app_poll();
    }
}

static void hold_and_release(bool expect_arm)
{
    for (unsigned elapsed = 0u; elapsed < 2100u; ++elapsed) {
        step(1u);
        CHECK(buzzer());
    }
    CHECK(!motion() && strcmp(display_state, "EMERGENCY STOP") == 0);
    button(false);
    step(40u);
    CHECK(!motion() && buzzer());
    step(1u);
    CHECK(motion() == expect_arm && display_motion == expect_arm && buzzer() != expect_arm);
    CHECK(strcmp(display_state, expect_arm ? "SAFE" : "EMERGENCY STOP") == 0);
}

void test_controller_app(void)
{
    tick_ms = 0u;
    capture_timer = (TIM_HandleTypeDef){0};
    pulse_timer = (TIM_HandleTypeDef){.reload = 34999u};
    HAL_GPIO_WritePin(ESTOP_BUTTON_GPIO_Port, ESTOP_BUTTON_Pin, GPIO_PIN_SET);
    app_init(&capture_timer, &pulse_timer, &display, &watchdog);

    step(150u);
    CHECK(strcmp(display_state, "SAFE") == 0 && !motion() && !display_motion && !buzzer());
    button(true);
    hold_and_release(true);

    button(true);
    CHECK(!motion() && display_motion); /* EXTI lowered PB10 before the next foreground tick. */
    hold_and_release(false);

    button(true);
    hold_and_release(true);
    puts("PASS B1 stops in EXTI, sounds continuously and requires deliberate rearm");

    echo_enabled = false;
    step(110u);
    CHECK(strcmp(display_state, "NO ECHO") == 0 && !motion() && !buzzer());
    echo_enabled = true;
    step(220u);
    CHECK(strcmp(display_state, "SAFE") == 0 && !motion() && !buzzer());
    puts("PASS no echo silences the buzzer and disarms through range recovery");
}
