// AudioOut: the core's 65536 Hz stereo resampled into 48 kHz grains, on the TV and, with players linked, on each
// player's controller. Declarations as PS5_VulkanTemplate's ps5/src/platform.c (MIT) drives them.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio.h"
#include <pthread.h>
#include <stdatomic.h>

void say(const char *fmt, ...);
int sceKernelUsleep(uint32_t microseconds);
int sceAudioOutInit(void);
int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
int sceAudioOutOutput(int32_t port, const void *samples);
int sceAudioOutClose(int32_t port);
int sceAudioOutSetVolume(int32_t port, int32_t channels, int32_t *vol);  // bit n = channel n; 32768 = 0 dB

// ---------------- audio: 65536 Hz from the GBA -> 48 kHz grains; the main port's ring paces the emulation ----------------
#define GRAIN 256
#define RING 8192  // stereo frames, power of two
#define AHEAD 2400 // ~50 ms queued before the game waits: audio is the clock, so it never drifts
// Outputs: [0] the main port (the TV, or the console's headphones), [1 + p] player p's controller (PADSPK:
// its speaker, or headphones in its jack), open while players are linked. Each has its own ring and thread.
// MULTI > SOUND (st.mp_audio) picks which play what.
struct aout {
  int16_t ring[RING * 2];
  atomic_uint r, w;
  atomic_int port;  // -1: none
  int mono;  // the port takes mono samples (PADSPK)
  atomic_int mute;  // plays silence but still paces (the main port when only controllers sound)
  int16_t last[2];
  double pos;  // in input frames, relative to `last` at index -1
  int thread;  // its thread runs
};
static struct aout aouts[1 + MAX_PLAYERS];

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

void audio_close(int o) {
  int port = atomic_exchange(&aouts[o].port, -1);
  if (port >= 0) sceAudioOutClose(port);
}

// Player p's controller (output 1 + p): the PADSPK port of their PS5 user, mono. It opens at volume 0, so
// ours is set to 0 dB; the controller's own volume (PS5 settings) still applies.
void audio_pad_open(int p, int32_t user) {
  if (atomic_load(&aouts[1 + p].port) >= 0) return;
  int port = sceAudioOutOpen(user, 4, 0, GRAIN, 48000, 0), rc = 0;
  int32_t vol[8] = {32768, 32768, 32768, 32768, 32768, 32768, 32768, 32768};
  if (port >= 0 && (rc = sceAudioOutSetVolume(port, 1, vol)) < 0) say("player %d: controller sound volume 0x%x", p + 1, rc);
  say("player %d: controller sound %s (0x%x)", p + 1, port >= 0 ? "on" : "unavailable", port);
  if (port >= 0) audio_port(1 + p, port, 1);
}

void audio_init(void) {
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

void audio_play(int o, const int16_t *in, size_t n) { audio_feed(&aouts[o], in, n); }
void audio_mute(int o, int mute) { atomic_store(&aouts[o].mute, mute); }

// Audio is the clock: wait while the main port has enough queued (it never drifts).
void audio_wait(void) {
  while (atomic_load(&aouts[0].port) >= 0 && atomic_load(&aouts[0].w) - atomic_load(&aouts[0].r) > AHEAD) sceKernelUsleep(1000);
}

