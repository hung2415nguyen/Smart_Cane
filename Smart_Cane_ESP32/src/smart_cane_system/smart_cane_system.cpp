#include "smart_cane_system.h"

#include "mod_audio_dfplayer/mod_audio_dfplayer.h"
#include "mod_cam_front/mod_cam_front.h"
#include "mod_fall_sw420/mod_fall_sw420.h"
#include "mod_foot_ultra/mod_foot_ultra.h"
#include "mod_gps_api/mod_gps_api.h"
#include "mod_sim_sos/mod_sim_sos.h"

void smart_cane_setup(void) {
    smartCaneSystemInit();
}

void smart_cane_loop(void) {
    smartCaneSystemUpdate();
}

void smartCaneSystemInit(void) {
    // Initialize every module for predictable startup order.
    mod_cam_front_init();
    mod_foot_ultra_init();
    mod_fall_sw420_init();
    mod_gps_api_init();
    mod_sim_sos_init();
    mod_audio_dfplayer_init();
}

void smartCaneSystemUpdate(void) {
    // Run the module event loops.
    mod_cam_front_update();
    mod_foot_ultra_update();
    mod_fall_sw420_update();
    mod_gps_api_update();
    mod_sim_sos_update();
    mod_audio_dfplayer_update();

    delay(LOOP_SLEEP_MS);
}
