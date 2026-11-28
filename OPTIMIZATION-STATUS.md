# Optimization status / continuation checkpoint

Updated 2026-11-28. Resume here before starting a new optimization. Numerical results are host measurements, not claims about i486 hardware. The detailed history and benchmark commands are in [PERFORMANCE.md](PERFORMANCE.md).

## Integrated / retained

| Work | State | Evidence |
|---|---|---|
| CGB tile background | Integrated PR #4 | 1.239646 -> 0.447007 s, hash-free host CPU; randomized and directed scanlines |
| LTO | Integrated PR #5, optional | Small/inconsistent host speed differences; normal default unchanged |
| Win32 CRT memory primitives | Integrated PR #6 | 160-byte copy 0.023191 -> 0.004348 s, fill 0.009676 -> 0.003148 s, compare 0.019518 -> 0.006359 s in isolated host microbenchmark |
| Muted APU output | Integrated PR #6 | Identical APU state/resumed samples; 26.3% less APU-only CPU, whole-engine DX not consistently faster |
| Small Land 2 dispatch | Integrated PR #7, optional | Final generated source real-input hash/SRAM checks and Linux/Win32 CI passed; large size reduction; default unchanged |
| Win32 GDI damage and pause timer | PR #8, pending revised Windows CI | Routine viewport-only invalidation; 777,600 margin pixels removed at 1920x1080; pixel partition test; actual memory DC benchmark in CI |

PR #6 CI: https://github.com/kbdfh98uv/SuperMarioLand-NativeRecomp/actions/runs/46188672304 (passed). Real-input 26 Land 1 regressions and 6,000 Land 2 frame hashes/SRAM passed. Muted/unmuted replay matched. Seven-run whole-engine CPU medians DMG old/audible/muted .252241/.251123/.245972 s; DX .417276/.411322/.424239 s. Do not extrapolate isolated APU acceleration to total CPU.

PR #7 CI: https://github.com/kbdfh98uv/SuperMarioLand-NativeRecomp/actions/runs/46189128437 (passed). Generated normal vs compact ELF sizes: Land 2 1,738,480 -> 608,024 bytes; Land 2 DX 3,311,344 -> 1,128,216 bytes. Seven-run normal/LTO/compact CPU medians DMG .254860/.252940/.265350; DX .419964/.427248/.421544. Prior prototype peak RSS (five repetitions) DMG 1792 -> 1132 KiB, DX 2488 -> 1556 KiB. Actual cross-linked Win32 compact executables DMG 582,144 bytes, DX 1,105,408 bytes; historical normal builds 1,714,176 and 3,287,040 bytes. PE subsystem 4.0; KERNEL32, USER32, GDI32, WINMM only. No Windows 95 execution claim. Use --small-aot only when footprint matters; standard predecoded profile remains default. See PERFORMANCE.md for commands.

## Rejected / deferred after measurement

Separate real-input hashed replays passed for these prototypes. Seven rotating hash-free runs per configuration, Linux x86-64; compare medians only within a batch.

| Experiment | Land 2 (baseline -> candidate CPU seconds) | Land 2 DX (baseline -> candidate CPU seconds) | Decision |
|---|---:|---:|---|
| HRAM-first | .263572 -> .252542 | .407046 -> .419683 | reject unconditional change |
| Page region switch | .263572 -> .255968 | .407046 -> .416493 | reject |
| 16-entry page classification | .263572 -> .261426 | .407046 -> .422866 | reject |
| Cached 4 KiB pointer pages (mapper/VRAM/WRAM invalidation, DMA guard and I/O fallback) | .254339 -> .256666 | .416854 -> .430554 | reject; added cache coherence and overhead |
| Inline 13 ALU helpers | .243651 -> .251834 | .412589 -> .418413 | reject |
| Specialize constant LDH/absolute LD8 | .243651 -> .249108 | .412589 -> .415949 | reject |
| Split AOT ROM/RAM guard | .243651 -> .250269 | .412589 -> .413067 | reject |
| CGB sprite clipped/direct/transparent row path | n/a | .407046 -> .416104 | reject |
| Event-free tick fast path | .263596 -> .261840 | .406595 -> .424446 | reject; 200,000 complete randomized DMG/CGB tick state comparisons pass |

No rejected candidate is compiled in production. The event-free path retained per-tick counter updates, not a cached deadline scheduler. The differential experiment is preserved in stability/experiments/event-free-tick.py and test-tick-differential.c; run with python3 stability/experiments/event-free-tick.py. It tests equivalence to the current tick implementation, not conformance to original hardware. It is independent of private game data.

## Compiler and flag liveness

Land 1 actual emitted C contains real ALU calls and grouped ticks. An initial conservative dead-flag candidate is to eliminate a register/immediate CP only when immediately followed by another register/immediate CP without a label, tick, memory read, call, or other statement. Both write all flags and neither reads old flags. Static scan found 22 emitted occurrences (mono) and 209 (DX). These are source-site counts, not measured execution counts. Prototype completed: remove only those adjacent direct CP calls from a temporary copy of generated rom.c, without moving ticks. All 26 reference cases passed. Seven-run medians mono .509 -> .502 s, DX 1.559 -> 1.629 s. ELF sizes mono 2,109,048 -> 2,109,056 bytes, DX 3,986,456 -> 3,982,368 bytes. Reject this narrow peephole: tiny size change, inconsistent speed, DX slower. No production codegen change; broader liveness remains open.

Clang 17 host benchmark, changing only generated rom.c: monochrome -Os 0.467 s (ELF 2,109,048 bytes; object 3,520,736) vs -O2 0.512 s (ELF 2,260,600 bytes; object 5,644,456), seven runs, both legacy cases pass. Keep -Os as default. DX -Os 1.436 s (ELF 3,986,456 bytes; object 6,002,824) vs -O2 1.455 s (ELF 4,363,288 bytes; object 10,233,648), seven runs, 24 DX/held-out regressions pass under each flag. Both editions retain -Os: smaller code and no demonstrated benefit from -O2. Remaining flag liveness and -O3/target tuning are not yet certified.

## Resume order / completion gate

1. Check PR #8 and its Windows/Linux run 46189407266. The actual GDI DIB benchmark step passed on run 46189407266; full Windows job was still executing. PR head 78560057735fc120b90d08c500f4a66046609a7e bounds resize/minimize requests via async Win32 calls and polls for state. Revised run 46190027531 is pending. Verify actual GDI benchmark log (pixel equality, time medians) and launch/resize/pause/minimize smoke tests. Only integrate after success; if a speed regression is substantial, split and re-evaluate viewport/timer changes independently.
2. Evaluate broader codegen flag liveness and additional compiler options only if profile evidence justifies it; the conservative adjacent-CP and -Os/-O2 experiments are complete. Keep only demonstrated improvements. For broader flag liveness, preserve all flags across ticks, labels, calls, memory side effects and interrupt boundaries; no full pass implemented yet.
3. Add per-component profile evidence before attempting a more invasive deadline scheduler. The rejected per-tick fast path is not evidence against all scheduling strategies; any cached deadline implementation must invalidate on relevant writes, preserve timer edge/reload and speed-switch behavior, and compare full machine state. Prioritize proven hot spots over speculative changes.
4. Evaluate whole-engine Win32 CRT/viewport/timer benefits on physical target hardware; complete Linux graphical/audio and Win32 input/audio tests, complete all four playthroughs and build final Windows/Linux artifacts locally from private inputs. Record frame latency/CPU/RSS, executable sizes and imports. Never track or upload private ROMs, patches, generated game code, or ROM-bearing binaries. i486-compatible compilation is not proof of working on an actual 486/Windows 95 system.

The project is not a final release. The production defaults retain the known-good CPU/memory/PPU timing paths.
