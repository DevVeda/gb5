// VideoOut: the game's picture (or the 240x160 menu) scaled into 1920x1080 as OPTIONS > SIZE says, with the LCD
// grid and colours, the achievement toast, the sun meter and RetroAchievements' indicators drawn over it.
// After an earlier port of ours (itself after PSXS5's ps5_video.c, GPL-3.0-or-later).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "video.h"
#include "card.h"
#include "core.h"
#include "ra.h"
#include <math.h>
#include <string.h>

void say(const char *fmt, ...);
int sceKernelUsleep(uint32_t microseconds);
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
static const struct settings *s;                 // Veda Menu's choices (main.c's)
static int lang_es;                               // console in Spanish
static int card_x, sun_x;                         // achievement card's / sun meter's left edge
static int sun_frames;                            // the sun meter shows while > 0
static int fbw = 240, fbh = 160;                  // picture size; linked, the grid: 2 players side by side, 3-4 in a 2x2 grid
int gw = 240, gh = 160;                           // the game's picture: one machine's, or the linked players' grid

static uint32_t rgba(double r, double g, double b) {
  uint32_t R = r > 255 ? 255 : (uint32_t)r, G = g > 255 ? 255 : (uint32_t)g, B = b > 255 ? 255 : (uint32_t)b;
  return 0xff000000u | B << 16 | G << 8 | R;
}

// Picture size (GBA: x6 1440x960 / fill height 1620x1080 / all of 16:9) and colours, from s->
void video_layout(void) {
  int k = H / fbh;  // SIZE_PIXEL: the biggest whole scale, x6 for the GBA, x7 for the Game Boy
  int pw = s->size == SIZE_PIXEL ? fbw * k : s->size == SIZE_FILL ? fbw * H / fbh : W, ph = s->size == SIZE_PIXEL ? fbh * k : H;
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
    if (s->color && !core->colors) {  // the GBA LCD: dark gamma and bleeding primaries (higan's model)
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
void video_size(int w, int h) {
  if (w == fbw && h == fbh) return;
  fbw = w, fbh = h;
  video_layout();
}

// fb as a 240x160 screen: a smaller picture (Game Boy) centred on black, for the rewind thumbnails.
const uint16_t *video_as240(const uint16_t *fb) {
  static uint16_t full[240 * 160];
  if (core->w == 240) return fb;
  int ox = (240 - core->w) / 2, oy = (160 - core->h) / 2;
  for (int y = 0; y < core->h; y++) memcpy(full + (oy + y) * 240 + ox, fb + y * core->w, (size_t)core->w * 2);
  return full;
}

int video_init(void) {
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
  video_layout();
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
#define CARD_Y 48  // the achievement toast's top; card_x comes from video_layout()

// c over px, alpha in c's top byte (the toast and the indicators are translucent)
static inline uint32_t blend(uint32_t px, uint32_t c) {
  uint32_t a = c >> 24;
  if (a == 255) return c;
  if (!a) return px;
  return 0xff000000u | ((((c >> 16 & 255) * a + (px >> 16 & 255) * (255 - a)) / 255) << 16) |
         ((((c >> 8 & 255) * a + (px >> 8 & 255) * (255 - a)) / 255) << 8) | (((c & 255) * a + (px & 255) * (255 - a)) / 255);
}

void video_present(const uint16_t *fb) {
  const int target = (vlast + 1) % VBUFS;
  const uint32_t *card = card_frame(), *sun = sun_frames > 0 ? card_sun(s->sun, lang_es) : NULL;
  int hud_h = 0;
  const uint32_t *hud = ra_hud(&hud_h);  // challenges, leaderboard trackers, progress: bottom right
  const int hud_y = H - CARD_Y - hud_h;
  if (sun_frames > 0) sun_frames--;
  for (int b = 0; b < VBLOCKS_X * VBLOCKS_Y; b++) {
    int by = b / VBLOCKS_X * 128, bx = b % VBLOCKS_X * 128;
    uint32_t *out = vframes[target] + (size_t)b * 128 * 128;
    for (int i = 0; i < 128 * 128; i++) {  // write-combined memory: in order, never scattered
      int v = untile[i], y = by + (v >> 7), x = bx + (v & 127), sy = srcy[y], sx = srcx[x];
      uint32_t px = sy >= 0 && sx >= 0 ? (s->lcd && (edgex[x] | edgey[y]) ? color_dim : color)[fb[sy * fbw + sx] & 0x7fff] : 0xff000000u;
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

void video_setup(const struct settings *settings, int es) { s = settings, lang_es = es; }
void video_sun(void) { sun_frames = 120; }  // the sun meter shows for 2 s

// The game's picture from now on: one machine's (core->w x core->h) or the linked players' grid.
void video_grid(int w, int h) {
  fbw = gw = w, fbh = gh = h;
  video_layout();
}

