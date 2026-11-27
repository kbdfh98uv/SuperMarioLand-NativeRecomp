#include "audio.h"
#include "minigb_apu.h"
#include <stdlib.h>
#include <string.h>

void *gb_audio_create(void) {
    return calloc(1, sizeof(struct minigb_apu_ctx));
}

void gb_audio_destroy(void *apu) {
    free(apu);
}

void gb_audio_reset(void *apu) {
    memset(apu, 0, sizeof(struct minigb_apu_ctx));
    minigb_apu_audio_init(apu);
}

uint8_t gb_audio_read(GBContext *ctx, uint16_t address) {
    return minigb_apu_audio_read(ctx->apu, address);
}

void gb_audio_write(GBContext *ctx, uint16_t address, uint8_t value) {
    minigb_apu_audio_write(ctx->apu, address, value);
}
