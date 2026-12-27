#!/bin/sh
# Mirrors the vcxproj PreBuildEvent: writes gitparams.h outside the source tree.
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$HERE/gen"
cd "${RE4_SRC:-$HERE/../..}" || exit 1
printf '#define GIT_CUR_COMMIT "%s"\n#define GIT_BRANCH "%s"\n' "$(git rev-parse HEAD)" "$(git rev-parse --abbrev-ref HEAD)" > "$HERE/gen/gitparams.h"
