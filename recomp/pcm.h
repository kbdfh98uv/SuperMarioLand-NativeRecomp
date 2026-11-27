#ifndef SML_PCM_H
#define SML_PCM_H

#include "game.h"
#include "pacing.h"

enum { PCM_CAPACITY = AUDIO_FRAMES_MAX + 8 };

/* Produce interleaved stereo pairs for one display period; correction is -1, 0 or 1. */
unsigned pcm_prepare(int16_t *dst, const int16_t *src, const FrameClock *clock,
                     int64_t *remainder, int correction);

#endif
