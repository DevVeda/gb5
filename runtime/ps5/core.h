// The emulated machine behind main.c, ra.c, cheats.c and rewind.c: gba_rt (GBA) or SameBoy (Game Boy /
// Game Boy Color). A native (recompiled) build of a game would be one more of these.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>

struct core {
  const char *ua;  // the emulator in RetroAchievements' User-Agent: "name/version"
  int w, h;        // picture size; frame() returns w*h BGR555 pixels
  void *(*make)(const uint8_t *rom, size_t len, const uint8_t *bios, size_t bios_len);  // bios may be NULL
  void (*free)(void *m);
  const uint16_t *(*frame)(void *m, uint16_t keys);  // keys: GBA bits (main.c GBA_*), 1 = pressed
  size_t (*audio)(void *m, int16_t *out, size_t max);  // interleaved stereo at 65536 Hz, max samples
  const uint8_t *(*save)(const void *m, size_t *len);  // battery save, valid until the next call
  void (*load_save)(void *m, const uint8_t *data, size_t len);
  const char *(*save_kind)(const void *m);
  uint32_t (*hw)(const void *m);  // menu.h HW_*
  void (*hw_input)(void *m, int32_t gyro, int32_t tilt_x, int32_t tilt_y, uint8_t light);
  uint8_t (*hw_rumble)(void *m);
  uint8_t *(*state_save)(const void *m, size_t *len);
  void (*state_free)(uint8_t *p, size_t len);
  int (*state_load)(void *m, const uint8_t *data, size_t len);  // 0 = loaded
  uint32_t (*ra_read)(const void *m, uint32_t addr, uint8_t *out, uint32_t n);  // RetroAchievements' address space
  uint16_t (*peek16)(void *m, uint32_t addr);  // cheats
  void (*poke16)(void *m, uint32_t addr, uint16_t v);
  void (*poke8)(void *m, uint32_t addr, uint8_t v);
  void (*colors)(void *m, int lcd);  // NULL: main.c's colour table does OPTIONS > LCD COLOURS
  // NULL: cheats.c runs CodeBreaker itself. Else the core applies these codes (the ones on), when gen differs
  // from the last call's.
  void (*cheats_set)(void *m, const char *const *codes, int n, unsigned gen);
  const char *rom_file;  // the ROM in a title folder: other titles with one can join on the link cable
  int max_players;       // the link cable (MULTI): 2-4 machines, 1 = none
  void *(*link_new)(void *const *ms, size_t n);  // ms[0] is player 1; the machines are borrowed, not freed
  void (*link_frame)(void *l, const uint16_t *keys);  // one frame for every linked machine; keys[i] as in frame()
  const uint16_t *(*link_fb)(const void *l, size_t i);
  void (*link_free)(void *l);  // unplugs; the machines go on alone
  int (*link_seeking)(const void *m);  // 1: alone, the game is looking for the cable
  // Online play (netplay.c): the system Veda Hub's rooms match on, and on = 1 makes the machines made from now on
  // deterministic: their random start from seed, their clock from epoch (the host's, UTC seconds; utc_offset to
  // its local time) plus the frames run. on = 0: the console's clock again. NULL: no online play for this console.
  const char *net_sys;
  void (*net_clock)(int on, uint64_t seed, uint64_t epoch, int32_t utc_offset);
};

extern const struct core *core;  // main.c picks it from the ROM in the title
extern const struct core gba_core, gb_core;
