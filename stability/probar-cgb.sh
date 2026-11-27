#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
R=recomp/supermarioland-recomp-main/gbrecomp/runtime
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
${CC:-cc} -std=gnu11 -O2 -DDX_EXTERNAL_ROM -DAUDIO_SAMPLE_RATE=22050 -DMINIGB_APU_AUDIO_FORMAT_S16SYS -Irecomp -Ibuild/vendor -I"$R/include" stability/test-cgb.c recomp/game.c recomp/frame-audio.c build/vendor/minigb_apu.c "$R/src/gbrt.c" "$R/src/ppu.c" "$R/src/interpreter.c" "$R/src/hwtrace.c" -o "$T/test"
"$T/test"
