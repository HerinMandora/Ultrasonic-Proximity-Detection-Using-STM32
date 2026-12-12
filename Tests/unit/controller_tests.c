#include "safety.h"
#include "ultrasonic.h"

#include <stdio.h>
#include <stdlib.h>

void test_controller_app(void);

#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expression); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

uint32_t tick_ms;
static uint32_t irq_mask;
static uint32_t fail_channel = UINT32_MAX;
TIM_HandleTypeDef capture_timer;
TIM_HandleTypeDef pulse_timer = {.reload = 34999u};
static unsigned capture_channels;
static unsigned pwm_starts;

uint32_t HAL_GetTick(void)
{
    return tick_ms;
}

uint32_t __get_PRIMASK(void)
{
    return irq_mask;
}

void __disable_irq(void)
{
    irq_mask = 1u;
}

void __DMB(void)
{
}

void __set_PRIMASK(uint32_t value)
{
    irq_mask = value;
}

HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *timer, uint32_t channel)
{
    CHECK(timer == &capture_timer);
    CHECK(channel == TIM_CHANNEL_1 || channel == TIM_CHANNEL_2);
    capture_channels |= channel == TIM_CHANNEL_1 ? 1u : 2u;
    return channel == fail_channel ? HAL_ERROR : HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *timer, uint32_t channel)
{
    CHECK(timer == &pulse_timer && channel == TIM_CHANNEL_2);
    CHECK(timer->counter == timer->reload);
    ++pwm_starts;
    return HAL_OK;
}

uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *timer, uint32_t channel)
{
    CHECK(timer == &capture_timer);
    CHECK(channel == TIM_CHANNEL_1 || channel == TIM_CHANNEL_2);
    return timer->capture[channel == TIM_CHANNEL_1 ? 0u : 1u];
}

static void begin_echo(uint32_t epoch_us, uint32_t timestamp_ms, uint32_t delay_us)
{
    CHECK(delay_us % 2u == 0u);
    pulse_timer.counter = delay_us / 2u;
    capture_timer.counter = epoch_us + delay_us;
    tick_ms = timestamp_ms;
    ultrasonic_trigger_irq(&pulse_timer);
}

static void capture(bool rising, uint32_t edge_us, uint32_t serviced_us, uint32_t timestamp_ms)
{
    capture_timer.counter = serviced_us;
    capture_timer.Channel = rising ? HAL_TIM_ACTIVE_CHANNEL_1 : HAL_TIM_ACTIVE_CHANNEL_2;
    capture_timer.capture[rising ? 0u : 1u] = edge_us;
    tick_ms = timestamp_ms;
    ultrasonic_capture_irq(&capture_timer);
}

static uint16_t range(RangeReading want, uint32_t timestamp_ms, uint32_t counter_us)
{
    uint16_t distance = 0u;
    tick_ms = timestamp_ms;
    capture_timer.counter = counter_us;
    CHECK(ultrasonic_poll(&distance) == want);
    CHECK(irq_mask == 0u);
    return distance;
}

static uint16_t complete_echo(uint32_t epoch_us, uint32_t timestamp_ms, uint32_t width_us)
{
    begin_echo(epoch_us, timestamp_ms, 0u);
    const uint32_t rise = epoch_us + 200u;
    const uint32_t fall = rise + width_us;
    capture(true, rise, rise, timestamp_ms);
    capture(false, fall, fall, timestamp_ms + width_us / 1000u);
    return range(RANGE_VALID, tick_ms, fall);
}

static void test_capture(void)
{
    const uint32_t ms = UINT32_MAX - 25u;
    const uint32_t us = UINT32_MAX - 70u;
    tick_ms = ms;
    CHECK(ultrasonic_start(&capture_timer, &pulse_timer));
    CHECK(capture_channels == 3u && pwm_starts == 1u);
    CHECK((pulse_timer.interrupts & TIM_IT_UPDATE) != 0u);

    /* Queue a rising edge before TIM3's delayed handler, then dispatch TIM2
       after TIM3 as on the board. TIM2's free-running count wraps here. */
    begin_echo(us, ms, 100u);
    capture(true, us + 50u, us + 110u, ms);
    capture(false, us + 1450u, us + 1450u, ms + 1u);
    CHECK(range(RANGE_VALID, ms + 1u, us + 1450u) == 240u);
    range(RANGE_PENDING, ms + 2u, us + 2000u);
    CHECK(complete_echo(us + 70000u, ms + 70u, 2000u) == 343u);
    CHECK(complete_echo(us + 140000u, ms + 140u, 10000u) == 1715u);
    CHECK(complete_echo(us + 210000u, ms + 210u, 23323u) == 4000u);

    const uint32_t absent_us = us + 280000u;
    const uint32_t absent_ms = ms + 280u;
    begin_echo(absent_us, absent_ms, 0u);
    range(RANGE_PENDING, absent_ms + 34u, absent_us + 34999u);
    range(RANGE_INVALID, absent_ms + 35u, absent_us + 35000u);

    const uint32_t bad_us = us + 350000u;
    const uint32_t bad_ms = ms + 350u;
    begin_echo(bad_us, bad_ms, 0u);
    capture(true, bad_us + 200u, bad_us + 200u, bad_ms);
    capture_timer.flags |= TIM_FLAG_CC2OF;
    capture(false, bad_us + 2200u, bad_us + 2200u, bad_ms + 2u);
    CHECK((capture_timer.flags & TIM_FLAG_CC2OF) == 0u);
    range(RANGE_INVALID, bad_ms + 2u, bad_us + 2200u);

    begin_echo(us + 420000u, ms + 420u, 0u);
    capture(true, us + 420200u, us + 420200u, ms + 420u);
    capture(false, us + 420316u, us + 420316u, ms + 420u);
    range(RANGE_INVALID, ms + 420u, us + 420316u);

    CHECK(complete_echo(us + 490000u, ms + 490u, 2000u) == 343u);
    range(RANGE_PENDING, ms + 634u, us + 634000u);
    range(RANGE_INVALID, ms + 635u, us + 635000u);
    CHECK(complete_echo(us + 640000u, ms + 640u, 2000u) == 343u);

    begin_echo(us + 710000u, ms + 710u, 0u);
    begin_echo(us + 780000u, ms + 780u, 0u);
    range(RANGE_INVALID, ms + 780u, us + 780000u);
    range(RANGE_PENDING, ms + 780u, us + 780001u);
    capture(true, us + 780200u, us + 780200u, ms + 780u);
    capture(false, us + 782200u, us + 782200u, ms + 782u);
    CHECK(range(RANGE_VALID, ms + 782u, us + 782200u) == 343u);

    fail_channel = TIM_CHANNEL_2;
    CHECK(!ultrasonic_start(&capture_timer, &pulse_timer));
    range(RANGE_INVALID, ms + 783u, us + 783000u);
    fail_channel = UINT32_MAX;
    puts("PASS production capture conversion, delayed IRQ, counter/tick wrap, timeouts and recovery");
}

static void state_is(const SafetyController *safety, SafetyState want)
{
    CHECK(safety_state(safety) == want);
}

static void test_recovery(void)
{
    SafetyController safety;
    const uint32_t origin = UINT32_MAX - 150u;
    safety_init(&safety, false);
    state_is(&safety, SAFETY_SENSOR_FAULT);
    CHECK(!safety_can_arm(&safety) && !safety.armed);
    safety_arm(&safety);
    CHECK(!safety.armed);

    safety_sample(&safety, origin, true, 500u);
    safety_sample(&safety, origin + 70u, true, 500u);
    state_is(&safety, SAFETY_SENSOR_FAULT);
    safety_sample(&safety, origin + 140u, true, 500u);
    state_is(&safety, SAFETY_SAFE);
    CHECK(safety_can_arm(&safety) && !safety.armed);
    safety_arm(&safety);
    CHECK(safety.armed);

    safety_sample(&safety, origin + 210u, false, 0u);
    state_is(&safety, SAFETY_SENSOR_FAULT);
    CHECK(!safety.distance_valid && !safety.armed);
    safety_sample(&safety, origin + 280u, true, 373u);
    safety_sample(&safety, origin + 350u, true, 369u);
    state_is(&safety, SAFETY_SENSOR_FAULT);
    safety_sample(&safety, origin + 420u, true, 376u);
    state_is(&safety, SAFETY_WARNING);
    CHECK(safety.distance_valid && !safety.armed && !safety_can_arm(&safety));

    safety_sample(&safety, origin + 490u, true, 500u);
    safety_sample(&safety, origin + 560u, true, 500u);
    CHECK(!safety_can_arm(&safety));
    safety_sample(&safety, origin + 630u, true, 500u);
    state_is(&safety, SAFETY_SAFE);
    CHECK(safety_can_arm(&safety) && !safety.armed);
    safety_arm(&safety);
    CHECK(safety.armed);
    safety_tick(&safety, origin + 879u);
    state_is(&safety, SAFETY_SAFE);
    safety_tick(&safety, origin + 880u);
    state_is(&safety, SAFETY_SENSOR_FAULT);
    CHECK(!safety.armed && !safety.distance_valid);

    safety_init(&safety, false);
    safety_sample(&safety, origin - 70u, true, 500u);
    safety_sample(&safety, origin, true, 500u);
    safety_sample(&safety, origin + 70u, true, 500u);
    safety_arm(&safety);
    CHECK(safety.armed);
    safety_tick(&safety, origin + 319u);
    state_is(&safety, SAFETY_SAFE);
    safety_tick(&safety, origin + 320u);
    state_is(&safety, SAFETY_SENSOR_FAULT);
    CHECK(!safety.armed);
    puts("PASS valid 36-38 cm echoes replace recovered fault, with deliberate rearm and stale disarm");
}

static void test_hysteresis(void)
{
    SafetyController safety;
    safety_init(&safety, false);
    safety_sample(&safety, 10u, true, 500u);
    safety_sample(&safety, 80u, true, 500u);
    safety_sample(&safety, 150u, true, 500u);
    state_is(&safety, SAFETY_SAFE);

    static const struct {
        uint16_t mm;
        SafetyState state;
    } cases[] = {
        {401u, SAFETY_SAFE},
        {400u, SAFETY_WARNING},
        {430u, SAFETY_WARNING},
        {431u, SAFETY_WARNING}, /* Median is still at the release threshold. */
        {431u, SAFETY_SAFE},
        {150u, SAFETY_CRITICAL}, /* The first critical echo overrides the median. */
        {170u, SAFETY_CRITICAL},
        {180u, SAFETY_CRITICAL},
        {181u, SAFETY_CRITICAL},
        {181u, SAFETY_WARNING},
        {240u, SAFETY_WARNING},
        {431u, SAFETY_WARNING},
        {431u, SAFETY_SAFE},
    };

    for (size_t index = 0u; index < sizeof cases / sizeof cases[0]; ++index) {
        safety_sample(&safety, 220u + (uint32_t)index * 70u, true, cases[index].mm);
        state_is(&safety, cases[index].state);
    }
    puts("PASS raw entry thresholds and median-based 3 cm release hysteresis");
}

static void test_emergency_stop(void)
{
    SafetyController safety;
    safety_init(&safety, true);
    state_is(&safety, SAFETY_EMERGENCY_STOP);
    CHECK(safety.estop && !safety.armed && !safety_can_arm(&safety));

    safety_sample(&safety, 10u, true, 500u);
    safety_sample(&safety, 80u, true, 500u);
    CHECK(!safety_can_arm(&safety));
    safety_sample(&safety, 150u, true, 500u);
    CHECK(safety_can_arm(&safety) && !safety.armed);
    safety_arm(&safety);
    state_is(&safety, SAFETY_SAFE);
    CHECK(safety.armed && !safety.estop);

    safety_stop(&safety);
    state_is(&safety, SAFETY_EMERGENCY_STOP);
    safety_arm(&safety);
    CHECK(safety.estop && !safety.armed);
    safety_sample(&safety, 220u, false, 0u);
    state_is(&safety, SAFETY_EMERGENCY_STOP);
    safety_sample(&safety, 290u, true, 500u);
    safety_sample(&safety, 360u, true, 500u);
    safety_sample(&safety, 430u, true, 430u);
    CHECK(!safety_can_arm(&safety));
    state_is(&safety, SAFETY_EMERGENCY_STOP);

    safety_sample(&safety, 500u, true, 500u);
    safety_sample(&safety, 570u, true, 500u);
    safety_arm(&safety);
    CHECK(safety.estop && !safety.armed);
    safety_sample(&safety, 640u, true, 500u);
    CHECK(safety_can_arm(&safety));
    safety_arm(&safety);
    state_is(&safety, SAFETY_SAFE);
    CHECK(!safety.estop && safety.armed);
    puts("PASS watchdog and deliberate emergency stop stay latched until qualified rearm");
}

int main(void)
{
    test_capture();
    test_recovery();
    test_hysteresis();
    test_emergency_stop();
    test_controller_app();
    return EXIT_SUCCESS;
}
