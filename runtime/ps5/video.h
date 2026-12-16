// VideoOut (video.c): main.c's picture on the TV.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "menu.h"

extern int gw, gh;  // the game's picture: one machine's, or the linked players' grid (video_grid)
void video_setup(const struct settings *s, int es);  // the options it draws with; before video_init
int video_init(void);                                  // 0 = the screen is ours
void video_layout(void);                               // after SIZE / LCD / COLOURS change
void video_size(int w, int h);                         // what video_present gets from now on (the menu: 240x160)
void video_grid(int w, int h);                         // the game's picture size; also video_size
const uint16_t *video_as240(const uint16_t *fb);       // a smaller game picture centred on a black 240x160 screen
void video_present(const uint16_t *fb);
void video_sun(void);                                  // show the solar sensor's meter for 2 s
