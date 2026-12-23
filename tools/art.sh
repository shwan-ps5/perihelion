#!/usr/bin/env bash
# The launcher's pictures, taken from the game itself: ps5/art/icon0.png, pic0.dds (with the name), pic1.dds.
set -euo pipefail
cd "$(dirname "$0")/.."
export SDL_VIDEODRIVER=offscreen
g++ -O2 -std=c++17 tools/dds.cpp -o build/dds
./build/perihelion --bare --start orrery --shot 9 build/icon.ppm --size 1024 1024
ffmpeg -loglevel error -y -i build/icon.ppm -vf "crop=700:700:150:290,scale=512:512:flags=lanczos" ps5/art/icon0.png
./build/perihelion --cover --start orrery --shot 9 build/pic0.ppm --size 3840 2160
./build/perihelion --bare --start orrery --shot 11 build/pic1.ppm --size 3840 2160
./build/dds build/pic0.ppm ps5/art/pic0.dds & ./build/dds build/pic1.ppm ps5/art/pic1.dds & wait
