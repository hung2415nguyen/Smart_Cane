#include "mod_fall_sw420.h"

static bool fall_detected = false;

void mod_fall_sw420_init(void) {
    pinMode(PIN_FALL_SW420, INPUT);
}

void mod_fall_sw420_update(void) {
    const int sensor_value = digitalRead(PIN_FALL_SW420);
    if (sensor_value == HIGH) {
        fall_detected = true;
    }
}
