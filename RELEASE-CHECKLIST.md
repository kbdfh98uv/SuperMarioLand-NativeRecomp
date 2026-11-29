# 0.2.0-rc1 — validation checklist

The four-edition Win32 and Linux collection is a release candidate, not a claim of complete game accuracy or certified Windows 95 compatibility.

- [x] Shared engine and separate edition executables, selector, portable compiler, GUI ZIP importer and private hash-checked inputs.
- [x] Per-edition preferences, controller mapping, FPS display, backup repair, exclusive save locking and error handling.
- [x] ROM-free CI for candidate code at 74d079e: Linux tests and Windows builds/launches of both Land 2 frontends, backup recovery, lock, preferences and selector.
- [x] Candidate source at 74d079e: cross-compiled both Land 2 editions with locally supplied actual game inputs and both Land 1 editions with synthetic cartridges on Linux.
- [x] Real-input headless Land 2 regression on 74d079e: each edition matched the interpreter on 1,500 frames from new save and 1,500 frames after reopening it (6,000 frames total), including cumulative video/audio hashes and complete SRAM.
- [x] Baseline Land 1 gameplay regression results documented in PR #1.
- [x] Repeated all 26 Land 1 actual-input regressions (2 mono, 12 DX, 12 held-out DX) on the candidate using exact hash-matched inputs recovered from user-provided private archives.
- [x] Repeated all 6,000 Land 2 actual-input regression frames on the unchanged guest engine; video/audio hashes and SRAM match.
- [x] Native Linux builds and 120-frame Xvfb graphical smoke tests succeeded for all four actual editions (silent build, no hardware audio validation).
- [x] [Final Linux/Windows PR CI](https://github.com/kbdfh98uv/SuperMarioLand-NativeRecomp/actions/runs/46185093282) passed: all four synthetic Linux windows, light mode persistence, save repair, native selector launches and Win32 builds. Integrated in PR #3.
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

## Post-merge checkpoint

- [x] Rebuilt the four private-input Windows executables and selector; PE32 4.0 and import metadata checked.
- [x] Rebuilt four silent Linux executables and selector; 120/120 Xvfb frames per edition.
- [x] Repeated 26 real Land1 reference cases and 6000 real Land2 replay frames at the pre-cache production revision.
- [x] Recorded candidate measurements and rejected bounded deadline performance adoption; preserved its reproducible experiment.
- [ ] Post-merge CI green on the exact final main revision.
- [ ] Real private ELF32 acceptance measurements, physical i486/Windows 95 and real ALSA/gamepad verification.
- [ ] Full playthroughs and final release certification.
