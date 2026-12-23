#!/usr/bin/env bash
# The launcher's pictures, taken from the game itself: ps5/art/icon0.png, pic0.dds (with the name), pic1.dds.
set -euo pipefail
cd "$(dirname "$0")/.."
export SDL_VIDEODRIVER=offscreen
g++ -O2 -std=c++17 tools/dds.cpp -o build/dds
# the icon: one sun, one comet at its perihelion
./build/perihelion --bare --start icon --shot 2.14 build/icon.ppm --size 2048 2048
ffmpeg -loglevel error -y -i build/icon.ppm -vf "crop=760:760:660:632,eq=contrast=1.12:saturation=1.25:brightness=0.01,scale=512:512:flags=lanczos" ps5/art/icon0.png
# the backgrounds: the title written in stars (the opening, as the name flares), and the icon's scene, wide
./build/perihelion --start intro --shot 14.25 build/pic0.ppm --size 3840 2160
./build/perihelion --bare --start icon --shot 2.14 build/pic1.ppm --size 3840 2160
./build/dds build/pic0.ppm ps5/art/pic0.dds & ./build/dds build/pic1.ppm ps5/art/pic1.dds & wait
