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


## Phase 2 — directed PPU cases and LTO experiment

The differential test now explicitly executes nine 144-line sequences (WX 0 through 7 and 166), changes SCX/SCY and LCDC BG/window maps and tile addressing between lines, and carries window state across lines. Independent pixel assertions exercise bank-1 X/Y flips, nonzero BG priority, color-zero transparency and disabling LCDC master priority. These check scanline-level behavior, not sub-scanline register writes.

The new replay --timing mode measures process CPU time inside the frame loop, without per-frame hashing or printing. The benchmark first validates each executable's 3,000 frame hash lines and SRAM against the normal build, then times seven rotating repetitions, comparing final SRAM each time. Initialization, process startup, save I/O and compilation are outside the timed region. This is a headless workload, not a Windows frontend benchmark.

Actual local Land 2 inputs, GCC 14.2.0 -O2, Intel Xeon Platinum 8573C x86-64:

| Edition | Original PPU, no LTO (s) | Tile PPU, no LTO (s) | Tile PPU, LTO (s) | LTO time reduction |
|---|---:|---:|---:|---:|
| Land 2 DMG | — | 0.268221 | 0.267909 | 0.12% |
| Land 2 DX | 1.239646 | 0.447007 | 0.429467 | 3.92% |

The hash-free DX PPU comparison reduces CPU time by 63.94% (2.77x throughput). LTO produced no meaningful improvement in this DMG sample and only a small improvement in DX; run-to-run variation overlaps the LTO differences. Do not interpret the latter as a proven speedup on i486 hardware. The independent old/new hash comparisons and SRAM were identical. Timing-mode output is not hashed; it checks SRAM and the existing gameplay checkpoints.

The experimental Win32 Land 2 DX build succeeded with Clang/LLD 17. It grew from 3,287,040 to 3,294,720 bytes (0.23%) and retained PE OS/subsystem versions 4.0 and only KERNEL32, USER32, GDI32 and WINMM DLL imports. That verifies linking and metadata, not executable compatibility on Windows 95 or CPU performance on the intended machine. The CRT remains a normal native object to provide compiler-generated helper symbols.

Reproduce with private inputs:
```sh
python3 preparar_roms.py --game sml2
python3 preparar_roms.py --game sml2dx
git show c13b87a:recomp/supermarioland-recomp-main/gbrecomp/runtime/src/ppu.c > /tmp/ppu-before.c
python3 stability/benchmark-lto.py --game both --baseline-ppu /tmp/ppu-before.c --runs 7
```

Opt-in separate output folders: `python compilar.py --game sml2dx --lto --out-dir salida-lto` or `python3 linux/build.py --game sml2dx --lto --out-dir salida-linux-lto`. The normal build and GUI defaults are unchanged. The LTO experiment is not promoted to the default until measured on the target Windows device; memory pages, CRT and event scheduling remain separate phases.
