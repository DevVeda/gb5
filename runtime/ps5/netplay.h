// Online link cable through Veda Hub (veda-hub docs/netplay.md, docs/gb5-netplay.md): every console runs every
// player's machine, as the local link cable does, and only the buttons of each frame travel (lockstep with an
// input delay). Shared by the PS5 title and the Mac test build.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { NP_OFF, NP_ROOM, NP_SYNC, NP_PLAY, NP_ENDED };

// titles: the folder holding GB5 title folders (each with core->rom_file and maybe bios.bin), where the other
// players' games and boot ROMs are looked up by MD5: /data/homebrew on the PS5, out/ on the Mac.
// rom, bios (may be NULL) and state are this player's: state is a save state of their game as it is now (core->
// state_save), so it goes on online from that moment, no restart. They must outlive the session.
void np_setup(const char *titles, const uint8_t *rom, size_t rom_len, const uint8_t *bios, size_t bios_len,
              const uint8_t *state, size_t state_len, const char *name);
// What Veda Hub shows about the room: the game's title and RetroAchievements badge id (as RA names the game);
// NULL title = the ROM header's title, no icon.
void np_game(const char *title, const char *badge);
int np_host(const char *hub);                    // hub "ip:port" (Veda Hub on this machine); 0 = asked
int np_join(const char *hub, const char *addr);  // addr: the host's room, "ip[:port]"
void np_start(void);                             // host, in the room with someone: everyone boots
void np_leave(void);
int np_poll(void);  // reads what arrived; returns the state (NP_*)
int np_state(void);
const char *np_room_addr(void);  // host: what the others type to join
int np_you(void);
int np_count(void);              // players in the room / the game
const char *np_name(int p);
const char *np_why(void);        // why it ended (NP_ENDED), or a room error; "" if none
int np_desync(void);             // the consoles' games differ: don't trust (or save) the result
// NP_PLAY: sends keys (GBA bits) for frame now + delay and runs one frame for every machine once all players'
// keys for it are in. 1 = a frame ran (np_fb / the machines' audio are new), 0 = still waiting for someone.
int np_step(uint16_t keys);
int np_waiting(void);            // frames np_step has been waiting in a row
void *np_machine(int p);         // player p's machine (the local one: np_machine(np_you()))
const uint16_t *np_fb(void);     // the local player's picture
