#!/bin/bash
# Commandos for the PS5, from your own GOG copy: Behind Enemy Lines, or with GAME=btcod Beyond the Call of Duty.
#   ./build.sh toolchain  once: PS5 SDK, RADV and signing tool into a Docker volume (1-2 h)
#   ./build.sh lift       unpack your GOG installer and recompile the game's program to C (on this Mac)
#   ./build.sh title      cross-compile, link and sign: dist/PPSA94100 (btcod: PPSA94101)
#   ./build.sh package    copy the game files and fonts into the title (then copy that folder to /data/homebrew)
# Options: GAME (bel, the default, or btcod), GOG_DIR (folder with the GOG installer; its language is the game's), BUILD_VOLUME, BUILD_IMAGE (the other ports' toolchain as it is).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
source "$HERE/tools/pins.env"
source "$HERE/tools/game.sh"
STEP=${1:-title}
GOG=${GOG_DIR:-"$HERE/gog"}
U=$HERE/upstream
GAMEDIR=$U/commandos-recomp/$GAME/game
die() { echo "error: $*" >&2; exit 1; }

sources() {
    if [ ! -d "$U/.git" ]; then
        git clone -q "$COMMANDOS_REPO" "$U"
        git -C "$U" -c advice.detachedHead=false checkout -q "$COMMANDOS_COMMIT"
        git -C "$U" apply "$HERE/patches/commandos-ps5.patch"
    fi
    if [ ! -f "$HERE/third_party/SDL2/include/SDL.h" ]; then
        mkdir -p "$HERE/third_party/SDL2"
        curl -fsSL "$SDL2_URL" | tar -xz -C "$HERE/third_party/SDL2" --strip-components=1
    fi
}

IMAGE=${BUILD_IMAGE:-gt4ps5-build} VOLUME=${BUILD_VOLUME:-gt4ps5-build-data}
container() {
    docker run --rm -e VOL=/build -e GAME="$GAME" -v "$VOLUME":/build -v "$HERE":/work "$IMAGE" bash "/work/tools/container/$1.sh"
}

case $STEP in
    toolchain)
        docker info > /dev/null 2>&1 || die "Docker is not running."
        docker image inspect "$IMAGE" > /dev/null 2>&1 || docker build -t "$IMAGE" "$HERE/docker"
        container toolchain ;;
    lift)
        sources
        if [ ! -f "$GAMEDIR/$EXE" ]; then
            if [ $GAME = bel ]; then names=("setup_commandos_-_behind_enemy_lines_*.exe" "Setup CBEL.exe")
            else names=("setup_commandos_-_beyond_the_call_of_duty_*.exe" "Setup CBTCOD.exe"); fi
            setup=
            for name in "${names[@]}"; do
                for f in "$GOG"/$name; do
                    if [ -z "$setup" ] && [ -f "$f" ]; then setup=$f; fi
                done
            done
            [ -n "$setup" ] || die "no installer of $TITLE_NAME in $GOG (set GOG_DIR)"
            [ ! -e "$GAMEDIR" ] || die "$GAMEDIR exists but has no $EXE: move it away first"
            mkdir -p "$HERE/work"
            tmp=$(mktemp -d "$HERE/work/unpack.XXXXXX")
            innoextract -q --gog -d "$tmp" "$setup"
            # older installers put the game under app/, newer ones at the top
            if [ -f "$tmp/app/$EXE" ]; then
                mv "$tmp/app" "$GAMEDIR"
            else
                mkdir "$GAMEDIR"
                for f in DATOS VIDEO "$ARCHIVE" "$EXE"; do mv "$tmp/$f" "$GAMEDIR/"; done
                # Beyond the Call of Duty's newer installer keeps its empty OUTPUT under app/
                if [ -d "$tmp/OUTPUT" ]; then mv "$tmp/OUTPUT" "$GAMEDIR/"; else mkdir "$GAMEDIR/OUTPUT"; fi
            fi
            echo "the installer's leftovers are in $tmp"
        fi
        [ -x "$HERE/work/venv/bin/python" ] || { python3 -m venv "$HERE/work/venv"; "$HERE/work/venv/bin/pip" install -q -r "$U/pcrecomp/requirements.txt"; }
        cd "$U/commandos-recomp"
        export COMMANDOS_GAME=$GAME
        for s in tools/rebase.py "tools/catalog.py --force" run_lift.py; do "$HERE/work/venv/bin/python" -I $s; done ;;
    title)
        docker info > /dev/null 2>&1 || die "Docker is not running."
        sources
        mkdir -p "$HERE/dist" "$HERE/work"
        for s in sdl2 ffmpeg compile title; do
            if [ $s = sdl2 ] && [ -f "$HERE/work/sdl2.done-$VOLUME" ]; then continue; fi
            container $s
            if [ $s = sdl2 ]; then touch "$HERE/work/sdl2.done-$VOLUME"; fi
        done ;;
    package)
        out=$HERE/dist/$TITLE_ID
        [ -f "$out/eboot.bin" ] || die "no title yet: run GAME=$GAME ./build.sh title first"
        mkdir -p "$out/game" "$out/rebased" "$out/fonts" "$out/data"
        # the game folder without the Windows programs and GOG's own files
        rsync -a --include "$EXE" --exclude '*.exe' --exclude '*.dll' --exclude '*.DLL' --exclude 'goggame-*' \
            --exclude webcache.zip "$GAMEDIR/" "$out/game/"
        # the runtime asks for Comandos.exe (bel) and the console's file system minds the case
        if [ "$EXE" != "$RUN_EXE" ]; then mv "$out/game/$EXE" "$out/game/$RUN_EXE"; fi
        cp "$U/commandos-recomp/$GAME/work/rebased/"*.exe "$out/rebased/"
        cp "$HERE"/third_party/fonts/*.ttf "$out/fonts/"
        chmod -R u+rwX,go+rX "$out"
        echo "done: copy $out to /data/homebrew/$TITLE_ID on the console ($(du -sh "$out" | cut -f1))" ;;
    *) die "unknown step '$STEP' (toolchain, lift, title, package)" ;;
esac
