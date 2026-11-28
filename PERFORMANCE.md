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


## Phase 3 — memory dispatch, sprites, CRT and muted audio

Baseline 03447ea; seven alternating/rotating repetitions, GCC -O2, real Land 2 replays, process CPU seconds without per-frame hashes. All candidates matched video/audio/SRAM in separate hashed validation.

| Variant | Land 2 (s) | Land 2 DX (s) | Decision |
|---|---:|---:|---|
| Baseline | 0.263572 | 0.407046 | retain |
| HRAM-first | 0.252542 | 0.419683 | reject unconditional path; DX regresses |
| 4 KiB page switch | 0.255968 | 0.416493 | reject; no consistent benefit |
| 16-entry page classification table | 0.261426 | 0.422866 | reject; extra indirect access |
| CGB sprite clipped spans/direct planes/transparent row skip | — | 0.416104 | reject; slower in this workload |

All variants preserve DMA checks and mapper/I/O fallback. This is not a verdict on an independently designed cached-pointer page table; that requires bank invalidation tests and remains pending. Sprite claimed-array and other strategies remain open. No experimental memory or sprite changes are in production.

CRT: word-at-a-time copy/fill/compare using packed may_alias 32-bit words, retaining exact byte order and tail handling. Native x86-64 microbenchmark (GCC -O2 -fno-builtin, single run) for 160-byte blocks: copy 0.023191 -> 0.004348 s, fill 0.009676 -> 0.003148 s, compare 0.019518 -> 0.006359 s. Four-byte fill was slightly slower (0.057854 -> 0.059927 s); larger block savings are substantial in this isolated test. No claim of actual Windows CPU reduction. CI exercises all 0..256 lengths and source/destination alignment offsets 0..7, canaries, and comparison ordering.

Muted audio: NULL output skips mixing but retains every frequency, duty, envelope, sweep, length, wave and LFSR update. The original callback and new normal/muted callback matched entire APU state and resumed samples in 4,000 randomized register-write frames plus periodic resume frames. Seven 10,000-frame APU-only samples: median audible 0.047085 s, muted 0.034715 s (26.3% lower APU CPU time). Frontends request NULL only when output is disabled/unavailable; normal replay remains hashed. Physical audio hardware and actual i486 performance remain unverified.

## Phase 4 — generated-code and memory-footprint experiments

Baseline 03447ea. All variants matched 3,000 video/audio hash lines and SRAM per edition in separate validation. Seven rotating hash-free CPU-time repetitions, GCC -O2 Linux x86-64 Xeon. Results vary between batches, so compare only within a batch.

| Experiment | Land 2 baseline → variant (s) | Land 2 DX baseline → variant (s) | Decision |
|---|---|---|---|
| Inline 13 ALU helpers into generated handlers | 0.243651 → 0.251834 | 0.412589 → 0.418413 | not retained; larger code, no benefit |
| Specialize LDH and absolute LD8 for HRAM | 0.243651 → 0.249108 | 0.412589 → 0.415949 | not retained |
| Split AOT ROM/RAM guards and decode | 0.243651 → 0.250269 | 0.412589 → 0.413067 | not retained |
| Event-free tick path (preserve all counters) | 0.263596 → 0.261840 | 0.406595 → 0.424446 | not retained; DX regresses |
| Small native-handler profile | 0.247670 → 0.245442 | 0.416430 → 0.423316 | optional; major size savings, no established speed gain |

The event-free tick prototype independently matched 200,000 randomized DMG/CGB ticks against the old routine, comparing CPU/PPU/APU, DMA/RTC/timer, IRQ registers and all memory. That is a narrower experiment than a cached deadline scheduler; it does not justify changing production timing or implementing block aggregation without further tests.

### Small Land 2 profile (optional)

The generated source retains the normal exhaustive per-offset table by default. With SML_AOT_SMALL it instead decodes immutable ROM operands at dispatch time into the same generated native handlers. It retains HALT-bug, DMA, bank mode, cross-bank operand and RAM-site guards. This is a size-oriented opcode/operand dispatch, not the same degree of predecoding as normal AOT. At this phase only Land 2/2 DX were affected; PR #10 subsequently extends the optional profile to both Land 1 editions. No commercial data is tracked.

| Edition | Normal headless ELF bytes | Small prototype bytes | Median peak RSS normal → small (KiB; 5 new-save runs) |
|---|---:|---:|---:|
| Land 2 | 1,734,384 | 603,936 | 1,792 → 1,132 |
| Land 2 DX | 3,311,344 | 1,128,224 | 2,488 → 1,556 |

These are measured prototype Linux headless sizes/RSS, not the native graphical process or Win95 hardware. DX CPU time rose about 1.65% in this sample; keep the standard profile as the default. Build locally after private input validation:
```sh
python compilar.py --game all --small-aot --out-dir salida-small
python3 linux/build.py --game all --small-aot --out-dir salida-linux-small
python3 stability/benchmark-lto.py --game both --small-aot --runs 7
```

## Phase 5 — Win32 presentation candidate

Routine drawn frames invalidate only the current game viewport. Full invalidation remains for resize, fullscreen, aspect changes and reset; WM_PAINT fills only intersections between dirty bounds and black margins and skips the image blit for margin-only damage. This preserves 10:9/stretch and nearest-neighbor output. At 1920x1080, the viewport is 1200x1080 and 777,600 surrounding pixels are no longer explicitly filled each ordinary frame (37.5% of the client pixel area). The dirty-region partition test checks exact coverage of arbitrary exposed rectangles. The Win32 smoke test adds resize, pause/resume and minimize/restore. The 1 ms timer request is balanced on pause/minimize transitions; game clock and sampling are unchanged. Actual DIB-backed memory DC benchmark in CI compares pixel-identical output and CPU time; it does not certify hardware GDI speed. Integrated via PR #8; follow-up selector cleanup and message-wait fixes passed CI. See the continuation checkpoint for measured results and limitations.


## Phases 6–7 and current continuation checkpoint

The packed-tile renderer (PR #9), compiler and bulk-TIMA comparisons, and optional Land 1 compact fallback (PR #10) are documented in [OPTIMIZATION-STATUS.md](OPTIMIZATION-STATUS.md), with exact measured medians, validation, native build sizes, and remaining release gates. The checkpoint supersedes the initial roadmap above. The final normal build remains speed-oriented; --small-aot is an opt-in footprint tradeoff for all four editions. No commercial data is tracked.
