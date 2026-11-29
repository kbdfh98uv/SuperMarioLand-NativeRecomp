#ifndef SML_WIN_PACING_H
#define SML_WIN_PACING_H
#include "pacing.h"
/* In overload, rebase instead of discarding an entire presentation slot.
 * Keep the original cadence in normal operation, and never repay a backlog. */
static inline void win_advance_clock(FrameClock *c, int64_t started, int64_t finished) {
    int64_t next = c->deadline + c->period;
    int64_t earliest = started + c->period / 2;
    if (next < earliest) next = earliest;
    if (next < finished) next = finished;
    c->deadline = next;
}
#endif
