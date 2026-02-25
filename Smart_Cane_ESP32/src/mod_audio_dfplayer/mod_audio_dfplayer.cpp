#include "mod_audio_dfplayer.h"
#include <string.h>

uint16_t mod_audio_dfplayer_track_from_label(const char *label) {
    // Map a human-readable label to a DFPlayer track number; replace with real table.
    if (label == NULL) {
        return 0;
    }

    // Simple placeholder mapping.
    if (strcmp(label, "sos") == 0) {
        return 1;
    }
    if (strcmp(label, "obstacle") == 0) {
        return 2;
    }

    return 0;
}

void mod_audio_dfplayer_init(void) {
    // Initialize DFPlayer here (Serial2, volume, etc.).
}

void mod_audio_dfplayer_update(void) {
    // Placeholder for regular DFPlayer tasks.
}

void mod_audio_dfplayer_play_label(const char *label) {
    const uint16_t track = mod_audio_dfplayer_track_from_label(label);
    if (track == 0) {
        return;
    }

    // Trigger DFPlayer playback here using the chosen track.
}
