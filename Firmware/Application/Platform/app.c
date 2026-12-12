#include "app.h"
#include "critical_section.h"
#include "main.h"
#include "oled.h"
#include "ultrasonic.h"
#include "../Portable/safety.h"

enum { REARM_HOLD_MS = 2000, BUTTON_RELEASE_MS = 40, WATCHDOG_FEED_MS = 100 };

static const char *const state_text[] = {
    "SAFE", "WARNING", "CRITICAL", "NO ECHO", "EMERGENCY STOP"
};

static SafetyController safety;
static IWDG_HandleTypeDef *watchdog_device;
static volatile bool stop_requested;
static uint32_t last_step;
static uint32_t last_watchdog_feed;
static uint32_t press_started;
static uint32_t release_started;
static bool button_held;
static bool release_pending;
static bool rearm_gesture;

static void motion_output(bool enabled)
{
    HAL_GPIO_WritePin(MOTION_EN_GPIO_Port, MOTION_EN_Pin, enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static bool button_down(void)
{
    return HAL_GPIO_ReadPin(ESTOP_BUTTON_GPIO_Port, ESTOP_BUTTON_Pin) == GPIO_PIN_RESET;
}

void app_init(TIM_HandleTypeDef *echo, TIM_HandleTypeDef *trigger,
              I2C_HandleTypeDef *display, IWDG_HandleTypeDef *watchdog)
{
    motion_output(false);
    safety_init(&safety, __HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST) != 0U);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    watchdog_device = watchdog;
    last_step = HAL_GetTick();
    last_watchdog_feed = last_step;
    if (!ultrasonic_start(echo, trigger)) {
        safety_sample(&safety, last_step, false, 0U);
    }
    oled_init(display);
}

static void service_button(uint32_t now)
{
    const bool pressed = button_down();
    const bool new_press = pressed && !button_held;
    if (new_press) {
        button_held = true;
        press_started = now;
        /* A press that stopped an armed controller cannot also rearm it. */
        rearm_gesture = !safety.armed && safety_can_arm(&safety);
    }
    if (stop_requested || new_press) {
        stop_requested = false;
        safety_stop(&safety);
        release_pending = false;
    }
    if (!button_held) {
        return;
    }
    if (!safety.distance_valid || safety.proximity != SAFETY_SAFE) {
        rearm_gesture = false;
    }
    if (pressed) {
        release_pending = false;
    } else if (!release_pending) {
        release_pending = true;
        release_started = now;
    } else if (now - release_started >= BUTTON_RELEASE_MS) {
        if (rearm_gesture && release_started - press_started >= REARM_HOLD_MS) {
            safety_arm(&safety);
        }
        button_held = false;
        release_pending = false;
    }
}

static void set_led(GPIO_TypeDef *port, uint16_t pin, bool on)
{
    HAL_GPIO_WritePin(port, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void service_buzzer(SafetyState state, uint32_t now)
{
    static SafetyState previous_state = SAFETY_SAFE;
    static uint32_t cycle_start;

    if (state != previous_state) {
        previous_state = state;
        cycle_start = now;
    }

    bool on = state == SAFETY_EMERGENCY_STOP;
    if (state == SAFETY_WARNING || state == SAFETY_CRITICAL) {
        const bool warning = state == SAFETY_WARNING;
        const uint32_t period = warning ? 1000U : 200U;
        const uint32_t on_time = warning ? 200U : 100U;
        const uint32_t elapsed = now - cycle_start;
        const uint32_t phase = elapsed % period;
        /* Keep the cycle start close to now so long alarms survive tick rollover. */
        cycle_start += elapsed - phase;
        on = phase < on_time;
    }
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void app_poll(void)
{
    const uint32_t now = HAL_GetTick();
    if (now == last_step) {
        __WFI();
        return;
    }
    last_step = now;

    uint16_t distance_mm = 0U;
    safety_tick(&safety, now);
    const RangeReading reading = ultrasonic_poll(&distance_mm);
    if (reading != RANGE_PENDING) {
        safety_sample(&safety, now, reading == RANGE_VALID, distance_mm);
    }

    /* Do not let the foreground assert PB10 after a button IRQ turned it off. */
    const uint32_t irq = interrupt_lock();
    service_button(now);
    const SafetyState state = safety_state(&safety);
    const bool enabled = state == SAFETY_SAFE && safety.armed;
    motion_output(enabled);
    interrupt_unlock(irq);

    set_led(LED_GREEN_GPIO_Port, LED_GREEN_Pin, state == SAFETY_SAFE);
    set_led(LED_YELLOW_GPIO_Port, LED_YELLOW_Pin, state == SAFETY_WARNING);
    set_led(LED_RED_GPIO_Port, LED_RED_Pin,
            state == SAFETY_CRITICAL || state == SAFETY_EMERGENCY_STOP ||
            (state == SAFETY_SENSOR_FAULT && now % 500U < 250U));
    service_buzzer(state, now);

    if (now - last_watchdog_feed >= WATCHDOG_FEED_MS) {
        (void)HAL_IWDG_Refresh(watchdog_device);
        last_watchdog_feed = now;
    }
    const bool show_distance = safety.distance_valid && state != SAFETY_SENSOR_FAULT;
    oled_poll(now, show_distance, safety.distance_mm, state_text[state], enabled);
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == ESTOP_BUTTON_Pin && button_down()) {
        motion_output(false);
        stop_requested = true;
    }
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *timer)
{
    ultrasonic_capture_irq(timer);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    ultrasonic_trigger_irq(timer);
}

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *i2c)
{
    oled_done_irq(i2c, true);
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *i2c)
{
    oled_done_irq(i2c, false);
}
