#ifndef SML_WIN_PACING_H
#define SML_WIN_PACING_H
#include "pacing.h"
/* Retain nominal phase across alternating expensive/cheap frames.
 * At most one period of debt: even after a long stall, at most two
 * immediately eligible slots; the message queue is polled each frame. */
static inline void win_advance_clock(FrameClock *c, int64_t started, int64_t finished) {
    (void)started;
    int64_t next = c->deadline + c->period;
    int64_t floor = finished - c->period;
    if (next < floor) next = floor;
    c->deadline = next;
}
/* Whole-frame costs, including presentation; update every 24 frames.
 * Require 10% headroom before increasing visual frequency again. */
typedef struct {
    unsigned stride, count, drawn;
    int64_t draw_work, skip_work;
} WinAdaptive;
static inline void win_adaptive_reset(WinAdaptive *a) {
    *a = (WinAdaptive){.stride=2};
}
static inline bool win_adaptive_update(WinAdaptive *a, int64_t work, bool drawn, int64_t period) {
    if (work < 0) work = 0;
    if (work > period * 8) work = period * 8;
    if (drawn) { a->draw_work += work; a->drawn++; }
    else a->skip_work += work;
    if (++a->count < 24) return false;
    unsigned old = a->stride;
    if (a->drawn && a->count > a->drawn) {
        int64_t d = a->draw_work / a->drawn;
        int64_t s = a->skip_work / (a->count - a->drawn);
        if (old < 4 && d + (old-1)*s > old*period)
            a->stride++;
        else if (old > 2 && d + (old-2)*s <= (old-1)*(period-period/10))
            a->stride--;
    }
    a->count = a->drawn = 0;
    a->draw_work = a->skip_work = 0;
    return old != a->stride;
}
#endif
