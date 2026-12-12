#ifndef SAFETY_H
#define SAFETY_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SAFETY_SAFE,
    SAFETY_WARNING,
    SAFETY_CRITICAL,
    SAFETY_SENSOR_FAULT,
    SAFETY_EMERGENCY_STOP
} SafetyState;

typedef struct {
    SafetyState proximity;
    uint32_t last_echo_ms;
    uint16_t distance_mm;
    uint16_t recent_mm[3];
    uint8_t next_sample;
    uint8_t valid_samples;
    uint8_t safe_samples;
    bool distance_valid;
    bool armed;
    bool estop;
} SafetyController;

void safety_init(SafetyController *safety, bool watchdog_reset);
void safety_sample(SafetyController *safety, uint32_t now, bool valid, uint16_t distance_mm);
void safety_tick(SafetyController *safety, uint32_t now);
void safety_stop(SafetyController *safety);
bool safety_can_arm(const SafetyController *safety);
void safety_arm(SafetyController *safety);
SafetyState safety_state(const SafetyController *safety);

#endif
