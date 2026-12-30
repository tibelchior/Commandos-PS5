#!/bin/bash
# Packs a built title into dist/Commandos-PS5-v<version>.zip: the title only, with none of the game's files.
#   tools/package-release.sh 1.0.0
# Run ./build.sh title first. Needs Docker: licence texts are copied from the build volume (BUILD_VOLUME).
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
source "$HERE/tools/pins.env"
source "$HERE/tools/game.sh"
VERSION=${1:?usage: tools/package-release.sh <version>}
SRC=$HERE/dist/$TITLE_ID
[ -f "$SRC/eboot.bin" ] || { echo "error: no title: run ./build.sh title first" >&2; exit 1; }
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
T=$STAGE/$TITLE_ID
L=$T/licenses
mkdir -p "$T/game" "$T/rebased" "$T/fonts" "$T/data" "$L"
cp "$SRC/eboot.bin" "$T/"
cp -R "$SRC/sce_sys" "$SRC/sce_module" "$T/"
cp "$HERE"/third_party/fonts/*.ttf "$T/fonts/"
cp "$HERE/third_party/fonts/LICENSE-Liberation" "$L/Liberation-OFL.txt"
cp "$HERE/tools/CONTROLS.txt" "$T/"
cp "$HERE/LICENSING.md" "$HERE/NOTICE.md" "$L/"
cp "$HERE/LICENSE" "$L/GPL-3.0.txt"
cp "$HERE/upstream/LICENSE" "$L/Commandos-recompilation-MIT.txt"
cp "$HERE/upstream/pcrecomp/NOTICE" "$L/pcrecomp-NOTICE.txt"
if [ "$EXE" = "$RUN_EXE" ]; then as=$EXE; else as="$EXE          renamed to $RUN_EXE (capital C)"; fi
cat > "$T/game/PUT_THE_GAME_FILES_HERE.txt" <<TXT
From your own GOG copy of $TITLE_NAME, copy into this folder:

  DATOS  OUTPUT  VIDEO  (folders; make an empty OUTPUT if your copy has none)
  $ARCHIVE
  $as
TXT
note=PUT_COMANDOS_EXE_HERE.txt
cat > "$T/rebased/$note" <<TXT
A second copy of the game's $EXE, named $RUN_EXE.
SHA-256 must start with $EXE_SHA: the title was made from that program.
TXT
docker run --rm -v "${BUILD_VOLUME:-gt4ps5-build-data}":/build:ro -v "$L":/out "${BUILD_IMAGE:-gt4ps5-build}" sh -c 'set -e
    cp /build/PS5_Vulkan/.deps/work/radv-src/licenses/MIT /out/Mesa-MIT.txt
    cp /build/PS5_Vulkan/.deps/work/radv-src/docs/license.rst /out/Mesa-license.rst
    cp /build/PS5_PayloadSDK/LICENSE /out/PS5_PayloadSDK-GPL-3.0.txt'
find "$STAGE" -name .DS_Store -delete
# nothing of the game's files or from a run may ship
bad=$(cd "$T" && find . -type f \( -iname '*.exe' -o -iname '*.dll' -o -iname '*.cfg' -o -iname 'WARGAME*' -o -iname 'WAR_MP*' -o -iname '*.log' \
    -o -path './data/*' \))
[ -z "$bad" ] || { echo "error: files that must not ship:" >&2; echo "$bad" >&2; exit 1; }
OUT=$HERE/dist/$RELEASE-v$VERSION.zip
rm -f "$OUT"
(cd "$STAGE" && zip -qr "$OUT" "$TITLE_ID")
echo "wrote $OUT ($(du -h "$OUT" | cut -f1))"
unzip -l "$OUT" | tail -n +4
