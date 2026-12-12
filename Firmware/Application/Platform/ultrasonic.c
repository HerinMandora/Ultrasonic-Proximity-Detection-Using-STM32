#include "ultrasonic.h"
#include "critical_section.h"

enum {
    ECHO_START_GUARD_US = 32,
    ECHO_WINDOW_US = 35000,
    MIN_ECHO_US = 117,
    MAX_ECHO_US = 23323,
    MISSING_TRIGGER_MS = 145,
    TRIGGER_TICK_US = 2
};

typedef enum { IDLE, WAIT_RISE, WAIT_FALL, COMPLETE, BAD_CAPTURE } CaptureState;

static TIM_HandleTypeDef *echo_timer;
static TIM_HandleTypeDef *trigger_timer;
static volatile CaptureState capture_state;
static volatile uint32_t trigger_us;
static volatile uint32_t last_trigger_ms;
static volatile uint32_t rise_age_us;
static volatile uint32_t pulse_us;
static volatile bool missed_reading;
static bool started;

bool ultrasonic_start(TIM_HandleTypeDef *echo, TIM_HandleTypeDef *trigger)
{
    const uint32_t irq = interrupt_lock();
    echo_timer = echo;
    trigger_timer = trigger;
    capture_state = IDLE;
    missed_reading = false;
    last_trigger_ms = HAL_GetTick();
    __HAL_TIM_CLEAR_FLAG(echo, TIM_FLAG_CC1 | TIM_FLAG_CC2 | TIM_FLAG_CC1OF | TIM_FLAG_CC2OF);

    started = HAL_TIM_IC_Start_IT(echo, TIM_CHANNEL_1) == HAL_OK &&
              HAL_TIM_IC_Start_IT(echo, TIM_CHANNEL_2) == HAL_OK;
    if (started) {
        /* The output starts low at ARR. Rollover starts the first full pulse. */
        __HAL_TIM_SET_COUNTER(trigger, __HAL_TIM_GET_AUTORELOAD(trigger));
        __HAL_TIM_CLEAR_FLAG(trigger, TIM_FLAG_UPDATE);
        __HAL_TIM_ENABLE_IT(trigger, TIM_IT_UPDATE);
        started = HAL_TIM_PWM_Start(trigger, TIM_CHANNEL_2) == HAL_OK;
    }
    interrupt_unlock(irq);
    return started;
}

void ultrasonic_trigger_irq(TIM_HandleTypeDef *timer)
{
    if (timer != trigger_timer) {
        return;
    }
    const uint32_t irq = interrupt_lock();
    const uint32_t pwm_ticks = __HAL_TIM_GET_COUNTER(trigger_timer);
    const uint32_t echo_now = __HAL_TIM_GET_COUNTER(echo_timer);

    /* Time the window from PWM rollover, even if its IRQ was delayed. */
    trigger_us = echo_now - pwm_ticks * TRIGGER_TICK_US;
    last_trigger_ms = HAL_GetTick();
    if (capture_state != IDLE) {
        missed_reading = true;
    }
    capture_state = WAIT_RISE;
    interrupt_unlock(irq);
}

void ultrasonic_capture_irq(TIM_HandleTypeDef *timer)
{
    if (timer != echo_timer ||
        (timer->Channel != HAL_TIM_ACTIVE_CHANNEL_1 && timer->Channel != HAL_TIM_ACTIVE_CHANNEL_2)) {
        return;
    }

    const bool rising = timer->Channel == HAL_TIM_ACTIVE_CHANNEL_1;
    const uint32_t channel = rising ? TIM_CHANNEL_1 : TIM_CHANNEL_2;
    const uint32_t overflow = rising ? TIM_FLAG_CC1OF : TIM_FLAG_CC2OF;
    const uint32_t irq = interrupt_lock();
    const uint32_t edge_us = HAL_TIM_ReadCapturedValue(timer, channel);
    const bool overwritten = __HAL_TIM_GET_FLAG(timer, overflow);
    if (overwritten) {
        __HAL_TIM_CLEAR_FLAG(timer, overflow);
    }
    const uint32_t age_us = edge_us - trigger_us;
    if (age_us >= ECHO_START_GUARD_US && age_us < ECHO_WINDOW_US) {
        if (overwritten && (capture_state == WAIT_RISE || capture_state == WAIT_FALL)) {
            capture_state = BAD_CAPTURE;
        } else if (capture_state == WAIT_RISE && rising) {
            rise_age_us = age_us;
            capture_state = WAIT_FALL;
        } else if (capture_state == WAIT_FALL) {
            if (rising) {
                capture_state = BAD_CAPTURE;
            } else if (age_us > rise_age_us) {
                /* HAL calls CH1 first even if a pending CH2 timestamp is older. */
                pulse_us = age_us - rise_age_us;
                capture_state = COMPLETE;
            }
        }
    }
    interrupt_unlock(irq);
}

RangeReading ultrasonic_poll(uint16_t *distance_mm)
{
    const uint32_t irq = interrupt_lock();
    /* Read the current tick under the lock if the trigger preempted the caller. */
    const uint32_t clock = HAL_GetTick();
    RangeReading result = RANGE_PENDING;
    uint32_t width = 0U;
    if (!started || clock - last_trigger_ms >= MISSING_TRIGGER_MS) {
        capture_state = IDLE;
        result = RANGE_INVALID;
    } else if (missed_reading) {
        missed_reading = false;
        result = RANGE_INVALID;
    } else if (capture_state == COMPLETE) {
        width = pulse_us;
        capture_state = IDLE;
        result = width >= MIN_ECHO_US && width <= MAX_ECHO_US ? RANGE_VALID : RANGE_INVALID;
    } else if (capture_state == BAD_CAPTURE ||
               (capture_state != IDLE && __HAL_TIM_GET_COUNTER(echo_timer) - trigger_us >= ECHO_WINDOW_US)) {
        capture_state = IDLE;
        result = RANGE_INVALID;
    }
    interrupt_unlock(irq);

    if (result == RANGE_VALID) {
        /* At 343 m/s, a round-trip microsecond represents 343/2000 mm. */
        *distance_mm = (uint16_t)((width * 343U + 1000U) / 2000U);
    }
    return result;
}
