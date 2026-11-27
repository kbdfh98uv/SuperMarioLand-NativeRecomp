#include "gbrt.h"
#include <stdio.h>

/* Independent reference: inspect the selected divider bit on every T-cycle. */
static void falling_edge(uint8_t *tima, uint8_t *interrupts)
{
    if (*tima == 0xff) {
        *tima = 0x93;
        *interrupts |= 4;
    } else {
        ++*tima;
    }
}

int test_timers(void)
{
    const unsigned bits[] = { 9, 3, 5, 7 };
    const uint16_t phases[] = { 0, 7, 15, 0xff, 0x7fff, 0xfffe, 0xffff };
    const unsigned spans[] = { 0, 1, 31, 456, 1024, 65537 };
    for (unsigned tac = 0; tac < 8; ++tac) {
        unsigned mask = (tac & 4) ? 1u << bits[tac & 3] : 0;
        for (unsigned p = 0; p < sizeof phases / sizeof phases[0]; ++p) {
            for (unsigned n = 0; n < sizeof spans / sizeof spans[0]; ++n) {
                uint8_t io[129] = {0};
                uint8_t tima = 0xfe, interrupts = 0x10;
                uint16_t div = phases[p];
                GBContext ctx = {.div_counter = div, .io = io};
                io[4] = div >> 8;
                io[5] = tima;
                io[6] = 0x93;
                io[7] = tac;
                io[15] = interrupts;
                for (unsigned i = 0; i < spans[n]; ++i) {
                    uint16_t next = (uint16_t)(div + 1);
                    if ((div & mask) && !(next & mask)) falling_edge(&tima, &interrupts);
                    div = next;
                }
                gb_tick(&ctx, spans[n]);
                if (ctx.div_counter != div || io[4] != div >> 8 ||
                    io[5] != tima || io[15] != interrupts) return 1;

                if (div & mask) falling_edge(&tima, &interrupts);
                gb_write8(&ctx, 0xff04, 0);
                if (ctx.div_counter || io[4] || io[5] != tima || io[15] != interrupts) return 1;
            }
        }
    }
    puts("Temporizador DIV/TIMA verificado en los cuatro ritmos, activo y desactivado.");
    return 0;
}
