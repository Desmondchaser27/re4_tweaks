#!/bin/sh
# Full clean rebuild. Needed because build.ninja has no header dependency tracking,
# so changing a header (e.g. Settings.h struct layout) would leave stale objects.
# Wine is warmed up first (a cold wineserver plus 16 parallel cl.exe launches can wedge), and ninja gets a timeout + one retry.
HERE=$(cd "$(dirname "$0")" && pwd)
export WINEPREFIX=$HERE/../msvc-prefix WINEDEBUG=-all
cd "$HERE" || exit 1
./prebuild.sh
python3 gen2.py
wineserver -p >/dev/null 2>&1; wineboot -u >/dev/null 2>&1
rm -f obj/*.obj obj/*.res dinput8.dll
# GameFlags.cpp (the last file) sometimes stalls inside Wine; a plain re-run of ninja finishes it in seconds, so retry a few times
# with a shorter timeout and only restart Wine if that does not help.
for attempt in 1 2 3; do
    timeout 200 ninja "$@" && exit 0
    echo "build hung or failed (attempt $attempt), retrying" >&2
done
pkill -f 'cl.exe' 2>/dev/null; wineserver -k 2>/dev/null; sleep 2
wineserver -p >/dev/null 2>&1; wineboot -u >/dev/null 2>&1
timeout 300 ninja "$@"
