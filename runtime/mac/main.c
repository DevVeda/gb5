// GB5 for the Mac: a test build, not shipped. The PS5 title's cores (ps5/gba.c gba-core, ps5/gb.c SameBoy, picked
// by the title's game.gba or game.gb) and its online link cable (ps5/netplay.c through Veda Hub's bus, here the
// vedanet binary) in an SDL2 window, so a Mac can be the other player of a PS5.
//   gb5-mac <title folder, e.g. out/GBCE57075 or out/GBAE03095> [--host | --join ip[:port]] [--hub ip:port] [--sav file] [--name nick]
// Keys: arrows, X = A, Z = B, Enter = Start, Right Shift = Select, A = L, S = R (S starts a hosted room instead). O goes online from this moment of the game
// (hosting with --host, joining with --join); S (host) starts once someone joined; Escape leaves online.
// The hub: --hub, else $VEDAHUB_NET, else 127.0.0.1:8046. Other players' games are looked up in the title
// folder's parent (out/). The save is <title folder>/mac.sav unless --sav.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "netplay.h"

const struct core *core = &gba_core;  // or &gb_core: main picks it by the title's ROM

void say(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  putchar('\n');
  fflush(stdout);
}

static uint8_t *slurp(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  *len = 0;
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *d = n > 0 ? malloc((size_t)n) : NULL;
  if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
  fclose(f);
  if (d) *len = (size_t)n;
  return d;
}

static void save(void *m, const char *path) {
  size_t len;
  const uint8_t *s = core->save(m, &len);
  FILE *f = s && len ? fopen(path, "wb") : NULL;
  if (f) { fwrite(s, 1, len, f); fclose(f); say("save: %s (%zu bytes)", path, len); }
}

static uint16_t keys_now(void) {
  const Uint8 *k = SDL_GetKeyboardState(NULL);
  return (uint16_t)((k[SDL_SCANCODE_X] ? 1 : 0) | (k[SDL_SCANCODE_Z] ? 2 : 0) | (k[SDL_SCANCODE_RSHIFT] ? 4 : 0) | (k[SDL_SCANCODE_RETURN] ? 8 : 0) |
                    (k[SDL_SCANCODE_RIGHT] ? 16 : 0) | (k[SDL_SCANCODE_LEFT] ? 32 : 0) | (k[SDL_SCANCODE_UP] ? 64 : 0) | (k[SDL_SCANCODE_DOWN] ? 128 : 0) |
                    (k[SDL_SCANCODE_S] ? 256 : 0) | (k[SDL_SCANCODE_A] ? 512 : 0));
}

int main(int argc, char **argv) {
  const char *dir = NULL, *join = NULL, *hub = getenv("VEDAHUB_NET"), *sav_path = NULL, *name = "Mac";
  int host = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--host")) host = 1;
    else if (!strcmp(argv[i], "--join") && i + 1 < argc) join = argv[++i];
    else if (!strcmp(argv[i], "--hub") && i + 1 < argc) hub = argv[++i];
    else if (!strcmp(argv[i], "--sav") && i + 1 < argc) sav_path = argv[++i];
    else if (!strcmp(argv[i], "--name") && i + 1 < argc) name = argv[++i];
    else dir = argv[i];
  }
  if (!dir) { fprintf(stderr, "usage: gb5-mac <title folder> [--host | --join ip[:port]] [--hub ip:port] [--sav file] [--name nick]\n"); return 2; }
  if (!hub || !hub[0]) hub = "127.0.0.1:8046";
  char path[512], titles[512], own_sav[512];
  size_t rom_len, bios_len, sav_len;
  snprintf(path, sizeof path, "%s/%s", dir, core->rom_file);
  uint8_t *rom = slurp(path, &rom_len);
  if (!rom) {  // not a GBA title: a Game Boy one?
    core = &gb_core;
    snprintf(path, sizeof path, "%s/%s", dir, core->rom_file);
    rom = slurp(path, &rom_len);
  }
  if (!rom) { fprintf(stderr, "no %s\n", path); return 1; }
  snprintf(path, sizeof path, "%s/bios.bin", dir);
  uint8_t *bios = slurp(path, &bios_len);
  snprintf(own_sav, sizeof own_sav, "%s", sav_path ? sav_path : "");
  if (!sav_path) snprintf(own_sav, sizeof own_sav, "%s/mac.sav", dir);
  uint8_t *sav = slurp(own_sav, &sav_len);
  snprintf(titles, sizeof titles, "%s", dir);
  char *slash = strrchr(titles, '/');
  if (slash && slash[1]) *slash = 0; else snprintf(titles, sizeof titles, ".");

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_Window *win = SDL_CreateWindow("GB5", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, core->w * 4, core->h * 4, SDL_WINDOW_RESIZABLE);
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
  SDL_RenderSetLogicalSize(ren, core->w, core->h);
  SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XBGR1555, SDL_TEXTUREACCESS_STREAMING, core->w, core->h);
  SDL_AudioSpec want = {.freq = 65536, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024}, got;
  SDL_AudioDeviceID audio = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);  // SDL converts to the device's rate
  if (audio) SDL_PauseAudioDevice(audio, 0);

  void *solo = core->make(rom, rom_len, bios, bios_len);
  if (sav) core->load_save(solo, sav, sav_len);
  if (core->colors) core->colors(solo, 1);
  uint8_t *state = NULL;  // the game as it went online
  size_t state_len = 0;
  static int16_t snd[16384];
  const uint16_t *fb = NULL;
  int last = -1, quit = 0;
  if (host || join) {  // online waits for O: first get the game where it should be
    say(host ? "press O in the window to host a room (from that moment of the game)" : "press O in the window to join %s (from that moment of the game)", join);
    SDL_SetWindowTitle(win, host ? "GB5 - O: host a room" : "GB5 - O: join");
  }
  char title[160];
  while (!quit) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) quit = 1, say("window closed");
      if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_S && host && np_state() == NP_ROOM) np_start();
      if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_O && (host || join) && np_state() == NP_OFF) {
        say("O: going online");
        core->state_free(state, state_len);
        state = core->state_save(solo, &state_len);  // online goes on from right here
        np_setup(titles, rom, rom_len, bios, bios_len, state, state_len, name);
        if (host ? np_host(hub) : np_join(hub, join)) say("no Veda Hub (vedanet) at %s", hub);
      }
      if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE && np_state() != NP_OFF) np_leave(), last = -1;
    }
    if (np_state() == NP_OFF) {
      fb = core->frame(solo, keys_now());
      size_t n = core->audio(solo, snd, sizeof snd / sizeof *snd);
      if (audio) SDL_QueueAudio(audio, snd, (Uint32)(n * 2));
    } else {
      int st = np_poll();
      if (st != last) {  // the window title says where the room is
        last = st;
        if (st == NP_ROOM) snprintf(title, sizeof title, "GB5 - room %s%s", np_room_addr(), host ? " (S: start)" : "");
        else if (st == NP_SYNC) snprintf(title, sizeof title, "GB5 - starting...");
        else if (st == NP_PLAY) snprintf(title, sizeof title, "GB5 - online, player %d of %d", np_you() + 1, np_count());
        else snprintf(title, sizeof title, "GB5 - ended: %s", np_why());
        SDL_SetWindowTitle(win, title);
        say("%s", title);
      }
      if (st == NP_ROOM && host && np_count() > 1) {
        static int told;
        if (!told++) say("%s joined: press S to start", np_name(1));
      }
      if (st == NP_PLAY) {
        if (np_step(keys_now())) {
          fb = np_fb();
          for (int p = 0; p < np_count(); p++) {  // every machine's sound is made; only this player's is played
            size_t n = core->audio(np_machine(p), snd, sizeof snd / sizeof *snd);
            if (p == np_you() && audio) SDL_QueueAudio(audio, snd, (Uint32)(n * 2));
          }
          if (np_desync()) SDL_SetWindowTitle(win, "GB5 - DESYNC: the games differ, nothing will be saved");
        } else {
          SDL_Delay(1);
          if (np_waiting() == 3000) say("waiting for the other player...");
          continue;
        }
      }
      if (st == NP_ENDED) {  // this player's game goes on alone from the online one; the others' stay theirs
        void *mine = np_machine(np_you());
        if (mine && !np_desync()) {
          size_t len;
          uint8_t *s = core->state_save(mine, &len);
          if (s && !core->state_load(solo, s, len)) save(solo, own_sav);
          core->state_free(s, len);
        }
        np_leave();
        last = -1;
        SDL_SetWindowTitle(win, "GB5");
        continue;
      }
      if (st != NP_PLAY) SDL_Delay(16);
    }
    if (fb) {
      SDL_UpdateTexture(tex, NULL, fb, core->w * 2);
      SDL_RenderClear(ren);
      SDL_RenderCopy(ren, tex, NULL, NULL);
      SDL_RenderPresent(ren);  // vsync paces it
    }
    while (audio && SDL_GetQueuedAudioSize(audio) > 65536 * 4 / 10) SDL_Delay(1);  // ~100 ms queued at most
  }
  if (np_state() == NP_PLAY && np_machine(np_you()) && !np_desync()) {
    size_t len;
    uint8_t *s = core->state_save(np_machine(np_you()), &len);
    if (s) core->state_load(solo, s, len);
    core->state_free(s, len);
  }
  np_leave();
  save(solo, own_sav);
  SDL_Quit();
  return 0;
}
