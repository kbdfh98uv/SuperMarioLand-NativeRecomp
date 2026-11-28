# 0.2.0-rc1 — validation checklist

The four-edition Win32 collection is a release candidate, not a claim of complete game accuracy or certified Windows 95 compatibility.

- [x] Shared engine and separate edition executables, selector, portable compiler, GUI ZIP importer and private hash-checked inputs.
- [x] Per-edition preferences, controller mapping, FPS display, backup repair, exclusive save locking and error handling.
- [x] ROM-free CI for candidate code at 74d079e: Linux tests and Windows builds/launches of both Land 2 frontends, backup recovery, lock, preferences and selector.
- [x] Candidate source at 74d079e: cross-compiled both Land 2 editions with locally supplied actual game inputs and both Land 1 editions with synthetic cartridges on Linux.
- [x] Real-input headless Land 2 regression on 74d079e: each edition matched the interpreter on 1,500 frames from new save and 1,500 frames after reopening it (6,000 frames total), including cumulative video/audio hashes and complete SRAM.
- [x] Baseline Land 1 gameplay regression results documented in PR #1.
- [ ] Re-run Land 1 real-input regressions on this candidate (the supplied archive contains Land 2 only).
- [ ] Full playthroughs of both Land 2 editions and real Windows graphical gameplay.
- [ ] Measure real gameplay CPU, RAM and FPS on target low-end hardware using the benchmark script.
- [ ] Verify physical gamepads and actual Windows 95 compatibility.

A preliminary Linux x86-64 headless run on an Intel Xeon Platinum 8573C (1479fcc, same guest engine as 74d079e) recorded these two-pass wall times, including hash comparison workload:

| Edition | Interpreter | AOT | AOT peak RSS observed |
|---|---:|---:|---:|
| Land 2 | 0.427 s | 0.374 s | 1,824 KiB |
| Land 2 DX | 1.436 s | 1.337 s | 2,684 KiB |

These are one local run per mode, not statistically robust estimates, target-device FPS, or memory measurements of the Win32 frontend. AOT trades additional lookup-table memory for speed; no new engine optimization is claimed. Windows measurements can be collected with stability/benchmark-windows.ps1.

No private ROM, patch, save, generated game code or playable binary is distributed. The new Linux frontend is developed independently of the Win32 binary. Its X11/ALSA build, selector, keyboard, save and configuration code are in linux/. Actual Linux audio devices and physical gamepads still require hardware validation.
