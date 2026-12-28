#!/usr/bin/env bash
# Puts everything needed to play in dist/SM64 Randomizer. Run tools/build.sh first, in the MSYS2 MINGW64 shell.
set -euo pipefail
cd "$(dirname "$0")/.."
game=build/us_pc/sm64.us.f3dex2e.exe
out="dist/SM64 Randomizer"
[ -f "$game" ] || { echo "Build the game first: tools/build.sh" >&2; exit 1; }

mkdir -p "$out"
cp "$game" "$out/"
cp README.md "$out/README.txt"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File launcher/build.ps1 -Out "$(cygpath -w "$PWD/$out")"

# Libraries that Windows doesn't come with. There are none unless the build settings change.
system=$(cygpath -u "$SYSTEMROOT")/System32
for dll in $(objdump -p "$game" | awk '/DLL Name/ {print $3}'); do
    if [ ! -f "$system/$dll" ] && [[ "$dll" != api-ms-win-* ]]; then
        cp "/mingw64/bin/$dll" "$out/" || { echo "$dll is missing" >&2; exit 1; }
    fi
done
echo "Ready to play: $(cygpath -w "$PWD/$out")"
