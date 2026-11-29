# Copilot Instructions for Interface_LCD

## Big picture architecture
- Runtime is **engine + dynamic UI plugin**: `main.cpp` starts `PlayerEngine`, then loads a `.so` plugin via `dlopen` (`createPlugin`/`destroyPlugin`).
- Core domain is in `core/` + `src/`: CD I/O, ALSA output, playback, spectrum analysis, MusicBrainz metadata, Bluetooth scan/connect.
- UI logic is concentrated in `plugins/player_champagne/lcd_interface_plugin.cpp` (large file); it consumes `PlayerEvent` callbacks and sends user intents back via `engine_->executeCommand(char)`.
- Plugin contract is in `core/plugin_interface.h` (`IPlayerEngine`, `IInterfacePlugin`, `PlayerEvent`, `DECLARE_PLUGIN`).
- Data flow: input (touch/mouse/remote) -> plugin command char -> engine command queue -> CD/audio/Bluetooth actions -> `PlayerEvent` back to plugin for rendering.

## Build, run, test workflows
- Configure/build:
  - `cmake -S . -B build`
  - `cmake --build build`
- Primary dev launch: `./lanceur.sh` (uses `build/cdplayer` + `build/plugins/player_champagne.so`).
- Installed launch path: `./cdplayer.sh` (uses `/usr/local/bin/cdplayer` + `/usr/local/lib/interface_lcd/plugins`).
- Useful runtime flags (passed to `cdplayer`): `--plugin`, `--device`, `--touchscreen`, `--mouse`, `--verbose`.
- Plugin harness (no real CD engine): build target `plugin_harness`, run `./build/plugin_harness --mouse` to validate plugin load/event plumbing.
- AVRCP remote test utility: `./build_test_tikkey.sh` then `./tikkey_remote.sh` (root required for `/dev/input/event*`).

## Resource and plugin conventions
- Plugin resources are bundled in `plugins/player_champagne/ressources.bin` and loaded at plugin init; if you change `plugins/player_champagne/ressources/**`, run `./regenerate_ressources.sh`.
- Plugin resolves resources from these roots: local `./plugins/player_champagne` and installed `/usr/local/lib/interface_lcd/plugins/player_champagne`.
- Keep plugin export ABI unchanged: must provide `createPlugin` and `destroyPlugin` (via `DECLARE_PLUGIN`).
- CMake target names matter:
  - shared plugin target: `player_champagne` -> outputs `build/plugins/player_champagne.so`
  - executable: `cdplayer`

## Command/event protocol you must preserve
- Engine command chars used across UI and remote include at least:
  - playback/CD: `d e p s n b + - q`
  - Bluetooth/UI actions: `t i o`
- `PlayerEngine::update()` emits periodic `TRACK_CHANGED` while playing; plugin depends on this for live LCD progress updates.
- `CD_INSERTED` includes disc + track metadata; `CD_METADATA` may follow with MusicBrainz fields. Preserve this two-event behavior when refactoring.

## Bluetooth/AVRCP integration points
- Output/input device scans and connect/disconnect live in `src/BluetoothManager.cpp` (shells out to `bluetoothctl`).
- AVRCP remote handling is plugin-side (`bluetooth_remote.h` + JSON `remote_control` in `ressources.json`).
- Remote key mappings are config-driven (`key_mappings` -> `action` + optional `key_event` char sent to engine).
- `expect` is optional but improves pairing reliability (`install_expect.sh`).

## Project-specific gotchas
- This repo has both dev and installed launch scripts; choose commands based on whether you run from `build/` or system install.
- `main.cpp` and `plugin_harness.cpp` both implement plugin path fallback order; update both if changing plugin naming/location policy.
- Cache paths are not fully unified (`~/.cache/interface-lcd` and `~/.cache/cdplayer` both exist in code); avoid assumptions when adding persistence.
- `install_dependencies.sh` contains older run hints (`interface_lcd` binary name); trust `CMakeLists.txt` targets and launcher scripts first.
