#include "mod_foot_ultra.h"

static bool is_muted = false;

static uint16_t mod_foot_read_distance_cm(void) {
    digitalWrite(PIN_FOOT_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(PIN_FOOT_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_FOOT_TRIG, LOW);

    const unsigned long duration = pulseIn(PIN_FOOT_ECHO, HIGH, 25000UL);
    return (uint16_t)(duration / 58U);
}

static void mod_foot_handle_buzzer(uint16_t distance_cm) {
    const bool should_alert = !is_muted && distance_cm > 0 && distance_cm <= FOOT_ALERT_DISTANCE_CM;
    digitalWrite(PIN_FOOT_BUZZER, should_alert ? HIGH : LOW);
}

static void mod_foot_handle_mute_button(void) {
    static int last_state = LOW;
    const int current_state = digitalRead(PIN_FOOT_MUTE_BTN);

    if (current_state == HIGH && last_state == LOW) {
        is_muted = !is_muted;
    }

    last_state = current_state;
}

void mod_foot_ultra_init(void) {
    pinMode(PIN_FOOT_TRIG, OUTPUT);
    pinMode(PIN_FOOT_ECHO, INPUT);
    pinMode(PIN_FOOT_BUZZER, OUTPUT);
    pinMode(PIN_FOOT_MUTE_BTN, INPUT);

    digitalWrite(PIN_FOOT_BUZZER, LOW);
}

void mod_foot_ultra_update(void) {
    mod_foot_handle_mute_button();
    const uint16_t distance_cm = mod_foot_read_distance_cm();
    mod_foot_handle_buzzer(distance_cm);
}
