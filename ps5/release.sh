#!/usr/bin/env bash
# A shareable build: no log address, no network code, zipped as Perihelion-<version>.zip with its SHA-256.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
PULSE_RELEASE=1 bash "$here/build.sh"
ver=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["contentVersion"])' "$here/param.json")
dist=$here/../build/ps5/dist
[[ ! -e $dist/PPSA99985/assets/loghost.txt ]] || { echo "release carries a log address" >&2; exit 2; }
rm -f "$dist/Perihelion-$ver.zip"
(cd "$dist" && zip -qr "Perihelion-$ver.zip" PPSA99985)
sha256sum "$dist/Perihelion-$ver.zip"
