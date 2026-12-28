#!/usr/bin/env bash
# Checks that the game has no Archipelago code and runs without a server.
# Usage: tests/rando/check_offline.sh [path/to/game.exe]
set -u
cd "$(dirname "$0")/../.."
exe=${1:-build/us_pc/sm64.us.f3dex2e.exe}
fails=0
check() { if [ "$2" = 0 ]; then echo "PASS: $1"; else echo "FAIL: $1"; fails=$((fails + 1)); fi; }

command -v objdump > /dev/null || { echo "FAIL: objdump is missing: run this in the MSYS2 MINGW64 shell"; exit 1; }
[ -f "$exe" ] || { echo "FAIL: $exe doesn't exist"; exit 1; }

! grep -rqE 'SM64AP_|sm64ap|APCpp' Makefile src include levels text
check "source has no Archipelago code" $?

grep -q 'SDL_GetPrefPath("", "sm64-rando-pc")' src/pc/platform.c && ! grep -q copy_userdata src/pc/platform.c
check "saves are kept apart from other SM64 PC games" $?

imports=$(objdump -p "$exe" | grep 'DLL Name')
! grep -qiE 'APCpp|ws2_32' <<< "$imports"
check "game doesn't load Archipelago or network libraries" $?

# Its own save folder, so the check never touches the player's settings or saves.
save=$(mktemp -d)
"$exe" --windowed --savepath "$(cygpath -m "$save")" > "$save/out.txt" 2>&1 &
pid=$!
sleep 10
kill -0 $pid 2>/dev/null
check "game keeps running for 10 seconds without a server" $?
kill $pid 2>/dev/null
wait $pid 2>/dev/null
rm -rf "$save"

exit $((fails > 0))
