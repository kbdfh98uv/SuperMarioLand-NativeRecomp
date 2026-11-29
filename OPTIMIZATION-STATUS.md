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
| Win32 GDI damage and pause timer | Integrated PR #8; selector-test race fixed | Routine viewport-only invalidation; 777,600 margin pixels removed at 1920x1080; pixel partition test; actual memory DC benchmark in CI |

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

Clang 17 host benchmark, changing only generated rom.c: monochrome -Os 0.467 s (ELF 2,109,048 bytes; object 3,520,736) vs -O2 0.512 s (ELF 2,260,600 bytes; object 5,644,456), seven runs, both legacy cases pass. Keep -Os as default. DX -Os 1.436 s (ELF 3,986,456 bytes; object 6,002,824) vs -O2 1.455 s (ELF 4,363,288 bytes; object 10,233,648), seven runs, 24 DX/held-out regressions pass under each flag. Both editions retain -Os: smaller code and no demonstrated benefit from -O2. Broader flag liveness remains open. Later compiler experiments are recorded in phase 6 and the closing checkpoint.

## Historical resume order / completion gate (superseded by closing checkpoint)

1. GDI is integrated; Windows selector-test teardown race fixed at 56d130a. Main runs 46190341650 and 46190456500 passed. PR #8 run 46190027531 failed ONLY in selector test file removal after a successful child launch, not GDI. DIB-backed GDI median CPU time at 1080p: .109375 -> .093750 s on PR, .125000 -> .109375 s on main; 800x600 .031250 -> .031250 s in both. Equal pixels. This is a memory DC benchmark with coarse CPU timer, not physical old hardware.
2. Evaluate broader codegen flag liveness and additional compiler options only if profile evidence justifies it; the conservative adjacent-CP and -Os/-O2 experiments are complete. Keep only demonstrated improvements. For broader flag liveness, preserve all flags across ticks, labels, calls, memory side effects and interrupt boundaries; no full pass implemented yet.
3. Add per-component profile evidence before attempting a more invasive deadline scheduler. The rejected per-tick fast path is not evidence against all scheduling strategies; any cached deadline implementation must invalidate on relevant writes, preserve timer edge/reload and speed-switch behavior, and compare full machine state. Prioritize proven hot spots over speculative changes.
4. Evaluate whole-engine Win32 CRT/viewport/timer benefits on physical target hardware; complete Linux graphical/audio and Win32 input/audio tests, complete all four playthroughs and build final Windows/Linux artifacts locally from private inputs. Record frame latency/CPU/RSS, executable sizes and imports. Never track or upload private ROMs, patches, generated game code, or ROM-bearing binaries. i486-compatible compilation is not proof of working on an actual 486/Windows 95 system.

The project is not a final release. The production defaults retain the known-good CPU/memory/PPU timing paths.


## Phase 6 — profile-guided second PPU optimization (PR #9)

Baseline source 83b75a6 (engine identical to 56d130a). GNU gprof instrumented 12 runs per edition (18,000 frames, new/resume alternating, hashing off). Flat self-sample fractions (approximate, sampling/instrumentation bias and possible attribution artifacts): DMG draw_dmg_span 27.06%, AOT 18.83%, tick 11.77%, render_scanline 9.41%; DX draw_cgb_span 48.66%, tick 12.16%, AOT 11.35%, render_scanline 5.95%. This prioritizes further PPU improvements over a speculative cached-deadline rewrite. Raw host profiling is not old-PC profiling.

DMG hoists tile address setup and handles leading/trailing partial tiles separately; full tiles use explicit compiler builtins for four-byte copies even with freestanding -fno-builtin. CGB aligned spans expand four source bits into packed color-index bytes, with portable endian fallback; raw framebuffer, RGB, priority and flip semantics unchanged. Partial path unchanged. Independent DMG previous-tile-loop differential and previous CGB pixel reference match 40,000 randomized lines plus directed CGB cases.

Actual local Land 2, GCC 14.2, Xeon Platinum 8573C, nine rotating runs of 3,000 frames, CPU time inside loop, no hash/printing; separate full hash/SRAM validation per build:

| Variant | Before (s) | After (s) |
|---|---:|---:|
| DMG -O2 -fno-builtin, inline copy only | .379446 | .260557 |
| DMG -O2 -fno-builtin, split spans + inline copy | .379446 | .253813 |
| DMG -O2, inline copy only | .298971 | .279114 |
| DMG -O2, split spans + inline copy | .298971 | .284074 |
| CGB -O2 -fno-builtin, packed four | .415897 | .324880 |
| CGB -O2, packed four | .411013 | .315741 |

No-builtin runs use host libc, not the custom Windows CRT. Retain split DMG for freestanding target, small host difference; retain CGB (23.18% less CPU time with normal flags). Source blob IDs matched local test sources. Real-input Land 1 26 cases and Land 2 6,000 frames against interpreter passed. Four real native Linux builds with --no-audio and Xvfb (120 drawn frames each) passed. PR #9 Linux/Win32 CI 46190951659 passed and was merged. Actual graphical audio hardware not validated.

Compiler whole-engine comparison on pre-PR #9 baseline (same GCC/host, 9 rotating repetitions):
| Edition | O2 (s) / bytes | O3 (s) / bytes | Os (s) / bytes |
|---|---|---|---|
| Land 2 | .261694 / 1738480 | .266989 / 1750544 | .348948 / 1730416 |
| Land 2 DX | .424537 / 3311344 | .410783 / 3323408 | .527005 / 3303280 |

Hashes and SRAM match for all variants. Keep O2 default; O3 not consistently faster, Os loses too much speed for ~8 KiB savings. These are headless ELF sizes; not Win32 metrics. Use stability/benchmark-engine.py --profile for subsequent profiles and compiler experiments, or --runtime-variant for a runtime-only comparison. Reproduce second PPU comparisons with stability/benchmark-ppu-packed.py --baseline-ref 56d130a --runs 9 (add --no-builtin for the freestanding-like experiment).

Bulk TIMA arithmetic candidate is preserved in stability/experiments/timer-bulk.py. It replaces repeated increments only after the first falling edge, preserving reload and interrupt semantics. 200,000 full-state differential ticks pass including 1..65535-cycle spans. Run without private inputs, or export experimental source with --export /tmp/timer-bulk.c and benchmark using stability/benchmark-engine.py --runtime-variant /tmp/timer-bulk.c. No production timer changes.


Post-merge main run 46191256364 failed the Windows minimize smoke check after successful GDI pixel validation and DX launch. The paused/minimized message wait mask 0xbf omitted QS_SENDMESSAGE (0x40). Use QS_ALLINPUT (0xff), preserving non-busy waiting, and require a bounded synchronous WM_NULL round trip in both paused and minimized states. Minimize/restore via posted WM_SYSCOMMAND. Revised main CI 46191632414 passed both Linux and Windows. This addresses a real responsiveness risk rather than suppressing the smoke test.


## Phase 7 — small AOT fallback for Land 1 (integrated PR #10)

The same optional profile is extended to Land 1, preserving the default specialized fallback and the original block-recompiled rom.c. Prototype changes only the fallback AOT source, with --small-aot; both variants pass all 26 real reference runs, and separate full SRAM comparison passes for every run. Clang 17, rom.c -Os, other host files -O2, seven alternating repetitions without frame hashing (mono: both 6000-frame gameplay patterns plus startup; DX: all twelve variant-zero level entrances). CPU time includes input replay and tiny checkpoint/report overhead.

| Edition | Normal ELF bytes | Small ELF bytes | CPU s normal -> small |
|---|---:|---:|---:|
| Land 1 | 2109080 | 1814240 | .968 -> 1.013 |
| Land 1 DX | 3986488 | 3212416 | 1.510 -> 1.589 |

Size reductions 13.98% and 19.42%; measured slower by 4.65% and 5.23%, respectively, so keep default unchanged. New benchmark-land1-small.py validates checked-in hashes and full SRAM before timing. Exact generator wrapper reproduced both tested Land 1 bodies and byte-identical Land 2 output. Linux and Windows CI 46191952229 passed; merged as a489fab. No old-machine performance claim.

## Closing checkpoint — integrated PRs #9 and #10

### Retained optional footprint profile

Real-input Win32 PE32 sizes, normal vs compact fallback, final PPU and message-wait changes:

| Edition | Normal bytes | Compact bytes | Headless peak RSS normal -> compact (KiB) |
|---|---:|---:|---:|
| Land 1 | 2008064 | 1713664 | 2428 -> 2100 |
| Land 1 DX | 3805696 | 3031552 | 3696 -> 3012 |

RSS is the median of five alternating runs of one real reference pattern (mono) or variant-zero level-zero entrance (DX). These are not full frontend RSS or target-device measurements. Default build retains the faster specialized fallback. Compact is now supported by all four editions; Land 1 still uses its original block recompiler. Seven-run hash-free timing and all 26 reference checks per profile plus full SRAM are recorded above.

### Further rejected experiments

After the second PPU optimization, nine alternating real-input 3000-frame CPU-time runs with GCC on Linux x86-64: bulk TIMA normal -> candidate Land 2 .254308 -> .274344 s, DX .347215 -> .347009 s. All separate hashed replays and SRAM match. Reject arithmetic bulk increment in production: regression in DMG and no meaningful DX gain. The 200000-state differential harness is retained. This is not an implementation or a rejection of every possible cached-deadline scheduler.

Clang 17 Win32 -mtune=pentium comparison for both Land 2 editions: identical executable bytes vs normal build. No default flag change. Host -O2/-O3/-Os measurements in phase 6; Land 1 -Os remains preferred for generated block code. No claim of i486 speed from either experiment.

### Local build verification

Real private inputs, normal profile, final PPU and message-wait source: all four Windows executables cross-linked using i486-targeted Clang/LLD 17; PE32 x86, OS/subsystem 4.0, imports only KERNEL32, USER32, GDI32 and WINMM. Selector only imports first three. Native Linux x86-64 builds used --no-audio; Xvfb smoke checks drew 120 of 120 requested frames in each edition and exited cleanly.

| Edition | Win32 bytes | Linux silent ELF bytes |
|---|---:|---:|
| Land 1 | 2008064 | 2554504 |
| Land 1 DX | 3805696 | 4239680 |
| Land 2 | 1716224 | 1744176 |
| Land 2 DX | 3289088 | 3317048 |
| Selector | 5120 | 17472 |

PR #10 preserves the exact previous normal generated bodies; its synthetic Linux/Windows CI passed, and the actual Land 1 compact fallback was cross-linked and validated headlessly as above. No private inputs, generated game data, or game-bearing executables uploaded. Use the builders locally with validated private inputs.

### Next work / release gate

1. Re-profile the current normal PPU engine before further optimization; only pursue additional memory, sprite or AOT alternatives if a measured hotspot warrants them. Existing page/cache/constant-address/sprite/ALU experiments are rejected, not active production code.
2. General flag liveness and a cached-deadline scheduler have not been implemented. The narrow adjacent-CP and two tick candidates are rejected by measurements. Any new algorithm must prove all observable instruction boundaries, DMA and timer edge/reload behavior, speed transitions, interrupts and memory effects; compare full state before enabling it. Do not call these lines complete or claim speedup from discarded experiments.
3. Physical i486/Win95 execution and performance, actual Win32 display/audio/input tests, Linux ALSA audio and full playthroughs of all four games remain unverified. No 32-bit Linux development runtime or Wine in this host. Final release certification requires those checks on the intended devices. Cross-link and metadata checks alone are insufficient. Source builds are ready for further validation, not a certified final release.

CI evidence: PR #9 46190951659; fixed main 46191632414; PR #10 46191952229 — all successful Linux and Windows. Check the latest main workflow before resuming.


## Second external audit (2026-11-28): measurement correction

The external audit highlights that x86-64 host CPU-time rejections do not establish the behavior of i486 cdecl builds. Reopen ABI-sensitive experiments after measuring dynamic host instructions in an actual ELF32 i386 executable compiled with -march=i486. Count Ir in the frame region with Callgrind, excluding hash calculation, process startup and save I/O. This remains a proxy, not CPU cycles, cache costs, or physical Windows performance.

New benchmark: stability/benchmark-ir32.py. CI uses disposable synthetic cartridges with ALU, WRAM and HRAM traffic, 60 new + 60 resumed frames, all profile hashes/SRAM checked separately. Local real-input mode uses the existing private Land 2 generated sources and 1500+1500 frames, without uploading them. Example: python3 stability/benchmark-ir32.py --game sml2; add --runtime-variant /tmp/candidate.c to compare another runtime. Requires GCC multilib, Valgrind and 32-bit loader debug symbols. Synthetic findings must not be presented as game measurements.

GDI benchmark now uses 600 frames per sample, high-resolution monotonic elapsed time (QPC on Windows), plus separate process CPU-time samples. The previous single 15.6 ms CPU-timer step is insufficient evidence of a reliable speedup. Pixel-equivalence and removed margin work remain valid; no production rendering changes in this phase.

Next: verify this measurement infrastructure in CI, run actual private inputs when a 32-bit environment is available, reconsider ALU/LDH/io-pointer caching and the tick fast path by instruction count before a general deadline scheduler. Benchmark sprite-dense Land 1 DX scenes separately. Physical target-device measurement and integer scaling remain open. No new performance claims before data.


### Audit follow-up: target-proxy controls and predeclared gate

First GCC ELF32 non-PIE synthetic run 46201994364 successfully measured normal/LTO/small Ir: DMG 165110332 / 148520570 / 185358584; CGB 194226994 / 177672040 / 214475246. LTO decreases Ir 10.05% / 8.52%; compact increases Ir 12.26% / 10.43%. Synthetic only; these are NOT game results and do not change defaults.

Revised proxy uses Clang by default, explicit -fno-pic -fno-pie, -no-pie, -march=i486, no SSE, freestanding, no stack protector, function/data sections, fixed ELF32 ET_EXEC verification. LTO uses LLD; benchmark-only non-LTO object wraps executable memcpy/memset/memcmp references with the exact win95/crt-memory.h implementations. Host loader, system calls and other C-library/compiler-runtime helpers remain Linux, not Win32. Report executable .text separately from file bytes (debug/data), Ir, Bc, Bi, Bcm/Bim, I1mr, D1mr/D1mw. Separate I1/D1 8 KiB each, 4 ways, 16-byte lines; selectable 4/8/16 KiB. This is a sensitivity model, not the unified cache or branch behavior of a real 486. Bc counts executed conditional branches, NOT taken branches; Bcm/Bim are simulated predictor misses, not 486 timings. --trace-dir optionally keeps uncompressed instruction/jump dumps and objdump disassembly locally for future dynamic taken-branch/mul/div analysis. Do not claim those counts until a parser has been validated against known execution sequences. Never upload private traces/disassembly.

Predeclared screening rule for a speed-oriented candidate: at least 5% fewer Ir in EACH real Land 2 edition, no more than 2% increase in .text, I1 misses no more than 5% higher at the same simulated configuration, identical video/audio/SRAM and targeted state regressions. Synthetic passes only nominate candidates. Compare other instruction mixes and caches, use physical target measurements before changing defaults; size-oriented optional profile has a different tradeoff. Threshold is deliberately conservative and not a hardware-cycle model. One deterministic measured new/resume pair per configuration, separate hash validation. If Callgrind cannot run on a host, native perf or QEMU-user/plugin are future alternate measurement backends, not implemented or needed for current CI.

Historical GCC run used -fno-pie and -no-pie; do not assume PIC overhead was present. No function-level dump was retained in the original job. Reproduce with stability/benchmark-ir32-legacy.py --synthetic, same engine, compiler flags and workloads, printing exclusive per-function costs and PIC/PIE macro status. Revised threshold allows at most 2% .text growth, fixed before real-input results. LTO can absorb functions into callers, so changes in exclusive function counts are not causal decompositions; inclusive counts overlap and must not be summed. The Clang measurement remains independent.


### Guest-opcode denominator and compiler resources

Run 46203976224 passed all three jobs. Each 60-frame synthetic phase has 526679 physical gb_tick calls and 117038 each gb_read8/gb_write8 calls, in both GCC and Clang modes. The synthetic loop contains exactly two data reads and two data writes per iteration, so equality is expected; the counts are not representative of the real game's instruction mix. GCC and Clang LTO tick self counts are distinct (32100899 vs 32100839 for DMG; equal only when rounded to 60.95 per call). The revised Clang proxy measured DMG normal/LTO 167233364/146166794 Ir, .text 26126/25723, I1mr 1714/1384; DX 199061192/176163766 Ir, .text 26190/25627, I1mr 54378/1898. Synthetic cache conflicts/layout dominate these tiny workloads; no approval of real-game LTO yet.

--guest-count uses an independent diagnostic executable with existing GB_AOT_COUNT HIT/MISS and a conditional interpreter opcode counter. Counted and uncounted hashes/SRAM must match, and only uncounted binaries run under Callgrind. MISS counts fallback entries, not interpreted instructions. The denominator is AOT hits plus interpreter decoded opcodes in Land 2; not ticks and not a validated all-instruction denominator for Land 1 block code. Diagnostic x86-64 local real-input runs (Clang -O2, private inputs, 1500 frames per phase) matched uncounted video/audio/SRAM:

| Edition/phase | AOT hits | Fallback entries | Interpreter opcodes |
|---|---:|---:|---:|
| Land 2 new | 5038555 | 60000 | 126000 |
| Land 2 resume | 5038362 | 60000 | 126000 |
| Land 2 DX new | 6188387 | 54760 | 114996 |
| Land 2 DX resume | 6194799 | 54760 | 114996 |

These are guest diagnostic counts, NOT measured 32-bit host instructions or native/guest ratios for real games. The private local host lacks Valgrind and i386 development files and rejects a minimal static ELF32 executable with Exec format error. Do not upload ROMs, patches, generated sources or binaries to public CI. On a compatible local Linux x86 host with multilib, Clang/LLD, Valgrind and GNU time, prepare private Land 2 inputs and run python3 stability/benchmark-ir32.py --function-report --guest-count --build-metrics. GNU time reports elapsed time and peak child RSS for each serial compile/remaining-sources-plus-link stage, not summed concurrent memory and not exclusively linker RSS. Real-input text/I1 acceptance gate remains unchanged. Land 1 requires a separate block-code opcode counter and frame-only profile around coverage.c game_frame calls, preserving -Os on rom.c, and all 26 reference cases; that implementation is still pending. Selective inlining and deadline candidates remain pending until comparable real-game host data. No production default change.


### Real-input interpreter histogram and optional RAM profile experiment

Each row of the real-input table above represents 1500 frames; total 3000 per edition. Guest decoded opcodes per frame 3442.9723 / 4204.3927 (Land 2 / DX). These counts are not physical tick counts: HALT, IRQ and DMA can add or aggregate ticks. Synthetic CPU duty is much higher; do not extrapolate the synthetic function mix.

New optional diagnostic GB_INTERP_PC_HIST (with GB_AOT_COUNT), exposed via --guest-count --pc-hist, records the pre-fetch PC without extra bus reads. Reset just before replay. Sum must equal interpreted opcode count. Real-input histogram and existing GB_AOT_PROFILE trace both confirmed all interpreted opcodes are in one HRAM OAM DMA routine: six PCs, two repeated 40 times per invocation. Land 2 1500 routine invocations / 126000 decoded instructions per replay; DX 1369 / 114996. Both new/resumed phases match these counts. Diagnostic video/audio/SRAM match baseline. Trace bytes not tracked.

Local-only experiment: feed the existing generator the private GB_AOT_PROFILE observations from the two phases; temporary output in a different directory (same edition basename), no change to production or private input files. Both real editions then report zero interpreter opcodes and zero fallback entries in these replays, with identical guest totals, all video/audio hashes and full SRAM. No general proof of all gameplay coverage; guarded RAM cases keep safe fallback. The optional aot/<game>.trace mechanism is already supported by preparar_roms.py.

Nine alternating 3000-frame headless Clang -O2 x86-64 CPU-time runs, hashing disabled, separate hash and full SRAM checks: Land 2 normal .280697 s / profile .275131 s (1.98% reduction); DX .384236 s / .436826 s (13.69% increase, noisy samples with significant overlap). Normal -> profiled ELF bytes 1731352 -> 1735448 and 3304216 -> 3308312. No consistent speed benefit, no change to default generated dispatch. No 32-bit real-input counts, cache or cycle measurements: host rejects ELF32, qemu-i386 and Valgrind unavailable. Re-evaluate with compatible private x86 host or QEMU plugin before adopting. Do not infer performance solely from zero fallback. Land 1 full block counters and real instruction-class profiles remain pending.

Previous diagnostic CI 46205728647 passed. The new PC histogram revision requires CI verification.


### Real-input scanline TSC measurements (no -pg)

PR #11 merged at 8a6c9b5; histogram CI 46206210167 passed. The local PPU, runtime and replay blobs matched main (a2bca877, 4b1fc4e9, 12836c86). Clang 17 -O2, Xeon Platinum 8573C x86-64, pinned to logical CPU 3. Nine rotated repetitions per edition/profile, 1500 new + 1500 resume frames per repetition. Separate uninstrumented, full scanline and background/sprite split builds, all 3000-frame video/audio hashes and full SRAM identical. Timed loops omit hashing. LFENCE/RDTSC/LFENCE brackets, median of 10001 empty intervals per process subtracted per measured interval, TSC frequency calibrated against CLOCK_MONOTONIC_RAW (~2.30 GHz). ~45 ticks/interval, ~2.82 us/frame for the full scanline measurement; split has two intervals per line. Actual 431988 rendered lines per 3000 frames in both editions (143.996/frame). TSC elapsed ticks are not actual core cycles. Interrupts/preemption and changes in generated code can perturb timings.

| Component (us/frame) | DMG median [min,max] | DX median [min,max] |
|---|---:|---:|
| Uninstrumented engine CPU | 88.65 [86.64,95.99] | 109.78 [102.82,144.76] |
| Full-scanline instrumented engine CPU | 97.57 [93.13,109.29] | 118.47 [110.92,162.34] |
| Corrected complete scanline render | 18.76 [17.35,21.23] | 33.83 [31.47,43.82] |
| Background/window (split diagnostic) | 11.41 [10.58,12.09] | 25.87 [25.32,35.50] |
| Sprite selection and render (split diagnostic) | 7.81 [7.37,8.61] | 8.17 [7.51,33.51] |

Full scanline medians corrected TSC ticks/frame 43137 / 77814. Background/window timing is inclusive, not exclusive draw_cgb_span. Rendering does not include all PPU event/register/HDMA work. DX split background vs sprites ~76/24% of the sum of the two component medians; rare large outliers in DX split runs. The instrumented full render is ~19.2%/28.6% of its own median engine CPU time; using uninstrumented denominator yields rough ~21.2%/30.8%, not an exact share.

gprof discrepancy investigated by repeating the same -pg executable, 20 real replay phases (30000 frames) per edition, hash-free, moncontrol around the loop, and summing the process clock readings: DMG 5.750356 s (191.68 us/frame) vs histogram 1.63 s; DX 7.715108 s (257.17 us/frame) vs histogram 2.32 s. Earlier DX histogram 2.11 s/30000 = 70.33 us/frame was sampled coverage, not total engine CPU. The gmon histogram covers only executable address range (original DX 0x400000..0x40bb68, 100 Hz); readelf confirms mcount imported from glibc, outside this range. Thus instrumented overhead and other external execution are not fully represented. Cannot isolate their individual costs from this data. Earlier uninstrumented DX .384236s/3000 =128.08 us/frame falls inside the new uninstrumented run range, not directly comparable to gprof totals. No claim that gprof percentages are a lower bound; bias may act in either direction.

Conclusion: investigate CGB background/window span costs ahead of sprite-only tuning for these paths, but do not infer i486 cycle/instruction proportions from Xeon timings. Need real 32-bit benchmark privately. No production engine changes or private data committed.


### Real-input CGB palette access audit and single-palette feasibility

Temporary diagnostic copies of runtime, PPU and replay, with unchanged production blobs (gbrt.c 4b1fc4e9, ppu.c a2bca877, replay 12836c86). Clang -O2 x86-64, real private Land 2 DMG/DX inputs, two 1500-frame replays (new/resume) per edition. Log bus attempts at gb_read8/gb_write8 for FF68..FF6B, classify LCD on LY<144 / LCD on VBlank / LCD off, record DMA blocking and pending sync delta. Compare cached RGB before/after actual data register write; no timing or extra bus accesses. Separate parallel 6-bit index diagnostic tracks actual final BG/OBJ index at every rendered pixel; asserts its palette resolves to original RGB at rendering, then compares against using one palette at game_frame return. All video/audio hashes and full SRAM identical to uninstrumented reference in each run. No private ROM, logs or generated code committed.

DMG: zero reads and writes to all four registers, all 3000 frames. DX: new/resume give identical counts, each 1500 frames:
- visible LCD on: FF68 14, FF69 836, FF6A 15, FF6B 1011 writes (1876 total); effective RGB changes BG 523, OBJ 691. In total 18 affected frames per phase. No reads, DMA blocked accesses or pending sync at access.
- VBlank: FF68 4, FF69 256, FF6A 3, FF6B 141 writes (404 total); RGB changes BG 242, OBJ 125. Four frames per phase. LCD off: zero accesses.
- Visible data writes are in modes 0 and 2, none in mode 3; six index writes in mode 3 per phase. At presentation, 183 rendered scanlines across 18 frames have a palette different from their render-time palette. This is conservative since not every entry is necessarily used. Actual parallel-index test: 5769 mismatched pixels across 82 lines and 13 frames per phase; max 1426 pixels in frame index 513. Six unrendered scanlines per phase excluded from pixel comparison; frame indices zero-based. Single final palette would be incorrect in 26/3000 DX frames. This rejects unconditional single-palette 8-bit CGB presentation for the tested workload, not all indexed designs. Consider palette-version/line snapshots, or switch to RGB on frames with actual palette changes, carefully preserve previously rendered lines and mid-frame changes. Do not claim faster until measured on real workloads. No inference about Land 1 DX (not measured) or other game paths. Prioritize OAM selection and/or background spans if hybrid complexity is not justified.


### Deadline experiment (AOT-only conservative first pass)

Prior PR #15 CI 46214233362 all green. Tick-cold/edge synthetic Ir changes DMG -3.72/-6.24%, CGB -3.12/-5.24%. With active TIMA, DMG -3.99/-1.39%, CGB -3.40/-1.18%. Edge fails the 5% gate on active TIMA. Preserve prior candidates for real private i486 profiling; no main merge.

New deadline candidate in stability/experiments/deadline-aot.py, only compact Land 2 generated AOT, no production code changes. Whitelist register/flag-only handlers; defer cycles until earliest PPU mode boundary or next TIMA edge. Flush before every other opcode, RAM guards, dispatcher exit and interpreter fallback. Immediate regular ticks when DMA, RTC, speed-switch countdown, pending EI/IRQ, halted/stopped/frame_done, LCD off or existing pending sync; no debug-mode deferral. All deferred cycles are bounded by the next event and flushed at the original instruction boundary at which it occurs. 200000 randomized sequences of 1-16 ticks passed local full CPU/PPU/APU/RAM/DMA/RTC/IRQ state comparator, including stopped-state agreement after every tick and full state after flush. Not a general scheduler for arbitrary hardware and Land1 block code, no claim of complete correctness beyond tested scope.

Clang17 -O2 Xeon x86-64 pinned CPU3, nine alternating 3000-frame real replays per edition. All video/audio hashes and full SRAM match. CPU seconds min/median/max:
- DMG normal .253346/.259847/.268793; deadline .276523/.282811/.296978 (+8.84% median).
- DX normal .316338/.322441/.334013; deadline .339125/.341518/.371996 (+5.92% median).
ELF file bytes 1731352 -> 1739712, 3304216 -> 3312576. Non-overlapping observed host ranges; the conservative candidate is slower. ELF32 synthetic tests and active-TIMA comparison requested before screening decision. Real 32-bit counts unavailable on local host. Do not infer full general scheduler impossible; broader safe bus/IRQ-aware invalidation might change balance. Keep this candidate isolated. No private code generated from ROMs, profiles or binaries tracked. Run python3 stability/benchmark-ir32.py --deadline-experiment --guest-count --build-metrics --function-report for local real-input 32-bit measurement.
### Tick cold-path candidates (not a deadline scheduler)

PRs #12/#13/#14 most recent completed CI runs 46210696000, 46213269872, 46213820951 all green. Their production acceptance remains blocked by real-input ELF32 instruction/cache measurements. This branch starts from unchanged main, not a stack of unaccepted candidates.

New independent tick experiment: do not duplicate the full event-free test or defer observable state. Variant cold outlines RTC, OAM DMA and speed-switch countdown (noinline). Variant edge also outlines the existing TIMA edge loop, executing it only when a timer edge occurs. DIV, frame counters, PPU synchronization, interrupt checks and delayed EI keep their existing order and semantics. No production source changes. Each passed 200000 full-state comparisons on x86-64 using the old reference tick body and existing full-state comparator augmented with zero cycles, odd cycles outside DMA, pending sync, cycle wrap and long advances. New ELF32 test and two synthetic workloads: original ALU/fixed RAM loop and the same loop with TAC enabled at a 16-T-cycle period. No guest IRQ enabled in that latter synthetic loop. Run python3 stability/benchmark-ir32.py --tick-experiment --guest-count --build-metrics --function-report with private inputs for actual measurements. Use --synthetic --timer-workload for the active-TIMA screening case. Real acceptance and general deadline scheduler remain open. Do not sum synthetic improvements across branches.


Real private Land 2 validation: same source blob 4b1fc4e9 as main, Clang17 -O2 pinned logical CPU 3, nine rotated 3000-frame measurements per edition/configuration; all 1500 new + 1500 resumed video/audio hashes and full SRAM identical. CPU seconds min/median/max:
| Edition/mode | Seconds | ELF bytes |
|---|---|---:|
| DMG normal | .252731/.254736/.301464 |1731352|
| DMG cold | .248353/.258720/.291363 |1731432|
| DMG edge | .248411/.251761/.261368 |1731472|
| DX normal | .316633/.320582/.331488 |3304216|
| DX cold | .307485/.313626/.344214 |3304296|
| DX edge | .306736/.314804/.331960 |3304336|
Small mixed x86-64 effect: cold +1.56%/-2.17% CPU time, edge -1.17%/-1.80% (DMG/DX). Overlapping ranges; no consistent host performance decision. Candidate generator published blob 445d54ea9432a65128082f84b045b86d91ff90a7 matches tested local file. No private input or binary uploaded. Real 32-bit acceptance, Land1 block-code tests, and general deadline scheduler remain pending.
### Selective AOT inlining experiment

Separate experimental branch; no production runtime/default changes. --inline-experiment compares normal, LTO, AOT-only always-inline ALU (13 flat helpers extracted verbatim from gbrt.c), fixed-WRAM/HRAM read/write fast paths, and both. Header is injected only during AOT compilation; all other translation units use the unchanged runtime. HRAM accessible during DMA, fixed WRAM only when DMA inactive, all other addresses fall back to original functions. Existing independent guest count and video/audio/SRAM checks apply. This is a synthetic screening experiment, not evidence of real i486 performance. Real input locally: python3 stability/benchmark-ir32.py --inline-experiment --guest-count --build-metrics --function-report. Real-input acceptance unchanged. PR12 CI green; PR13 previous combined CI Linux jobs green, Windows pending when inspected.

CI 46213539006 dynamic instruction-count job passed. Clang18 ELF32 i486, 120 synthetic frames (1053358 guest opcodes in every mode):
| Edition/mode | Ir | .text bytes | I1mr |
|---|---:|---:|---:|
| DMG normal |167233364|26126|1714|
| DMG LTO |146166794|25723|1384|
| DMG ALU inline |164541464|26222|996|
| DMG memory inline |148273208|26430|1432|
| DMG both |143591648|26510|942|
| CGB normal |199061192|26190|54378|
| CGB LTO |176163766|25627|1898|
| CGB ALU inline |194730736|26254|528|
| CGB memory inline |179398806|26462|488|
| CGB both |175185396|26542|474|
Combined synthetic screening passes: Ir -14.14%/-11.99%, .text +1.47%/+1.34%. Memory-only also passes; ALU-only does not. These synthetic loops heavily favor fixed RAM, so no production acceptance. Real private Land2 replays on x86-64 Clang17 -O2 (3000 frames per mode, 7 rotated repetitions) all video/audio hashes and full SRAM match:
| Edition/mode | CPU seconds min/median/max | ELF file bytes |
|---|---|---:|
| DMG normal |.253776/.256766/.274916|1731352|
| DMG ALU |.252321/.258067/.265835|1735448|
| DMG memory |.259110/.268390/.284940|1735504|
| DMG both |.259737/.267357/.295871|1735504|
| DX normal |.317218/.328458/.343154|3304216|
| DX ALU |.319281/.321979/.340307|3308312|
| DX memory |.321092/.323224/.525257|3308368|
| DX both |.322013/.329268/.335143|3308368|
No consistent speed win on host. Keep candidate separate until real 32-bit data. Independent differential test locally passed 1048576 binary ALU combinations (operands and carry), 1024 unary cases, 196608 randomized 16-bit/offset cases and 16642 memory read/write cases across fixed/banked WRAM, HRAM and boundary registers with DMA active/inactive. New 32-bit differential test CI required. PR13 combined CI 46213269872 all jobs passed, still draft. Next compare tick fast path by actual instruction count, not synthetic extrapolation. No production changes or private inputs published.
### Candidate: cache sprite selection by scanline (not accepted yet)
### CGB indexed hybrid candidate (experimental only)

Separate source patch, applied by stability/benchmark-cgb-hybrid.py in a disposable directory. Do not apply to release sources: it changes the CGB framebuffer representation and display contract; existing Windows/Linux frontends have not been adapted. Before any effective palette write, materialize only pending indexed lines using the old colors. Track lines individually so skipped or partially rendered frames preserve historical RGB. When all 144 lines are valid under the current palette, expose the 8-bit surface (64 colors) and copy the palette; otherwise resolve remaining lines and present RGB. Keep existing RGB storage, plus approximately 404 bytes of PPU fields. No memory footprint reduction claimed. BG priority remains separate.

Clang 17 -O2 pinned logical CPU 3 on Xeon x86-64. Independent baseline, indexed candidate and candidate forced RGB. 40,000 random and 1296 directed line tests plus 5760 line slots with palette changes/partial draws passed. Land 2 DX two 1500-frame replay phases, all hashes and full SRAM equal for each configuration. Land 1 DX all 24 level/reference cases (both variants) match independent reference and full SRAM. Land 2 DX: 2956 indexed / 44 RGB frames; Land 1 DX: 22165 indexed / 83 RGB frames summed across 24 independent replay processes.

Hash-free CPU seconds, min/median/max (9 rotated repetitions Land 2 DX, 7 Land 1 DX, twelve variant-zero cases for timing):
- Land 2 DX: original .338635/.343377/.350576; indexed .317239/.325148/.335608 (5.31% lower median); forced RGB .341048/.347559/.355301 (1.22% higher).
- Land 1 DX: original 1.451/1.473/1.554; indexed 1.327/1.354/1.405 (8.08% lower); forced RGB 1.442/1.458/1.611 (1.02% lower).
ELF file bytes normal/candidate 3304216/3308544 and 3986488/3990776. These engine-only timings exclude actual GDI/X11 display work and do not establish 32-bit Ir, old-device gains or memory savings.

Run CC=clang python3 stability/benchmark-cgb-hybrid.py --self-test without ROMs; with locally prepared private generated sources, run --game both. The patch is anchored to fd13708 (pre-OAM-cache main); do not blindly apply to another runtime. New ROM-free Windows DIB experiment compares 8/32-bpp source at 320x288 and 640x480 into 8/16/32-bpp memory targets, 7 alternating repetitions of 300 frames, QPC and CPU medians/ranges, destination-equivalence check. No real display performance claim until measured. PR #12 OAM cache CI 46210696000 green but still separate, awaiting real 32-bit gate. Candidates not combined or adopted. No commercial inputs or generated files tracked.


### Combined indexed CGB and OAM candidate, frontend adapter

PR #12 and initial PR #13 both all-green (46210696000, 46212577790). GDI memory DC experiment, 300 presents per sample, seven alternating repeats, destination-equivalent pixels in all six combinations. QPC seconds normal/indexed: 320x288 8bpp .3551376/.0169033; 16bpp .1145987/.0183205; 32bpp .017482/.0154787; 640x480 8bpp .3629233/.0293821; 16bpp .1242582/.0336218; 32bpp .0543887/.0304627. This is a modern Windows memory target, not hardware display or Win95 timings. RGB palette conversion on low-depth memory surfaces may dominate; real presentation including palette updates still requires validation.

Added incremental experimental patch, not applied to production. Combine exact OAM candidate with existing hybrid CGB patch. Win32 chooses DIB source bits 8 or 32 and supplies 64 RGBQUAD colors for indexed frames; DMG remains 4 colors. X11 accepts indexed CGB by resolving palette per pixel in the existing scaling loop (no X11 speed claim). Reset clears published pointers. Combined differential test: 40000 random lines, 1296 directed lines, 28800 consecutive lines with OAM changes, partial/complete DMA and 5760 palette/partial-draw slots including OAM changes passed locally. Both DX real editions all hashes and full SRAM match across four modes. Headless benchmark (same pinned Xeon, Clang17 -O2, Land1 rom.c -Os), 9 rotated Land2DX / 7 Land1DX repetitions:
- Land2DX normal .317789/.323715/.344964, OAM .299976/.307513/.325425, hybrid .305495/.307272/.330597, combined .277734/.281248/.296588 seconds min/median/max. Combined median 13.12% lower.
- Land1DX normal 1.384/1.391/1.420, OAM 1.251/1.272/1.315, hybrid 1.277/1.305/1.364, combined 1.225/1.246/1.296. Combined median 10.42% lower.
These are engine CPU measurements only, not sum of previous independent savings or an i486 acceptance result. Real DX inputs private, no ROM/code generated from ROM published. Use stability/benchmark-cgb-combined.py --self-test or --win32 (synthetic only; launches on Windows), or without flags for private real-input four-mode comparisons. New CI pending. Main remains unmodified.


## Post-merge validation checkpoint

The OAM scanline cache is now part of production (#12); the indexed CGB output, combined output adapter, selective inlining, tick cold-path and bounded AOT deadline changes are retained as **experiments**, not automatically enabled release optimizations. Merging the experiment harnesses does not accept their runtime changes. The original branch CI runs for #12–16 completed successfully. The subsequent merge of #13 exposed a patch-base conflict in the ROM-free hybrid test: its patch expects the pre-OAM runtime. Both disposable experiment harnesses now normalize that base by reversing the exact OAM patch only when its reverse check succeeds, and otherwise require the forward check to succeed. This preserves the intended normal/OAM/hybrid/combined comparisons and never reverses production source in place.

Bounded deadline scheduling (#16) is rejected for performance adoption: measured synthetic ELF32 Ir increased 1.68%/1.14% (DMG/CGB) and 5.92%/5.16% with active TIMA; real x86-64 CPU also increased 8.84%/5.92%. Full-state checks pass, but correctness alone is not a performance win. A broader deadline scheduler remains unproven.

A private counted Land2 flag-write audit (1500 new + 1500 resumed frames per edition, matching video/audio/SRAM) found potential overwritten complete-flag writes of 123216/123216 DMG and 128659/128731 DX per phase; adjacent counts 89153/89153 and 95406/95478; no CP candidates in either edition. These are diagnostic opportunities, not verified dead flags across observable hardware events or a measured optimization. Do not introduce risky removal for this narrow result.

All 26 private Land1 reference cases and both 3000-frame Land2 interpreter regressions were rebuilt and repeated at fd13708; four Win32 executables plus selector and four silent Linux executables plus selector were rebuilt. Each Linux title drew 120/120 frames in Xvfb. OAM-only and combined DX candidate cross-builds remain separately testable. Neither physical Windows 95 compatibility nor real i486 speed is certified. The local execution host cannot run ELF32 and lacks Valgrind/qemu-i386/Wine and ALSA headers. Real-input 32-bit acceptance, physical audio/controls, full playthroughs and final release certification remain outstanding. Never publish private game inputs or game-bearing binaries to CI.

The first post-merge CI also found duplicate `--timer-workload` registration and two AOT compile steps targeting the same object, potentially overwriting the deadline variant with baseline code. The consolidated benchmark now registers a single timer switch, makes the three experiment selectors mutually exclusive, and compiles the selected AOT source exactly once with the selected flags in both timed and separately counted builds. This repairs the harness; it does not change the engine.


## Pentium 133 MHz / Windows 98 SE optimization candidate

User measurement in 86Box at 100% speed: Super Mario Land light mode 39 processed/19 drawn FPS maximized with sound, 50–58 processed FPS in a small window with sound, 60 processed FPS in a small window muted. These are actual user observations, not physical Pentium hardware results. Source baseline 6db1d36, OAM cache already integrated. No changes to guest CPU timing or ROM inputs.

- Win32 pacing rebases when work overruns instead of discarding an entire native-period slot; retains normal phase and minimum half-period separation between frame starts. 600 simulated 18ms frames: original 29.86 FPS, revised 55.56 FPS; 100000 randomized deadline invariants. Not an actual Win98 performance measurement.
- F5 (default on in candidate): routine frame direct client DC, native-resolution device-compatible bitmap, upload only on changed frames, then StretchBlt with COLORONCOLOR. WM_PAINT retains exposure/resize/margin repair. Original path selectable; cached path fails closed on errors or display depth below 16 bits. No new DLLs. F7 (default on): group two consecutive 22050Hz stereo PCM blocks per WaveOut submission, target two queued buffers when available; F7 restores single-frame submission. May add up to one frame of input-to-audio latency, queue correction can differ from single-frame mode. No change to APU sample rate or format.
- 32-bit bounded PCM quotient/remainder fast path, general fallback; 60000 differential periods with 1MHz/10MHz/1GHz clocks and randomized correction: exact samples and remainder.
- APU edge quotient guarded fast path, constant mix gains, exact signed power-of-two wave attenuation, blocks of eight samples only when no length/env/sweep/frequency event can occur. 50000 randomized audio frames with mute/resume, register writes and retriggers: exact samples and full APU state against independent baseline. Nine alternating 30000-frame synthetic APU timings in local Clang17 x86-64 -O2 -fno-builtin: baseline .129261/.121226/.118792/.122147/.135612/.124118/.122299/.119960/.158722 s; candidate .093243/.092777/.097580/.092941/.101013/.101664/.095201/.098352/.172796 s. Median .122299/.097580 s (20.2% reduction, last pair noisy). No measured Pentium speed claim.
- F6 writes per-second *.perf.csv in exe folder while enabled: CPU+PPU, APU, paint, PCM+WaveOut, waits, saves, deadlines, empty/queued/dropped audio, cached/direct blits, dimensions, modes. Coarse timeGetTime wall-clock intervals, not independent CPU-cycle counters; GDI may defer work. Off by default; F6 toggles.
- Four Win32 PE32 cross-builds using private verified inputs, old-system imports only. Candidate branch; actual guest Windows98 A/B test and GDI/Win32 CI pending. No private ROM, IPS, generated code or executable committed.

All four actual-input regressions repeated after final APU changes: 26 Land1 legacy/held-out cases passed; 6000 Land2 frames matched interpreter video/audio/full SRAM. Final four Win32 executables 2014208/3811840/1722880/3295232 bytes. All PE32, subsystem 4.0, no new DLL dependencies. The initial branch CI failed because the old CGB patch touches game.c, which now includes profiling hooks. Historical patch experiments in CI run in a pinned detached pre-Pentium worktree; the production smoke tests still run on the current candidate. No silent patch conflict or overwrite. Added actual Windows synthetic F5/F6/F7 smoke and CSV check. Actual real-game Win98 execution still unverified.


### Pentium follow-up: select GDI backend using measured source/target formats

PR17 CI 46219398662 all green. All twelve Windows memory-DIB cached/direct comparisons had equal pixels; 150 presentations per sample (5 alternating repetitions). 640x576 8->16 direct .0173458 s vs cached .0292805 s; 8->32 .015427/.0347253; 32->16 .0625537/.0307485; 32->32 .0323719/.0332655. This motivates default AUTO: direct DIB for 8-bit sources and 24/32-bit outputs, compatible bitmap for RGB32 on 15/16-bit targets; no caching on palettized displays. F5 still toggles fast presentation vs legacy WM_PAINT. F8 cycles AUTO/direct/forced-cache independently; CSV adds gdi_mode (0/1/2) and display_bits. Driver-specific old Windows behavior still requires the user's A/B tests. Cache the viewport on size/display/aspect changes instead of doing GetClientRect and aspect calculations for every routine frame. 192 ROM-free policy checks pass locally; new Win32 smoke exercises all three modes. A proposed unrouted-channel APU mixing bypass passed 50000 differential audio frames but showed no consistent host timing advantage (all-routed median baseline .077201 vs candidate .078862 s), so reverted, retaining tested PR17 APU. No claims of new Pentium FPS measurements. 


### Pentium adaptive presentation candidate (unmeasured on Win98)
User-provided 27.6-second CSV at 640x414, sound on, fixed half-rate: 41.1 processed FPS / 20.5 drawn FPS, 21.2 ms per GDI draw, 8.45 ms mean CPU+PPU+APU work, and 20% waiting. Candidate: one period of bounded timing debt, adapt light mode between 1/2, 1/3 and 1/4 draws from measured whole-frame costs over 24 frames, with 10% recovery hysteresis. F9 optionally caps the centered viewport at 320x288 (session-only). CSV includes stretch, actual viewport, cap and current stride. F2 off remains full drawing; Linux retains fixed light mode. No APU or guest timing changes. Win98 actual FPS, audio, color depth and GDI comparisons still require guest tests; no physical hardware or real ROM acceptance claimed.
