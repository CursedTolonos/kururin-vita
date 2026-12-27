#!/bin/bash
set -eu
export VITASDK=${VITASDK:-$HOME/gsvita/vitasdk}
export PATH="$VITASDK/bin:$PATH"
src=$(realpath "$(dirname "$0")")
dir=$(mktemp -d)
cd "$dir"
cp -r "$src"/{scripts,src,include,config,port,kururin.toml,vita.mk} .
libs=$(sed -n 's/^Libs: -L[^ ]* //p' "$VITASDK/arm-vita-eabi/lib/pkgconfig/sdl2.pc")
bash "$src/port/mp2k/build.sh" "${MP2K_BUILD_DIR:-$dir/mp2k}"
mkdir -p "$dir/mp2k"
if [ -n "${MP2K_BUILD_DIR:-}" ]; then cp "$MP2K_BUILD_DIR/libnativeaudio.a" "$dir/mp2k/"; fi
make -s -j12 -f vita.mk vita OUT=build LIBS="$libs"
cd build
arm-vita-eabi-size game.elf
vita-elf-create game.elf game.velf
vita-make-fself -s game.velf eboot.bin
vita-mksfoex -s APP_VER=01.13 -s TITLE_ID=KURU00001 "Kuru Kuru Kururin" param.sfo
vita-pack-vpk -s param.sfo -b eboot.bin -a ../port/shell/icon0.png=sce_sys/icon0.png -a ../port/shell/pic0.png=sce_sys/pic0.png -a ../port/shell/livearea=sce_sys/livearea Kururin.vpk
python3 -c 'import zipfile; z=zipfile.ZipFile("Kururin.vpk"); assert z.testzip() is None and z.read("eboot.bin")[:4]==b"SCE\0" and b"KURU00001" in z.read("sce_sys/param.sfo")'
if [ -n "${NATIVE_AUDIT_DIR:-}" ]; then
    mkdir -p "$NATIVE_AUDIT_DIR"
    arm-vita-eabi-nm -n game.elf > "$NATIVE_AUDIT_DIR/symbols.txt"
    cp game.elf "$NATIVE_AUDIT_DIR/"
fi
cp Kururin.vpk "$src/"
