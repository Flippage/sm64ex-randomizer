#!/usr/bin/env bash
# Writes build/us_pc/drive.txt: struct layouts and symbol addresses for drive.py.
set -euo pipefail
cd "$(dirname "$0")/../.."
exe=${1:-build/us_pc/sm64.us.f3dex2e.exe}
flags=$(make -s VERSION=us WINDOWS_BUILD=1 TARGET_BITS=64 BETTERCAMERA=1 NOEXTRACT=1 print-CFLAGS | sed -n 's/^CFLAGS is .* set to \[\(.*\)\]$/\1/p')
gcc $flags -w -mconsole -o build/us_pc/offsets.exe tests/rando/offsets.c
build/us_pc/offsets.exe build/us_pc/drive.txt
nm "$exe" | awk 'NF==3 && $2 ~ /[BDRTbdrt]/ && !seen[$3]++ {print "sym." $3 "=" strtonum("0x" $1)}' >> build/us_pc/drive.txt
