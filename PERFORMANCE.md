# Performance audit — phase 1: CGB background

Baseline: `c13b87a78c10cb5d9a3364234f323e45014d0185`. The production CGB background fetches one tile row and its attributes per span, not per pixel. The prior renderer is retained only in the differential test build. The sprite path skips empty lines and avoids initializing CGB-only scratch storage in DMG. No guest scheduling, CPU instruction, memory mapping, APU or Windows build flags changed.

## Measured result

Actual private Land 2 DX 1.8.1, AOT, Linux x86-64 Intel Xeon Platinum 8573C, host C compiler -O2. Seven alternating runs per version. Each run includes 1,500 new + 1,500 resumed frames, hash generation, output capture and save I/O; compilation is excluded.

| Run | Before (s) | After (s) |
|---|---:|---:|
| 1 | 1.5117 | 0.5749 |
| 2 | 1.3752 | 0.5820 |
| 3 | 1.3657 | 0.8406 |
| 4 | 1.3533 | 0.6528 |
| 5 | 1.4470 | 0.5587 |
| 6 | 1.3961 | 0.6658 |
| 7 | 1.4668 | 0.6289 |
| Median | 1.3961 | 0.6289 |

Elapsed time decreased **54.95%**, equivalent to 2.22x throughput on this headless workload. All 42,000 frame hash pairs (21,000 per version) and every final SRAM image matched. The deterministic synthetic test independently matched 20,000 CGB scanlines with randomized VRAM, scroll, window and sprite state. The test does not establish hardware-accurate PPU behavior; it checks equivalence to the previous implementation.

Reproduce locally, without publishing game data:
```sh
python3 preparar_roms.py --game sml2dx
python3 stability/benchmark-ppu.py --baseline-ref c13b87a --runs 7
```

These results are not Windows FPS, GDI timing, whole-process CPU or target-device battery measurements. Use the existing Windows benchmark script on the actual target machine.

## Next phases

1. Test helper inlining/LTO behind an opt-in build switch; retain i486 code generation and verify binary imports and full regressions.
2. Measure memory access by page; preserve DMA bus restrictions, bank mapping and I/O side effects; specialize constant HRAM/LDH only after differential tests.
3. Design the next-event CPU scheduler with separate CPU/base-clock domains. Its budget must stop at PPU boundaries, timer edges/reload, DMA events, speed switches, and pending interrupts/EI delay. Synchronize before observable reads/writes. Retain the existing per-instruction path as a reference and compare complete machine state, not just frame hashes.
4. Evaluate fixed-size memory copies, GDI margin invalidation, integer scaling and timer resolution release in separate changes. APU mute optimization requires NR52 and channel-state equivalence, not just silent output.

No unmeasured speedups are attributed to these future phases.
