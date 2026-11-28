#!/usr/bin/env python3
"""Reproduce the rejected event-free tick experiment without editing runtime sources."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
R = ROOT / "recomp/supermarioland-recomp-main/gbrecomp/runtime"
FAST = r"""
void gb_tick(GBContext* ctx, uint32_t cycles) {
#ifndef GB_TICK_DEBUG
    if (cycles && ctx->last_sync_cycles == ctx->cycles && !ctx->rtc.active &&
        !ctx->dma.active && ctx->speed_switch_halt <= 0 && !ctx->ime_pending) {
        uint16_t old_div = ctx->div_counter;
        uint8_t tac = ctx->io[0x07];
        if ((tac & 4) && cycles >= timer_periods[tac & 3] - (old_div & (timer_periods[tac & 3]-1))) goto slow;
        GBPPU *ppu = (GBPPU *)ctx->ppu;
        if (ppu && (ppu->lcdc & LCDC_LCD_ENABLE)) {
            uint32_t delta = cycles;
            if (ctx->model == GB_MODEL_CGB && (ctx->io[0x4D]&0x80)) delta >>= 1;
            uint32_t elapsed = ppu->mode_cycles + delta;
            if (elapsed >= mode_length[ppu->mode]) goto slow;
            ppu->mode_cycles = elapsed;
        }
        ctx->cycles += cycles;
        ctx->frame_cycles += cycles;
        ctx->last_sync_cycles = ctx->cycles;
        ctx->div_counter = old_div + (uint16_t)cycles;
        ctx->io[0x04] = (uint8_t)(ctx->div_counter >> 8);
        if (ctx->frame_done || (ctx->ime && (ctx->io[0x0F] & ctx->io[0x80] & 0x1F))) ctx->stopped = 1;
        return;
    }
slow:
#endif
    tick_slow(ctx,cycles);
}
void gb_tick_reference(GBContext* ctx, uint32_t cycles){tick_slow(ctx,cycles);}
"""
def main():
    source = (R / "src/gbrt.c").read_text()
    original = "void gb_tick(GBContext* ctx, uint32_t cycles) {"
    marker = "void gb_handle_interrupts(GBContext* ctx) {"
    if source.count(original) != 1 or source.count(marker) != 1:
        raise SystemExit("Runtime changed; re-audit the experimental patch.")
    source = source.replace(original, "static void tick_slow(GBContext* ctx, uint32_t cycles) {", 1)
    source = source.replace(marker, FAST + "\n" + marker, 1)
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        (t / "tick.c").write_text(source)
        flags = [os.environ.get("CC", "gcc"), "-std=gnu11", "-O2", "-DDX_EXTERNAL_ROM",
                 "-DAUDIO_SAMPLE_RATE=22050", "-DMINIGB_APU_AUDIO_FORMAT_S16SYS",
                 "-Irecomp", "-Ibuild/vendor", "-I" + str(R / "include")]
        sources = [Path(__file__).with_name("test-tick-differential.c"),
                   "recomp/game.c", "recomp/frame-audio.c", "build/vendor/minigb_apu.c",
                   t / "tick.c", R / "src/ppu.c", R / "src/interpreter.c", R / "src/hwtrace.c"]
        subprocess.run([*flags, *map(str, sources), "-o", str(t / "test")], cwd=ROOT, check=True)
        p = subprocess.run([str(t / "test")], cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            print(p.stderr)
            raise SystemExit(p.returncode)
        print(p.stdout, end="")
if __name__ == "__main__":
    main()
