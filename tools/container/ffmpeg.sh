#!/bin/bash
# A small FFmpeg for the PS5: the game's movies (AVI: Cinepak, ADPCM) and the sounds Miles decodes.
# The source is a copy already in the toolchain volume (FFMPEG_SRC, or the DiRT ports' one), else it is downloaded.
source "$(dirname "$0")/common.sh"
install_crt
[ -f "$OUT/ffmpeg-inst/lib/libavcodec.a" ] && { echo "ffmpeg: already built"; exit 0; }
SRC=${FFMPEG_SRC:-$VOL/tree-dirt3/Dirt3/build/deps/src/ffmpeg-7.1.1}
if [ ! -f "$SRC/configure" ]; then
    SRC=$TREE/ffmpeg-release; mkdir -p "$SRC"
    log "ffmpeg download"
    curl -fsSL "$FFMPEG_URL" | tar -xJ -C "$SRC" --strip-components=1
fi
S=$TREE/ffmpeg-src; mkdir -p "$S"; cp -a "$SRC"/. "$S"/
cd "$S"
make distclean > /dev/null 2>&1 || true
T=$PS5_SDK_DIR/bin
log "ffmpeg configure"
./configure --prefix="$OUT/ffmpeg-inst" --enable-cross-compile --arch=x86_64 --target-os=freebsd \
    --cc="$T/prospero-clang" --cxx="$T/prospero-clang++" --ar="$T/prospero-ar" --ranlib="$T/prospero-ranlib" \
    --nm="$T/prospero-nm" --strip="$T/prospero-strip" --enable-static --disable-shared --enable-pic --disable-debug \
    --disable-autodetect --disable-x86asm --disable-programs --disable-doc --disable-everything --disable-network \
    --disable-avdevice --disable-avfilter \
    --enable-decoder=cinepak,adpcm_ms,adpcm_ima_wav,pcm_s16le,pcm_u8,mp3,mp3float,indeo3,indeo4,indeo5,msvideo1,msrle \
    --enable-demuxer=avi,wav,mp3 --enable-parser=mpegaudio --enable-protocol=file \
    > "$OUT/ffmpeg-configure.log" 2>&1 || { tail -20 "$OUT/ffmpeg-configure.log"; tail -20 ffbuild/config.log; exit 1; }
log "ffmpeg build"
make -j"$(nproc)" install > "$OUT/ffmpeg-build.log" 2>&1 || { grep -m20 -E 'error' "$OUT/ffmpeg-build.log"; exit 1; }
ls "$OUT/ffmpeg-inst/lib"
