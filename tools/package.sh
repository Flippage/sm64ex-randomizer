#!/usr/bin/env bash
# Makes the release: dist/SM64 Randomizer and a zip of it. Nothing in it is from the ROM; the launcher takes that from
# the player's own. Run tools/build.sh first, in the MSYS2 MINGW64 shell.
set -euo pipefail
cd "$(dirname "$0")/.."
game=build/us_pc/sm64.us.f3dex2e.exe
out="dist/SM64 Randomizer"
zip="dist/SM64-Randomizer-PC.zip"
[ -f "$game" ] || { echo "Build the game first: tools/build.sh" >&2; exit 1; }

# Libraries that Windows doesn't come with. There are none unless the build settings change.
system=$(cygpath -u "$SYSTEMROOT")/System32
for dll in $(objdump -p "$game" | awk '/DLL Name/ {print $3}'); do
    if [ ! -f "$system/$dll" ] && [[ "$dll" != api-ms-win-* ]]; then
        echo "The game needs $dll, which Windows doesn't have. Link it into the game." >&2; exit 1
    fi
done

mkdir -p "$out"
rm -f "$out/sm64.us.f3dex2e.exe" "$zip" # from before the launcher made the game
powershell.exe -NoProfile -ExecutionPolicy Bypass -File launcher/build.ps1 -Pack
build/us_pc/pack.exe baserom.us.z64 "$game" "$out/game.dat"
cp README.md "$out/README.txt"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File launcher/build.ps1 -Out "$(cygpath -w "$PWD/$out")"
# Only these three: once you've played, your own copy of the game is in that folder too.
powershell.exe -NoProfile -Command "Compress-Archive -LiteralPath 'dist/SM64 Randomizer/SM64 Randomizer.exe', 'dist/SM64 Randomizer/game.dat', 'dist/SM64 Randomizer/README.txt' -DestinationPath '$zip'"
echo "Ready to play: $(cygpath -w "$PWD/$out")"
echo "Ready to share: $(cygpath -w "$PWD/$zip")"
# Launchers find the zip by its name and the release's tag, and refuse one with folders in it. See launcher/Updater.cs.
echo "Its release's tag has to be v$(tr -d '[:space:]' < launcher/version.txt)"
