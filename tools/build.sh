#!/usr/bin/env bash
# Builds the Windows game. Run it from the MSYS2 MINGW64 shell.
# Usage: tools/build.sh [extra make arguments]
set -euo pipefail
cd "$(dirname "$0")/.."

if [ "${MSYSTEM:-}" != MINGW64 ]; then
    echo "Run this from the 'MSYS2 MINGW64' shell." >&2
    exit 1
fi
if [ ! -f baserom.us.z64 ]; then
    echo "Copy your Super Mario 64 (USA) ROM here as baserom.us.z64." >&2
    exit 1
fi
expected=9bef1128717f958171a4afac3ed78ee2bb4e86ce
actual=$(sha1sum < baserom.us.z64 | cut -d' ' -f1)
if [ "$actual" != "$expected" ]; then
    echo "baserom.us.z64 isn't the expected US ROM (SHA-1 $actual)." >&2
    exit 1
fi

exec make -j$(( ($(nproc) + 1) / 2 )) VERSION=us WINDOWS_BUILD=1 TARGET_BITS=64 BETTERCAMERA=1 "$@"
