#!/bin/sh
# Builds re4_tweaks' dinput8.dll for Windows on Linux, using the real MSVC compiler under Wine.
#
# How it works (everything lives in re4_tweaks/linux-env; run ../setup.sh once to install the toolchain):
#   msvc/         the MSVC toolchain (cl.exe, link.exe, headers, x86 libs), unpacked with msvc-wine
#   winsdk/       the Windows SDK headers and libs
#   msvc-prefix/  a Wine prefix the compiler runs in (WINEPREFIX)
#   re4_build/    this folder (linux-env/re4_build):
#       env.sh       sets INCLUDE / LIB / CLEXE / LINKEXE for the 32-bit (x86) MSVC target
#       cl.sh        runs `wine cl.exe ...`   (compiles one .cpp to an .obj)
#       link.sh      runs `wine link.exe ...` (links the .obj files and the .def file into dinput8.dll)
#       rc.sh        runs the resource compiler
#       prebuild.sh  writes gen/gitparams.h (the commit hash and branch the mod shows)
#       gen2.py      generates build.ninja from the Visual Studio project
#       build.ninja  the list of source files and compile flags (copied from the Visual Studio project); ninja runs
#                    the compiles in parallel
#       rebuild.sh   cleans the objects, warms up Wine, runs prebuild.sh and ninja (with a timeout and one retry)
#   The sources are read from the repository this linux-env folder is in (whatever branch is checked out).
#
# Usage:
#   build.sh            full clean build, output linux-env/re4_build/dinput8.dll
#   build.sh --deploy   same, then copy the DLL into the game's Bin32 folder (see GAME_DIR below; refused while the game is running)
#
# Set RE4_SRC=/path/to/another/checkout (e.g. a git worktree) to build that checkout instead of this repository.
#
# A full rebuild is used on purpose: build.ninja has no header dependency tracking, so after a header change
# an incremental build would leave stale objects.
# Do not pipe the output through `tail`/`head`: a closed pipe can kill the Wine processes.

# ======================================================================================================================
# WHERE THE GAME IS INSTALLED (only used by --deploy)
# This must be the game's "Bin32" folder (the one that contains bio4.exe). The default is the usual Steam location.
# If the game is installed somewhere else (Steam library on another drive, Flatpak Steam, GOG, a non-Steam copy, ...),
# either edit the path on the next line or leave it alone and set RE4_GAME_DIR when you run the script:
#     RE4_GAME_DIR="/mnt/games/SteamLibrary/steamapps/common/Resident Evil 4/Bin32" linux-env/re4_build/build.sh --deploy
# Flatpak Steam keeps its library in ~/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/
# ======================================================================================================================
GAME_DIR="${RE4_GAME_DIR:-$HOME/.local/share/Steam/steamapps/common/Resident Evil 4/Bin32}"

HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/dinput8.dll

"$HERE/rebuild.sh" || { echo "BUILD FAILED" >&2; exit 1; }
[ -f "$OUT" ] || { echo "BUILD FAILED: no dinput8.dll produced" >&2; exit 1; }
echo "built: $(ls -l --time-style=+%F\ %T "$OUT" | cut -d' ' -f5-)"

if [ "$1" = "--deploy" ]; then
    if [ ! -f "$GAME_DIR/bio4.exe" ]; then
        echo "Not deploying: no bio4.exe in \"$GAME_DIR\"." >&2
        echo "Set RE4_GAME_DIR to the game's Bin32 folder, or edit GAME_DIR at the top of $0" >&2
        exit 2
    fi
    if ps -eo comm | grep -qi '^bio4'; then
        echo "The game is running; not deploying. Close it and run: cp $OUT \"$GAME_DIR/dinput8.dll\"" >&2
        exit 2
    fi
    cp "$OUT" "$GAME_DIR/dinput8.dll" && echo "deployed to $GAME_DIR"
fi
