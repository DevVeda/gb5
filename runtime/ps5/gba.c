// The GBA through gba_rt (runtime/src/lib.rs, gba-core): the core.h machine for game.gba.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.h"

void *gba_new(const uint8_t *rom, size_t len);
void *gba_new_bios(const uint8_t *rom, size_t len, const uint8_t *bios, size_t bios_len);
const uint16_t *gba_frame(void *m, uint16_t keys);
size_t gba_audio(void *m, int16_t *out, size_t max);
const uint8_t *gba_save(const void *m, size_t *len);
void gba_load_save(void *m, const uint8_t *data, size_t len);
void gba_free(void *m);
const char *gba_save_kind(const void *m);
uint32_t gba_hw(const void *m);
void gba_hw_input(void *m, int32_t gyro, int32_t tilt_x, int32_t tilt_y, uint8_t light);
uint8_t gba_hw_rumble(void *m);
uint8_t *gba_state_save(const void *m, size_t *len);
void gba_state_free(uint8_t *p, size_t len);
int gba_state_load(void *m, const uint8_t *data, size_t len);
void *gba_link_new(void *const *ms, size_t n);  // link cable: the machines run in lockstep, ms[0] is the master
void gba_link_frame(void *l, const uint16_t *keys);
const uint16_t *gba_link_fb(const void *l, size_t i);
void gba_link_free(void *l);  // unlinks; the machines stay
int gba_link_seeking(const void *m);  // 1: alone in multiplayer mode, the game wants a cable
uint32_t gba_ra_read(const void *m, uint32_t addr, uint8_t *out, uint32_t n);
uint16_t gba_peek16(void *m, uint32_t addr);
void gba_poke16(void *m, uint32_t addr, uint16_t v);
void gba_poke8(void *m, uint32_t addr, uint8_t v);

void gba_net_clock(int32_t on, int64_t epoch);

// gba-core's cartridge clock reads local civil time: the host's, so every console shows the same.
static void net_clock(int on, uint64_t seed, uint64_t epoch, int32_t utc_offset) {
  (void)seed;  // nothing random in gba-core
  gba_net_clock(on, (int64_t)epoch + utc_offset);
}

#ifndef CORE_VERSION
#define CORE_VERSION "0.0.0"  // build.sh passes vendor/gba-core/Cargo.toml's version
#endif
static void *gba_make(const uint8_t *rom, size_t len, const uint8_t *bios, size_t bios_len) {
  return bios ? gba_new_bios(rom, len, bios, bios_len) : gba_new(rom, len);
}
const struct core gba_core = {"gba-core/" CORE_VERSION, 240, 160, gba_make, gba_free, gba_frame, gba_audio, gba_save, gba_load_save,
                              gba_save_kind, gba_hw, gba_hw_input, gba_hw_rumble, gba_state_save, gba_state_free, gba_state_load,
                              gba_ra_read, gba_peek16, gba_poke16, gba_poke8, NULL, NULL,
                              "game.gba", 4, gba_link_new, gba_link_frame, gba_link_fb, gba_link_free, gba_link_seeking,
                              "gba", net_clock};
