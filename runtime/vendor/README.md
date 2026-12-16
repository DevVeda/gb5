`gba-core` and `armv4t` from https://github.com/DevVeda/gba-recomp (GB5's fork, now the upstream;
the original https://github.com/JRickey/gba-recomp is inactive) at
0ed2666f7dcfcc72d1526cac928d35b0a73dbec4 (MIT OR Apache-2.0, LICENSE-MIT).

Patched for a PS5 title, which forbids TLS: `#![no_std]` + `alloc`, every `std::`
path routed to `src/nostd.rs` (trace env vars read as unset, debug prints compile
away). Two fixes made here are now in the fork's main: MSR writing CPSR's T bit
switches ARM/Thumb as hardware does (`exec_msr`; Pokémon Pinball R&S), and the
cartridge RTC moves data bytes LSB first whatever the command order (`bit_pos`;
Pokémon Ruby/Sapphire/Emerald's "internal battery has run dry").
The fork also has JRickey/gba-recomp#4 (by Dean K Pearce): an ARM STM without writeback stores the
unchanged base when rn is in the list but not the lowest register.
Saves: `runtime/overrides.tsv` (derived from mGBA's override table, MPL-2.0) is
consulted before the ROM's library strings for the save type and the RTC
(`backup::override_for`); SRAM is 32 KB mirrored across its 64 KB window as on the
cartridge (64 KB only for `sram64` rows), and a 512-byte EEPROM saves as 512 bytes,
so game.sav files match other emulators' .sav.
Save states: serde derives on Machine, Cpu, MemMap (+Timer, Dma, VPhase), Apu, Flash,
Eeprom, Rtc and their enums; `#[serde(skip)]` on ROM, BIOS, the decode cache, audio_buf,
the HLE sound engines (mp2k/gax/rdrv, never armed by gba2ps5) and their taps.
Generated C from gba-recomp must come from the same commit: it depends on
the `repr(C)` layout of `Machine`/`Cpu`.
Link cable: `gba-core/src/link.rs` adds SIO multiplayer mode (SIOMULTI0-3, SIOCNT start/busy,
SI/SD/id, SIOMLT_SEND, baud-rate timing, serial IRQ; normal/UART modes stay plain storage) and
`Link`, which runs 2-4 machines in lockstep (512-cycle slices, cut at transfer completion) and
first aligns their video phase. `MemMap::sio` is `#[serde(skip)]`, so the state format is
unchanged. Unit tests in link.rs; the Pokémon end-to-end host test stays local (gitignored).

`sameboy/` is [SameBoy](https://github.com/LIJI32/SameBoy) v1.0.4 (Expat, `sameboy/LICENSE`): `Core/` and
`version.mk` unchanged, built with libretro's source list plus `cheats.c`, without the debugger or rewind (see
`build.sh`). `BootROMs/cgb_boot.bin` is SameBoy's own free CGB boot ROM, assembled from that tag with
RGBDS 1.0.4 (`make bootroms`); `ps5/gb.c` embeds it with `.incbin`.
