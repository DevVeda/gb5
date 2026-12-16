// AudioOut (audio.c). Outputs: 0 the main port (the TV, or the console's headphones), 1 + p player p's controller.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>

#define MAX_PLAYERS 4
void audio_init(void);                              // the main port
void audio_pad_open(int p, int32_t user);          // player p's controller speaker (that PS5 user's), mono
void audio_close(int o);
void audio_play(int o, const int16_t *in, size_t n);  // n stereo frames at 65536 Hz
void audio_mute(int o, int mute);                   // plays silence but still paces
void audio_wait(void);                              // until the main port wants more: the frame clock
