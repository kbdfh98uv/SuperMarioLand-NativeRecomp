# Super Mario Land Native Collection

This branch targets 0.2.0. The Windows builder produces one standalone Win32 game per edition and a 32-bit game selector. All games use the same CPU, PPU, APU and presentation sources.

| Build target | Edition | Cartridge | Battery save |
|---|---|---|---|
| `mono` | Super Mario Land Rev 1 | DMG, MBC1 | — |
| `dx` | Super Mario Land DX 2.0 | CGB, MBC5 | `smldx.sav` |
| `sml2` | Super Mario Land 2 USA/Europe v1.0 | DMG, MBC1 | `sml2.sav` |
| `sml2dx` | Super Mario Land 2 DX 1.8.1 USA/Europe | CGB, MBC5 | `sml2dx.sav` |

To import a private ZIP or folder without renaming files manually, run `python importar_roms.py "path/to/inputs.zip"` first. Only supported hashes are copied into the ignored local input directory.

Open **Abrir compilador.cmd** and choose one edition or **Coleccion completa (4 ediciones)**. The builder validates every selected input before compiling. See the [input names and hashes](roms/README.md). From the command line, `python compilar.py --game all --jobs 2` builds all four. The default and `--game both` build the two Land 1 editions.

Open **salida/Coleccion.exe** to play. It enables the editions present alongside it, starts the chosen game with that directory as its working directory, then exits. You can move the folder to another PC. Keep the save files there when moving an existing collection. Games also use the executable directory when launched directly. Save updates flush a temporary file before publication, preserve a correctly sized backup if the main file is truncated, repair the primary on the next save even if SRAM has not changed, and report failures on exit. Backups are not game-checksum validated. Battery-backed games hold an exclusive lock file for the lifetime of the process, so two instances cannot write the same save; the OS releases the lock even after a crash. The empty lock file may remain. The per-edition .cfg stores window size, sound, light mode and stretch preference. F4 displays actual game-frame and rendered-frame rates; legacy Windows joystick buttons 1/2/3/4 map to A/B/Select/Start, with stick or POV directions. Controller input is ignored without focus. To build just the menu, use `python compilar.py --game selector`.

## Verification

The Linux headless replay uses the same CPU dispatch, PPU and APU as the Land 2 Win32 builds. It compares cumulative video and audio hashes after each frame and the complete 8 KiB SRAM after each pass against an interpreter run. Each game and execution mode uses an isolated save directory, and the runner reports the first divergent frame. It checks the title, file selection, map and first level, then reopens the save in a fresh process and repeats the input. Each edition runs 1,500 frames per pass. The two Land 1 editions retain their existing replays.

After preparing the private inputs locally, run:

```sh
python preparar_roms.py --game all
python stability/probar-coleccion.py
# Or test one Land 2 edition only:
python stability/probar-coleccion.py --game sml2dx
python stability/probar-hibrido.py
```

GitHub Actions tests save-transaction failures, builds and launches both Land 2 Win32 frontends using synthetic cartridges, checks exclusive save locking and preference persistence, and launches substitute Windows executables to exercise game selection without private inputs. Both Land 2 editions remain experimental pending a full playthrough. Compatibility with Windows 95 hardware remains unverified.

## Measure actual Windows gameplay

Run `powershell -NoProfile -ExecutionPolicy Bypass -File stability/benchmark-windows.ps1 -Game sml2 -Seconds 60` after building that edition. The script starts the local game, enables F4 stats, samples CPU (100% = one logical core), working set, private memory, peak working set and FPS each second, and writes CSV in `registros/`. Play normally while it runs. Missing FPS samples are blank (e.g. before the first title update); paused/background samples are not representative of gameplay. It leaves the game open for safe saving. Results depend on hardware and input sequence and are not comparable to synthetic CI timings.

## Native Linux frontend (experimental)

Requires a Linux X11 session or XWayland, a C/C++ compiler, Python 3, pkg-config, Xlib and ALSA development headers. On Debian/Ubuntu/Mint: `sudo apt install build-essential python3 pkg-config libx11-dev libasound2-dev`. On Arch: `sudo pacman -S --needed base-devel python libx11 alsa-lib`.

After importing your private inputs, run `python3 linux/build.py --game all --jobs 2` (or use mono, dx, sml2, sml2dx, both). Executables go to `salida-linux/`; launch the desired edition directly or open the native Coleccion selector (which replaces itself with the selected game). Each save uses the executable directory and the same format as Windows. Never copy over a save while the game is running. Keyboard: arrows, X/Z, Enter, Shift; P/Esc pause, M mute, F2 light mode, F3 stretch, F4 FPS, F11 fullscreen (requires a compatible window manager). Audio uses ALSA nonblocking playback and falls back to silent play if no device is available. Per-edition settings use the same binary format as Windows. Linux legacy joystick devices /dev/input/js0 through js3 are detected automatically (override with SML_JOYSTICK); F5 toggles controller input. Buttons 1/2 map to A/B, 3/4 or 7/8 to Select/Start. Physical controller mapping and audio hardware remain unverified. Windows behavior is unchanged. No SDL.

For a silent build without ALSA development headers, add `--no-audio`. This is a build-time option, distinct from the runtime `--mute` switch.
