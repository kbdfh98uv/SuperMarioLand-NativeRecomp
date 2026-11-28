# Native Collection — experimental phase 1

This branch adds an initial Super Mario Land 2 DMG build target using the existing Win32 frontend and hybrid AOT runtime. It is not a validated release.

- Land 1 Mono and DX retain their existing names and the `both` option.
- `python compilar.py --game sml2 --jobs 2` builds Land 2 from a locally supplied `roms/sml2.gb`. The GUI also exposes the experimental option.
- `--game all` builds the three variants.
- Land 2 saves use `sml2.sav`, separately from `smldx.sav`.
- The AOT address space separates ROM offsets from RAM, including 512 KiB cartridges.
- No game files, generated sources or binaries are distributed.

Reference for the supported ROM revision: https://github.com/sp00nznet/supermarioland2-recomp (MIT; same recompiler family). No upstream game-derived code is copied.

Acceptance before merging: CI passes, locally build all three targets, test Land 2 boot, file selection, map and gameplay, save/restart and compare both Land 1 variants against existing regressions. Full playthrough and actual old Windows testing remain outstanding. Land 2 DX and standalone collection launcher are later milestones.
