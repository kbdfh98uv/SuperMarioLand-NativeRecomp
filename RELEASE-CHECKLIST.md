# 0.2.0-rc1 — validation checklist

The four-edition Win32 collection is a release candidate, not a claim of complete game accuracy or certified Windows 95 compatibility.

- [x] Shared engine and separate edition executables, selector, portable compiler and private hash-checked inputs.
- [x] Baseline real-input Land 2 replays (title, slot, map, level and save reopen) and Land 1 regression results documented in PR #1.
- [x] Save transaction protection and ROM-free CI on the previous baseline (PR #2, commit 62dd666).
- [ ] Verify latest commit CI (including synthetic native Windows launch).
- [ ] Repeat real-input regression replays on the candidate; complete both Land 2 editions.
- [ ] Measure real gameplay CPU, RAM and FPS on target low-end hardware using the benchmark script.
- [ ] Verify physical gamepads and actual Windows 95 compatibility.

No private ROM, patch, save, generated game code or playable binary is distributed. Linux remains a host for building/testing; a native Linux graphical frontend is a separate platform project. No CPU/AOT optimization claim is made without measurements and equivalent gameplay results.
