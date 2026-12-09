#!/usr/bin/env bash
# Builds the Linux portable release in out/release:
#   Aegis-Wing-XBLA-Recomp-v<VERSION>-linux-x86_64.tar.gz, holding one folder "Aegis Wing/":
#     Aegis Wing.sh        starts the game; imports the player's own package the first time
#     README.txt, licenses/
#     recomplauncher.json  how RecompLauncher sets up and starts this release
#     resources/runtime/   the game ("Aegis Wing"), its .so files and aegis_wing_setup
# The game data is imported into resources/assets and the saves and settings live in
# resources/userdata, as in the Windows release. The release carries no game content: the
# audit below refuses anything that looks like it, and anything that names the builder.
# Run after the Linux build. Usage: tools/make_linux_release.sh [build dir] [version]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="${1:-$ROOT/out/build/linux-amd64-release}"
VERSION="${2:-$(tr -d ' \r\n' < "$ROOT/VERSION")}"
PKG="$ROOT/packaging"
OUT="$ROOT/out/release"
NAME="Aegis-Wing-XBLA-Recomp-v$VERSION-linux-x86_64"
STAGE="$OUT/staging-linux/Aegis Wing"
RUNTIME="$STAGE/resources/runtime"
SDK="$(sed -n 's/^REXSDK_DIR:PATH=//p' "$BUILD/CMakeCache.txt")"

for f in aegis_wing aegis_wing_setup; do
  [ -f "$BUILD/$f" ] || { echo "missing $BUILD/$f - build first" >&2; exit 1; }
done
[ -d "$SDK/thirdparty" ] || { echo "REXSDK_DIR not found in $BUILD/CMakeCache.txt" >&2; exit 1; }
[ -f "$ROOT/recomplauncher.json" ] || { echo "missing $ROOT/recomplauncher.json" >&2; exit 1; }
if command -v python3 >/dev/null 2>&1; then
  python3 -c 'import json, sys; json.load(open(sys.argv[1], encoding="utf-8"))' "$ROOT/recomplauncher.json" ||
    { echo "recomplauncher.json is not valid JSON" >&2; exit 1; }
fi
command -v patchelf >/dev/null 2>&1 || { echo "patchelf not found: install it" >&2; exit 1; }

rm -rf "$OUT/staging-linux" "$OUT/$NAME.tar.gz"
mkdir -p "$RUNTIME" "$STAGE/licenses/third-party"

# Release root.
install -m 755 "$PKG/linux/Aegis Wing.sh" "$STAGE/Aegis Wing.sh"
sed "s/@VERSION@/$VERSION/g" "$PKG/linux/README.txt" > "$STAGE/README.txt"
# RecompLauncher reads it from the top of the release, never from the repo.
install -m 644 "$ROOT/recomplauncher.json" "$STAGE/recomplauncher.json"

# resources/runtime: the game finds its .so files beside itself ($ORIGIN only, never a
# build folder) and its data in resources/assets and resources/userdata because it runs
# from a folder named runtime (src/aegis_wing_paths.h).
install -m 755 "$BUILD/aegis_wing" "$RUNTIME/Aegis Wing"
install -m 755 "$BUILD/aegis_wing_setup" "$RUNTIME/aegis_wing_setup"
while IFS= read -r -d '' lib; do
  install -m 644 "$lib" "$RUNTIME/"
done < <(find "$BUILD" -maxdepth 2 -name '*.so' -type f -print0)
for f in "$RUNTIME/Aegis Wing" "$RUNTIME"/*.so; do patchelf --set-rpath '$ORIGIN' "$f"; done
for lib in librexruntime.so librexgpu-xenos.so; do
  [ -f "$RUNTIME/$lib" ] || { echo "$lib was not built" >&2; exit 1; }
done
# Every library the game needs must be beside it or a system one.
if LD_LIBRARY_PATH="" ldd "$RUNTIME/Aegis Wing" | grep -q "not found"; then
  echo "The game needs libraries that are neither shipped nor found:" >&2
  ldd "$RUNTIME/Aegis Wing" | grep "not found" >&2; exit 1
fi

# Licences: the project's own, the STFS reader's (aegis_wing_setup is GPL-3.0), ReXGlue's,
# FidelityFX's and the third-party notices, then the texts of the code compiled into the
# ReXGlue runtime (the same list as tools/Make-Release.ps1).
for f in "$PKG"/licenses/*.txt; do
  [ "$(basename "$f")" = LICENSE-Tracy.txt ] || install -m 644 "$f" "$STAGE/licenses/"
done
install -m 644 "$ROOT/LICENSE" "$STAGE/licenses/LICENSE-Aegis-Wing-XBLA-Recomp.txt"
while read -r name path; do
  [ -f "$SDK/thirdparty/$path" ] || { echo "third-party licence missing: $path" >&2; exit 1; }
  install -m 644 "$SDK/thirdparty/$path" "$STAGE/licenses/third-party/$name.txt"
done <<'LICENCES'
SDL3 sdl3/LICENSE.txt
FFmpeg FFmpeg/LICENSE.md
FFmpeg-LGPL-2.1 FFmpeg/COPYING.LGPLv2.1
libmspack-LGPL-2.1 libmspack/libmspack/COPYING.LIB
fmt fmt/LICENSE
spdlog spdlog/LICENSE
snappy snappy/COPYING
xxHash xxHash/LICENSE
o1heap o1heap/LICENSE
aes_128 aes_128/LICENSE
des crypto/des/LICENSE
imgui imgui/LICENSE.txt
tomlplusplus tomlplusplus/LICENSE
simde simde/COPYING
utfcpp utfcpp/LICENSE
volk volk/LICENSE.md
VulkanMemoryAllocator vulkan-memory-allocator/LICENSE.txt
glslang glslang/LICENSE.txt
SPIRV-Tools spirv-tools/LICENSE
SPIRV-Headers spirv-headers/LICENSE
Vulkan-Headers vulkan-headers/LICENSE.md
LICENCES

# Audit: the five root items, no game data, no user state, nothing naming the builder.
bad=0
for item in "$STAGE"/* "$STAGE"/.[!.]*; do
  [ -e "$item" ] || continue
  case "$(basename "$item")" in "Aegis Wing.sh"|README.txt|recomplauncher.json|licenses|resources) ;;
    *) echo "AUDIT: unexpected item in the release root: $item" >&2; bad=1 ;; esac
done
for item in "Aegis Wing.sh" README.txt recomplauncher.json licenses resources; do
  [ -e "$STAGE/$item" ] || { echo "AUDIT: missing from the release root: $item" >&2; bad=1; }
done
[ "$(ls -A "$STAGE/resources")" = runtime ] || { echo "AUDIT: resources holds more than runtime" >&2; bad=1; }
while IFS= read -r -d '' f; do
  name="$(basename "$f")"
  case "$name" in
    assets|userdata|logs|cache|Game|Media|aegis_wing.toml|default.xex|ArcadeInfo.xml|guest_image.bin|\
    high_scores.tsv|userdata-location.txt|*.xex|*.bin|*.log|*.xzp|*.xwb|*.xur|*.ttf|*.dmp|*.tmp|*.ps1|core|core.*)
      echo "AUDIT: $f must never ship" >&2; bad=1 ;;
  esac
  if [ -f "$f" ]; then
    [ "$(stat -c %s "$f")" -le $((64 * 1024 * 1024)) ] || { echo "AUDIT: unexpectedly large: $f" >&2; bad=1; }
    case "$(head -c 4 "$f" 2>/dev/null | tr -d '\0')" in
      LIVE|PIRS|"CON ") echo "AUDIT: an Xbox 360 package: $f" >&2; bad=1 ;;
    esac
  fi
done < <(find "$STAGE" -mindepth 1 -print0)
# No file identical to a file of the developer's extracted game data, when it is here.
if [ -d "$ROOT/game" ]; then
  find "$STAGE" -type f -exec sha256sum {} + | cut -d' ' -f1 | sort -u > "$OUT/staging-linux.sums"
  if find "$ROOT/game" -type f -exec sha256sum {} + | cut -d' ' -f1 | sort -u | comm -12 - "$OUT/staging-linux.sums" | grep -q .; then
    echo "AUDIT: a release file is identical to a game data file" >&2; bad=1
  fi
  rm -f "$OUT/staging-linux.sums"
fi
# The builder's home folder, user name and git e-mail, as a path part or anywhere (4+
# characters). A user called "deck" is only checked as a path part ("/home/deck/"): the
# word itself is in SDL's own SDL_hidapi_steamdeck.c.
me="$(id -un)"
words=("$HOME/" "/home/$me/" "/$me/" "Users/$me" "C:/Users/" 'C:\Users\')
email="$(git -C "$ROOT" config user.email 2>/dev/null || true)"
[ ${#email} -ge 4 ] && words+=("$email")
[ ${#me} -ge 4 ] && [ "$me" != deck ] && words+=("$me")
for word in "${words[@]}"; do
  if grep -rlaiF -- "$word" "$STAGE" >/dev/null 2>&1; then
    echo "AUDIT: \"$word\" appears in:" >&2; grep -rlaiF -- "$word" "$STAGE" >&2; bad=1
  fi
done
for f in "$RUNTIME/Aegis Wing" "$RUNTIME"/*.so; do
  rp="$(readelf -d "$f" | sed -n 's/.*\(RPATH\|RUNPATH\).*\[\(.*\)\]/\2/p')"
  [ -z "$rp" ] || [ "$rp" = '$ORIGIN' ] || { echo "AUDIT: $f search path $rp" >&2; bad=1; }
done
[ "$bad" = 0 ] || { echo "Release audit failed." >&2; exit 1; }

(cd "$OUT/staging-linux" && tar --owner=0 --group=0 --sort=name -czf "$OUT/$NAME.tar.gz" "Aegis Wing")
echo "TAR:    $OUT/$NAME.tar.gz"
echo "Size:   $(du -sh "$OUT/$NAME.tar.gz" | cut -f1)"
echo "Files:  $(find "$RUNTIME" -type f | wc -l) in resources/runtime"
echo "SHA256: $(sha256sum "$OUT/$NAME.tar.gz" | cut -d' ' -f1)"
