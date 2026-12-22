#!/bin/sh
#
# This script updates all fluid (.fl) files to the Fluid version provided
# by the first command argument which should be the full path of the Fluid
# version that has been built from sources.
#
# Use no argument to find `fluid` on the current `PATH`.
#
# The script must be executed in the FLTK root directory.
#
# Usage:
#
# misc/update-fluid-files.sh [ /path/to/fluid ]
#
# Detailed usage:
#
# Step 1: build FLTK from sources, or just fluid, for instance:
#         $ cmake --build <build-dir> [ --target fluid ]
# Step 2: run this script (from the FLTK root directory)
#         $ misc/update-fluid-files.sh <build-dir>/bin/fluid
# Step 3: build FLTK from sources (again), this time the entire build
#         $ cmake --build <build-dir>
#
# Note: Fluid (.fl) files in the test/ and example/ folders are not
#         updated by this script. You may want to do this manually,
#         but it's not necessary to write the code (.cxx/.h) files in
#         this case, so just run `fluid -u <name.fl>`, for instance:
#         $ cd test
#         $ for f in *.fl; do /path/to/fluid -u $f; done
#

FLUID="${1:-fluid}"

case "$FLUID" in
    /*) ;;
    */*) FLUID="$(pwd)/$FLUID" ;;
esac

git ls-files -- fluid src | grep '\.fl$' | while IFS= read -r f; do
    dir=$(dirname "$f")
    file=$(basename "$f")
    printf "updating '%s' ...\n" "$f"
    ( cd "$dir" && "$FLUID" -u -c "$file" )
done
