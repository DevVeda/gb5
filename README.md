# GB5

<p align="center"><img src="assets/logo.svg" width="128" alt="GB5 logo"></p>

<p align="center"><a href="https://ko-fi.com/DevVeda"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi"></a></p>

[English version](#english) · [Versión en español](#espanol)

<a id="english"></a>

## English

Turns a Game Boy Advance, Game Boy or Game Boy Color ROM into a **native PS5 title** (jailbroken console),
with its own icon, background and name on the home screen. GBA games run on the core of
[gba-recomp](https://github.com/DevVeda/gba-recomp) (`gba-core`); Game Boy and Game Boy Color games on
[SameBoy](https://github.com/LIJI32/SameBoy), as on a Game Boy Color (original Game Boy games get its colour
palettes, or run on a real Game Boy with its boot ROM). They come with the features below:

- **RetroAchievements** through [RA Hub](#ra-en): a notice when it connects, a PS5-trophy-style toast
  for each unlock and the achievement list in the menu.
- **Veda Menu** (previously GB5 Menu) on **L2 + R2**: tabs for save states, link-cable multiplayer, achievements, cheats and options.
- **Rewind** on **L3**: the last 2 minutes, with thumbnails.
- **Cheats** from [libretro-database](https://github.com/libretro/libretro-database): CodeBreaker for GBA,
  GameShark and Game Genie for Game Boy / Game Boy Color; both updatable from the console itself.
- **Cartridge hardware** on the DualSense: gyro (turn the controller), tilt, rumble and the solar
  sensor (the touchpad).
- **Artwork** from [SteamGridDB](https://www.steamgriddb.com), or your own.
- Optional **real BIOS** (yours): the GBA boot intro. For Game Boy, put `bios/gbc_bios.bin` (2304 bytes) and/or
  `bios/gb_bios.bin` (256 bytes): colour games boot with the GBC one, original Game Boy games with the Game Boy one
  (and then run on a Game Boy: green with LCD colours on, grey off). Without them, SameBoy's free GBC intro.
- Cartridge saves in every format (SRAM, Flash 64/128 KB, EEPROM) and the real-time clock (RTC).

Use it from the terminal (`gb5.py`) or from a local web page that previews the PS5 home screen.

> **Legal:** only use ROMs and BIOS you dumped yourself. None of that goes in this repository.

### Quick start (no compiling)

1. Download the zip for your system from [Releases](../../releases/latest) and unzip it.
2. Open `gb5` (`gb5.exe` on Windows): the web UI opens in your browser. Everything it makes (`out/`, `cheatdb/`) stays next to it.
   - macOS: the first time, right-click → Open (the app isn't signed). If it still refuses:
     `xattr -d com.apple.quarantine gb5`.
   - Windows: SmartScreen may warn; "More info" → "Run anyway".
3. Optional, in the **Settings** tab: your SteamGridDB API key (for artwork search) and your GBA BIOS
   (for the boot intro).

The same file works in a terminal: `./gb5 build ROM --sgdb`, `./gb5 deploy out/<ID> --host <PS5 IP>`…
The requirements below are only for building GB5 yourself.

### Requirements

**Mac, Linux or Windows with WSL 2** (Ubuntu commands in brackets):

| What | For |
|---|---|
| Python 3.10+ | `gb5.py` (standard library only) |
| A C compiler: Xcode Command Line Tools (`xcode-select --install`) [`sudo apt install build-essential`] | building `mksys` (icon and backgrounds) |
| Rust (`brew install rustup` [[rustup.rs](https://rustup.rs)], then `rustup default stable` and `rustup target add x86_64-unknown-freebsd`) | the core |
| Docker with the `ps5title` image (Arch amd64 + clang 18); on WSL, Docker Desktop with WSL integration | linking and signing `eboot.bin` |
| [PS5_Vulkan + PS5_VulkanTemplate](https://github.com/mihawk-99/PS5_Vulkan), built (default `~/ps5gpu`) | the title's CRT, platform layer, `ps5-native-tool` and `libc.prx` |
| [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) + LLVM 18 (`brew install llvm@18` [`sudo apt install llvm-18 clang-18 lld-18`]) | the payload that registers titles |
| A SteamGridDB API key, saved in the web UI's **Settings** tab (`settings.json`, not versioned) | artwork search on SteamGridDB (optional) |

**WSL:** keep the project inside WSL (`~/gb5`, not `/mnt/c/...`: much faster), and open the web UI
from Windows at `http://localhost:8080`.

**PS5**, jailbroken: kstuff, **ShadowMountPlus 1.7beta9 or newer** (older versions only accept
`PPSA`/`CUSA`/`FAKE`/`LAPY` IDs), elfldr (port 9021) and an FTP server (port 2121).
Optional: [RA Hub](https://github.com/DevVeda/rahub) for achievements ([how it's used](#ra-en)).

### Setup

```bash
./setup.sh                        # Python 3.10+ and a C compiler: enough to build games (eboot.bin and register.elf come prebuilt)
./setup.sh --runtime              # also Rust + FreeBSD target and LLVM 18; checks Docker, PS5_Vulkan and ps5-payload-sdk

runtime/build.sh                  # eboot.bin (runtime/dist/), after every runtime change
make -C tools                     # register.elf
```

`setup.sh` uses Homebrew, apt, dnf or pacman and can be run again at any time. The Docker image,
PS5_Vulkan and ps5-payload-sdk can't be installed from it: it says which ones are missing.

`runtime/build.sh` reads `PS5GPU` (where PS5_Vulkan and PS5_VulkanTemplate live) and `IMAGE` (the Docker
image) when the defaults don't fit; also from `runtime/local.env` (local, not versioned), e.g.
`PS5GPU=/path/to/ps5gpu`.

Optional: your BIOS at `bios/gba_bios.bin` (16 KB). Every game gets it.

### Usage

#### Terminal

```bash
# build: name, icon and background from SteamGridDB, cheats, the BIOS if it's in bios/
python3 gb5.py build "roms/Pokemon - Emerald Version (USA, Europe).zip" --sgdb

# upload to the PS5 and register it on the home screen (only what changed goes up)
python3 gb5.py deploy out/GBAE05350 --host YOUR-PS5-IP

# remove it from the home screen (--delete also deletes its folder, ROM and save included)
python3 gb5.py uninstall GBAE05350 --host YOUR-PS5-IP --delete

# after a runtime change (runtime/build.sh): bring it to every game installed on that PS5
python3 gb5.py update-all --host YOUR-PS5-IP
```

`update-all` only touches the games in `out/` that are installed on the console, uploads only what
changed and skips (and reports) the ones that are open.

`build` options:

| Option | |
|---|---|
| `--sgdb` | name, icon and background from SteamGridDB (whatever you pass by hand wins) |
| `--name`, `--icon`, `--hero`, `--launch` | your own name and images (any format; centre-cropped) |
| `--music` | a ready `snd0.at9` (48 kHz, 2 MiB max; there's no free ATRAC9 encoder) |
| `--size pixel\|fill\|16:9` | picture size to start with |
| `--a-button cross\|circle` | which button is the GBA's A: ✕ (`cross`) or ○ (`circle`) |
| `--lcd`, `--gba-colors` (`--no-lcd`…) | LCD grid / GBA screen colours |
| `--hardcore`, `--lb-popups` (`--no-hardcore`…) | RetroAchievements hardcore mode / leaderboard alerts and trackers on screen (both off by default) |
| `--mp-audio` | sound with 2+ players: `tv_pads` (player 1 on the TV, the others on their controllers; default), `tv` (player 1 only), `pads` (each on their own controller) |
| `--save` | import a `.sav` (mGBA, VBA, cartridge). **After deploying, the first PS5 profile to open the game gets it, replacing its own** |
| `--bios` | your BIOS; `--bios none` to leave it out |
| `--title-id` | force the ID |

Takes `.gba` and `.zip` (as No-Intro sets come). While building it tells you the game's save type, the
cheats it gets and the extra hardware it uses.

Left out, those four come from the web UI's **Settings** tab (else `16:9`, A on ✕, both off). They are only the starting point
(`defaults.txt` in the title). Whatever you change in the game (Veda Menu → Options) goes to
`settings.txt` and always wins, even if you build and deploy again.

#### Web

```bash
python3 gb5.py serve   # http://127.0.0.1:8080
```

Pick the ROM, artwork (yours or SteamGridDB's), music and save; see how it will
look on the PS5 home screen and which cheats it gets; then **Create and download .zip** (the title folder, to copy
yourself) or upload it straight to the console. The
**Update all games on the PS5** button does what `update-all` does. The **Settings** tab holds the
Veda Menu options every game starts with, the GBA BIOS (saved as `bios/gba_bios.bin`), the Game Boy /
Game Boy Color boot ROMs (`bios/gb_bios.bin`, `bios/gbc_bios.bin`) and your SteamGridDB API key.

#### The title ID

A PS5 wants 4 letters + 5 digits. It's `GBA` + the region letter of the cartridge's game code, with the
rest of the code and the revision in the digits: Pokémon Emerald USA (`BPEE`) is `GBAE05350`. It's
unique per game and version, so building again replaces the same icon. Codes with digits (Boktai
`U3IE`) go to the 88000–99999 range; no code (homebrew): `GBAX` + a number taken from the ROM.
Game Boy cartridges have no game code: `GBC` + `J` (Japan) or `E` (elsewhere) + a number taken from the ROM.

### In the game

| Controller | GBA |
|---|---|
| ✕ / △ | A |
| ○ / □ | B |
| L1 / R1 | L / R |
| Options | Start |
| Touchpad (click) | Select |
| D-pad / left stick | D-pad |

**Options** can switch it to A = ○, B = ✕ (Nintendo's positions).

**L2 + R2** opens the **Veda Menu**: the game pauses and the menu fills the screen, in the style of Pokémon's
options. **L1 / R1** change tabs, **✕** picks, **○** closes; reopened, each tab's cursor is where you left it.
The header says whether RetroAchievements runs in hardcore or casual.

- **Game**: Resume; Save / Load state 1–3 (left/right changes the slot); Turbo ×1 / ×2 / ×4; Reset; Quit
- **Multi**: **Players** 1–4: each extra player turns on another DualSense and picks another PS5 user. A
  **Player N** row per new player opens the list of games: this one or any other GB5 title on the console
  (Ruby with Emerald, say), played from their own save in that title. **Apply** joins them by the link
  cable (trades, battles, races): 2 players side by side, 3-4 in a 2×2 grid. Load state and rewind are off
  while linked. Back with **1** and Apply. When a game looks for the cable for a second (the Cable Club,
  say), the menu opens here by itself with 2 players picked; closed, it waits until the game stops looking.
  Single-pak play (one cartridge for everyone) doesn't open it: every player needs their own game.
  Game Boy / Game Boy Color: 2 players (Red with Blue, Gold with Crystal…), any GB5 Game Boy title on the console.
  **Online** (with [Veda Hub](https://github.com/DevVeda/rahub) running on every console; GBA 2-4 players, Game Boy 2):
  **Online: host a room** shows the room's address; on the other console, **Online: join** and type that IP. The host
  picks **Start**. Each console needs the other player's game installed as a GB5 title (and the same boot ROM).
  Nothing restarts: each game goes on online from where it was, and back alone from where it got online; each console
  keeps only its own player's game. No states, rewind, turbo,
  cheats or hardcore online (RetroAchievements counts it as softcore).
  **Sound** picks who hears what: **TV + pads** (player 1 on the TV, every other player their own game on
  their controller's speaker, or headphones in its jack), **TV only** (player 1), or **Pads only** (each
  player on their controller; the TV stays free for music the PS5 plays in the background). Headphones in
  any controller take the console's main sound too (PS5 Settings > Sound > Audio Output > Output to
  Headphones), so with headphones use **Pads only**
- **Cheevos**: the RetroAchievements list with progress
- **Cheats**: turn them on and off one by one (all start off). **Update from the internet** fetches the
  game's latest file from libretro-database through RA Hub, without the computer, and keeps the ones you had on.
- In long lists (Cheevos, Cheats): **←/→** jump 10 rows; **△** opens a keyboard to search them by name
  (✕ types, □ deletes, △ clears, ○ back to the filtered list).
- **Options**: size (16:9, fill height, integer: every GBA pixel exactly 6×6, every Game Boy one 7×7), LCD grid, LCD colours (GBA or GBC screen),
  A button ✕/○, hardcore, leaderboard alerts, and only in the games that have them: rumble on/off,
  sunlight, gyro axis and sensitivity, tilt sensitivity and levelling

#### Cartridge hardware

| Game (examples) | On the GBA | On the DualSense |
|---|---|---|
| Boktai | solar sensor | slide a finger across the touchpad (left dark, right full sun); or Options → Sun |
| WarioWare: Twisted! | gyro | turn the controller like a steering wheel; axis and sensitivity in Options |
| Yoshi Topsy-Turvy | tilt | tilt the controller; how you hold it at start is "level" (Options → Level tilt here) |
| Drill Dozer, WarioWare: Twisted! | rumble motor | the controller's rumble (Options → Rumble) |
| Pokémon Pinball (GBC), Perfect Dark | rumble cartridge (MBC5) | the controller's rumble (Options → Rumble) |
| Kirby Tilt 'n' Tumble | tilt (MBC7) | tilt the controller, as with Yoshi |

Which cartridge has what comes from `runtime/overrides.tsv` (mGBA's table).

**L3** opens rewind: the right stick scrubs the last 2 minutes (the further over, the faster; the
D-pad, a second at a time). The GBA's A goes back to that point; B or L3 cancels.

With the real BIOS, **Select + Start** during the intro hides the Nintendo logo (and A, B or the D-pad
make a sound): the original easter egg.

<a id="ra-en"></a>

### RetroAchievements

With [RA Hub](https://github.com/DevVeda/rahub) running on the PS5 and signed in:

- The game takes the session from `127.0.0.1:8045/session`.
- All its RetroAchievements calls go through `/dorequest`, since the title has no TLS of its own.
- Badges come from `/badge` and cheat updates from `/cheats`.
- An unlock shows a toast like the PS5's trophy one (badge + name), top right. RetroAchievements notices
  (connected, offline, hardcore, leaderboards) use the same toast with a gold "RA" tile.
- Bottom right, while they apply: measured progress (`3/10`, a few seconds) and active challenges.
  Leaderboards on screen (trackers bottom right; started, failed, submitted, your rank as toasts top right)
  are off by default (some run the whole game); turn them on in Settings or Veda Menu → Options.
  Leaderboards run and submit either way.
- **Offline:** a game that was started online once also starts without a connection. Unlocks and
  leaderboard entries RetroAchievements hasn't confirmed are kept in `ra_pending.txt` and sent when the
  connection returns, in that session or the next one.

**Hardcore mode** (Settings, or Veda Menu → Options): no state loading, rewind or cheats; turning it on in a
game resets it, turning it off is always allowed. The game says which mode it started in. GB5 identifies
itself as `GB5/<version> (PS5) gba-core/<version> rcheevos/<version>` (RA Hub passes it on). Until RetroAchievements approves
GB5 its server shows "Unknown Emulator" and only casual (softcore) unlocks count.
Achievements depend on the ROM's MD5: use clean (No-Intro) dumps.

### What's in each title

`/data/homebrew/<ID>/` on the console (`/app0` for the game):

| File | |
|---|---|
| `eboot.bin`, `sce_module/libc.prx` | the runtime |
| `game.gba` | the ROM |
| `sce_sys/` | `param.json`, `icon0.png`, `pic0.dds` / `pic1.dds` (4K BC7 backgrounds), `snd0.at9` |
| `bios.bin`, `cheats.txt`, `cheats_src.txt` | optional (the BIOS; the cheats and the libretro file they come from) |
| `defaults.txt` | the options it was built with |
| `log.txt` | what happened: detected save type, BIOS, RetroAchievements, states |
| `user/<PS5 user>/` | **each PS5 profile's own:** `game.sav` (cartridge save), `state1-3.bin`, `settings.txt` (options changed in the game), `cheats_on.txt`, and RetroAchievements' `ra_pending.txt` (unlocks not yet confirmed) and `ra_*_<user>.json` (for offline starts) |

Every PS5 profile has its own saves, options and RetroAchievements account (signed in to RA Hub from that
profile). A `game.sav` in the title folder itself (an older GB5, or `--save`) goes to the first profile
that opens the game.

### Layout

```
gb5.py           CLI + the web page's server (standard library only)
setup.sh             installs the prerequisites
web/index.html       the web page
mksys.c              icon0.png and BC7 DDS backgrounds
runtime/
  build.sh           builds (Rust on this machine) and links + signs (Docker) eboot.bin
  src/lib.rs         gba_rt: C API over gba-core (frames, audio, saves, states, RAM)
  ps5/core.h, gb.c   the machine behind the frontend: gba_rt, or SameBoy for Game Boy / Game Boy Color
  ps5/main.c         video (VideoOut), audio (AudioOut), controller, main loop
  ps5/menu.c         Veda Menu and the rewind screen
  ps5/ra.c, card.c   RetroAchievements, the unlock toast and the sun meter
  ps5/cheats.c       CodeBreaker engine
  ps5/rewind.c       rewind history
  overrides.tsv      save type / hardware per game (from mGBA)
  vendor/            gba-core and armv4t (patched, see vendor/README.md), SameBoy, rcheevos, stb
tools/register.c     payload that registers/uninstalls titles in ShadowMountPlus
```

### Known limits

- The game runs on `gba-core`'s **interpreter**, not on gba-recomp's recompiled code (yet). It's more
  than fast enough.
- No e-Reader.
- Home-screen music: only with a ready `.at9`.
- Cheats: plain CodeBreaker only. Encrypted GameShark/Action Replay ones aren't listed.
- Save states belong to a runtime version: after some updates, old ones are refused (the cartridge
  save is never touched).

What's pending is in `TODO.md` (local, not versioned).

### Troubleshooting

- **It's not on the home screen:** look at `/data/shadowmount/debug.log`.
  `game info unavailable` means ShadowMountPlus is too old.
- **The game doesn't start or acts up:** `/data/homebrew/<ID>/log.txt`.
- **`is in use` on deploy:** the game is open on the PS5; close it.
- **The icon doesn't change:** `deploy` reinstalls only when the artwork changed, because the home
  screen caches it.

### Privacy and cost

- GB5 has no servers, telemetry or accounts. What leaves your machine (SteamGridDB, GitHub, your PS5,
  RetroAchievements through RA Hub) is listed in [PRIVACY.md](PRIVACY.md).
- Everything in GB5 is free. Ko-fi donations are welcome but unlock nothing.

### Thanks

GB5 stands on these projects. Thank you to their authors:

- [gba-recomp](https://github.com/JRickey/gba-recomp) by JRickey: `gba-core` and `armv4t`, the emulation core (GB5 uses its fork, [DevVeda/gba-recomp](https://github.com/DevVeda/gba-recomp)).
- [SameBoy](https://github.com/LIJI32/SameBoy) by Lior Halphon: the Game Boy / Game Boy Color core and its free boot ROM.
- [RGBDS](https://github.com/gbdev/rgbds): assembles SameBoy's boot ROM.
- [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan): the title's CRT, platform layer and `libc.prx`.
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) and [elfldr](https://github.com/john-tornblom/ps5-payload-elfldr): payloads on the console.
- [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) by drakmor: puts the titles on the home screen.
- [RetroAchievements](https://retroachievements.org) and [rcheevos](https://github.com/RetroAchievements/rcheevos).
- [mGBA](https://github.com/mgba-emu/mgba): the save type / cartridge hardware table and reference behaviour.
- [libretro-database](https://github.com/libretro/libretro-database): the cheats.
- [SteamGridDB](https://www.steamgriddb.com): the artwork.
- [stb](https://github.com/nothings/stb), [bc7enc](https://github.com/richgel999/bc7enc) and [PyInstaller](https://github.com/pyinstaller/pyinstaller).
- [SDL](https://www.libsdl.org): the Mac test build (`runtime/mac`), for online play against a PS5.

### Licences

- **GB5 is free software under the GPL-3.0-or-later** ([`LICENSE`](LICENSE)): the CLI, the web UI, the tools
  and the runtime. Use it, study it, change it, fork it and share it; changed versions you distribute must
  stay open under the same licence. Third-party parts keep their own licences, listed below.
- The runtime has to be GPL anyway: it links [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)'s
  CRT and platform layer. `sce_module/libc.prx` is GPL-3.0-or-later too, generated from that repo's source
  (see its [`runtime/README.md`](https://github.com/mihawk-99/PS5_Vulkan/blob/main/runtime/README.md)).
- [`gba-core` and `armv4t`](https://github.com/DevVeda/gba-recomp) (the emulation core, patched): MIT / Apache-2.0.
- [SameBoy](https://github.com/LIJI32/SameBoy) (`runtime/vendor/sameboy`: its core and the assembled CGB boot ROM): Expat (MIT).
- [rcheevos](https://github.com/RetroAchievements/rcheevos): MIT.
- [stb](https://github.com/nothings/stb): public domain / MIT.
- [bc7enc](https://github.com/richgel999/bc7enc): MIT / Unlicense.
- `runtime/overrides.tsv` derives from [mGBA](https://github.com/mgba-emu/mgba)'s table: MPL-2.0.
- Cheats are downloaded from [libretro-database](https://github.com/libretro/libretro-database)
  (CC-BY-SA-4.0) when you build; GB5 ships none.
- The release zips bundle Python and [PyInstaller](https://github.com/pyinstaller/pyinstaller)'s
  bootloader (GPL-2.0-or-later with an exception that allows distributing it inside other programs).

### AI disclosure

AI was used creating this piece of software, use at own discretion.

<a id="espanol"></a>

## Español

Convierte un ROM de Game Boy Advance, Game Boy o Game Boy Color en un **título nativo de PS5** (con
jailbreak), con su icono, su fondo y su nombre en el menú de inicio. Los juegos de GBA corren con el núcleo de
[gba-recomp](https://github.com/DevVeda/gba-recomp) (`gba-core`); los de Game Boy y Game Boy Color con
[SameBoy](https://github.com/LIJI32/SameBoy), como en una Game Boy Color (los de Game Boy original reciben sus
paletas de color, o corren en una Game Boy de verdad con su boot ROM). Traen lo de abajo:

- **RetroAchievements** a través de [RA Hub](#ra-es): aviso al conectar, aviso de logro
  como el de trofeos de la PS5 y lista de logros en el menú.
- **Veda Menu** con **L2 + R2**: pestañas de estados de guardado, multijugador por cable link, logros, cheats y opciones.
- **Rebobinado** con **L3**: los últimos 2 minutos, con miniaturas.
- **Cheats** de [libretro-database](https://github.com/libretro/libretro-database): CodeBreaker en GBA,
  GameShark y Game Genie en Game Boy / Game Boy Color; actualizables desde la propia consola.
- **Hardware de cartucho** con el DualSense: giroscopio (girar el mando), inclinación, vibración y
  sensor solar (el touchpad).
- **Arte** de [SteamGridDB](https://www.steamgriddb.com), o el tuyo.
- **BIOS real** opcional (la tuya): intro de GBA al arrancar. Para Game Boy, pon `bios/gbc_bios.bin` (2304 bytes)
  y/o `bios/gb_bios.bin` (256 bytes): los juegos en color arrancan con la de GBC, los de Game Boy original con la
  de Game Boy (y corren en una Game Boy: verde con colores LCD, gris sin ellos). Sin ellas, la intro libre de SameBoy.
- Guardado de cartucho en todos los formatos (SRAM, Flash 64/128 KB, EEPROM) y reloj (RTC).

Se usa desde la terminal (`gb5.py`) o desde una web local con vista previa del menú de la PS5.

> **Legal:** usa solo ROMs y BIOS que hayas volcado tú. Nada de eso va en este repositorio.

### Inicio rápido (sin compilar)

1. Baja el zip de tu sistema en [Releases](../../releases/latest) y descomprímelo.
2. Abre `gb5` (`gb5.exe` en Windows): la web se abre en tu navegador. Todo lo que crea (`out/`, `cheatdb/`) queda junto al programa.
   - macOS: la primera vez, clic derecho → Abrir (la app no está firmada). Si aun así no abre:
     `xattr -d com.apple.quarantine gb5`.
   - Windows: SmartScreen puede avisar; "Más información" → "Ejecutar de todas formas".
3. Opcional, en la pestaña **Ajustes**: tu API key de SteamGridDB (para buscar arte) y tu BIOS de GBA
   (para la intro al arrancar).

El mismo archivo sirve en terminal: `./gb5 build ROM --sgdb`, `./gb5 deploy out/<ID> --host <IP de la PS5>`…
Los requisitos de abajo son solo para compilar GB5 tú mismo.

### Requisitos

**Mac, Linux o Windows con WSL 2** (entre corchetes, los comandos de Ubuntu):

| Qué | Para qué |
|---|---|
| Python 3.10+ | `gb5.py` (solo librería estándar) |
| Un compilador de C: Xcode Command Line Tools (`xcode-select --install`) [`sudo apt install build-essential`] | compilar `mksys` (icono y fondos) |
| Rust (`brew install rustup` [[rustup.rs](https://rustup.rs)], luego `rustup default stable` y `rustup target add x86_64-unknown-freebsd`) | el núcleo |
| Docker con la imagen `ps5title` (Arch amd64 + clang 18); en WSL, Docker Desktop con la integración de WSL | enlazar y firmar el `eboot.bin` |
| [PS5_Vulkan + PS5_VulkanTemplate](https://github.com/mihawk-99/PS5_Vulkan) ya compilados (por defecto en `~/ps5gpu`) | CRT, platform layer, `ps5-native-tool` y `libc.prx` del título |
| [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) + LLVM 18 (`brew install llvm@18` [`sudo apt install llvm-18 clang-18 lld-18`]) | el payload que registra los títulos |
| Una API key de SteamGridDB, guardada en la pestaña **Ajustes** de la web (`settings.json`, no se versiona) | buscar arte en SteamGridDB (opcional) |

**WSL:** deja el proyecto dentro de WSL (`~/gb5`, no en `/mnt/c/...`: es mucho más rápido) y abre la
web desde Windows en `http://localhost:8080`.

**PS5** con jailbreak: kstuff, **ShadowMountPlus 1.7beta9 o más nuevo** (las versiones anteriores solo
aceptan IDs `PPSA`/`CUSA`/`FAKE`/`LAPY`), elfldr (puerto 9021) y un servidor FTP (puerto 2121).
Opcional: [RA Hub](https://github.com/DevVeda/rahub) para los logros ([cómo se usa](#ra-es)).

### Instalación

```bash
./setup.sh                        # Python 3.10+ y un compilador de C: basta para crear juegos (eboot.bin y register.elf vienen hechos)
./setup.sh --runtime              # además Rust + target FreeBSD y LLVM 18; comprueba Docker, PS5_Vulkan y ps5-payload-sdk

runtime/build.sh                  # el eboot.bin (runtime/dist/), tras cada cambio del runtime
make -C tools                     # register.elf
```

`setup.sh` usa Homebrew, apt, dnf o pacman y se puede repetir cuando quieras. La imagen de Docker,
PS5_Vulkan y ps5-payload-sdk no se pueden instalar desde él: avisa de cuáles faltan.

`runtime/build.sh` lee `PS5GPU` (dónde están PS5_Vulkan y PS5_VulkanTemplate) e `IMAGE` (la imagen de
Docker) si no usas los valores por defecto; también desde `runtime/local.env` (local, no se versiona),
por ejemplo `PS5GPU=/ruta/a/ps5gpu`.

Opcional: tu BIOS en `bios/gba_bios.bin` (16 KB). Se incluye sola en cada juego.

### Uso

#### Terminal

```bash
# construir: nombre, icono y fondo de SteamGridDB, cheats, BIOS si está en bios/
python3 gb5.py build "roms/Pokemon - Emerald Version (USA, Europe).zip" --sgdb

# subir a la PS5 y registrarlo en el menú (solo sube lo que cambió)
python3 gb5.py deploy out/GBAE05350 --host IP-DE-TU-PS5

# quitarlo del menú (--delete borra también la carpeta, con ROM y partida)
python3 gb5.py uninstall GBAE05350 --host IP-DE-TU-PS5 --delete

# tras cambiar el runtime (runtime/build.sh): llevarlo a todos los juegos instalados en esa PS5
python3 gb5.py update-all --host IP-DE-TU-PS5
```

`update-all` solo toca los juegos de `out/` que están instalados en la consola, sube solo lo que cambió
y salta (avisando) los que estén abiertos.

Opciones de `build`:

| Opción | |
|---|---|
| `--sgdb` | nombre, icono y fondo de SteamGridDB (lo que pases a mano tiene prioridad) |
| `--name`, `--icon`, `--hero`, `--launch` | nombre e imágenes propias (cualquier formato; se recortan al centro) |
| `--music` | `snd0.at9` ya codificado (48 kHz, máx. 2 MiB; no hay encoder ATRAC9 libre) |
| `--size pixel\|fill\|16:9` | tamaño de la imagen al empezar |
| `--a-button cross\|circle` | qué botón es la A de la GBA: ✕ (`cross`) u ○ (`circle`) |
| `--lcd`, `--gba-colors` (`--no-lcd`…) | filtro LCD / colores de la pantalla de GBA |
| `--hardcore`, `--lb-popups` (`--no-hardcore`…) | modo hardcore de RetroAchievements / avisos y marcadores de clasificaciones en pantalla (ambos apagados por defecto) |
| `--mp-audio` | sonido con 2+ jugadores: `tv_pads` (jugador 1 en la TV, los demás en su mando; por defecto), `tv` (solo el jugador 1), `pads` (cada uno en su mando) |
| `--save` | importar un `.sav` (mGBA, VBA, cartucho). **Tras desplegar, se lo queda el primer perfil de la PS5 que abra el juego, reemplazando el suyo** |
| `--bios` | tu BIOS; `--bios none` para no incluirla |
| `--title-id` | forzar el ID |

Acepta `.gba` y `.zip` (como vienen los sets No-Intro). Al construir dice qué tipo de guardado tiene el
juego, qué cheats lleva y qué hardware extra usa.

Si no las pasas, esas cuatro salen de la pestaña **Ajustes** de la web (si no, `16:9`, A en ✕, ambos apagados). Son solo el punto de partida
(`defaults.txt` en el título). Lo que cambies en el juego (Veda Menu → Opciones) se guarda en
`settings.txt` y siempre gana, aunque vuelvas a construir y desplegar.

#### Web

```bash
python3 gb5.py serve   # http://127.0.0.1:8080
```

Eliges ROM, arte (tuyo o de SteamGridDB), música y partida; ves cómo quedará
en el menú de la PS5 y la lista de cheats; y luego **Crear y descargar .zip** (la carpeta del título,
para copiarla tú) o la subes directo a la consola. El botón **Actualizar todos
los juegos en la PS5** hace lo mismo que `update-all`. La pestaña **Ajustes** guarda las opciones del Veda Menu
con las que empieza cada juego, la BIOS de GBA (se guarda como `bios/gba_bios.bin`), las de Game Boy /
Game Boy Color (`bios/gb_bios.bin`, `bios/gbc_bios.bin`) y tu API key de SteamGridDB.

#### El ID del título

Una PS5 exige 4 letras + 5 números. Se usa `GBA` + la región del código del cartucho y, en los números,
el resto del código y la revisión: Pokémon Emerald USA (`BPEE`) es `GBAE05350`. Es único por juego y
versión, así que reconstruir reemplaza el mismo icono. Los códigos con dígitos (Boktai `U3IE`) van al
rango 88000–99999; sin código (homebrew): `GBAX` + un número sacado del ROM. Los cartuchos de Game Boy no
tienen código: `GBC` + `J` (Japón) o `E` (resto) + un número sacado del ROM.

### En el juego

| Mando | GBA |
|---|---|
| ✕ / △ | A |
| ○ / □ | B |
| L1 / R1 | L / R |
| Options | Start |
| Touchpad (clic) | Select |
| Cruceta / stick izquierdo | cruceta |

En **Opciones** se puede cambiar a A = ○, B = ✕ (las posiciones de Nintendo).

**L2 + R2** abre el **Veda Menu**: el juego se pausa y el menú ocupa la pantalla, al estilo de las opciones
de Pokémon. **L1 / R1** cambian de pestaña, **✕** elige, **○** cierra; al reabrirlo, el cursor de cada pestaña
sigue donde lo dejaste. La cabecera dice si RetroAchievements va en hardcore o casual.

- **Partida**: Continuar; Guardar / Cargar estado 1–3 (izquierda/derecha cambia la ranura); Turbo ×1 / ×2 / ×4;
  Reiniciar; Salir
- **Multi**: **Jugadores** 1–4: cada jugador extra enciende otro DualSense y elige otro usuario de la PS5. Una
  fila **Jugador N** por cada jugador nuevo abre la lista de juegos: este u otro título de GB5 de la consola
  (Ruby con Emerald, por ejemplo), con su propia partida de ese título. **Aplicar** los une por el cable link
  (intercambios, combates, carreras): 2 jugadores lado a lado, 3-4 en una cuadrícula de 2×2. Cargar estado y
  rebobinar no van mientras están conectados. Se vuelve con **1** y Aplicar. Cuando un juego busca el cable
  durante un segundo (el Club de cable, por ejemplo), el menú se abre solo aquí con 2 jugadores elegidos; si se
  cierra, espera a que el juego deje de buscarlo. El modo de un solo cartucho no lo abre: cada jugador necesita su juego.
  Game Boy / Game Boy Color: 2 jugadores (Rojo con Azul, Oro con Cristal…), cualquier título de Game Boy de GB5 en la consola.
  **Online** (con [Veda Hub](https://github.com/DevVeda/rahub) corriendo en cada consola; GBA 2-4 jugadores, Game Boy 2):
  **Online: crear sala** muestra la dirección de la sala; en la otra consola, **Online: unirse** y escribir esa IP.
  El anfitrión elige **Empezar**. Cada consola necesita el juego del otro instalado como título de GB5 (y la misma boot
  ROM). Nada se reinicia: cada juego sigue online desde donde estaba, y vuelve a jugarse solo desde donde quedó
  online; cada consola guarda solo el juego de su jugador. Online no hay
  estados, rebobinado, turbo, cheats ni hardcore (RetroAchievements lo cuenta como softcore).
  **Sonido** elige quién oye qué: **TV + mandos** (el jugador 1 en la TV y cada uno de los demás su partida en
  el altavoz de su mando, o en los auriculares conectados a él), **Solo TV** (el jugador 1) o **Solo mandos**
  (cada uno en su mando; la TV queda libre para música que la PS5 reproduzca de fondo). Unos auriculares en
  cualquier mando se llevan también el sonido principal de la consola (Ajustes de la PS5 > Sonido > Salida de
  audio > Salida a auriculares), así que con auriculares usa **Solo mandos**
- **Logros**: lista de RetroAchievements con progreso
- **Cheats**: activar o desactivar uno a uno (todos empiezan apagados). **Actualizar desde internet**
  baja la versión más reciente del juego en libretro-database a través de RA Hub, sin el computador, y mantiene
  activados los que tenías.
- En las listas largas (Logros, Cheats): **←/→** saltan de 10 en 10; **△** abre un teclado para buscar por nombre
  (✕ escribe, □ borra, △ borra todo, ○ vuelve a la lista filtrada).
- **Opciones**: tamaño (16:9, llenar alto, entero: cada píxel de GBA mide exactamente 6×6, cada uno de Game Boy 7×7), filtro LCD,
  colores LCD (pantalla de GBA o de GBC), botón A ✕/○, hardcore, avisos de clasificación, y solo en los juegos que los tienen:
  vibración sí/no, sol, eje y sensibilidad del giroscopio, sensibilidad y centrado de la inclinación

#### Hardware del cartucho

| Juego (ejemplos) | En la GBA | En el DualSense |
|---|---|---|
| Boktai | sensor solar | deslizar un dedo por el touchpad (izquierda oscuro, derecha pleno sol); o Opciones → Sol |
| WarioWare: Twisted! | giroscopio | girar el mando como un volante; eje y sensibilidad en Opciones |
| Yoshi Topsy-Turvy | inclinación | inclinar el mando; la posición al arrancar es "nivelado" (Opciones → Centrar inclinación) |
| Drill Dozer, WarioWare: Twisted! | motor de vibración | la vibración del mando (Opciones → Vibración) |
| Pokémon Pinball (GBC), Perfect Dark | cartucho con vibración (MBC5) | la vibración del mando (Opciones → Vibración) |
| Kirby Tilt 'n' Tumble | inclinación (MBC7) | inclinar el mando, como en Yoshi |

Qué cartucho tiene qué sale de `runtime/overrides.tsv` (la tabla de mGBA).

**L3** abre el rebobinado: el stick derecho recorre los últimos 2 minutos (más inclinado, más rápido;
la cruceta, de segundo en segundo). A de la GBA vuelve a ese punto; B o L3 cancela.

Con la BIOS real, **Select + Start** durante la intro esconde el logo de Nintendo (y A, B o la cruceta
suenan): el huevo de pascua original.

<a id="ra-es"></a>

### RetroAchievements

Con [RA Hub](https://github.com/DevVeda/rahub) corriendo en la PS5 y la sesión iniciada:

- El juego toma la sesión de `127.0.0.1:8045/session`.
- Todas sus llamadas a RetroAchievements pasan por `/dorequest`, porque el título no tiene TLS propio.
- Los badges llegan por `/badge` y la actualización de cheats por `/cheats`.
- Al desbloquear un logro sale un aviso como el de trofeos de la PS5 (badge + nombre), arriba a la derecha. Los
  avisos de RetroAchievements (conectado, sin conexión, hardcore, clasificaciones) usan el mismo aviso con un cuadro "RA" dorado.
- Abajo a la derecha, mientras aplican: progreso medido (`3/10`, unos segundos) y retos activos. Las
  clasificaciones (leaderboards) en pantalla (marcadores abajo a la derecha; iniciado, fallido, enviado y tu
  puesto como avisos arriba a la derecha) vienen apagadas (algunas duran todo el juego); se encienden en Ajustes o
  Veda Menu → Opciones. Las clasificaciones funcionan y se envían igual.
- **Sin conexión:** un juego que ya arrancó una vez con conexión también arranca sin ella. Los logros y
  las entradas de clasificación que RetroAchievements no ha confirmado se guardan en `ra_pending.txt` y se
  envían cuando vuelve la conexión, en esa sesión o en la siguiente.

**Modo hardcore** (Ajustes, o Veda Menu → Opciones): sin cargar estados, rebobinar ni cheats; activarlo en un
juego lo reinicia, desactivarlo se puede siempre. El juego avisa en qué modo empezó. GB5 se identifica como
`GB5/<versión> (PS5) gba-core/<versión> rcheevos/<versión>` (RA Hub lo reenvía). Hasta que RetroAchievements apruebe GB5, su
servidor muestra "Unknown Emulator" y solo cuentan los logros casual (softcore). Los logros dependen del MD5 del ROM: usa dumps limpios (No-Intro).

### Qué hay en cada título

`/data/homebrew/<ID>/` en la consola (`/app0` para el juego):

| Archivo | |
|---|---|
| `eboot.bin`, `sce_module/libc.prx` | el runtime |
| `game.gba` | el ROM |
| `sce_sys/` | `param.json`, `icon0.png`, `pic0.dds` / `pic1.dds` (fondos BC7 4K), `snd0.at9` |
| `bios.bin`, `cheats.txt`, `cheats_src.txt` | opcionales (la BIOS; los cheats y de qué archivo de libretro salen) |
| `defaults.txt` | las opciones con que se construyó |
| `log.txt` | qué pasó: guardado detectado, BIOS, RetroAchievements, estados |
| `user/<usuario PS5>/` | **lo de cada perfil de la PS5:** `game.sav` (partida del cartucho), `state1-3.bin`, `settings.txt` (opciones cambiadas en el juego), `cheats_on.txt`, y de RetroAchievements `ra_pending.txt` (logros sin confirmar) y `ra_*_<usuario>.json` (para arrancar sin conexión) |

Cada perfil de la PS5 tiene sus partidas, sus opciones y su cuenta de RetroAchievements (la que inicie
sesión en RA Hub desde ese perfil). Un `game.sav` en la carpeta del título (de un GB5 anterior, o de
`--save`) pasa al primer perfil que abra el juego.

### Estructura

```
gb5.py           CLI + servidor de la web (solo librería estándar)
setup.sh             instala los requisitos
web/index.html       la web
mksys.c              icon0.png y fondos DDS BC7
runtime/
  build.sh           compila (Rust en este equipo) y enlaza + firma (Docker) el eboot.bin
  src/lib.rs         gba_rt: API de C sobre gba-core (frames, audio, guardado, estados, RAM)
  ps5/core.h, gb.c   la máquina detrás del frontend: gba_rt, o SameBoy para Game Boy / Game Boy Color
  ps5/main.c         video (VideoOut), audio (AudioOut), mando, bucle
  ps5/menu.c         Veda Menu y pantalla de rebobinado
  ps5/ra.c, card.c   RetroAchievements, el aviso de logro y el medidor de sol
  ps5/cheats.c       motor CodeBreaker
  ps5/rewind.c       historial de rebobinado
  overrides.tsv      tipo de guardado / hardware por juego (de mGBA)
  vendor/            gba-core y armv4t (parcheados, ver vendor/README.md), SameBoy, rcheevos, stb
tools/register.c     payload que registra/desinstala títulos en ShadowMountPlus
```

### Límites conocidos

- El juego corre con el **intérprete** de `gba-core`, no con el código recompilado de gba-recomp
  (todavía). Va de sobra de rápido.
- No se emula el e-Reader.
- Música del menú: solo con un `.at9` ya hecho.
- Cheats: solo CodeBreaker en claro. Los GameShark/Action Replay cifrados no se listan.
- Los estados de guardado son de la versión del runtime: tras ciertas actualizaciones, los viejos se
  rechazan (la partida del cartucho no se toca).

Lo pendiente está en `TODO.md` (local, no se versiona).

### Si algo falla

- **No aparece en el menú:** mira `/data/shadowmount/debug.log`.
  `game info unavailable` significa que ShadowMountPlus es demasiado viejo.
- **El juego no arranca o se comporta raro:** `/data/homebrew/<ID>/log.txt`.
- **`is in use` al desplegar:** el juego está abierto en la PS5; ciérralo.
- **El icono no cambia:** `deploy` reinstala solo cuando cambió el arte, porque el menú lo guarda en caché.

### Privacidad y coste

- GB5 no tiene servidores, telemetría ni cuentas. Lo que sale de tu equipo (SteamGridDB, GitHub, tu PS5,
  RetroAchievements a través de RA Hub) está en [PRIVACY.md](PRIVACY.md#espanol).
- Todo en GB5 es gratis. Las donaciones en Ko-fi se agradecen, pero no desbloquean nada.

### Agradecimientos

GB5 se apoya en estos proyectos. Gracias a sus autores:

- [gba-recomp](https://github.com/JRickey/gba-recomp) de JRickey: `gba-core` y `armv4t`, el núcleo de emulación (GB5 usa su fork, [DevVeda/gba-recomp](https://github.com/DevVeda/gba-recomp)).
- [SameBoy](https://github.com/LIJI32/SameBoy) de Lior Halphon: el núcleo de Game Boy / Game Boy Color y su boot ROM libre.
- [RGBDS](https://github.com/gbdev/rgbds): ensambla la boot ROM de SameBoy.
- [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan): el CRT, el platform layer y `libc.prx` del título.
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) y [elfldr](https://github.com/john-tornblom/ps5-payload-elfldr): los payloads en la consola.
- [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) de drakmor: pone los títulos en el menú de inicio.
- [RetroAchievements](https://retroachievements.org) y [rcheevos](https://github.com/RetroAchievements/rcheevos).
- [mGBA](https://github.com/mgba-emu/mgba): la tabla de tipo de guardado / hardware del cartucho y el comportamiento de referencia.
- [libretro-database](https://github.com/libretro/libretro-database): los cheats.
- [SteamGridDB](https://www.steamgriddb.com): el arte.
- [stb](https://github.com/nothings/stb), [bc7enc](https://github.com/richgel999/bc7enc) y [PyInstaller](https://github.com/pyinstaller/pyinstaller).
- [SDL](https://www.libsdl.org): el build de prueba para Mac (`runtime/mac`), para jugar online contra una PS5.

### Licencias

- **GB5 es software libre bajo la GPL-3.0-or-later** ([`LICENSE`](LICENSE)): la CLI, la web, las herramientas
  y el runtime. Úsalo, estúdialo, cámbialo, haz forks y compártelo; las versiones modificadas que distribuyas
  tienen que seguir abiertas con la misma licencia. Las partes de terceros conservan sus licencias, abajo.
- El runtime tiene que ser GPL de todos modos: enlaza con el CRT y el platform layer de
  [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan). `sce_module/libc.prx` también es GPL-3.0-or-later,
  generado desde el código de ese repo (ver su [`runtime/README.md`](https://github.com/mihawk-99/PS5_Vulkan/blob/main/runtime/README.md)).
- [`gba-core` y `armv4t`](https://github.com/DevVeda/gba-recomp) (el núcleo de emulación, parcheado): MIT / Apache-2.0.
- [SameBoy](https://github.com/LIJI32/SameBoy) (`runtime/vendor/sameboy`: su núcleo y la boot ROM de CGB ensamblada): Expat (MIT).
- [rcheevos](https://github.com/RetroAchievements/rcheevos): MIT.
- [stb](https://github.com/nothings/stb): dominio público / MIT.
- [bc7enc](https://github.com/richgel999/bc7enc): MIT / Unlicense.
- `runtime/overrides.tsv` deriva de la tabla de [mGBA](https://github.com/mgba-emu/mgba): MPL-2.0.
- Los cheats se descargan de [libretro-database](https://github.com/libretro/libretro-database)
  (CC-BY-SA-4.0) al construir; GB5 no incluye ninguno.
- Los zips de las releases incluyen Python y el bootloader de [PyInstaller](https://github.com/pyinstaller/pyinstaller)
  (GPL-2.0-or-later con una excepción que permite distribuirlo dentro de otros programas).

### Uso de IA

Se usó IA para crear este software; úsalo bajo tu propio criterio.
