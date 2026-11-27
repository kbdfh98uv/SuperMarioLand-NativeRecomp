#include "pcm.h"
#include <string.h>

unsigned pcm_prepare(int16_t *dst, const int16_t *src, const FrameClock *clock,
                     int64_t *remainder, int correction)
{
    const unsigned source_count = AUDIO_FRAMES_MAX - 1;
    *remainder += clock->period * AUDIO_SAMPLE_RATE;
    int64_t count = *remainder / clock->frequency + correction;
    *remainder %= clock->frequency;
    if (count < 2 || count > PCM_CAPACITY) return 0;
    if ((unsigned)count == source_count) {
        memcpy(dst, src, source_count * 2 * sizeof(*dst));
        return source_count;
    }

    uint32_t step = ((source_count - 1u) << 16) / ((unsigned)count - 1u);
    uint32_t position = 0;
    for (unsigned i = 0; i < (unsigned)count; ++i, position += step) {
        unsigned at = 2u * (position >> 16);
        int fraction = (position >> 8) & 255;
        for (unsigned channel = 0; channel < 2; ++channel) {
            int first = src[at + channel], next = src[at + channel + 2];
            *dst++ = (int16_t)(first + ((next - first) * fraction >> 8));
        }
    }
    return (unsigned)count;
}
