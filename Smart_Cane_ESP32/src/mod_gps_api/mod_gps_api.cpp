#include "mod_gps_api.h"

static unsigned long last_push_ms = 0;
static const unsigned long gps_publish_interval_ms = 5000;

static void mod_gps_api_publish_fix(void) {
    // Placeholder: integrate GPS parsing + FastAPI request here.
}

void mod_gps_api_init(void) {
    last_push_ms = millis();
}

void mod_gps_api_update(void) {
    const unsigned long now = millis();
    if (now - last_push_ms >= gps_publish_interval_ms) {
        mod_gps_api_publish_fix();
        last_push_ms = now;
    }
}
