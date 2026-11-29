/* Replay the USA/Europe v1.0 first slot with the release CPU and PPU. */
#include "game.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef SML_CALLGRIND
#include <valgrind/callgrind.h>
#endif
#ifndef SML_REPLAY_FRAMES
#define SML_REPLAY_FRAMES 1500
#endif

extern uint8_t game_test_peek(uint16_t);
#ifdef GB_AOT_COUNT
extern unsigned long long gb_aot_hits,gb_aot_misses,gb_interpreter_opcodes;
#endif
#ifdef GB_INTERP_PC_HIST
extern unsigned long long gb_interpreter_pc_hist[65536];
#endif
static uint8_t save[GAME_SAVE_SIZE], check[GAME_SAVE_SIZE];

static uint8_t input(unsigned frame) {
    if ((frame >= 180 && frame < 184) || (frame >= 340 && frame < 344)) return PAD_START;
    if (frame >= 470 && frame < 474) return PAD_A;
    if (frame < 550) return 0;
    return PAD_RIGHT | PAD_B | (frame % 52 < 20 ? PAD_A : 0);
}

int main(int argc, char **argv) {
    assert(argc == 3 || argc == 4);
    bool timing = argc == 4 && !strcmp(argv[3], "--timing");
    bool mute_reference = argc == 4 && !strcmp(argv[3], "--mute-reference");
    bool mute_check = argc == 4 && !strcmp(argv[3], "--mute-check");
    bool mute_timing = argc == 4 && !strcmp(argv[3], "--mute-timing");
    assert(argc == 3 || timing || mute_reference || mute_check || mute_timing);
    timing |= mute_timing;
    int resume = strcmp(argv[1], "resume") == 0;
    if (resume) {
        FILE *f = fopen(argv[2], "rb");
        assert(f && fread(save, 1, sizeof save, f) == sizeof save && fgetc(f) == EOF);
        fclose(f);
        game_import_save(save);
    }
    assert(game_start());
    if (resume) {
        game_export_save(check);
        assert(memcmp(save, check, sizeof save) == 0);
    }
    uint32_t video = 2166136261u, sound = 2166136261u;
    int16_t audio[AUDIO_FRAMES_MAX*2];
#ifdef GB_AOT_COUNT
    unsigned long long start_hits=gb_aot_hits,start_misses=gb_aot_misses,start_interp=gb_interpreter_opcodes;
#endif
#ifdef GB_INTERP_PC_HIST
    memset(gb_interpreter_pc_hist,0,sizeof gb_interpreter_pc_hist);
#endif
    clock_t start = timing ? clock() : 0;
#ifdef SML_CALLGRIND
    if (timing) { CALLGRIND_START_INSTRUMENTATION; CALLGRIND_ZERO_STATS; }
#endif
    for (unsigned frame = 0; frame < SML_REPLAY_FRAMES; ++frame) {
        bool quiet = (mute_reference || mute_check) && (frame % 120 < 90);
        assert(game_frame(input(frame), (mute_check && quiet) || mute_timing ? NULL : audio));
        if (!timing) {
        for (int i = 0; i < GAME_WIDTH*GAME_HEIGHT; ++i) {
#ifdef SML_MONO
            video = (video ^ game_shades[i]) * 16777619u;
#else
            video = (video ^ game_rgb[i]) * 16777619u;
#endif
        }
        if (!quiet) for (unsigned i = 0; i < AUDIO_FRAMES_MAX*2; ++i)
            sound = (sound ^ (uint16_t)audio[i]) * 16777619u;
        printf("%08x %08x\n", video, sound);
        }
#ifndef SML_SYNTHETIC_REPLAY
        if (!resume) {
            uint8_t mode = game_test_peek(0xff9b);
            if (frame == 119) assert(mode == 0x01); /* title */
            if (frame == 239) assert(mode == 0x1a); /* file selection */
            if (frame == 419) assert(mode == 0x0c); /* map */
            if (frame == 659) assert(mode == 0x04); /* playable level */
        }
#endif
    }
#ifdef SML_CALLGRIND
    if (timing) { CALLGRIND_DUMP_STATS; CALLGRIND_STOP_INSTRUMENTATION; }
#endif
    if (timing) printf("cpu_seconds=%.6f\n", (double)(clock()-start)/CLOCKS_PER_SEC);
#ifdef GB_AOT_COUNT
    fprintf(stderr,"AOT hits=%llu misses=%llu interpreter_opcodes=%llu\n",gb_aot_hits-start_hits,gb_aot_misses-start_misses,gb_interpreter_opcodes-start_interp);
#endif
#ifdef GB_INTERP_PC_HIST
    for(unsigned pc=0;pc<65536;pc++)if(gb_interpreter_pc_hist[pc])fprintf(stderr,"PC %04x %llu\n",pc,gb_interpreter_pc_hist[pc]);
#endif
    game_export_save(save);
    FILE *f = fopen(argv[2], "wb");
    assert(f && fwrite(save, 1, sizeof save, f) == sizeof save);
    assert(fclose(f) == 0);
    game_stop();
    return 0;
}
