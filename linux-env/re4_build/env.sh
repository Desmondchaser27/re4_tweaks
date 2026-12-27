# Source me: sets up wine + MSVC (x86 target) env. All paths are relative to this file's location (re4_tweaks/linux-linux-env/re4_build).
ENV_DIR=$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")/.." && pwd)
REPO_DIR=${RE4_SRC:-$(cd "$ENV_DIR/.." && pwd)}
export ENV_DIR REPO_DIR
export WINEPREFIX=$ENV_DIR/msvc-prefix WINEDEBUG=-all WINEARCH=win64
MSVC=$ENV_DIR/msvc/VC/Tools/MSVC/14.52.37025
SDK=$ENV_DIR/winsdk/splat
w() { echo "Z:${1//\//\\}"; }
export INCLUDE="$(w $MSVC/include);$(w $MSVC/atlmfc/include);$(w $SDK/sdk/include/ucrt);$(w $SDK/sdk/include/um);$(w $SDK/sdk/include/shared)"
export LIB="$(w $MSVC/lib/x86);$(w $MSVC/atlmfc/lib/x86);$(w $SDK/sdk/lib/ucrt/x86);$(w $SDK/sdk/lib/um/x86)"
export CLEXE=$MSVC/bin/Hostx64/x86/cl.exe LINKEXE=$MSVC/bin/Hostx64/x86/link.exe
