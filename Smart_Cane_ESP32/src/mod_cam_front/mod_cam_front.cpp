#include "mod_cam_front.h"

static uint16_t mod_cam_front_read_distance_cm(void) {
    // Trigger a single ultrasonic burst and measure the echo time.
    digitalWrite(PIN_CAM_FRONT_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(PIN_CAM_FRONT_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_CAM_FRONT_TRIG, LOW);

    const unsigned long duration = pulseIn(PIN_CAM_FRONT_ECHO, HIGH, 25000UL);
    return (uint16_t)(duration / 58U); // Rough conversion to centimeters.
}

void mod_cam_front_init(void) {
    pinMode(PIN_CAM_FRONT_TRIG, OUTPUT);
    pinMode(PIN_CAM_FRONT_ECHO, INPUT);
}

void mod_cam_front_update(void) {
    const uint16_t distance_cm = mod_cam_front_read_distance_cm();
    (void)distance_cm; // Placeholder: publish via MQTT or steer camera.
}
