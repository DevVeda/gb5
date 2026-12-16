// Online link cable (netplay.h). GB5's own DATA messages over Veda Hub's bus, first byte the kind:
//   'C' host's config: u64 seed, u64 epoch (the RTC's start, UTC seconds), u8 input delay, u8 players,
//       i32 the host's offset from UTC (seconds: the clock GBA cartridges show is local)
//   'I' a player's info: ROM MD5[16], boot ROM MD5[16] (zeros: none, the core's own), u32 state length
//   'S' a piece of that player's machine state (a save state of their game as it is): u32 offset + bytes
//   'K' keys: u32 frame, u16 keys (GBA bits)
//   'H' state check: u32 frame, u32 hash of every machine
//   'X' abort: why, as text
// Integers little endian. Veda Hub's "game" is GB5's netplay version, not a ROM: Red and Blue may meet, and each
// console checks here that it has every player's game (and boot ROM) installed.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "netplay.h"
#include "core.h"
#include "net.h"
#include "rhash/md5.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void say(const char *fmt, ...);

#define NP_GAME "gb5-net-3"  // bump when these messages change: older GB5s then get "game" from the hub
#define MAXP 4
#define RING 256              // frames of keys kept per player (the delay is far smaller)
#define DELAY 2               // ponytail: fixed input delay, LAN; make it a room option once played over the internet
#define CHECK_EVERY 60

static int state = NP_OFF, you, count, host, desync, waiting;
static char names[MAXP][32], why[64], room_addr[64], my_name[32], titles_dir[128];
static const uint8_t *my_rom, *my_bios, *my_state;
static size_t my_rom_len, my_bios_len, my_state_len;

// the game being set up / played
static uint64_t seed, epoch;
static int32_t utc_offset;
static int delay, have_cfg;
struct player {
  int info;                 // 'I' arrived
  uint8_t rom_md5[16], bios_md5[16];
  uint8_t *state;
  uint32_t state_len, state_got;
  uint32_t key_frame[RING];  // which frame keys[] holds, per slot
  uint16_t keys[RING];
};
static struct player pl[MAXP];
static void *ms[MAXP], *link_;
static uint8_t *roms[MAXP], *bioses[MAXP];  // what this console found for each player
static size_t rom_lens[MAXP], bios_lens[MAXP];
static uint32_t frame, sent_upto;  // next frame to run / keys sent for frames < sent_upto
#define CHECKS 8
static uint32_t checks[2][CHECKS][2];  // [0] this console's, [1] the others': (frame + 1, hash) of the last checks

static void check(int theirs, uint32_t f, uint32_t h) {  // compare as soon as both sides have frame f
  uint32_t *mine = checks[theirs][f / CHECK_EVERY % CHECKS], *other = checks[!theirs][f / CHECK_EVERY % CHECKS];
  mine[0] = f + 1, mine[1] = h;
  if (other[0] == f + 1 && other[1] != h && !desync) { desync = 1; say("netplay: DESYNC at frame %u", f); }
}

static void md5(const uint8_t *d, size_t n, uint8_t out[16]) {
  md5_state_t s;
  md5_init(&s);
  md5_append(&s, d, (int)n);
  md5_finish(&s, out);
}

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> 8 * i); }
static void wr64(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> 8 * i); }
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | (uint64_t)rd32(p + 4) << 32; }

static int data(const uint8_t *msg, size_t len) {  // a DATA frame: the hub fills in the player byte
  uint8_t buf[NET_MAX];
  if (len + 1 > sizeof buf) return -1;
  buf[0] = 0;
  memcpy(buf + 1, msg, len);
  return net_send(NET_DATA, buf, len + 1);
}

static void ctrl(const char *json) { net_send(NET_CTRL, json, strlen(json)); }

// "key":"value" or "key":number in a flat JSON object from the hub (it writes them plainly, no escapes we need)
static int jstr(const char *js, const char *key, char *out, size_t n) {
  char k[24];
  snprintf(k, sizeof k, "\"%s\":", key);
  const char *p = strstr(js, k);
  if (!p) return 0;
  p += strlen(k);
  while (*p == ' ') p++;
  size_t i = 0;
  if (*p == '"')
    for (p++; *p && *p != '"' && i + 1 < n; p++) out[i++] = *p;
  else
    for (; *p && *p != ',' && *p != '}' && i + 1 < n; p++) out[i++] = *p;
  out[i] = 0;
  return 1;
}

static void end(const char *reason) {
  if (state == NP_OFF || state == NP_ENDED) return;  // the first reason is the one to show
  snprintf(why, sizeof why, "%s", reason);
  say("netplay: ended (%s)", reason);
  state = NP_ENDED;
}

static void abort_all(const char *reason) {  // tell the others why, then stop
  uint8_t m[64] = {'X'};
  size_t n = strlen(reason) < sizeof m - 2 ? strlen(reason) : sizeof m - 2;
  memcpy(m + 1, reason, n);
  data(m, n + 1);  // the room stays until np_leave: leaving now could close it before the others read why
  end(reason);
}

void np_setup(const char *titles, const uint8_t *rom, size_t rom_len, const uint8_t *bios, size_t bios_len,
              const uint8_t *state_, size_t state_len, const char *name) {
  snprintf(titles_dir, sizeof titles_dir, "%s", titles);
  my_rom = rom, my_rom_len = rom_len, my_bios = bios, my_bios_len = bios_len, my_state = state_, my_state_len = state_len;
  snprintf(my_name, sizeof my_name, "%s", name && name[0] ? name : "GB5");
}

static void reset(void) {
  if (link_) core->link_free(link_);
  link_ = NULL;
  for (int p = 0; p < MAXP; p++) {
    if (ms[p]) core->free(ms[p]);
    free(pl[p].state);
    free(roms[p]), free(bioses[p]);
    ms[p] = NULL, roms[p] = bioses[p] = NULL;
    memset(&pl[p], 0, sizeof pl[p]);
    names[p][0] = 0;
  }
  if (core->net_clock) core->net_clock(0, 0, 0, 0);  // back to the console's clock
  state = NP_OFF, you = count = host = desync = waiting = have_cfg = 0;
  frame = sent_upto = 0;
  why[0] = room_addr[0] = 0;
  memset(checks, 0, sizeof checks);
}

static int room(const char *hub, const char *json) {
  reset();
  if (!core->net_clock) { snprintf(why, sizeof why, "console"); return -1; }  // not deterministic yet (GBA)
  if (net_open(hub)) { snprintf(why, sizeof why, "hub"); say("netplay: no Veda Hub at %s", hub); return -1; }
  ctrl(json);
  state = NP_ROOM;
  return 0;
}

static char game_title[64 * 2 + 1], game_badge[24];  // JSON-escaped title (at most ~60 bytes of UTF-8), badge id

void np_game(const char *title, const char *badge) {
  game_title[0] = game_badge[0] = 0;
  if (!title) return;
  size_t cut = strlen(title), o = 0;
  if (cut > 60)  // ~60 bytes, never half a UTF-8 character: back to the start of the one at the cut
    for (cut = 60; cut && ((unsigned char)title[cut] & 0xC0) == 0x80; cut--) {}
  for (size_t i = 0; i < cut; i++) {
    unsigned char c = (unsigned char)title[i];
    if (c < 0x20) continue;
    if (c == '"' || c == '\\') game_title[o++] = '\\';
    game_title[o++] = (char)c;
  }
  game_title[o] = 0;
  for (size_t i = 0; badge && badge[i] && i + 1 < sizeof game_badge; i++) {
    char c = badge[i];
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) { game_badge[0] = 0; return; }
    game_badge[i] = c, game_badge[i + 1] = 0;
  }
}

// RA didn't name the game: the title in the ROM's header (GB/GBC 0x134, 16 bytes, 11 on colour carts; GBA 0xA0, 12)
static void header_title(void) {
  int gb = !strcmp(core->net_sys, "gb");
  size_t at = gb ? 0x134 : 0xA0, n = gb ? (my_rom_len > 0x143 && (my_rom[0x143] == 0x80 || my_rom[0x143] == 0xC0) ? 11 : 16) : 12, o = 0;
  if (my_rom_len < at + n) return;
  for (size_t i = 0; i < n && my_rom[at + i]; i++)
    game_title[o++] = my_rom[at + i] >= 0x20 && my_rom[at + i] < 0x7F && my_rom[at + i] != '"' && my_rom[at + i] != '\\' ? (char)my_rom[at + i] : ' ';
  while (o && game_title[o - 1] == ' ') o--;
  game_title[o] = 0;
  game_badge[0] = 0;
}

int np_host(const char *hub) {
  char js[512], extra[200] = "";
  if (!game_title[0]) header_title();
  if (game_title[0]) snprintf(extra, sizeof extra, game_badge[0] ? ",\"title\":\"%s\",\"icon\":\"%s\"" : ",\"title\":\"%s\"", game_title, game_badge);
  snprintf(js, sizeof js, "{\"t\":\"host\",\"sys\":\"%s\",\"game\":\"" NP_GAME "\",\"max\":%d,\"name\":\"%s\"%s}", core->net_sys, core->max_players, my_name, extra);
  host = 1;
  int r = room(hub, js);
  host = r == 0;
  return r;
}

int np_join(const char *hub, const char *addr) {
  char js[256];
  snprintf(js, sizeof js, "{\"t\":\"join\",\"addr\":\"%s\",\"sys\":\"%s\",\"game\":\"" NP_GAME "\",\"name\":\"%s\"}", addr, core->net_sys, my_name);
  return room(hub, js);
}

static void send_info(void) {
  uint8_t m[1 + 16 + 16 + 4] = {'I'};
  md5(my_rom, my_rom_len, m + 1);
  if (my_bios) md5(my_bios, my_bios_len, m + 17);
  wr32(m + 33, (uint32_t)my_state_len);
  data(m, sizeof m);
  static uint8_t piece[NET_MAX];
  piece[0] = 'S';
  for (size_t off = 0; off < my_state_len; off += 60000) {
    size_t n = my_state_len - off < 60000 ? my_state_len - off : 60000;
    wr32(piece + 1, (uint32_t)off);
    memcpy(piece + 5, my_state + off, n);
    data(piece, 5 + n);
  }
}

static void got_config(const uint8_t *m) {
  seed = rd64(m), epoch = rd64(m + 8), delay = m[16], count = m[17], utc_offset = (int32_t)rd32(m + 18);
  if (count < 2 || count > core->max_players || you >= count) { abort_all("players"); return; }
  have_cfg = 1;
  state = NP_SYNC;
  say("netplay: %d players, delay %d, seed %llx", count, delay, (unsigned long long)seed);
  send_info();
  // this console's own entry, as the others will get it
  struct player *me = &pl[you];
  md5(my_rom, my_rom_len, me->rom_md5);
  if (my_bios) md5(my_bios, my_bios_len, me->bios_md5);
  me->state_len = me->state_got = (uint32_t)my_state_len;
  if (my_state_len && (me->state = malloc(my_state_len))) memcpy(me->state, my_state, my_state_len);
  me->info = 1;
}

void np_start(void) {
  if (state != NP_ROOM || !host || count < 2) return;
  uint8_t m[1 + 22] = {'C'};
  time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  wr64(m + 1, (uint64_t)now * 2654435761u ^ (uint64_t)clock());  // any seed: everyone uses the host's
  wr64(m + 9, (uint64_t)now);  // the RTC starts at the host's wall clock, then counts frames
  m[17] = DELAY;
  m[18] = (uint8_t)count;
  wr32(m + 19, (uint32_t)(int32_t)local.tm_gmtoff);
  data(m, sizeof m);
  got_config(m + 1);
}

// A title folder's file whose MD5 is md5 (a ROM, or bios.bin), read whole; NULL if none has it.
static uint8_t *find(const uint8_t want[16], const char *file, size_t *len) {
  char path[300];
  DIR *d = opendir(titles_dir);
  struct dirent *e;
  uint8_t *found = NULL;
  while (d && !found && (e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    snprintf(path, sizeof path, "%s/%s/%s", titles_dir, e->d_name, file);
    FILE *f = fopen(path, "rb");
    if (!f) continue;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 && n <= 32 << 20 ? malloc((size_t)n) : NULL, h[16];
    if (b && fread(b, 1, (size_t)n, f) == (size_t)n && (md5(b, (size_t)n, h), !memcmp(h, want, 16))) found = b, *len = (size_t)n;
    else free(b);
    fclose(f);
  }
  if (d) closedir(d);
  return found;
}

static const uint8_t zero16[16];

// Every player's info and state are in: find their games, build the machines in player order, plug them in.
static void boot(void) {
  for (int p = 0; p < count; p++) {
    if (!pl[p].info || pl[p].state_got < pl[p].state_len) return;  // not yet
  }
  for (int p = 0; p < count; p++) {
    if (p == you) {
      roms[p] = malloc(my_rom_len), rom_lens[p] = my_rom_len;
      if (roms[p]) memcpy(roms[p], my_rom, my_rom_len);
      if (my_bios && (bioses[p] = malloc(my_bios_len))) memcpy(bioses[p], my_bios, my_bios_len), bios_lens[p] = my_bios_len;
    } else {
      roms[p] = find(pl[p].rom_md5, core->rom_file, &rom_lens[p]);
      if (memcmp(pl[p].bios_md5, zero16, 16)) bioses[p] = find(pl[p].bios_md5, "bios.bin", &bios_lens[p]);
    }
    char who[48];
    snprintf(who, sizeof who, "%s", names[p][0] ? names[p] : "?");
    if (!roms[p]) { snprintf(why, sizeof why, "rom:%s", who); abort_all(why); return; }
    if (memcmp(pl[p].bios_md5, zero16, 16) && !bioses[p]) { snprintf(why, sizeof why, "bios:%s", who); abort_all(why); return; }
  }
  core->net_clock(1, seed, epoch, utc_offset);  // before the machines: their RAM fill and RTC come from it
  for (int p = 0; p < count; p++) {
    ms[p] = core->make(roms[p], rom_lens[p], bioses[p], bios_lens[p]);
    if (!ms[p]) { abort_all("memory"); return; }
    // each player's game goes on from where it was: their machine's state, the same bytes on every console
    if (pl[p].state_len && core->state_load(ms[p], pl[p].state, pl[p].state_len)) { abort_all("state"); return; }
  }
  link_ = core->link_new(ms, (size_t)count);
  if (!link_) { abort_all("link"); return; }
  frame = 0, sent_upto = (uint32_t)delay;  // frames below the delay run with no keys, on every console
  state = NP_PLAY;
  say("netplay: playing, you are player %d of %d", you + 1, count);
}

static void got_data(int from, const uint8_t *m, size_t n) {
  if (from < 0 || from >= MAXP || !n) return;
  struct player *p = &pl[from];
  switch (m[0]) {
    case 'C': if (n >= 23 && from == 0 && !have_cfg) got_config(m + 1); break;
    case 'I':
      if (n < 37 || p->info) break;
      memcpy(p->rom_md5, m + 1, 16), memcpy(p->bios_md5, m + 17, 16);
      p->state_len = rd32(m + 33);
      if (p->state_len > (8u << 20) || (p->state_len && !(p->state = calloc(1, p->state_len)))) { abort_all("state"); break; }
      p->info = 1;
      break;
    case 'S': {
      uint32_t off = n >= 5 ? rd32(m + 1) : 0, len = n >= 5 ? (uint32_t)(n - 5) : 0;
      if (!p->info || off > p->state_len || len > p->state_len - off) break;
      memcpy(p->state + off, m + 5, len);
      p->state_got += len;
      break;
    }
    case 'K':
      if (n >= 7) {
        uint32_t f = rd32(m + 1);
        p->key_frame[f % RING] = f, p->keys[f % RING] = (uint16_t)(m[5] | m[6] << 8);
      }
      break;
    case 'H':
      if (n >= 9) check(1, rd32(m + 1), rd32(m + 5));  // ponytail: one slot for every other player; fine for 2
      break;
    case 'X': {
      char r[64];
      say("netplay: player %d aborts", from + 1);
      snprintf(r, sizeof r, "%.*s", (int)(n - 1 < sizeof r - 1 ? n - 1 : sizeof r - 1), (const char *)m + 1);
      end(r);
      break;
    }
  }
}

int np_poll(void) {
  if (state == NP_OFF || state == NP_ENDED) return state;
  const uint8_t *d;
  size_t n;
  int t;
  while ((t = net_recv(&d, &n)) > 0) {
    if (t == NET_DATA && n >= 1) { got_data(d[0], d + 1, n - 1); continue; }
    if (t != NET_CTRL) continue;
    char js[512], k[16], v[64];
    snprintf(js, sizeof js, "%.*s", (int)(n < sizeof js - 1 ? n : sizeof js - 1), (const char *)d);
    if (!jstr(js, "t", k, sizeof k)) continue;
    if (!strcmp(k, "room") || !strcmp(k, "joined")) {
      if (jstr(js, "you", v, sizeof v)) you = atoi(v) < 0 || atoi(v) >= MAXP ? 0 : atoi(v);
      if (jstr(js, "addr", v, sizeof v)) snprintf(room_addr, sizeof room_addr, "%s", v);
      snprintf(names[you], sizeof names[you], "%s", my_name);
      if (count < you + 1) count = you + 1;
      say("netplay: in the room as player %d %s", you + 1, room_addr);
    } else if (!strcmp(k, "peer") && jstr(js, "player", v, sizeof v)) {
      int p = atoi(v);
      if (p >= 0 && p < MAXP) {
        jstr(js, "name", names[p], sizeof names[p]);
        if (count < p + 1) count = p + 1;
      }
    } else if (!strcmp(k, "gone")) {
      end("gone");  // ponytail: anyone leaving ends it; a room could wait for someone else
    } else if (!strcmp(k, "closed") || !strcmp(k, "error")) {
      jstr(js, "why", v, sizeof v);
      end(v[0] ? v : k);
    }
    if (state == NP_OFF || state == NP_ENDED) return state;
  }
  if (t < 0 && state != NP_ENDED) end("net");
  if (state == NP_SYNC) boot();
  return state;
}

static uint32_t state_hash(void) {
  uint32_t h = 2166136261u;
  for (int p = 0; p < count; p++) {
    size_t len;
    uint8_t *s = core->state_save(ms[p], &len);
    for (size_t i = 0; s && i < len; i++) h = (h ^ s[i]) * 16777619u;
    core->state_free(s, len);
  }
  return h;
}

int np_step(uint16_t keys) {
  if (state != NP_PLAY) return 0;
  if (sent_upto <= frame + (uint32_t)delay) {  // this console's keys for frame + delay, once
    uint32_t f = frame + (uint32_t)delay;
    uint8_t m[7] = {'K'};
    wr32(m + 1, f);
    m[5] = (uint8_t)keys, m[6] = (uint8_t)(keys >> 8);
    data(m, sizeof m);
    pl[you].key_frame[f % RING] = f, pl[you].keys[f % RING] = keys;
    sent_upto = f + 1;
  }
  uint16_t k[MAXP] = {0};
  for (int p = 0; p < count; p++) {
    if (frame < (uint32_t)delay) continue;  // the first frames: nobody's keys
    if (pl[p].key_frame[frame % RING] != frame) { waiting++; return 0; }
    k[p] = pl[p].keys[frame % RING];
  }
  core->link_frame(link_, k);
  waiting = 0;
  if (frame % CHECK_EVERY == CHECK_EVERY - 1) {  // everyone hashes the same frames: compare
    uint32_t h = state_hash();
    check(0, frame, h);
    uint8_t m[9] = {'H'};
    wr32(m + 1, frame), wr32(m + 5, h);
    data(m, sizeof m);
  }
  frame++;
  return 1;
}

void np_leave(void) {
  if (net_up()) ctrl("{\"t\":\"leave\"}");
  net_close();
  reset();
}

int np_state(void) { return state; }
const char *np_room_addr(void) { return room_addr; }
int np_you(void) { return you; }
int np_count(void) { return count; }
const char *np_name(int p) { return p >= 0 && p < MAXP ? names[p] : ""; }
const char *np_why(void) { return why; }
int np_desync(void) { return desync; }
int np_waiting(void) { return waiting; }
void *np_machine(int p) { return p >= 0 && p < count ? ms[p] : NULL; }
const uint16_t *np_fb(void) { return link_ ? core->link_fb(link_, (size_t)you) : NULL; }
