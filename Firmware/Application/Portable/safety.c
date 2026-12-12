#include "safety.h"

enum {
    CRITICAL_MM = 150,
    WARNING_MM = 400,
    HYSTERESIS_MM = 30,
    VALID_SAMPLES_REQUIRED = 3,
    STALE_MS = 250
};

void safety_init(SafetyController *safety, bool watchdog_reset)
{
    *safety = (SafetyController){.proximity = SAFETY_SAFE, .estop = watchdog_reset};
}

static void sensor_unavailable(SafetyController *safety)
{
    safety->distance_valid = false;
    safety->valid_samples = 0;
    safety->next_sample = 0;
    safety->safe_samples = 0;
    safety->armed = false;
}

static uint16_t median_distance(const uint16_t samples[3])
{
    const uint16_t low = samples[0] < samples[1] ? samples[0] : samples[1];
    const uint16_t high = samples[0] < samples[1] ? samples[1] : samples[0];
    if (samples[2] < low) {
        return low;
    }
    return samples[2] > high ? high : samples[2];
}

void safety_sample(SafetyController *safety, uint32_t now, bool valid, uint16_t distance_mm)
{
    if (!valid || distance_mm < 20U || distance_mm > 4000U) {
        sensor_unavailable(safety);
        return;
    }

    safety->distance_valid = true;
    safety->last_echo_ms = now;
    safety->recent_mm[safety->next_sample] = distance_mm;
    safety->next_sample = (uint8_t)((safety->next_sample + 1U) % VALID_SAMPLES_REQUIRED);
    if (safety->valid_samples < VALID_SAMPLES_REQUIRED) {
        ++safety->valid_samples;
    }
    const uint16_t filtered_mm = safety->valid_samples == VALID_SAMPLES_REQUIRED ?
                                 median_distance(safety->recent_mm) : distance_mm;
    safety->distance_mm = filtered_mm;
    if (distance_mm <= WARNING_MM + HYSTERESIS_MM) {
        safety->safe_samples = 0;
    } else if (safety->safe_samples < VALID_SAMPLES_REQUIRED) {
        ++safety->safe_samples;
    }

    /* React to the current echo immediately. Require a clear median to release. */
    const uint16_t release_mm = distance_mm < filtered_mm ? distance_mm : filtered_mm;
    if (distance_mm <= CRITICAL_MM ||
        (safety->proximity == SAFETY_CRITICAL && release_mm <= CRITICAL_MM + HYSTERESIS_MM)) {
        safety->proximity = SAFETY_CRITICAL;
    } else if (distance_mm <= WARNING_MM ||
               (safety->proximity != SAFETY_SAFE && release_mm <= WARNING_MM + HYSTERESIS_MM)) {
        safety->proximity = SAFETY_WARNING;
    } else {
        safety->proximity = SAFETY_SAFE;
    }
}

void safety_tick(SafetyController *safety, uint32_t now)
{
    if (safety->distance_valid && now - safety->last_echo_ms >= STALE_MS) {
        sensor_unavailable(safety);
    }
}

void safety_stop(SafetyController *safety)
{
    safety->estop = true;
    safety->safe_samples = 0;
    safety->armed = false;
}

bool safety_can_arm(const SafetyController *safety)
{
    return safety->distance_valid && safety->safe_samples == VALID_SAMPLES_REQUIRED;
}

void safety_arm(SafetyController *safety)
{
    if (safety_can_arm(safety)) {
        safety->estop = false;
        safety->armed = true;
    }
}

SafetyState safety_state(const SafetyController *safety)
{
    if (safety->estop) {
        return SAFETY_EMERGENCY_STOP;
    }
    if (!safety->distance_valid || safety->valid_samples < VALID_SAMPLES_REQUIRED) {
        return SAFETY_SENSOR_FAULT;
    }
    return safety->proximity;
}
