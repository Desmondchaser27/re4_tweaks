#!/bin/bash
# Installs the toolchain used to build re4_tweaks' dinput8.dll on Linux and configures its Wine prefix.
# Everything is installed inside this linux-env folder, so the checkout is self-contained:
#   linux-env/msvc-wine/    helper scripts from github.com/mstorsjo/msvc-wine (downloads MSVC from Microsoft)
#   linux-env/msvc/         the MSVC compiler and libraries (x86 + x64 hosts, with ATL)      (git-ignored, ~2.5 GB)
#   linux-env/msvc-cache/   download cache for the above                                      (git-ignored, ~0.8 GB)
#   linux-env/winsdk/       Windows SDK headers/libs, made with `xwin splat`                  (git-ignored, ~1.9 GB)
#   linux-env/msvc-prefix/  Wine prefix the compiler runs in (64-bit, so wine runs the 64-bit-host cl.exe) (git-ignored, ~3 GB)
#   linux-env/re4_build/    the build scripts (tracked)
# Afterwards build with: linux-env/re4_build/build.sh [--deploy]
#
# This downloads several GB from Microsoft (Visual Studio build tools) and the xwin Windows SDK mirror, and installing
# them means accepting Microsoft's license terms (https://go.microsoft.com/fwlink/?LinkId=2086102 and the Windows SDK
# license), so you must pass --accept-license yourself:
#   linux-env/setup.sh --accept-license
# The script is safe to re-run; steps that are already done are skipped.
#
# Requirements: git, python3, wine (tested with wine 11.23), ninja, cabextract or 7z (msi/cab unpacking), llvm-rc
# (resource compiler, package "llvm"), and rust's cargo (only if xwin is not installed). Arch: pacman -S git python wine
# ninja cabextract p7zip llvm msitools rust
# Tested versions: MSVC 14.52.37025, xwin 0.10.0, Windows SDK 10.0.26100 (what xwin gives at the time of writing),
# msvc-wine commit 38ecd7f.

set -e
ENV_DIR=$(cd "$(dirname "$0")" && pwd)
REPO_DIR=$(dirname "$ENV_DIR")

if [ "$1" != "--accept-license" ]; then
    sed -n '2,/^# The script is safe/p' "$0" | sed 's/^# \{0,1\}//' >&2
    echo >&2; echo "Re-run with --accept-license to download and install." >&2
    exit 1
fi

missing=""
for t in git python3 wine ninja llvm-rc; do command -v $t >/dev/null || missing="$missing $t"; done
command -v cabextract >/dev/null || command -v 7z >/dev/null || missing="$missing cabextract-or-7z"
command -v xwin >/dev/null || [ -x "$HOME/.cargo/bin/xwin" ] || command -v cargo >/dev/null || missing="$missing cargo-or-xwin"
[ -z "$missing" ] || { echo "Missing tools:$missing" >&2; exit 1; }

echo "== 1/5 msvc-wine"
[ -d "$ENV_DIR/msvc-wine/.git" ] || git clone https://github.com/mstorsjo/msvc-wine.git "$ENV_DIR/msvc-wine"

echo "== 2/5 MSVC compiler"
if [ ! -x "$ENV_DIR/msvc/VC/Tools/MSVC/14.52.37025/bin/Hostx64/x86/cl.exe" ]; then
    # --with-sdk no: the Windows SDK comes from xwin (step 3). --only-host: skip ARM tools.
    "$ENV_DIR/msvc-wine/vsdownload.py" --accept-license --dest "$ENV_DIR/msvc" --cache "$ENV_DIR/msvc-cache" \
        --with-sdk no --with-atl yes --architecture x86 x64 --only-host yes
else echo "already installed"; fi
# build scripts pin this exact MSVC version in env.sh; warn if a different one was installed
ls "$ENV_DIR/msvc/VC/Tools/MSVC" | grep -qx 14.52.37025 || echo "WARNING: MSVC version differs from 14.52.37025; edit linux-env/re4_build/env.sh (MSVC=...) and rc.sh" >&2

echo "== 3/5 Windows SDK (xwin)"
XWIN=$(command -v xwin || echo "$HOME/.cargo/bin/xwin")
[ -x "$XWIN" ] || { cargo install xwin --locked; XWIN="$HOME/.cargo/bin/xwin"; }
if [ ! -d "$ENV_DIR/winsdk/splat/sdk/include/um" ]; then
    mkdir -p "$ENV_DIR/winsdk"
    ( cd "$ENV_DIR/winsdk" && "$XWIN" --accept-license --arch x86 --variant desktop --include-atl \
        --cache-dir "$ENV_DIR/winsdk/.cache" splat --output "$ENV_DIR/winsdk/splat" )
else echo "already installed"; fi

echo "== 4/5 Wine prefix"
export WINEPREFIX="$ENV_DIR/msvc-prefix" WINEARCH=win64 WINEDEBUG=-all
if [ ! -d "$WINEPREFIX/drive_c" ]; then
    wineboot -i      # creates the prefix (a separate one from the game's Proton prefix)
    wineserver -w
else echo "already created"; fi

echo "== 5/5 build files"
# Header names the code includes in a different case than the files on disk (Linux is case sensitive)
mkdir -p "$ENV_DIR/re4_build/gen"
ln -sfn "$REPO_DIR/dllmain/D3D9hook.h" "$ENV_DIR/re4_build/gen/D3D9Hook.h"
ln -sfn "$REPO_DIR/Wrappers/x3daudio1_7.h" "$ENV_DIR/re4_build/gen/X3DAudio1_7.h"
# The repo has both Wrappers/ and a lowercase "wrappers" name in some includes
[ -e "$REPO_DIR/wrappers" ] || ln -sfn Wrappers "$REPO_DIR/wrappers"
grep -qx wrappers "$REPO_DIR/.git/info/exclude" 2>/dev/null || echo wrappers >> "$REPO_DIR/.git/info/exclude"
chmod +x "$ENV_DIR"/re4_build/*.sh "$ENV_DIR/re4_build/gen2.py"
"$ENV_DIR/re4_build/prebuild.sh" && python3 "$ENV_DIR/re4_build/gen2.py"

echo
echo "Done. Build with: $ENV_DIR/re4_build/build.sh   (add --deploy to copy the DLL into the game folder)"
