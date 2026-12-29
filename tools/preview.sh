#!/usr/bin/env bash
# Compila o simulador e gera as imagens da interface: tools/preview.sh [pasta] (padrão: build/preview)
set -euo pipefail
cd "$(dirname "$0")/.."
out=${1:-build/preview}
[ -d .pio/libdeps/native ] || pio pkg install -e native
mkdir -p build "$out"
deps=.pio/libdeps/native
cc -O2 -c "$deps/QRCode/src/qrcode.c" -o build/qrcode.o
c++ -std=gnu++17 -O2 -Wall -Wextra -Ilib/core/src -Ilib/ui/src -I"$deps/QRCode/src" -I"$deps/ArduinoJson/src" \
  sim/main.cpp lib/core/src/*.cpp lib/ui/src/*.cpp build/qrcode.o -o build/sim
raw=(-loglevel error -y -f rawvideo -pix_fmt rgb24 -s 480x320)
for s in setup wifi search pair 0 1 2 3 4 5 6 8 detail pending offline multi menu pair2 ias ias3; do
  build/sim "$s" 1 1 3400 | ffmpeg "${raw[@]}" -i - "$out/$s.png"
done
gif() {  # nome cena quadros fps [filtro]
  build/sim "$2" "$3" "$4" | ffmpeg "${raw[@]}" -r "$4" -i - \
    -vf "${5:-null},split[a][b];[a]palettegen=max_colors=96:stats_mode=diff[p];[b][p]paletteuse=dither=none:diff_mode=rectangle" "$out/$1.gif"
}
gif boot boot 45 15
gif demo demo 210 15
gif grid 6 60 15
gif especies especies 90 15
gif detail detail 45 15
i=0
for m in parado pensando digitando esperando festa erro sem-tokens dormindo; do
  gif "pet-$m" "pet$i" 60 15 "crop=180:140:150:82"
  i=$((i + 1))
done
echo "imagens em $out"
