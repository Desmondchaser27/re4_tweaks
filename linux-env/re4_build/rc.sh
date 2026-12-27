#!/bin/bash
. "$(dirname "$(readlink -f "$0")")/env.sh"
S=$ENV_DIR/winsdk/splat
exec llvm-rc /FO "$2" /I $S/sdk/include/um /I $S/sdk/include/shared /I $S/sdk/include/ucrt /I $ENV_DIR/msvc/VC/Tools/MSVC/14.52.37025/atlmfc/include /I $REPO_DIR/dllmain "$1"
