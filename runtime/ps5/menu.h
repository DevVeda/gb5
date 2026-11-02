// Veda Menu (L2 + R2): drawn at GBA resolution over the paused game, in the style of Pokémon's
// OPTION screen, with tabs (GAME, MULTI, ACHIEVEMENTS, CHEATS, OPTIONS), for every game (menu.c).
#pragma once
#include <stdint.h>

enum { SIZE_PIXEL, SIZE_FILL, SIZE_STRETCH, SIZE_COUNT };  // integer x6 1440x960 / fill height 1620x1080 / 16:9
enum { MP_AUDIO_TV_PADS, MP_AUDIO_TV, MP_AUDIO_PADS, MP_AUDIO_COUNT };  // with 2+ players: who hears what (main.c)

struct settings {
  int size;   // SIZE_*
  int lcd;    // LCD grid between GBA pixels
  int color;  // GBA screen colours (duller, as the real LCD)
  int turbo;  // 1, 2 or 4 emulated frames per shown frame
  int swap_ab;  // 0: GBA A = Circle, B = Cross (Nintendo positions); 1: A = Cross, B = Circle
  int sun;      // solar sensor carts: sunlight 0..10 (touchpad or OPTIONS)
  int gyro;     // gyro carts: controller axis and sign, 0..5 = X+ X- Y+ Y- Z+ Z-
  int rumble;   // rumble carts: pass the motor to the DualSense
  int gyro_sens, tilt_sens;  // 1..10, 5 = mGBA's scale (x level / 5)
  int hardcore;  // RetroAchievements hardcore: no state loading, rewind or cheats; turning it on resets the game
  int lb_popups;  // RetroAchievements leaderboard notifications + trackers (off by default); RA lets players hide them
  int mp_audio;   // MP_AUDIO_*: player 1 on the TV + the others on their controllers / TV only / controllers only
};

enum { MENU_NONE, MENU_CLOSED, MENU_RESET, MENU_QUIT, MENU_SAVE_STATE, MENU_LOAD_STATE, MENU_RECENTER, MENU_UPDATE_CHEATS, MENU_HARDCORE, MENU_PLAYERS,
       MENU_NET_HOST, MENU_NET_JOIN, MENU_NET_START, MENU_NET_LEAVE };  // MULTI > ONLINE (netplay.h)
// MENU_NET_JOIN: the host's address the player typed.
const char *menu_net_addr(void);
void menu_net(int ok);  // this console's games can go online: MULTI shows ONLINE
// Cartridge extras, as gba_hw(): which sensor rows OPTIONS shows.
enum { HW_CLOCK = 1, HW_LIGHT = 2, HW_GYRO = 4, HW_RUMBLE = 8, HW_TILT = 16 };

// slots_used: bit n set = state slot n (1..3) has a file. multi: opens on MULTI with PLAYERS at 2 (a game
// looking for the link cable).
void menu_open(int slots_used, unsigned hw, int multi);
// The state slot (1..3) for MENU_SAVE_STATE / MENU_LOAD_STATE.
int menu_slot(void);
// The CHEATS tab shows "UPDATE FROM THE INTERNET" when the title knows its libretro cheat file.
void menu_cheats_updatable(int yes);
// How many players are linked now, 1..4 (more than 1: LOAD STATE greys out). MULTI > PLAYERS picks how many
// MENU_PLAYERS (APPLY) asks for: menu_players_wanted().
void menu_players(int n);
void menu_max_players(int n);  // the console's link cable: GBA 4, Game Boy 2
int menu_players_wanted(void);
void menu_close(void);
// The new players' game list: names[0] is this game, the rest other GB5 titles on the console. MULTI has a
// PLAYER n row per new player that opens it (none with only this game). menu_game(p) is the one picked for
// player p+1 (p = 1..3) for MENU_PLAYERS.
void menu_games(const char *const *names, int n);
int menu_game(int p);
// A line at the foot of the tab now showing (the cheat update's result); "" clears it.
void menu_status(const char *msg);
int menu_is_open(void);
// Raw DualSense buttons this frame (pad_sample.buttons). Changes *s; returns MENU_*.
int menu_input(uint32_t buttons, struct settings *s);
// Draws the menu over fb (240x160 BGR555, a copy of the paused frame).
void menu_draw(uint16_t *fb, const struct settings *s, int es);

// Rewind mode: over fb (already the selected moment's screen), the timeline strip and the time.
void rewind_draw(uint16_t *fb, int sel, int es, int swap_ab);

// Options files, "size=2\nlcd=0\n...": settings_defaults() then settings_read() each file in order
// (defaults.txt from gb5.py build, then settings.txt the menu writes); missing keys keep their value.
void settings_defaults(struct settings *s);
void settings_read(const char *path, struct settings *s);
void settings_save(const char *path, const struct settings *s);
