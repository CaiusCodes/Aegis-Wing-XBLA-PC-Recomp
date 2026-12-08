#!/bin/bash
# Inside aw-build: ReXGlue at the pinned commit (once, from GitHub, with its submodules), this
# project from ~/bundles/aw-src.tar.gz (sent by rebuild.sh), then the Linux build and the
# release tarball (tools/make_linux_release.sh). Log: ~/build.log, i.e.
# ~/aw-build-home/build.log on the Deck.
set -x
PIN=3eb9b511b4140d2769e27be63eae57d41bfa2afa  # ReXGlue v0.9.0, as cmake/RexgluePatch.cmake
SRC="$HOME/aegis-wing"
mkdir -p "$SRC"
# The project's files are replaced; rexglue-sdk/ and out/ stay (incremental builds).
tar -xzf "$HOME/bundles/aw-src.tar.gz" -C "$SRC" || exit 2
if [ "$(git -C "$SRC/rexglue-sdk" rev-parse HEAD 2>/dev/null)" != "$PIN" ]; then
  rm -rf "$SRC/rexglue-sdk"
  git init -q "$SRC/rexglue-sdk" || exit 3
  cd "$SRC/rexglue-sdk" || exit 3
  git remote add origin https://github.com/rexglue/rexglue-sdk.git
  git fetch --depth 1 origin "$PIN" && git checkout -q FETCH_HEAD || exit 3
  git submodule update --init --recursive --depth 1 --jobs 4 ||
    git submodule update --init --recursive --jobs 4 || exit 4
fi
cd "$SRC" || exit 5
export CMAKE_BUILD_PARALLEL_LEVEL=6
# (cmake/RexgluePatch.cmake applies patches/rexglue.patch to rexglue-sdk here.)
cmake --preset linux-amd64-release \
  -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld || exit 6
echo "== build $(date)"
cmake --build out/build/linux-amd64-release -- -k 0
rc=$?
echo "== build exit $rc $(date)"
[ "$rc" = 0 ] || exit 7
bash tools/make_linux_release.sh out/build/linux-amd64-release || exit 8
echo "== aw-build done $(date)"
