#!/usr/bin/env bash
# GB5 for the Mac (test build, not shipped): runtime/mac/main.c + the PS5 title's cores (GBA, Game Boy) and netplay.
#   bash runtime/mac/build.sh   ->  runtime/target/mac/gb5-mac      (needs SDL2: brew install sdl2)
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
out=$here/target/mac
mkdir -p "$out/obj"
# CLT's ld can't read the newest SDK's .tbd files: link against an older one when there is one
old=$(ls -d /Library/Developer/CommandLineTools/SDKs/MacOSX2[0-6]*.sdk 2>/dev/null | sort -V | tail -n 1 || true)
[[ -n $old ]] && export SDKROOT=$old
sb=$here/vendor/sameboy
ver=$(sed -n 's/^VERSION := //p' "$sb/version.mk")
for c in gb sgb apu memory mbc timing display camera sm83_cpu joypad save_state random rumble cheats; do
    clang -std=gnu11 -O2 -w -Dtime=gb5_time -DGB_INTERNAL -DGB_DISABLE_DEBUGGER -DGB_DISABLE_REWIND -D_GNU_SOURCE \
        -DGB_VERSION="\"$ver\"" -c "$sb/Core/$c.c" -o "$out/obj/sb_$c.o"
done
# gba_rt (the GBA core, Rust) for this Mac
export PATH="/opt/homebrew/opt/rustup/bin:$HOME/.cargo/bin:$PATH"
(cd "$here" && cargo build --release --offline --target-dir "$out/rust")
clang -std=gnu11 -O2 -w -c "$here/vendor/rcheevos/src/rhash/md5.c" -I"$here/vendor/rcheevos/include" -o "$out/obj/md5.o"
clang -std=gnu11 -O2 -Wall -Wno-unused-function -I"$here/ps5" -I"$sb/Core" -I"$here/vendor/rcheevos/src" $(sdl2-config --cflags) \
    -DGB_VERSION="\"$ver\"" -DBOOT_ROM="\"$sb/BootROMs/cgb_boot.bin\"" \
    "$here/mac/main.c" "$here/ps5/gb.c" "$here/ps5/gba.c" "$here/ps5/net.c" "$here/ps5/netplay.c" "$out"/obj/*.o \
    "$out/rust/release/libgba_rt.a" \
    $(sdl2-config --libs) -o "$out/gb5-mac"
echo "==> $out/gb5-mac"
