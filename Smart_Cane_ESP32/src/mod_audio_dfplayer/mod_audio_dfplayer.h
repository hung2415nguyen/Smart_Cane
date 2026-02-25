#ifndef MOD_AUDIO_DFPLAYER_H
#define MOD_AUDIO_DFPLAYER_H

#include <Arduino.h>
#include <stdint.h>
#include "config/config.h"

void mod_audio_dfplayer_init(void);
void mod_audio_dfplayer_update(void);
uint16_t mod_audio_dfplayer_track_from_label(const char *label);
void mod_audio_dfplayer_play_label(const char *label);

#endif // MOD_AUDIO_DFPLAYER_H
