// Game Boy / Game Boy Color through SameBoy (vendor/sameboy, Expat): the core.h machine for game.gb.
// The player's boot ROM (bios.bin) picks the console: 256 bytes = a Game Boy (DMG), 2304 = a Game Boy Color.
// Without one, a Game Boy Color with SameBoy's own free boot ROM, so original Game Boy games get the colour
// palettes a real GBC gives them.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.h"
#include "menu.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "gb.h"

#ifndef GB_VERSION
#define GB_VERSION "0.0.0"  // build.sh passes vendor/sameboy/version.mk's
#endif

#ifdef __APPLE__  // the host test (Mach-O)
#define RODATA ".const_data"
#define SYM "_"
#else
#define RODATA ".section .rodata"
#define SYM ""
#endif
__asm__(RODATA "\n.balign 16\n" SYM "cgb_boot:\n.incbin \"" BOOT_ROM "\"\n" SYM "cgb_boot_end:\n.text");
extern const unsigned char cgb_boot[], cgb_boot_end[];

#define W 160
#define H 144

// SameBoy's clock: build.sh compiles its Core with -Dtime=gb5_time. Alone it is the console's; online it is the
// host's start time plus the cycles the linked machines ran, the same on every console.
static int net_on;
static uint64_t net_epoch, net_ticks;  // ticks: 8 MHz, as GB_run counts them
time_t gb5_time(time_t *t) {
  time_t v = net_on ? (time_t)(net_epoch + net_ticks / 8388608) : time(NULL);
  if (t) *t = v;
  return v;
}

static void net_clock(int on, uint64_t seed, uint64_t epoch, int32_t utc_offset) {
  (void)utc_offset;  // SameBoy keeps time_t (UTC) and works out the cartridge clock from it
  net_on = on, net_epoch = epoch, net_ticks = 0;
  if (on) GB_random_seed(seed);
}
#define SND 8192  // stereo samples queued between audio() calls: a frame makes ~1100

struct gbm {
  GB_gameboy_t *gb;
  uint32_t px[W * H];  // SameBoy writes what rgb() returns: BGR555
  uint16_t fb[W * H];
  int16_t snd[SND * 2];
  size_t n;  // stereo samples in snd
  uint8_t *bat;
  size_t bat_len;
  const uint8_t *boot;  // what the boot ROM callback loads
  size_t boot_len;
  uint8_t own_boot[2304];  // the player's
  unsigned cheat_gen;  // cheats_set's generation last applied (0: none yet)
  double rumble_sum;  // the motor's level summed over this frame's changes (MBC5 rumble carts)
  int rumble_n;
  double rumble_last;
  int vblank;  // a frame ended (linked: each machine runs until its own)
  struct gbm *peer;  // the other Game Boy on the link cable, NULL when unplugged
  int bit_out;  // linked: the bit this one sends next
  int serial_tries;  // unlinked: transfers the game started (it looks for a cable)
};

static uint32_t rgb(GB_gameboy_t *gb, uint8_t r, uint8_t g, uint8_t b) {
  (void)gb;
  return (uint32_t)(b >> 3) << 10 | (uint32_t)(g >> 3) << 5 | r >> 3;
}

static void sample(GB_gameboy_t *gb, GB_sample_t *s) {
  struct gbm *m = GB_get_user_data(gb);
  if (m->n == SND) return;  // nobody drained it (menu, turbo): drop
  m->snd[m->n * 2] = s->left;
  m->snd[m->n * 2 + 1] = s->right;
  m->n++;
}

static void quiet(GB_gameboy_t *gb, const char *s, GB_log_attributes_t a) { (void)gb, (void)s, (void)a; }

static void rumble_cb(GB_gameboy_t *gb, double level) {
  struct gbm *m = GB_get_user_data(gb);
  m->rumble_sum += level;
  m->rumble_n++;
  m->rumble_last = level;
}

static void vblank_cb(GB_gameboy_t *gb, GB_vblank_type_t type) {
  (void)type;
  ((struct gbm *)GB_get_user_data(gb))->vblank = 1;
}

// The link cable, bit by bit as SameBoy's libretro core wires two of them: each side's outgoing bit is latched
// when its clock starts a bit, and swapped with the other side's when the bit ends.
static void serial_start(GB_gameboy_t *gb, bool bit) {
  struct gbm *m = GB_get_user_data(gb);
  m->bit_out = bit;
  if (!m->peer) m->serial_tries++;
}

static bool serial_end(GB_gameboy_t *gb) {
  struct gbm *m = GB_get_user_data(gb);
  if (!m->peer) return true;  // nothing plugged in: the line floats high
  bool in = GB_serial_get_data_bit(m->peer->gb);
  GB_serial_set_data_bit(m->peer->gb, m->bit_out);
  return in;
}

static void boot(GB_gameboy_t *gb, GB_boot_rom_t type) {
  (void)type;  // the model never changes, nor its boot ROM
  struct gbm *m = GB_get_user_data(gb);
  GB_load_boot_rom_from_buffer(gb, m->boot, m->boot_len);
}

static void *make(const uint8_t *rom, size_t len, const uint8_t *bios, size_t bios_len) {
  struct gbm *m = calloc(1, sizeof *m);
  if (!m || !(m->gb = GB_alloc())) { free(m); return NULL; }
  int dmg = bios && bios_len == 256;
  m->boot = cgb_boot, m->boot_len = (size_t)(cgb_boot_end - cgb_boot);
  if (bios && (bios_len == 256 || bios_len == sizeof m->own_boot)) {
    memcpy(m->own_boot, bios, bios_len);
    m->boot = m->own_boot, m->boot_len = bios_len;
  }
  GB_init(m->gb, dmg ? GB_MODEL_DMG_B : GB_MODEL_CGB_E);
  GB_set_user_data(m->gb, m);
  GB_set_log_callback(m->gb, quiet);
  GB_set_boot_rom_load_callback(m->gb, boot);
  boot(m->gb, dmg ? GB_BOOT_ROM_DMG : GB_BOOT_ROM_CGB);
  GB_set_rgb_encode_callback(m->gb, rgb);
  GB_set_pixels_output(m->gb, m->px);
  GB_set_sample_rate(m->gb, 65536);
  GB_set_highpass_filter_mode(m->gb, GB_HIGHPASS_ACCURATE);
  GB_apu_set_sample_callback(m->gb, sample);
  GB_set_rumble_mode(m->gb, GB_RUMBLE_CARTRIDGE_ONLY);
  GB_set_rumble_callback(m->gb, rumble_cb);
  GB_set_vblank_callback(m->gb, vblank_cb);
  GB_set_serial_transfer_bit_start_callback(m->gb, serial_start);
  GB_set_serial_transfer_bit_end_callback(m->gb, serial_end);
  GB_load_rom_from_buffer(m->gb, rom, len);
  GB_reset(m->gb);
  return m;
}

static void gb_free(void *p) {
  struct gbm *m = p;
  GB_free(m->gb);
  GB_dealloc(m->gb);
  free(m->bat);
  free(m);
}

static void set_keys(struct gbm *m, uint16_t keys) {
  static const GB_key_t map[8] = {GB_KEY_A, GB_KEY_B, GB_KEY_SELECT, GB_KEY_START, GB_KEY_RIGHT, GB_KEY_LEFT, GB_KEY_UP, GB_KEY_DOWN};
  for (int i = 0; i < 8; i++) GB_set_key_state(m->gb, map[i], keys >> i & 1);  // GBA bit order, L/R unused
}

static void picture_out(struct gbm *m) {
  for (int i = 0; i < W * H; i++) m->fb[i] = (uint16_t)m->px[i];
}

static const uint16_t *frame(void *p, uint16_t keys) {
  struct gbm *m = p;
  set_keys(m, keys);
  GB_run_frame(m->gb);
  picture_out(m);
  return m->fb;
}

static size_t audio(void *p, int16_t *out, size_t max) {
  struct gbm *m = p;
  size_t k = m->n * 2 < max ? m->n * 2 : max & ~(size_t)1;
  memcpy(out, m->snd, k * sizeof *out);
  memmove(m->snd, m->snd + k, (m->n * 2 - k) * sizeof *out);
  m->n -= k / 2;
  return k;
}

static const uint8_t *save(const void *cp, size_t *len) {
  struct gbm *m = (struct gbm *)cp;
  int n = GB_save_battery_size(m->gb);
  *len = 0;
  if (n <= 0) return NULL;
  if ((size_t)n != m->bat_len) {
    free(m->bat);
    m->bat_len = (m->bat = malloc((size_t)n)) ? (size_t)n : 0;
  }
  if (!m->bat || GB_save_battery_to_buffer(m->gb, m->bat, m->bat_len)) return NULL;  // 0 = written
  *len = m->bat_len;
  return m->bat;
}

static void load_save(void *p, const uint8_t *d, size_t len) { GB_load_battery_from_buffer(((struct gbm *)p)->gb, d, len); }

static const char *save_kind(const void *cp) {
  return GB_save_battery_size(((struct gbm *)cp)->gb) > 0 ? "battery RAM" : "none";
}

static uint32_t hw(const void *cp) {  // MBC5 rumble, MBC7 accelerometer (Kirby Tilt 'n' Tumble), MBC3 clock
  GB_gameboy_t *gb = ((struct gbm *)cp)->gb;
  const uint8_t *rom = GB_get_direct_access(gb, GB_DIRECT_ACCESS_ROM0, &(size_t){0}, &(uint16_t){0});
  uint8_t type = rom ? rom[0x147] : 0;
  return (type >= 0x1C && type <= 0x1E ? HW_RUMBLE : 0) | (GB_has_accelerometer(gb) ? HW_TILT : 0) | (type == 0x0F || type == 0x10 ? HW_CLOCK : 0);
}

// Tilt arrives in the GBA tilt sensor's units (main.c: 8 x 9.81 per G); the MBC7 wants G, same direction.
static void hw_input(void *p, int32_t g, int32_t x, int32_t y, uint8_t l) {
  (void)g, (void)l;
  struct gbm *m = p;
  if (GB_has_accelerometer(m->gb)) GB_set_accelerometer_values(m->gb, x / 78.48, y / 78.48);
}

static uint8_t hw_rumble(void *p) {  // the motor's mean level over the frames since the last call, 0-255
  struct gbm *m = p;
  double v = m->rumble_n ? m->rumble_sum / m->rumble_n : m->rumble_last;
  m->rumble_sum = 0, m->rumble_n = 0;
  return (uint8_t)(v * 255);
}

static uint8_t *state_save(const void *cp, size_t *len) {
  GB_gameboy_t *gb = ((struct gbm *)cp)->gb;
  size_t n = GB_get_save_state_size(gb);
  uint8_t *d = malloc(n);
  if (d) GB_save_state_to_buffer(gb, d);
  *len = d ? n : 0;
  return d;
}

static void state_free(uint8_t *d, size_t len) { (void)len; free(d); }
static int state_load(void *p, const uint8_t *d, size_t len) { return GB_load_state_from_buffer(((struct gbm *)p)->gb, d, len); }

// rcheevos' map: the CPU bus (0x0000-0xFFFF) except that 0xA000 is always cartridge RAM bank 0 and 0xD000 work
// RAM bank 1 (what the game has paged in there changes all the time on a GBC: read through the bus, achievements
// saw values flip and unlocked by themselves), then GBC work RAM banks 2-7 (0x10000) and cartridge RAM banks
// 1-15 (0x16000), as RetroArch's SameBoy core lays them out.
static uint32_t ra_read(const void *cp, uint32_t addr, uint8_t *out, uint32_t n) {
  GB_gameboy_t *gb = ((struct gbm *)cp)->gb;
  size_t ram_len = 0, cart_len = 0;
  uint16_t bank;
  const uint8_t *ram = GB_get_direct_access(gb, GB_DIRECT_ACCESS_RAM, &ram_len, &bank);
  const uint8_t *cart = GB_get_direct_access(gb, GB_DIRECT_ACCESS_CART_RAM, &cart_len, &bank);
  uint32_t i = 0;
  for (; i < n; i++, addr++) {
    uint32_t a = addr >= 0xE000 && addr < 0xFE00 ? addr - 0x2000 : addr;  // echo RAM
    if (a >= 0xA000 && a < 0xC000 && a - 0xA000 < cart_len) out[i] = cart[a - 0xA000];
    else if (a >= 0xC000 && a < 0xE000 && a - 0xC000 < ram_len) out[i] = ram[a - 0xC000];  // banks 0 and 1
    else if (addr < 0x10000) out[i] = GB_safe_read_memory(gb, (uint16_t)addr);
    else if (addr < 0x16000 && 0x2000 + addr - 0x10000 < ram_len) out[i] = ram[0x2000 + addr - 0x10000];
    else if (addr >= 0x16000 && 0x2000 + addr - 0x16000 < cart_len) out[i] = cart[0x2000 + addr - 0x16000];
    else break;
  }
  return i;
}

static uint16_t peek16(void *p, uint32_t a) {
  GB_gameboy_t *gb = ((struct gbm *)p)->gb;
  return (uint16_t)(GB_safe_read_memory(gb, (uint16_t)a) | GB_safe_read_memory(gb, (uint16_t)(a + 1)) << 8);
}
static void poke8(void *p, uint32_t a, uint8_t v) { GB_write_memory(((struct gbm *)p)->gb, (uint16_t)a, v); }
static void poke16(void *p, uint32_t a, uint16_t v) { poke8(p, a, (uint8_t)v); poke8(p, a + 1, (uint8_t)(v >> 8)); }

static void colors(void *p, int lcd) {  // OPTIONS > LCD COLOURS: the GBC screen's, or the Game Boy's green
  GB_gameboy_t *gb = ((struct gbm *)p)->gb;
  if (GB_is_cgb(gb)) GB_set_color_correction_mode(gb, lcd ? GB_COLOR_CORRECTION_MODERN_BALANCED : GB_COLOR_CORRECTION_DISABLED);
  else GB_set_palette(gb, lcd ? &GB_PALETTE_DMG : &GB_PALETTE_GREY);
}

// The cheats that are on (GameShark / Game Genie, "+" between codes), for SameBoy to patch the game's reads.
// gen changes whenever the list does; a new machine has applied none.
static void cheats_set(void *p, const char *const *codes, int n, unsigned gen) {
  struct gbm *m = p;
  if (m->cheat_gen == gen) return;
  GB_remove_all_cheats(m->gb);
  for (int i = 0; i < n; i++) {
    char buf[1024], *save = NULL;
    snprintf(buf, sizeof buf, "%s", codes[i]);
    for (char *c = strtok_r(buf, "+", &save); c; c = strtok_r(NULL, "+", &save)) GB_import_cheat(m->gb, c, "", true);
  }
  GB_set_cheats_enabled(m->gb, n > 0);
  m->cheat_gen = gen;
}

// ---------------- link cable: two Game Boys (the four-player adapter isn't emulated) ----------------
struct gblink { struct gbm *m[2]; };

static void *link_new(void *const *ms, size_t n) {
  struct gblink *l = n == 2 ? malloc(sizeof *l) : NULL;
  if (!l) return NULL;
  l->m[0] = ms[0], l->m[1] = ms[1];
  l->m[0]->peer = l->m[1], l->m[1]->peer = l->m[0];
  return l;
}

// One frame each, in lockstep: whichever is behind runs (SameBoy's libretro loop), so both see the other's
// clock within an instruction.
static void link_frame(void *p, const uint16_t *keys) {
  struct gblink *l = p;
  int64_t delta = 0;
  for (int i = 0; i < 2; i++) set_keys(l->m[i], keys[i]), l->m[i]->vblank = 0;
  while (!l->m[0]->vblank || !l->m[1]->vblank) {
    if (delta >= 0) {
      unsigned t = GB_run(l->m[0]->gb);
      delta -= t;
      net_ticks += t;
    } else {
      delta += GB_run(l->m[1]->gb);
    }
  }
  for (int i = 0; i < 2; i++) picture_out(l->m[i]);
}

static const uint16_t *link_fb(const void *p, size_t i) { return ((const struct gblink *)p)->m[i]->fb; }

static void link_free(void *p) {
  struct gblink *l = p;
  l->m[0]->peer = l->m[1]->peer = NULL;
  free(l);
}

// The game started a transfer since the last call and nobody answered, or waits on the other side's clock.
static int link_seeking(const void *cp) {
  struct gbm *m = (struct gbm *)cp;
  int tries = m->serial_tries;
  m->serial_tries = 0;
  return !m->peer && (tries > 0 || (GB_safe_read_memory(m->gb, 0xFF02) & 0x81) == 0x80);
}

const struct core gb_core = {"SameBoy/" GB_VERSION, W, H, make, gb_free, frame, audio, save, load_save, save_kind, hw, hw_input, hw_rumble,
                             state_save, state_free, state_load, ra_read, peek16, poke16, poke8, colors, cheats_set,
                             "game.gb", 2, link_new, link_frame, link_fb, link_free, link_seeking,
                             "gb", net_clock};  // GB and GBC share rooms: Red and Gold trade through the Time Capsule
