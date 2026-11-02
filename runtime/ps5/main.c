// GB5 title frontend: gba_rt (the GBA) -> VideoOut, AudioOut, DualSense.
// The title folder (/app0 while it runs) holds game.gba (or game.gb, core.h); each PS5 user's battery save, states and options
// go to /app0/user/<user id>/.
// VideoOut copy after an earlier port of ours (itself after PSXS5's ps5_video.c, GPL-3.0-or-later);
// pad and audio declarations as PS5_VulkanTemplate's ps5/src/platform.c (MIT) drives them.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>

#include "card.h"
#include "cheats.h"
#include "core.h"
#include "menu.h"
#include "ra.h"
#include "rewind.h"
#include "netplay.h"

// gba_rt (runtime/src/lib.rs)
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
                              "gba", NULL};  // ponytail: no online GBA until gba-core's clock is deterministic
const struct core *core = &gba_core;

typedef struct { void *data, *metadata, *reserved0, *reserved1; } VideoBuffer;
typedef struct { uint8_t reserved[80]; } VideoAttribute;
int sceVideoOutOpen(int user_id, int bus_type, int index, const void *param);
int sceVideoOutSetFlipRate(int handle, int rate);
void sceVideoOutSetBufferAttribute2(VideoAttribute *attr, uint64_t pixel_format, uint32_t tiling_mode, uint32_t width,
                                    uint32_t height, uint64_t option, uint32_t dcc_control, uint64_t dcc_clear_color);
int sceVideoOutRegisterBuffers2(int handle, int set_index, int buffer_index_start, VideoBuffer *buffers, int buffer_count,
                                VideoAttribute *attr, int category, void *option);
int sceVideoOutSubmitFlip(int handle, int buffer_index, uint32_t flip_mode, int64_t flip_arg);
int sceVideoOutIsFlipPending(int handle);
int sceVideoOutWaitVblank(int handle);
int sceKernelAllocateMainDirectMemory(size_t len, size_t align, int type, int64_t *phys);
int sceKernelMapDirectMemory(void **addr, size_t len, int prot, int flags, int64_t phys, size_t align);
int sceKernelUsleep(uint32_t microseconds);
int sceSystemServiceHideSplashScreen(void);
int sceSystemServiceLoadExec(const char *path, const char *const *argv);
int sceSystemServiceParamGetInt(int param_id, int *value);
int sceUserServiceInitialize(const void *params);
int sceUserServiceGetInitialUser(int32_t *user_id);
int sceUserServiceGetLoginUserIdList(int32_t ids[4]);  // -1 = empty
int scePadInit(void);
int scePadOpen(int32_t user_id, int32_t port_type, int32_t index, const void *params);
int scePadClose(int32_t handle);
int scePadRead(int32_t handle, void *samples, int32_t capacity);
int scePadSetMotionSensorState(int32_t handle, int enable);
int scePadSetVibrationMode(int32_t handle, int32_t mode);
int scePadSetVibration(int32_t handle, const uint8_t motors[2]);
int sceAudioOutInit(void);
int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
int sceAudioOutOutput(int32_t port, const void *samples);
int sceAudioOutClose(int32_t port);
int sceAudioOutSetVolume(int32_t port, int32_t channels, int32_t *vol);  // bit n = channel n; 32768 = 0 dB

#define ROM_PATH "/app0/game.gba"
#define GB_ROM_PATH "/app0/game.gb"  // a Game Boy / Game Boy Color title instead (gb.c)
#define BIOS_PATH "/app0/bios.bin"  // optional: the player's own BIOS (GBA 16 KB, GB 256 B, GBC 2304 B), for the boot intro
#define LOG_PATH "/app0/log.txt"
#define DEFAULTS_PATH "/app0/defaults.txt"  // the options gb5.py build chose; settings.txt wins
#define CHEATS_PATH "/app0/cheats.txt"   // gb5.py writes it
#define CHEATS_SRC_PATH "/app0/cheats_src.txt" // the libretro .cht name gb5.py matched, then its folder (gb, gbc; none = gba): the menu can refresh it
// Each PS5 user has their own folder: game.sav, state1-3.bin (slots), settings.txt (Veda Menu's
// choices, menu.c), cheats_on.txt and the RetroAchievements queue. The rest of the title is shared.
#define USER_DIR "/app0/user"
static char udir[48], sav_path[80], set_path[80], cheats_on_path[80];

static FILE *logfile;
void say(const char *fmt, ...) {  // also used by ra.c
  if (!logfile) return;
  va_list ap;
  va_start(ap, fmt);
  vfprintf(logfile, fmt, ap);
  va_end(ap);
  fputc('\n', logfile);
  fflush(logfile);
}

// The CRT calls this after main returns: exit() would show as a crash, so ask the shell to close us.
void catchReturnFromMain(int status) {
  say("exit %d", status);
  sceSystemServiceLoadExec("exit", NULL);
  for (;;) sceKernelUsleep(100000);
}

// ---------------- video: the 240x160 picture scaled into 1920x1080 as the menu's DISPLAY says ----------------
#define W 1920
#define H 1080
#define VBUFS 3
#define VFRAME 0x1000000u
#define VBLOCKS_X (W / 128)
#define VBLOCKS_Y ((H + 127) / 128)

static int vout = -1, vlast;
static int64_t vflips = 1;
static uint32_t *vframes[VBUFS];
static uint16_t untile[128 * 128];  // memory offset in a 64 KiB tile -> (y << 7 | x)
static int16_t srcx[W], srcy[VBLOCKS_Y * 128];  // screen -> GBA pixel, -1 = border
static uint8_t edgex[W], edgey[VBLOCKS_Y * 128];  // last screen column / row of a GBA pixel: the LCD grid
static uint32_t color[32768], color_dim[32768];   // BGR555 -> VideoOut bytes R,G,B,A (dim: on the grid)
static struct settings st;                       // Veda Menu's choices
static int lang_es;                               // console in Spanish
static int card_x, sun_x;                         // achievement card's / sun meter's left edge
static int sun_frames;                            // the sun meter shows while > 0
static int fbw = 240, fbh = 160;                  // picture size; linked, the grid: 2 players side by side, 3-4 in a 2x2 grid
static int gw = 240, gh = 160;                    // the game's picture: one machine's, or the linked players' grid

static uint32_t rgba(double r, double g, double b) {
  uint32_t R = r > 255 ? 255 : (uint32_t)r, G = g > 255 ? 255 : (uint32_t)g, B = b > 255 ? 255 : (uint32_t)b;
  return 0xff000000u | B << 16 | G << 8 | R;
}

// Picture size (GBA: x6 1440x960 / fill height 1620x1080 / all of 16:9) and colours, from st.
static void layout(void) {
  int k = H / fbh;  // SIZE_PIXEL: the biggest whole scale, x6 for the GBA, x7 for the Game Boy
  int pw = st.size == SIZE_PIXEL ? fbw * k : st.size == SIZE_FILL ? fbw * H / fbh : W, ph = st.size == SIZE_PIXEL ? fbh * k : H;
  if (fbw == gw && fbh == gh && (gw > core->w || gh > core->h)) {  // the players' grid: the biggest whole scale
    k = W / fbw < H / fbh ? W / fbw : H / fbh;  // GBA x4 for 2, x3 for 3-4; Game Boy x6 for 2
    pw = fbw * k, ph = fbh * k;
  }
  int ox = (W - pw) / 2, oy = (H - ph) / 2, rows = VBLOCKS_Y * 128;
  for (int x = 0; x < W; x++) srcx[x] = x >= ox && x < ox + pw ? (x - ox) * fbw / pw : -1;
  for (int y = 0; y < rows; y++) srcy[y] = y >= oy && y < oy + ph ? (y - oy) * fbh / ph : -1;
  for (int x = 0; x < W; x++) edgex[x] = srcx[x] >= 0 && (x + 1 == W || srcx[x + 1] != srcx[x]);
  for (int y = 0; y < rows; y++) edgey[y] = srcy[y] >= 0 && (y + 1 == rows || srcy[y + 1] != srcy[y]);
  card_x = W - CARD_W - 48;  // the toast: top right over the picture, where the PS5 puts its own
  sun_x = ox >= SUN_W + 20 ? (ox - SUN_W) / 2 : 24;  // the meter: the left border, else over the picture
  for (int c = 0; c < 32768; c++) {
    int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    double R, G, B;
    if (st.color && !core->colors) {  // the GBA LCD: dark gamma and bleeding primaries (higan's model)
      double lr = pow(r / 31.0, 4.0), lg = pow(g / 31.0, 4.0), lb = pow(b / 31.0, 4.0), k = 255.0 * 255.0 / 280.0;
      R = pow((50 * lg + 255 * lr) / 255, 1 / 2.2) * k;
      G = pow((30 * lb + 230 * lg + 10 * lr) / 255, 1 / 2.2) * k;
      B = pow((220 * lb + 10 * lg + 50 * lr) / 255, 1 / 2.2) * k;
    } else {
      R = r << 3 | r >> 2, G = g << 3 | g >> 2, B = b << 3 | b >> 2;
    }
    color[c] = rgba(R, G, B);
    color_dim[c] = rgba(R * 0.7, G * 0.7, B * 0.7);
  }
}

// The picture is w x h from now on (the menu and the rewind screen are 240x160 whatever the game is).
static void picture(int w, int h) {
  if (w == fbw && h == fbh) return;
  fbw = w, fbh = h;
  layout();
}

// fb as a 240x160 screen: a smaller picture (Game Boy) centred on black, for the rewind thumbnails.
static const uint16_t *as240(const uint16_t *fb) {
  static uint16_t full[240 * 160];
  if (core->w == 240) return fb;
  int ox = (240 - core->w) / 2, oy = (160 - core->h) / 2;
  for (int y = 0; y < core->h; y++) memcpy(full + (oy + y) * 240 + ox, fb + y * core->w, (size_t)core->w * 2);
  return full;
}

static int video_init(void) {
  int64_t phys = 0;
  void *mem = NULL;
  VideoBuffer bufs[VBUFS];
  VideoAttribute attr;
  int rc;
  for (uint32_t y = 0; y < 128; y++) {
    uint32_t row = ((y << 4) & 0x70u) ^ ((y << 5) & 0xf00u) ^ ((y << 9) & 0x1000u) ^ ((y << 8) & 0x4000u);
    for (uint32_t x = 0; x < 128; x++) {
      uint32_t col = ((x << 2) & 0xcu) ^ ((x << 5) & 0x380u) ^ ((x << 4) & 0x400u) ^ ((x << 6) & 0x800u) ^ ((x << 9) & 0xa000u);
      untile[(row ^ col) >> 2] = (uint16_t)(y << 7 | x);
    }
  }
  layout();
  for (int i = 0; (vout = sceVideoOutOpen(0xff, 0, 0, NULL)) < 0 && i < 80; i++) sceKernelUsleep(100000);
  if (vout < 0) return say("sceVideoOutOpen 0x%x", vout), -1;
  if ((rc = sceKernelAllocateMainDirectMemory(VFRAME * VBUFS, 0x200000, 3, &phys))) return say("AllocateMainDirectMemory 0x%x", rc), -1;
  if ((rc = sceKernelMapDirectMemory(&mem, VFRAME * VBUFS, 0x33, 0, phys, 0x200000))) return say("MapDirectMemory 0x%x", rc), -1;
  memset(mem, 0, VFRAME * VBUFS);
  for (int i = 0; i < VBUFS; i++) {
    vframes[i] = (uint32_t *)((uint8_t *)mem + (size_t)i * VFRAME);
    bufs[i] = (VideoBuffer){vframes[i], NULL, NULL, NULL};
  }
  memset(&attr, 0, sizeof attr);
  sceVideoOutSetFlipRate(vout, 0);
  sceVideoOutSetBufferAttribute2(&attr, 0x8000000022000000ull, 0, W, H, 0, 0, 0);  // RGBA8, tiled
  if ((rc = sceVideoOutRegisterBuffers2(vout, 0, 0, bufs, VBUFS, &attr, 0, NULL))) return say("RegisterBuffers2 0x%x", rc), -1;
  sceVideoOutSubmitFlip(vout, 0, 1, vflips++);
  return 0;
}

// ponytail: one thread writes 1080p in ~2 ms; split it across threads if a profile says so
#define CARD_Y 48  // the achievement toast's top; card_x comes from layout()

// c over px, alpha in c's top byte (the toast and the indicators are translucent)
static inline uint32_t blend(uint32_t px, uint32_t c) {
  uint32_t a = c >> 24;
  if (a == 255) return c;
  if (!a) return px;
  return 0xff000000u | ((((c >> 16 & 255) * a + (px >> 16 & 255) * (255 - a)) / 255) << 16) |
         ((((c >> 8 & 255) * a + (px >> 8 & 255) * (255 - a)) / 255) << 8) | (((c & 255) * a + (px & 255) * (255 - a)) / 255);
}

static void present(const uint16_t *fb) {
  const int target = (vlast + 1) % VBUFS;
  const uint32_t *card = card_frame(), *sun = sun_frames > 0 ? card_sun(st.sun, lang_es) : NULL;
  int hud_h = 0;
  const uint32_t *hud = ra_hud(&hud_h);  // challenges, leaderboard trackers, progress: bottom right
  const int hud_y = H - CARD_Y - hud_h;
  if (sun_frames > 0) sun_frames--;
  for (int b = 0; b < VBLOCKS_X * VBLOCKS_Y; b++) {
    int by = b / VBLOCKS_X * 128, bx = b % VBLOCKS_X * 128;
    uint32_t *out = vframes[target] + (size_t)b * 128 * 128;
    for (int i = 0; i < 128 * 128; i++) {  // write-combined memory: in order, never scattered
      int v = untile[i], y = by + (v >> 7), x = bx + (v & 127), sy = srcy[y], sx = srcx[x];
      uint32_t px = sy >= 0 && sx >= 0 ? (st.lcd && (edgex[x] | edgey[y]) ? color_dim : color)[fb[sy * fbw + sx] & 0x7fff] : 0xff000000u;
      if (sun && x >= sun_x && x < sun_x + SUN_W && y >= CARD_Y && y < CARD_Y + SUN_H) px = sun[(y - CARD_Y) * SUN_W + x - sun_x];
      if (card && x >= card_x && x < card_x + CARD_W && y >= CARD_Y && y < CARD_Y + CARD_H) px = blend(px, card[(y - CARD_Y) * CARD_W + x - card_x]);
      if (hud && x >= card_x && x < card_x + CARD_W && y >= hud_y && y < hud_y + hud_h) px = blend(px, hud[(y - hud_y) * CARD_W + x - card_x]);
      out[i] = px;
    }
  }
  __asm__ volatile("sfence" ::: "memory");
  for (int spins = 0; sceVideoOutIsFlipPending(vout) > 0 && spins < 4; spins++) sceVideoOutWaitVblank(vout);
  sceVideoOutSubmitFlip(vout, target, 1, vflips++);
  vlast = target;
}

// ---------------- audio: 65536 Hz from the GBA -> 48 kHz grains; the main port's ring paces the emulation ----------------
#define GRAIN 256
#define RING 8192  // stereo frames, power of two
#define AHEAD 2400 // ~50 ms queued before the game waits: audio is the clock, so it never drifts
#define MAX_PLAYERS 4
// Outputs: [0] the main port (the TV, or the console's headphones), [1 + p] player p's controller (PADSPK:
// its speaker, or headphones in its jack), open while players are linked. Each has its own ring and thread.
// MULTI > SOUND (st.mp_audio) picks which play what.
static struct aout {
  int16_t ring[RING * 2];
  atomic_uint r, w;
  atomic_int port;  // -1: none
  int mono;  // the port takes mono samples (PADSPK)
  atomic_int mute;  // plays silence but still paces (the main port when only controllers sound)
  int16_t last[2];
  double pos;  // in input frames, relative to `last` at index -1
  int thread;  // its thread runs
} aouts[1 + MAX_PLAYERS];

static void *audio_main(void *arg) {
  struct aout *a = arg;
  int16_t grain[GRAIN * 2] __attribute__((aligned(64)));
  for (;;) {
    int port = atomic_load(&a->port);
    if (port < 0) { sceKernelUsleep(5000); continue; }
    unsigned r = atomic_load(&a->r), avail = atomic_load(&a->w) - r;
    int mute = atomic_load(&a->mute);
    for (unsigned i = 0; i < GRAIN; i++) {
      int have = i < avail && !mute;  // underrun or muted: silence
      int16_t L = have ? a->ring[(r + i) % RING * 2] : 0, R = have ? a->ring[(r + i) % RING * 2 + 1] : 0;
      if (a->mono) grain[i] = (int16_t)((L + R) / 2);
      else grain[i * 2] = L, grain[i * 2 + 1] = R;
    }
    atomic_store(&a->r, r + (avail < GRAIN ? avail : GRAIN));
    if (sceAudioOutOutput(port, grain) < 0) sceKernelUsleep(5000);  // blocks one grain
  }
  return NULL;
}

// Hands `port` to output o (its thread starts the first time); what was queued is dropped.
static void audio_port(int o, int port, int mono) {
  struct aout *a = &aouts[o];
  pthread_t t;
  a->mono = mono;
  atomic_store(&a->r, atomic_load(&a->w));
  a->pos = 0;
  a->last[0] = a->last[1] = 0;
  atomic_store(&a->port, port);
  if (!a->thread) a->thread = pthread_create(&t, NULL, audio_main, a) == 0;
}

static void audio_close(int o) {
  int port = atomic_exchange(&aouts[o].port, -1);
  if (port >= 0) sceAudioOutClose(port);
}

// Player p's controller (output 1 + p): the PADSPK port of their PS5 user, mono. It opens at volume 0, so
// ours is set to 0 dB; the controller's own volume (PS5 settings) still applies.
static void audio_pad_open(int p, int32_t user) {
  if (atomic_load(&aouts[1 + p].port) >= 0) return;
  int port = sceAudioOutOpen(user, 4, 0, GRAIN, 48000, 0), rc = 0;
  int32_t vol[8] = {32768, 32768, 32768, 32768, 32768, 32768, 32768, 32768};
  if (port >= 0 && (rc = sceAudioOutSetVolume(port, 1, vol)) < 0) say("player %d: controller sound volume 0x%x", p + 1, rc);
  say("player %d: controller sound %s (0x%x)", p + 1, port >= 0 ? "on" : "unavailable", port);
  if (port >= 0) audio_port(1 + p, port, 1);
}

static void audio_init(void) {
  for (int o = 0; o <= MAX_PLAYERS; o++) atomic_store(&aouts[o].port, -1);
  int rc = sceAudioOutInit(), port;
  if (rc < 0 && rc != (int)0x8026000e) { say("sceAudioOutInit 0x%x", rc); return; }
  if ((port = sceAudioOutOpen(0xff, 0, 0, GRAIN, 48000, 1)) < 0) { say("sceAudioOutOpen 0x%x", port); return; }
  audio_port(0, port, 0);
}

// Linear resample of n frames into output a; the fractional position carries over.
static void audio_feed(struct aout *a, const int16_t *in, size_t n) {
  if (atomic_load(&a->port) < 0 || !n) return;
  const double step = 65536.0 / 48000.0;
  unsigned w = atomic_load(&a->w);
  for (; a->pos < n - 1; a->pos += step) {
    int i = (int)a->pos;  // i may be -1: interpolate from the previous frame's last sample
    double f = a->pos - i;
    for (int c = 0; c < 2; c++) {
      double x = i < 0 ? a->last[c] : in[i * 2 + c], y = in[(i + 1) * 2 + c];
      a->ring[w % RING * 2 + c] = (int16_t)(x + (y - x) * f);
    }
    if (w - atomic_load(&a->r) < RING - 1) w++;  // full: drop
  }
  atomic_store(&a->w, w);
  a->last[0] = in[(n - 1) * 2];
  a->last[1] = in[(n - 1) * 2 + 1];
  a->pos -= n;
}

// ---------------- pad ----------------
struct pad_sample {  // 120 bytes as the console writes it
  uint32_t buttons;
  uint8_t left_x, left_y, right_x, right_y, l2, r2;
  uint8_t pad_[2];
  float orientation[4];       // quaternion
  float accel[3];             // G, controller axes
  float angular_velocity[3];  // rad/s
  uint8_t touches, touch_res[3];
  uint32_t touch_res2;
  struct { uint16_t x, y; uint8_t id, res[3]; } touch[2];  // 0..1919 across
  int32_t connected;
  uint64_t timestamp_us;
  uint8_t extension[16];
  uint8_t connected_count;
  uint8_t remaining[15];
};
_Static_assert(sizeof(struct pad_sample) == 120, "pad samples are 120 bytes");
enum { PAD_OPTIONS = 0x8, PAD_UP = 0x10, PAD_RIGHT = 0x20, PAD_DOWN = 0x40, PAD_LEFT = 0x80, PAD_L1 = 0x400, PAD_R1 = 0x800,
       PAD_TRIANGLE = 0x1000, PAD_CIRCLE = 0x2000, PAD_CROSS = 0x4000, PAD_SQUARE = 0x8000, PAD_TOUCH_PAD = 0x100000,
       PAD_INTERCEPTED = 0x80000000u };
enum { PAD_L2 = 0x100, PAD_R2 = 0x200, PAD_L3 = 0x2 };  // also from the analog triggers below
enum { GBA_A = 1, GBA_B = 2, GBA_SELECT = 4, GBA_START = 8, GBA_RIGHT = 16, GBA_LEFT = 32, GBA_UP = 64, GBA_DOWN = 128, GBA_R = 256, GBA_L = 512 };
static int pad = -1;

static struct pad_sample last_pad;

// This frame's DualSense buttons (0 while the shell has the pad). L2/R2 count from half-way down.
static uint32_t pad_read(int h, struct pad_sample *ls) {
  static struct pad_sample s[8];
  int n = h < 0 ? 0 : scePadRead(h, s, 8);
  if (n > 0) *ls = s[n - 1];
  if (ls->buttons & PAD_INTERCEPTED) return 0;
  return ls->buttons | (ls->l2 > 127 ? PAD_L2 : 0) | (ls->r2 > 127 ? PAD_R2 : 0);
}

// GBA keys, 1 = pressed. Nintendo layout by position: A right (circle), B bottom (cross).
static uint16_t gba_keys(uint32_t b, const struct pad_sample *ls) {
  uint16_t keys = 0;
  uint32_t a = st.swap_ab ? PAD_CROSS : PAD_CIRCLE, bb = st.swap_ab ? PAD_CIRCLE : PAD_CROSS;  // OPTIONS > A BUTTON
  if (b & (a | PAD_TRIANGLE)) keys |= GBA_A;
  if (b & (bb | PAD_SQUARE)) keys |= GBA_B;
  if (b & PAD_TOUCH_PAD) keys |= GBA_SELECT;
  if (b & PAD_OPTIONS) keys |= GBA_START;
  if (b & PAD_L1) keys |= GBA_L;
  if (b & PAD_R1) keys |= GBA_R;
  if (!b && ls->buttons & PAD_INTERCEPTED) return 0;
  if (b & PAD_RIGHT || ls->left_x > 192) keys |= GBA_RIGHT;
  if (b & PAD_LEFT || ls->left_x < 64) keys |= GBA_LEFT;
  if (b & PAD_UP || ls->left_y < 64) keys |= GBA_UP;
  if (b & PAD_DOWN || ls->left_y > 192) keys |= GBA_DOWN;
  return keys;
}

// ---------------- files ----------------
static uint8_t *slurp(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *d = n > 0 ? malloc((size_t)n) : NULL;
  if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
  fclose(f);
  *len = d ? (size_t)n : 0;
  return d;
}

// Write next to the old save, then rename: a crash mid-write never loses the last good one.
static void save_flush(void *m, const char *sav_path, uint32_t *last_hash) {
  size_t len;
  const uint8_t *s = core->save(m, &len);
  if (!len) return;
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) h = (h ^ s[i]) * 16777619u;
  if (h == *last_hash) return;
  char tmp[88];
  snprintf(tmp, sizeof tmp, "%s.tmp", sav_path);
  FILE *f = fopen(tmp, "wb");
  if (!f) { say("save: cannot write"); return; }
  int ok = fwrite(s, 1, len, f) == len;
  ok &= fclose(f) == 0;
  if (ok && rename(tmp, sav_path) == 0) {
    chmod(sav_path, 0666);  // FTP (another process) must be able to read it
    *last_hash = h;
  } else {
    say("save: write failed");
  }
}

// ---------------- cartridge sensors from the DualSense ----------------
// Scales after mGBA's SDL frontend: gyro 1 rad/s = 52 units around 0x700; tilt 1 m/s^2 = 8 units
// around 0x3A0. OPTIONS > SENS scales them by level / 5 (1 = a fifth, 10 = double).
#define GYRO_UNITS 52.0f
#define TILT_UNITS (8.0f * 9.81f)  // the DualSense reports G
static float tilt_cx, tilt_cy;      // the controller held level (CENTRAR INCLINACION)
static int tilt_centred;

static void recenter(void) {
  tilt_cx = last_pad.accel[0];
  tilt_cy = last_pad.accel[1];
  tilt_centred = 1;
  say("tilt: level at %.2f %.2f", tilt_cx, tilt_cy);
}

static void sensors(void *m, unsigned hw) {
  static const int lux[11] = {0, 5, 11, 18, 27, 42, 62, 84, 109, 139, 183};  // mGBA's solar levels
  static int last_touch = -1;
  if (hw & HW_LIGHT && last_pad.touches && !(last_pad.buttons & PAD_INTERCEPTED)) {
    int level = last_pad.touch[0].x * 11 / 1920;  // finger across the touchpad: dark .. full sun
    level = level < 0 ? 0 : level > 10 ? 10 : level;
    if (level != last_touch || st.sun != level) sun_frames = 120;  // show the meter for 2 s
    if (st.sun != level) { st.sun = level; settings_save(set_path, &st); }
    last_touch = level;
  } else if (!last_pad.touches) {
    last_touch = -1;
  }
  if (hw & HW_TILT && !tilt_centred) recenter();  // first frame: however the player holds it is level
  int axis = st.gyro / 2, sign = st.gyro % 2 ? -1 : 1;
  float gk = st.gyro_sens / 5.0f, tk = st.tilt_sens / 5.0f;
  int gyro = (int)(sign * last_pad.angular_velocity[axis] * GYRO_UNITS * gk);
  int tx = (int)((last_pad.accel[0] - tilt_cx) * TILT_UNITS * tk), ty = (int)((last_pad.accel[1] - tilt_cy) * TILT_UNITS * tk);
  core->hw_input(m, gyro, tx, ty, (uint8_t)lux[st.sun]);
}

static void rumble(int duty) {
  static int last = -1;
  if (pad < 0 || duty == last) return;
  const uint8_t motors[2] = {(uint8_t)duty, (uint8_t)(duty / 2)};  // big motor, a little of the small one
  scePadSetVibration(pad, motors);
  last = duty;
}

// ---------------- cheats from the internet: RA Hub fetches libretro-database's file over HTTPS ----------------
char *ra_hub_get(const char *path, size_t *len);  // ra.c

static void update_cheats(const char *src, const char *sys, int es) {
  char path[512], msg[48];
  size_t o = (size_t)snprintf(path, sizeof path, "/cheats?s=%s&f=", sys[0] ? sys : "gba");
  for (const unsigned char *c = (const unsigned char *)src; *c && o + 4 < sizeof path; c++)  // URL-encode the name
    o += (size_t)((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || strchr("-_.~", *c)
                      ? snprintf(path + o, sizeof path - o, "%c", *c) : snprintf(path + o, sizeof path - o, "%%%02X", *c));
  size_t len;
  char *cht = ra_hub_get(path, &len);
  int n = cht ? cheats_update(cht, len) : -1;
  free(cht);
  if (!cht) snprintf(msg, sizeof msg, "%s", es ? "SIN CONEXION CON RA HUB" : "NO CONNECTION TO RA HUB");
  else if (n < 0) snprintf(msg, sizeof msg, "%s", es ? "NO SE PUDO ACTUALIZAR" : "COULD NOT UPDATE");
  else snprintf(msg, sizeof msg, es ? "CHEATS ACTUALIZADOS: %d" : "CHEATS UPDATED: %d", n);
  menu_status(msg);
  say("cheats update: %s", msg);
}

// ---------------- save states: "GBAS", machine length + bytes (gba_rt), RA progress length + bytes ----------------
static int states_present(void) {
  int mask = 0;
  char path[64];
  struct stat sb;
  for (int s = 1; s <= 3; s++) {
    snprintf(path, sizeof path, "%s/state%d.bin", udir, s);
    if (stat(path, &sb) == 0 && sb.st_size > 12) mask |= 1 << s;
  }
  return mask;
}

static void state_save(void *m, int slot) {
  char path[64], tmp[72];
  size_t mlen = 0, rlen = ra_state_size();
  uint8_t *mb = core->state_save(m, &mlen), *rb = rlen ? malloc(rlen) : NULL;
  if (rb && ra_state_save(rb, rlen)) { free(rb); rb = NULL; }
  if (!rb) rlen = 0;
  snprintf(path, sizeof path, "%s/state%d.bin", udir, slot);
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = mb ? fopen(tmp, "wb") : NULL;
  uint32_t ml = (uint32_t)mlen, rl = (uint32_t)rlen;
  int ok = f && fwrite("GBAS", 1, 4, f) == 4 && fwrite(&ml, 4, 1, f) == 1 && fwrite(mb, 1, mlen, f) == mlen &&
           fwrite(&rl, 4, 1, f) == 1 && (!rlen || fwrite(rb, 1, rlen, f) == rlen);
  if (f) ok &= fclose(f) == 0;
  if (ok && rename(tmp, path) == 0) chmod(path, 0666);  // as game.sav: never half a state under the real name
  say("state %d: %s (%zu + %zu bytes)", slot, ok ? "saved" : "save FAILED", mlen, rlen);
  core->state_free(mb, mlen);
  free(rb);
}

static int state_load(void *m, int slot) {
  char path[64];
  size_t len;
  snprintf(path, sizeof path, "%s/state%d.bin", udir, slot);
  uint8_t *d = slurp(path, &len);
  uint32_t ml = 0, rl = 0;
  int ok = d && len >= 12 && !memcmp(d, "GBAS", 4);
  if (ok) memcpy(&ml, d + 4, 4);
  ok = ok && 8 + (size_t)ml + 4 <= len;
  if (ok) memcpy(&rl, d + 8 + ml, 4);
  ok = ok && 12 + (size_t)ml + rl <= len && core->state_load(m, d + 8, ml) == 0;
  if (ok) ra_state_load(d + 12 + ml, rl);
  say("state %d: %s", slot, ok ? "loaded" : "load FAILED (missing, damaged or from another version)");
  free(d);
  return ok;
}

// The folder of the PS5 user who opened the game. Files still in the title folder (an older GB5, or a .sav
// that gb5.py deploy uploaded) move to whoever opens the game first, and are theirs from then on.
static void user_files(int32_t user) {
  static const char *mine[] = {"game.sav", "settings.txt", "state1.bin", "state2.bin", "state3.bin", "cheats_on.txt", "ra_pending.txt"};
  char from[64], to[80];
  snprintf(udir, sizeof udir, USER_DIR "/%08x", (uint32_t)user);
  mkdir(USER_DIR, 0777);
  mkdir(udir, 0777);
  chmod(USER_DIR, 0777);  // FTP (another process) lists and backs them up
  chmod(udir, 0777);
  for (size_t i = 0; i < sizeof mine / sizeof *mine; i++) {
    snprintf(from, sizeof from, "/app0/%s", mine[i]);
    snprintf(to, sizeof to, "%s/%s", udir, mine[i]);
    if (rename(from, to) == 0) say("%s: now user %08x's", mine[i], (uint32_t)user);
  }
  snprintf(sav_path, sizeof sav_path, "%s/game.sav", udir);
  snprintf(set_path, sizeof set_path, "%s/settings.txt", udir);
  snprintf(cheats_on_path, sizeof cheats_on_path, "%s/cheats_on.txt", udir);
}

// ---------------- PLAYERS 2-4: more GBAs on the link cable, each another PS5 user's controller and save ----------------
static void *ms[MAX_PLAYERS], *link_;  // ms[0] is player 1's machine; link_ is set while np > 1
static int np = 1;                        // players
static int seek, idle, seek_armed = 1;    // frames the game has looked for a cable / not; MULTI may open by itself
static int pads[MAX_PLAYERS] = {-1, -1, -1, -1};  // [0] unused: player 1 is `pad`
static int32_t users[MAX_PLAYERS];
static struct pad_sample last_pads[MAX_PLAYERS];
static char savs[MAX_PLAYERS][112];
static uint32_t hash1, hashes[MAX_PLAYERS];  // save_flush: what each game.sav holds
static uint16_t grid[480 * 320];  // the pictures: side by side (2), or 2x2 (3-4, the 4th black with 3); gw x gh of it

// New players' choices: this game, then the other GB5 titles installed for the same console (/data/homebrew/GB*/
// with core->rom_file), by name.
#define HOMEBREW "/data/homebrew"
#define MAX_GAMES 128
static struct game { char id[16], name[40]; } games[MAX_GAMES];
static const char *game_names[MAX_GAMES];
static int game_count;

// "key": "value" in a param.json, copied (UTF-8 made ASCII for the menu font); "" when missing.
static void json_str(const char *path, const char *key, char *out, size_t n) {
  size_t len;
  char *j = (char *)slurp(path, &len), raw[160], *p;
  out[0] = 0;
  if (!j) return;
  j = realloc(j, len + 1);
  j[len] = 0;
  if ((p = strstr(j, key)) && (p = strchr(p + strlen(key), ':')) && (p = strchr(p, '"'))) {
    size_t k = 0;
    for (p++; *p && *p != '"' && k + 1 < sizeof raw; p++) raw[k++] = *p;
    raw[k] = 0;
    text_ascii(out, n, raw);
  }
  free(j);
}

static int by_name(const void *a, const void *b) { return strcmp(((const struct game *)a)->name, ((const struct game *)b)->name); }

static void find_games(int es) {
  char own[16], path[96];
  struct stat sb;
  json_str("/app0/sce_sys/param.json", "\"titleId\"", own, sizeof own);
  snprintf(games[0].name, sizeof games[0].name, "%s", es ? "ESTE JUEGO" : "THIS GAME");
  game_count = 1;
  DIR *d = opendir(HOMEBREW);
  struct dirent *e;
  while (d && (e = readdir(d)) && game_count < MAX_GAMES) {
    if (strncmp(e->d_name, "GB", 2) || strlen(e->d_name) >= sizeof games[0].id || !strcmp(e->d_name, own)) continue;
    snprintf(path, sizeof path, HOMEBREW "/%s/%s", e->d_name, core->rom_file);  // same console only
    if (stat(path, &sb)) continue;
    struct game *g = &games[game_count++];
    snprintf(g->id, sizeof g->id, "%s", e->d_name);
    snprintf(path, sizeof path, HOMEBREW "/%s/sce_sys/param.json", e->d_name);
    json_str(path, "\"titleName\"", g->name, sizeof g->name);
    if (!g->name[0]) snprintf(g->name, sizeof g->name, "%s", g->id);
  }
  if (d) closedir(d);
  else say("players: cannot list " HOMEBREW ": only this game");
  qsort(games + 1, (size_t)game_count - 1, sizeof *games, by_name);
  for (int i = 0; i < game_count; i++) game_names[i] = games[i].name;
  menu_games(game_names, game_count);
  say("players: %d games to choose from", game_count);
}

// The next player is a signed-in PS5 user not playing yet (turning on another DualSense asks the console who
// uses it). They play games[game] (0 = this one) from their own save in that title's folder, written back there.
// NULL when added, else why not (for the menu).
static const char *player_add(int game, const uint8_t *rom, size_t rom_len, const uint8_t *bios, size_t bios_len, int es) {
  int32_t ids[4] = {-1, -1, -1, -1}, u = -1;
  sceUserServiceGetLoginUserIdList(ids);
  for (int i = 0; i < 4 && u == -1; i++) {
    u = ids[i];
    for (int p = 0; p < np; p++)
      if (u == users[p]) u = -1;
  }
  if (u == -1) return es ? "ENCIENDE OTRO MANDO\nY ELIGE OTRO\nUSUARIO" : "TURN ON ANOTHER\nCONTROLLER AND PICK\nANOTHER USER";
  int pad_n = scePadOpen(u, 0, 0, NULL);
  if (pad_n < 0) {
    say("players: scePadOpen 0x%x", pad_n);
    return es ? "NO SE PUDO ABRIR\nEL OTRO MANDO" : "COULD NOT OPEN\nTHE OTHER CONTROLLER";
  }
  char title[48], dir[72], path[96];
  size_t len, rom_n_len = rom_len;
  const uint8_t *rom_n = rom;
  uint8_t *other = NULL;
  snprintf(title, sizeof title, game ? HOMEBREW "/%s" : "/app0", games[game].id);
  if (game) {
    snprintf(path, sizeof path, "%s/%s", title, core->rom_file);
    if (!(other = slurp(path, &rom_n_len))) {
      scePadClose(pad_n);
      say("players: cannot read %s", path);
      return es ? "NO SE PUDO LEER\nESE JUEGO" : "COULD NOT READ\nTHAT GAME";
    }
    rom_n = other;
  }
  snprintf(dir, sizeof dir, "%s/user", title);  // as user_files() lays it out
  mkdir(dir, 0777);
  chmod(dir, 0777);
  snprintf(dir, sizeof dir, "%s/user/%08x", title, (uint32_t)u);
  mkdir(dir, 0777);
  chmod(dir, 0777);
  // ponytail: a title not opened since per-user saves still has its game.sav at the top: this player starts
  // without it (whoever opens that title first gets it). Open it once alone to sort that out.
  int p = np++;
  snprintf(savs[p], sizeof savs[p], "%s/game.sav", dir);
  // another title boots with its own bios.bin (a Game Boy Color game can't use a Game Boy boot ROM), if any
  size_t own_len = 0;
  uint8_t *own = NULL;
  if (game) {
    snprintf(path, sizeof path, "%s/bios.bin", title);
    own = slurp(path, &own_len);
  }
  ms[p] = game ? core->make(rom_n, rom_n_len, own && (core != &gba_core || own_len == 16384) ? own : NULL, own_len) : core->make(rom_n, rom_n_len, bios, bios_len);
  if (core->colors) core->colors(ms[p], st.color);
  free(other);  // make copied it
  free(own);
  uint8_t *sav = slurp(savs[p], &len);
  if (sav) { core->load_save(ms[p], sav, len); free(sav); }
  pads[p] = pad_n;
  users[p] = u;
  hashes[p] = 0;
  audio_pad_open(p, u);
  say("player %d: user %08x, %s, %s", p + 1, (uint32_t)u, game ? games[game].id : "this game", sav ? "save loaded" : "new save");
  return NULL;
}

// ---------------- online: the link cable to another console, through Veda Hub (netplay.c) ----------------
#define VEDAHUB_NET "127.0.0.1:8046"  // Veda Hub's room bus, on this console
static uint8_t *net_state;            // this player's game as it went online, a save state (netplay.c reads it until it ends)
static size_t net_state_len;

static const char *net_text(const char *why, int es) {  // netplay.c / Veda Hub's reason, for the menu
  static char t[48];
  if (!strncmp(why, "rom:", 4) || !strncmp(why, "bios:", 5)) {
    const char *who = strchr(why, ':') + 1;
    snprintf(t, sizeof t, why[0] == 'r' ? (es ? "FALTA EL JUEGO DE\n%.20s" : "MISSING %.20s'S\nGAME") : (es ? "FALTA LA BIOS DE\n%.20s" : "MISSING %.20s'S\nBIOS"), who);
    return t;
  }
  static const char *const msgs[][3] = {
      {"hub", "VEDA HUB NO ESTA\nCORRIENDO", "VEDA HUB IS NOT\nRUNNING"},
      {"console", "ESTA CONSOLA AUN NO\nJUEGA ONLINE", "NO ONLINE FOR THIS\nCONSOLE YET"},
      {"full", "LA SALA ESTA LLENA", "THE ROOM IS FULL"},
      {"game", "EL OTRO TIENE OTRA\nVERSION DE GB5", "THE OTHER HAS ANOTHER\nGB5 VERSION"},
      {"net", "SE CORTO LA RED", "THE NETWORK FAILED"},
      {"closed", "LA SALA YA NO EXISTE", "THE ROOM IS GONE"},
      {"host", "EL ANFITRION SE FUE", "THE HOST LEFT"},
      {"gone", "EL OTRO JUGADOR\nSE FUE", "THE OTHER PLAYER\nLEFT"},
      {"busy", "VEDA HUB YA ESTA\nEN UNA SALA", "VEDA HUB IS ALREADY\nIN A ROOM"},
  };
  for (size_t i = 0; i < sizeof msgs / sizeof *msgs; i++)
    if (!strcmp(why, msgs[i][0])) return msgs[i][es ? 1 : 2];
  snprintf(t, sizeof t, es ? "ONLINE: %.30s" : "ONLINE: %.30s", why);
  return t;
}

// Online is over: this player's game goes on alone from where it is online (its machine's state, save included,
// written to game.sav at once), unless the consoles' games differed: then from where it went online. The other
// players' games stay theirs, on their consoles.
static void net_finish(void *m, int es) {
  void *mine = np_machine(np_you());
  if (mine && np_desync()) menu_status(es ? "LAS PARTIDAS NO\nCOINCIDIAN: NO SE\nGUARDO NADA" : "THE GAMES DIFFERED:\nNOTHING WAS SAVED");
  else if (mine) {
    size_t len;
    uint8_t *st = core->state_save(mine, &len);
    if (st && core->state_load(m, st, len) == 0) {
      hash1 = 0;  // write it now
      save_flush(m, sav_path, &hash1);
      say("online: the game goes on from the online one (%zu bytes)", len);
    }
    core->state_free(st, len);
  }
  np_leave();
  core->state_free(net_state, net_state_len);
  net_state = NULL;
}

// Goes to `want` players (1..4): the last ones leave (saves written), new ones join with the games the menu
// picked; stops at the first that can't (its reason returned for the menu). The cable is plugged in again.
static const char *players_set(void *m, int32_t user, int want, const uint8_t *rom, size_t rom_len, const uint8_t *bios, size_t bios_len, int es) {
  const char *why = NULL;
  if (link_) core->link_free(link_);
  link_ = NULL;
  ms[0] = m;
  users[0] = user;
  while (np > want) {
    np--;
    audio_close(1 + np);
    save_flush(ms[np], savs[np], &hashes[np]);
    core->free(ms[np]);
    ms[np] = NULL;
    scePadClose(pads[np]);
    pads[np] = -1;
  }
  while (np < want && !(why = player_add(menu_game(np), rom, rom_len, bios, bios_len, es))) {}
  if (np > 1) link_ = core->link_new(ms, (size_t)np);
  if (np > 1) audio_pad_open(0, user);  // player 1's controller, for MULTI > SOUND = PADS ONLY
  else audio_close(1);  // ponytail: a game mid-session sees the cable unplugged and back
  fbw = gw = np > 1 ? 2 * core->w : core->w;
  fbh = gh = np > 2 ? 2 * core->h : core->h;
  if (np == 3)  // the 4th quadrant stays black
    for (int y = core->h; y < gh; y++) memset(grid + y * gw + core->w, 0, (size_t)core->w * 2);
  layout();
  menu_players(np);
  say("players: %d", np);
  return why;
}

int main(void) {
  if ((logfile = fopen(LOG_PATH, "w"))) chmod(LOG_PATH, 0666);
  sceSystemServiceHideSplashScreen();
  size_t rom_len, sav_len;
  uint8_t *rom = slurp(ROM_PATH, &rom_len);
  if (!rom && (rom = slurp(GB_ROM_PATH, &rom_len))) core = &gb_core;
  if (!rom) { say("no %s or %s", ROM_PATH, GB_ROM_PATH); return 1; }
  fbw = gw = core->w, fbh = gh = core->h;
  menu_max_players(core->max_players);
  menu_net(core->net_clock != NULL);
  size_t bios_len = 0;
  uint8_t *bios = slurp(BIOS_PATH, &bios_len);  // rom and bios stay in memory: RESET builds the machine again
  int bios_fits = core == &gba_core ? bios_len == 16384 : bios_len == 256 || bios_len == 2304;  // GB: DMG or CGB boot ROM
  if (bios && !bios_fits) { say("bios.bin is %zu bytes, not a boot ROM for this console: ignored", bios_len); free(bios); bios = NULL; }
  void *m = core->make(rom, rom_len, bios, bios_len);
  say("%s, bios: %s", core->ua, bios ? (bios_len == 256 ? "real (bios.bin, Game Boy)" : bios_len == 2304 ? "real (bios.bin, Game Boy Color)" : "real (bios.bin)")
                                     : core == &gba_core ? "built-in (HLE)" : "SameBoy's (Game Boy Color)");
  int32_t user = 0xff;
  sceUserServiceInitialize(NULL);
  sceUserServiceGetInitialUser(&user);  // who opened the game: their saves, options and achievements
  user_files(user);
  settings_defaults(&st);
  settings_read(DEFAULTS_PATH, &st);
  settings_read(set_path, &st);
  ra_lb_popups(st.lb_popups);
  if (core->colors) core->colors(m, st.color);
  ra_start(m, rom, rom_len, st.hardcore, user, udir);  // async: signs in through RA Hub, notifies when connected
  uint8_t *sav = slurp(sav_path, &sav_len);
  say("cartridge saves to: %s", core->save_kind(m));
  if (sav) { core->load_save(m, sav, sav_len); free(sav); say("save loaded: %zu bytes", sav_len); }
  int lang = -1, es = sceSystemServiceParamGetInt(1, &lang) == 0 && (lang == 3 || lang == 20);  // es-ES, es-419
  lang_es = es;
  unsigned hw = core->hw(m);  // cartridge extras: solar sensor, gyro, rumble, tilt
  cheats_load(CHEATS_PATH, cheats_on_path);
  size_t src_len;
  static char cheat_src[256], cheat_sys[8];  // "Name (USA) (Code Breaker).cht", "gbc"
  uint8_t *src = slurp(CHEATS_SRC_PATH, &src_len);
  size_t k = 0;
  for (; src && k < src_len && k + 1 < sizeof cheat_src && src[k] != '\n' && src[k] != '\r'; k++) cheat_src[k] = (char)src[k];
  while (src && k < src_len && (src[k] == '\n' || src[k] == '\r')) k++;
  for (size_t j = 0; src && k < src_len && j + 1 < sizeof cheat_sys && src[k] >= 'a' && src[k] <= 'z'; k++) cheat_sys[j++] = (char)src[k];
  free(src);  // slurp's buffer has no terminator: copy up to the first line break
  menu_cheats_updatable(cheat_src[0] != 0);
  find_games(es);

  if (scePadInit() >= 0) pad = scePadOpen(user, 0, 0, NULL);
  if (pad >= 0) {
    scePadSetMotionSensorState(pad, 1);  // gyro / tilt carts read the controller's motion
    scePadSetVibrationMode(pad, 2);      // two-motor rumble (not the DualSense haptics mode)
  }
  say("pad %d, cartridge extras 0x%x", pad, hw);
  if (video_init()) return 1;
  audio_init();
  say("running %zu-byte ROM", rom_len);

  static uint16_t paused[240 * 160];  // the frame under the menu
  static int16_t scratch[4096 * 2];
  const uint16_t *fb = NULL;
  uint32_t prev_b = 0;
  int rw_mode = 0, rw_sel = 0, rw_tick = 0;
  for (unsigned frame = 1;;) {
    uint32_t b = pad_read(pad, &last_pad), press = b & ~prev_b;
    prev_b = b;
    // ---- rewind: L3 stops on the timeline; right stick / d-pad scrub; GBA A goes back there, GBA B or L3 cancels
    // online: what arrived; when it ends, this player's save comes back and the menu says why
    int net = np_state();
    if (net != NP_OFF) {
      static int was_playing;
      net = np_poll();
      if (net == NP_ENDED) {
        const char *why = net_text(np_why(), es);
        int differed = np_desync(), played = np_machine(np_you()) != NULL;  // net_finish forgets them
        net_finish(m, es);
        if (played && !differed && !menu_is_open()) {
          // mid-game: like pulling the cable out, the game goes on and finds out itself; a toast says why
          char body[64];
          snprintf(body, sizeof body, "%s%s", why, es ? " (cable desconectado)" : " (cable unplugged)");
          for (char *c = body; *c; c++) if (*c == '\n') *c = ' ';
          card_notice("Online", body);
          seek_armed = 0, seek = 1;  // and MULTI doesn't pop up while the game still looks for the cable
        } else {
          if (!differed) menu_status(why);
          if (!menu_is_open()) menu_open(states_present(), hw, 0);
        }
        fb = core->frame(m, 0);  // the online picture is gone with its machines
        net = NP_OFF;
      } else if (net == NP_PLAY && !was_playing && menu_is_open()) {
        menu_close();  // the game starts on every console
      } else if (net != NP_PLAY && !menu_is_open() && fb) {
        menu_open(states_present(), hw, 0);  // in the room the game waits: online starts from the state it sent
      }
      was_playing = net == NP_PLAY;
    }
    if (!rw_mode && fb && !menu_is_open() && !st.hardcore && np == 1 && net == NP_OFF && press & PAD_L3) {  // no rewind in hardcore, linked or online
      rewind_mark(m, as240(fb));  // "now" is the newest point
      rw_mode = 1;
      rumble(0);
      rw_sel = rw_tick = 0;
      continue;
    }
    if (rw_mode) {
      uint32_t ga = st.swap_ab ? PAD_CROSS : PAD_CIRCLE, gb = st.swap_ab ? PAD_CIRCLE : PAD_CROSS;
      int dx = (int)last_pad.right_x - 128, n = rewind_count();
      if (!n || press & (gb | PAD_L3)) {  // nothing recorded (out of memory?) or cancelled
        rw_mode = 0;
      } else if (press & ga) {
        if (rewind_restore(m, rw_sel) == 0) fb = NULL;  // the framebuffer moved: the next gba_frame gives it
        rw_mode = 0;
      } else {
        // stick: the further over, the faster (every 8, 3 or 1 frames); left = further back
        int every = dx < -110 || dx > 110 ? 1 : dx < -75 || dx > 75 ? 3 : dx < -40 || dx > 40 ? 8 : 0;
        if (every && ++rw_tick % every == 0) rw_sel += dx < 0 ? 1 : -1;
        if (press & PAD_LEFT) rw_sel++;
        if (press & PAD_RIGHT) rw_sel--;
        rw_sel = rw_sel < 0 ? 0 : rw_sel >= n ? n - 1 : rw_sel;
        memcpy(paused, rewind_thumb(rw_sel), sizeof paused);
        rewind_draw(paused, rw_sel, es, st.swap_ab);
        picture(240, 160);
        present(paused);
        continue;
      }
      if (!fb) continue;  // restored: run a frame first
    }
    // A game looking for the link cable for 1 s opens MULTI. Closed without linking, or linked, it opens again
    // only once the game has left multiplayer mode for 3 s (out of the Cable Club, say).
    if (fb && !menu_is_open()) {
      if (np > 1) seek_armed = 0;
      if (np == 1 && net == NP_OFF && core->max_players > 1 && core->link_seeking(m)) idle = 0, seek++;
      else if (++idle >= 180) seek = 0, seek_armed = 1;
      if (seek_armed && seek >= 60) { seek_armed = 0; say("link: the game looks for a cable, MULTI opens"); menu_open(states_present(), hw, 1); rumble(0); }
    }
    if (fb && !menu_is_open() && (b & (PAD_L2 | PAD_R2)) == (PAD_L2 | PAD_R2)) { if (seek) seek_armed = 0; menu_open(states_present(), hw, 0); rumble(0); }
    if (menu_is_open()) {  // paused: the game doesn't run, the menu draws over its last frame
      struct settings before = st;
      int act = menu_input(b, &st);
      if (memcmp(&before, &st, sizeof st)) {
        layout();
        if (core->colors) core->colors(m, st.color);
      }
      if (act != MENU_NONE) settings_save(set_path, &st);
      if (net != NP_OFF && (act == MENU_SAVE_STATE || act == MENU_LOAD_STATE || act == MENU_RESET || act == MENU_PLAYERS)) act = MENU_NONE;  // greyed too
      if (act == MENU_QUIT) {
        if (net != NP_OFF) net_finish(m, es);
        players_set(m, user, 1, rom, rom_len, bios, bios_len, es);
        break;
      }
      if (act == MENU_NET_HOST || act == MENU_NET_JOIN) {  // online from this very moment of the game: its state
        core->state_free(net_state, net_state_len);
        net_state = core->state_save(m, &net_state_len);
        np_setup(HOMEBREW, rom, rom_len, bios, bios_len, net_state, net_state ? net_state_len : 0, ra_user());
        const char *title = NULL, *badge = NULL;
        np_game(ra_game(&title, &badge) ? title : NULL, badge);  // Veda Hub shows the game in the room
        if (act == MENU_NET_HOST ? np_host(VEDAHUB_NET) : np_join(VEDAHUB_NET, menu_net_addr())) menu_status(net_text(np_why(), es));
        else menu_status("");
      }
      if (act == MENU_NET_START) np_start();
      if (act == MENU_NET_LEAVE) {
        net_finish(m, es);
        fb = core->frame(m, 0);  // the online picture is gone with its machines
        net = NP_OFF;
      }
      if (act == MENU_RECENTER) recenter();
      if (act == MENU_UPDATE_CHEATS) update_cheats(cheat_src, cheat_sys, es);
      if (act == MENU_SAVE_STATE) state_save(m, menu_slot());
      if (act == MENU_LOAD_STATE && !st.hardcore && state_load(m, menu_slot())) fb = NULL;  // the framebuffer moved: next gba_frame gives it
      if (act == MENU_PLAYERS) {  // the picture changes, so back to the game unless someone couldn't join
        int was = np;
        const char *why = players_set(m, user, menu_players_wanted(), rom, rom_len, bios, bios_len, es);
        if (why && was == 1 && np > 1) {  // some joined: the menu stays over player 1's picture, now in the grid
          for (int y = 0; y < core->h; y++) memcpy(grid + y * gw, fb + y * core->w, (size_t)core->w * 2);
          fb = grid;
        }
        if (why) menu_status(why);
        else { menu_close(); fb = NULL; continue; }
      }
      if (act == MENU_HARDCORE) ra_set_hardcore(st.hardcore);
      ra_lb_popups(st.lb_popups);
      if (act == MENU_RESET || (act == MENU_HARDCORE && st.hardcore)) {  // hardcore on: from the start, as RA requires
        players_set(m, user, 1, rom, rom_len, bios, bios_len, es);  // the link holds the old machine
        save_flush(m, sav_path, &hash1);
        core->free(m);
        m = core->make(rom, rom_len, bios, bios_len);
        if (core->colors) core->colors(m, st.color);
        if ((sav = slurp(sav_path, &sav_len))) { core->load_save(m, sav, sav_len); free(sav); }
        ra_reset(m);
        fb = NULL;
        say("reset");
        continue;
      }
      if (menu_is_open()) {  // GBA linked: over player 1's picture in the grid, the others still showing; else full screen
        int in_grid = np > 1 && core->w == 240;
        const uint16_t *under = in_grid ? fb : as240(np > 1 ? core->link_fb(link_, 0) : fb);
        for (int y = 0; y < 160; y++) memcpy(paused + y * 240, under + y * (in_grid ? gw : 240), 240 * 2);
        if (!in_grid) picture(240, 160);
        menu_draw(paused, &st, es);
        if (in_grid)  // player 1 is top left in every layout
          for (int y = 0; y < 160; y++) memcpy(grid + y * gw, paused + y * 240, 240 * 2);
        present(in_grid ? grid : paused);
        continue;
      }
    }
    while (atomic_load(&aouts[0].port) >= 0 && atomic_load(&aouts[0].w) - atomic_load(&aouts[0].r) > AHEAD) sceKernelUsleep(1000);
    if (net == NP_PLAY) {  // online: every player's machine runs a frame once everyone's keys for it are in
      static int16_t in[4096 * 2];
      if (!np_step(gba_keys(b, &last_pad))) {
        if (np_waiting() == 2000) card_notice("Online", es ? "Esperando al otro jugador..." : "Waiting for the other player...");
        if (np_waiting() % 16 == 0 && fb) present(fb);  // keep the toast moving
        sceKernelUsleep(1000);
        continue;
      }
      fb = np_fb();
      for (int p = 0; p < np_count(); p++) {  // every machine makes sound; this player's plays
        size_t n = core->audio(np_machine(p), in, sizeof in / sizeof *in) / 2;
        if (p == np_you()) audio_feed(&aouts[0], in, n);
      }
      picture(gw, gh);
      present(fb);
      continue;
    }
    struct timespec t0, t1;
    if (np > 1) clock_gettime(CLOCK_MONOTONIC, &t0);
    // TURBO runs several GBA frames per shown frame; only the last one's sound is played, so the
    // audio clock above keeps the shown frames at normal speed and the game runs st.turbo times faster.
    for (int t = 0; t < st.turbo; t++, frame++) {
      if (!st.hardcore) cheats_apply(m, gba_keys(b, &last_pad));  // no cheats in hardcore
      if (hw) sensors(m, hw);  // ponytail: cartridge sensors and rumble are player 1's only
      if (link_) {
        uint16_t keys[MAX_PLAYERS] = {gba_keys(b, &last_pad)};
        for (int p = 1; p < np; p++) keys[p] = gba_keys(pad_read(pads[p], &last_pads[p]), &last_pads[p]);
        core->link_frame(link_, keys);
        for (int p = 0; p < np; p++)
          for (int y = 0; y < core->h; y++)
            memcpy(grid + (p / 2 * core->h + y) * gw + p % 2 * core->w, core->link_fb(link_, (size_t)p) + y * core->w, (size_t)core->w * 2);
        fb = grid;
      } else {
        fb = core->frame(m, gba_keys(b, &last_pad));
        rewind_record(m, as240(fb));
      }
      ra_frame();  // RetroAchievements: player 1
      if (t + 1 < st.turbo)  // only the last frame's sound plays
        for (int p = 0; p < np; p++) core->audio(p ? ms[p] : m, scratch, sizeof scratch / sizeof *scratch);
      if (frame % 30 == 0) {  // ~0.5 s after the game saves; writes only when it changed
        save_flush(m, sav_path, &hash1);
        for (int p = 1; p < np; p++) save_flush(ms[p], savs[p], &hashes[p]);
      }
    }
    if (np > 1) {  // linked: every machine runs on this thread; log.txt gets the cost about once a second
      static double emu_ms;
      static int emu_n;
      clock_gettime(CLOCK_MONOTONIC, &t1);
      emu_ms += (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
      if (++emu_n == 60) {  // ponytail: one thread for all; a thread per machine if this nears 16.7 ms
        say("players %d, turbo x%d: %.2f ms per frame emulating (of 16.7)", np, st.turbo, emu_ms / 60);
        emu_ms = 0;
        emu_n = 0;
      }
    }
    {  // the sound: TV + CONTROLLERS (player 1 on the main port, the others on theirs), TV ONLY, CONTROLLERS ONLY
      static int16_t in[4096 * 2];
      int pads = np > 1 && st.mp_audio != MP_AUDIO_TV, tv = np == 1 || st.mp_audio != MP_AUDIO_PADS;
      atomic_store(&aouts[0].mute, !tv);  // still fed: it paces the game
      for (int p = 0; p < np; p++) {
        size_t n = core->audio(p ? ms[p] : m, in, sizeof in / sizeof *in) / 2;
        if (!p) audio_feed(&aouts[0], in, n);
        if (pads && (p || !tv)) audio_feed(&aouts[1 + p], in, n);  // unfed: it plays silence
      }
    }
    if (hw & HW_RUMBLE) {  // the share of these frames the cart's motor was on; OPTIONS > RUMBLE can mute it
      int duty = core->hw_rumble(m);
      rumble(st.rumble ? duty : 0);
    }
    picture(gw, gh);
    present(fb);
  }
  rumble(0);
  save_flush(m, sav_path, &hash1);  // QUIT from the menu: the CRT then closes the title (catchReturnFromMain)
  return 0;
}
