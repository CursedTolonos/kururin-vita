#!/bin/bash
set -eu
export VITASDK=${VITASDK:-$HOME/gsvita/vitasdk}
export PATH="$VITASDK/bin:$PATH"
src=$(realpath "$(dirname "$0")")
mkdir -p "$1"
out=$(realpath "$1")
for file in "$src"/*.cpp; do
    obj="$out/$(basename "${file%.cpp}").o"
    if [[ ! -e "$obj" || "$file" -nt "$obj" ]]; then
        arm-vita-eabi-g++ -std=gnu++23 -O2 -mcpu=cortex-a9 -ffunction-sections -fdata-sections -DFMT_HEADER_ONLY -I"$src" -c "$file" -o "$obj"
    fi
done
arm-vita-eabi-ar rcs "$out/libnativeaudio.a" "$out"/*.o
