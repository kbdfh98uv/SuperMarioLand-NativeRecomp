#ifndef MARIO_PACING_H
#define MARIO_PACING_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int64_t frequency;
    int64_t period;
    int64_t deadline;
    int64_t refresh;
} FrameClock;

/* Match a near-native integer divisor of the primary monitor's refresh.
   Present midway between vblanks, giving the compositor time to pick up the surface. */
static inline void configure_clock(FrameClock *c, int64_t now, int64_t refresh,
                            int64_t vblank, bool reset)
{
    const int64_t native = (c->frequency * 70224 + 2097152) / 4194304;
    int64_t period = native;
    if (refresh >= c->frequency / 1000 && refresh <= c->frequency / 30) {
        int64_t divisor = (native + refresh / 2) / refresh;
        int64_t candidate = divisor * refresh;
        if (divisor >= 1 && candidate >= native - native / 100 &&
                            candidate <= native + native / 100) {
            period = candidate;
        } else refresh = 0;
    } else refresh = 0;

    if (!c->period || !!refresh != !!c->refresh ||
        (refresh && (refresh > c->refresh + c->refresh / 100 ||
                     refresh < c->refresh - c->refresh / 100))) reset = true;
    c->refresh = refresh;
    c->period = period;

    if (reset) c->deadline = now;
    if (refresh && vblank > 0 && vblank > now - c->frequency && vblank < now + c->frequency) {
        int64_t delta = (vblank + refresh / 2 - c->deadline) % refresh;
        if (delta < 0) delta += refresh;
        if (!reset) {
            if (delta > refresh / 2) delta -= refresh;
            /* Follow measured phase gradually if the monitor clock drifts. */
            int64_t trim = c->frequency / 4000;
            if (delta > trim) delta = trim;
            if (delta < -trim) delta = -trim;
        }
        c->deadline += delta;
    }
}

static inline void advance_clock(FrameClock *c, int64_t started, int64_t finished)
{
    /* After a late wake, keep the phase but discard expired presentation slots.
       Never run a burst of back-to-back emulation frames to repay a stall. */
    int64_t earliest = started + c->period / 2;
    if (earliest <= finished) earliest = finished + 1;
    int64_t distance = earliest - c->deadline;
    int64_t steps = distance > 0 ? (distance + c->period - 1) / c->period : 1;
    c->deadline += steps * c->period;
}
#endif
