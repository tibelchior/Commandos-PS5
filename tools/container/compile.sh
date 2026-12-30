#!/bin/bash
# Cross-compiles the lifted game, the win32hle runtime and the console glue into objects; title.sh links them.
source "$(dirname "$0")/common.sh"
install_crt
SDK=$PS5_SDK_DIR
RADV=$VK/.deps/native/radv-release
P=/work/upstream/pcrecomp
G=/work/upstream/commandos-recomp
GEN=$G/$GAME/src/recomp/gen
[ -f "$GEN/recomp_dispatch.c" ] || { echo "no lifted code: run GAME=$GAME ./build.sh lift first" >&2; exit 2; }
B=$OUT/obj$SUFFIX LOGS=$OUT/logs$SUFFIX; mkdir -p "$B/gen" "$B/rt" "$B/glue" "$LOGS"
CC="$SDK/bin/prospero-clang"
MEM="-DRECOMP_MEM_BASE=0x1000000000ull -DRECOMP_LOCAL_REGS -DRECOMP_RETADDR=0u"
export CC B GEN P MEM

log "lifted game"
cat > "$OUT/cc-gen$SUFFIX.sh" <<'EOS'
src=$1; rel=${src#$GEN/}; o=$B/gen/$(echo "${rel%.c}" | tr / _).o
[ "$o" -nt "$src" ] && exit 0
"$CC" -c -O2 -fPIC -fwrapv -fno-strict-aliasing -ffp-contract=off -g0 -w $MEM -I"$P/runtime/recomp32" -I"$P/runtime" -I"$GEN" -o "$o" "$src" || exit 255
EOS
find "$GEN" -name '*.c' ! -name recomp_part.c -print0 | xargs -0 -n 1 -P "$(nproc)" bash "$OUT/cc-gen$SUFFIX.sh"
echo "$(ls "$B/gen" | wc -l) objects"

log "runtime and glue"
rm -f "$B"/rt/*.o "$B"/glue/*.o
INC=(-I/work/ps5/shim -I/work/ps5/glue -I"$OUT/sdl2-inc" -I"$OUT/sdl2-inc/SDL2" -I"$P/runtime/recomp32" -I"$P/runtime/win32hle" -I"$P/runtime"
     -I"$GEN" -I"$G/src/runtime" -I"$OUT/ffmpeg-inst/include" -I"$VK/.deps/native/zlib/zlib-1.3.2" -I/work/third_party/stb)
# the game's hook addresses (<game>/CMakeLists.txt's WIDE list, in commandos.cmake's order)
WIDE=$(python3 - "$G/$GAME/CMakeLists.txt" <<'EOS'
import re, sys
s = open(sys.argv[1]).read()
v = re.search(r'WIDE "([^"]+)"', s).group(1).split(',')
n = "MODE OPEN VIEW NAME NAME_FLAGS NAME_BIT STEP STATE LOBBY NET GO".split()
print(' '.join(f'-DWIDE_{k}={x}' for k, x in zip(n, v)))
EOS
)
fail=0
one() {  # dir source [flags]
    local d=$1 f=$2; shift 2
    local n; n=$(basename "${f%.*}")
    "$CC" -c -O2 -g -fPIC -fno-omit-frame-pointer -fwrapv -fno-strict-aliasing -D_GNU_SOURCE -D__BSD_VISIBLE=1 -DHLE_WITH_FFMPEG $MEM \
        -Wall -Wno-unused-function -Wno-unused-but-set-variable -Wno-unused-variable -Wno-missing-braces "${INC[@]}" "$@" \
        -o "$d/$n.o" "$f" > "$LOGS/cc-$n.log" 2>&1 || { echo "--- ${f##*/}"; grep -m10 error "$LOGS/cc-$n.log"; fail=1; }
}
for f in "$P"/runtime/win32hle/*.c; do case $f in *_selftest.c) ;; *) one "$B/rt" "$f" ;; esac; done
one "$B/rt" "$P/runtime/cdda/cdda.c"
one "$B/rt" "$G/$GAME/mac/port.c" $WIDE
for f in "$G/src/runtime/wide.c" "$G/src/runtime/mac.c"; do one "$B/rt" "$f" $WIDE "-DARCHIVE=\"$ARCHIVE\""; done
# the console code knows which game it serves (ps5_game.c's addresses, names)
GAMEDEF=; [ $GAME = btcod ] && GAMEDEF=-DGAME_BTCOD
for f in /work/ps5/glue/*.c /work/ps5/shim/*.c; do one "$B/glue" "$f" $GAMEDEF; done
for s in ps5_present ps5_audio ps5_keyboard; do
    "$SDK/bin/prospero-clang++" -std=gnu++20 -O2 -g -DNDEBUG -Wall -I"$RADV/include" -I"$OUT/sdl2-inc/SDL2" -c "/work/ps5/glue/$s.cpp" -o "$B/glue/$s.o" \
        > "$LOGS/cc-$s.log" 2>&1 || { echo "--- $s"; grep -m10 error "$LOGS/cc-$s.log"; fail=1; }
done
[ $fail = 0 ] || { echo "compile failed (logs in $LOGS)"; exit 1; }
echo ok
