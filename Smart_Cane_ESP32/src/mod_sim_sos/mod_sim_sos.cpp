#include "mod_sim_sos.h"

static bool sos_armed = false;

static void mod_sim_sos_send_alert(void) {
    // Placeholder: send SMS/call via A7680C to SOS_PHONE_NUMBER.
}

static void mod_sim_sos_handle_button(void) {
    static int last_state = LOW;
    const int current_state = digitalRead(PIN_SOS_BUTTON);

    if (current_state == HIGH && last_state == LOW) {
        sos_armed = true;
    }

    last_state = current_state;
}

void mod_sim_sos_init(void) {
    pinMode(PIN_SOS_BUTTON, INPUT);
}

void mod_sim_sos_update(void) {
    mod_sim_sos_handle_button();

    if (sos_armed) {
        mod_sim_sos_send_alert();
        sos_armed = false;
    }
}
