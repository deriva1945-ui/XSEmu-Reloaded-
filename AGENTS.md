# AGENTS.md — the map of XSEmu

> **XSEmu Reloaded** (from 2026-12-07): a modified XSEmu. Runners: LarpCity's larp only (`larp` for NVIDIA,
> `larp-amd`); the launcher writes larp's NVIDIA driver profile itself (`launcher/src/core/NvidiaProfile`,
> `--nvidia-profile check|apply|remove`); 13 languages (`launcher/i18n/`, `launcher/src/core/Language`,
> `scripts/i18n_sync.py`). What changed: `docs/reloaded/CAMBIOS.md`; credits: `CREDITOS.md`; plan and
> report: `docs/reloaded/PLAN.md`, `docs/reloaded/INFORME.md`. The tests build in upstream XSEmu's runner
> list (`scripts/test_data/upstream_catalog.json`) to try the logic on every kind of runner; the real list
> is checked by `tst_runnercatalog` and `scripts/check_runner_catalog.py`. Windows build: `scripts\build-windows.cmd`.

XSEmu is a Windows launcher for Xbox Series X|S (GDK) games and the runners that play them, plus the
new XSEmu Core, which is being rebuilt from scratch in `core/`. This file says where everything
lives, what it is for, where its tests are, and how to build and test it. A PR that adds, moves or
removes a path updates the nearest AGENTS.md in the same PR: for a path inside a Core crate, that
crate's own (`core/crates/<crate>/AGENTS.md`); for any other path, this file.

Rules for every change: [CONTRIBUTING.md](CONTRIBUTING.md) (PR size, description sections, commits,
licences). No game files, console SDK headers or binaries, keys or dumps in the repository, ever.

## Top level

| Path | What it is for | Tests |
|---|---|---|
| `launcher/` | XSEmu Launcher, the Qt 6 desktop app (C++17): game library, runners, saves, settings, in-game view, self-update. [launcher/README.md](launcher/README.md) is its guide. | `launcher/tests/` (ctest) |
| `core/` | The new XSEmu Core (Rust + D3D12), its own Cargo workspace: one crate per module under `core/crates/`. Design: [docs/core/ARCHITECTURE.md](docs/core/ARCHITECTURE.md). See the core/ section below. | `cargo test --workspace` in `core/` (unit tests beside the code) |
| `runners/` | `catalog.json`, the runner catalog: every runner the launcher offers, where people get it (`source`: GitHub, Fluxer, Discord or a website, with a link when known), its pin, its mirrors, how it runs, how it loads mods (`mods`) and how it fares on Linux (`linux`: support level, a Linux pin, its Wine prefix recipe); the launcher fetches it from main on GitHub at start (raw, else through GitHub's API), caches it and builds it in as the offline fallback. `catalog.schema.json` is its schema. `diagnosis-rules.json` (Reloaded, plan 3; schema `diagnosis-rules.schema.json`) holds the rules that name a larp session's likely cause, built into the launcher. `tuning-rules.json` (Reloaded, plan 5; schema `tuning-rules.schema.json`) holds the changes Analyze my PC proposes, built in. Adding a runner is a PR against `catalog.json` ([launcher/README.md](launcher/README.md#the-runner-catalog)). | `scripts/test_check_runner_catalog.py`, `launcher/tests/tst_runnercatalog.cpp` |
| `docs/` | `launcher-linux.md` (the launcher on Linux: each runner's support level, how a Windows runner starts through umu-run, Proton or Wine in its own prefix, how the run is tracked and stopped, and what is untested), `core/ARCHITECTURE.md` (the Core's design: process model inside the launcher, module map, memory model, GPU and shader paths, telemetry contract, ray-tracing toggle, build order), `launcher-protocol.md` (the launcher ↔ Core protocol over `--control-pipe` / `--progress-json`; `tst_protocol` checks the examples in it), `launcher-saves.md` and `launcher-wgs-format.md` (save formats the Saves page reads and writes, and the automatic sync between runners), `launcher-mods.md` (the mod library, load order and conflicts, how a run gets a game's mods, and how each runner loads them), `self-update-test.md` (proving the self-update end to end on Windows), `releases/<tag>.md` (what is new in a release; `release.yml` opens that release's body with it). | via the launcher tests; `scripts/test_package_release.py` for `releases/` |
| `scripts/` | `package_release.py` (builds a release's assets and `xsemu-manifest.json`; `XSEmuReloaded` names, and the AlicuecanoV6 mod menu in `mods\AlicuecanoV6` checked against its `paquete.json`), `make_icon.py` (draws `assets/logo/XSEmu.ico` and `xsemu-discord-512.png`, the logo asset for Discord, from `xsemu-mark.svg`, stdlib only; `--check`), `configure-launcher-release.ps1` (configures a release build), `build-linux-appimage.sh` (the Linux launcher as an AppImage, with linuxdeploy at pinned versions), `pin_runners.py` (moves runner pins in `runners/catalog.json`, asking a runner's mirrors when its own forge refuses), `check_runner_catalog.py` (checks the catalog against its schema and rules), `check_diagnosis_rules.py` (Reloaded, plan 3: `runners/diagnosis-rules.json` against its schema and rules), `check_tuning_rules.py` (Reloaded, plan 5: `runners/tuning-rules.json` likewise), `gen_larp_settings_map.py` (Reloaded: `runners/larp-settings-map.json`, which LARP_* variable is which key of larp's `settings.ini` or `menu_style.ini` by larp version, read from larp's source on GitHub; run with `python -I`, `--check`), `runner_catalog.py` (the catalog's path and its one canonical writer), `gen_gfx10_opcodes.py` and `extract_gfx10_vectors.py` (the shader decoder's opcode tables and test vectors), `wording_sweep.py` (the takedown-risk wording sweep: lists any wording about one console title, its publisher, own-copy or release-state talk, and checks that none is left and that no text people see names the community mirror's host or XSEmu's own download mirror (the R2 bucket); `test_wording_sweep.py` runs it as a check), `re/` (helpers for reading console binaries: PE exports, embedded shader containers). | `scripts/test_*.py` (unittest) |
| `tools/sgdb-proxy/` | The SteamGridDB proxy the launcher's cover art goes through (Bun + TypeScript, deployed on Unkey). [Its README](tools/sgdb-proxy/README.md). | `tools/sgdb-proxy/test/` (vitest) |
| `launcher/i18n/` (Reloaded) | One JSON per language (English text → translation) for the 13 codes, in `i18n.qrc`. `scripts/i18n_sync.py` keeps the keys (`--check`, `--report`); `scripts/i18n_apply_tsv.py` and `scripts/i18n_apply_blocks.py` fill them from `scripts/i18n_data/*.tsv` and `*.blocks`; `scripts/i18n_wrap.py` and `scripts/i18n_wrap2.py` put the code's visible texts in `XT()`. | `python scripts/i18n_sync.py --check` |
| `assets/` | `logo/` (the app mark and wordmark the launcher and the README use), `readme/` (README screenshots). | — |
| `.github/workflows/` | `core.yml` (the Core: fmt, tests and clippy on Linux, clippy for the Windows target, a Windows build and tests, with WARP from NuGet so the dispatch test runs), `launcher.yml` (build and test the launcher on Windows and Linux, and build, package and start the release's AppImage on ubuntu-22.04 the way `release.yml` does), `release.yml` (a tagged release: the launcher only, the Windows zip and the Linux AppImage), `pin-runners.yml` (daily runner pin bump in `runners/catalog.json`), `sgdb-proxy.yml` (checks the proxy), `wording.yml` (the wording sweep on every pull request and push to main, whatever paths change). | — |
| `README.md`, `CONTRIBUTING.md`, `HANDOFF.md`, `UPSTREAM.md`, `THIRD_PARTY.md`, `LICENSE` | What XSEmu is; how to contribute; the current state and what is next; where the removed Cores came from and where history keeps them; every outside source and fetched runner with its licence; GPL-3.0-or-later. | — |

## The launcher (`launcher/`)

| Path | What it is for |
|---|---|
| `src/main.cpp` | Entry point: services, the main window, the command-line lever (`--state`, `--grab`, `--list-states`). |
| `src/core/` | Everything without UI, built as the `xsemu_core` library and unit tested. Runners: `Runner.{h,cpp}` (a runner's spec, tokens, the recommendation), `RunnerCatalog` (the runner list from `runners/catalog.json`: parsing and its rules, the saved copy, the built-in copy, the fetch from its addresses in turn), `RunnerManager` (install state, which runner a game runs with, install/update/move/uninstall), `RunnerSetup` (a runner's setup steps, such as larp's NVIDIA driver profile: running each as the player, as administrator only through Windows' prompt behind its `Elevator`, and what each last answered), `RunnerInstall` and `RunnerUpdate` (each falls back to a runner's mirrors in order), `RunnerDetect` (runner installs the player set up before the launcher, the games and save folders that go with them, and the background scan that finds them; on Linux also inside Wine prefixes, with homes in the prefix's AppData; `RunnerManager::adopt` takes one in place or copies it), `CustomRunner`, `Toolchains`. Running: `EmulatorController` (Play, launch checks, the control pipe), `WarmupController` (pre-cache, and XSEmu Core's `warm-up --check` after each run and warm-up, which Play's warm-up question reads), `ProcessGate`, `ProcessTree` (on Linux the tree is every process carrying its `XSEMU_TREE` tag and their descendants, so a detached wineserver is in it), `WineLauncher` (Linux: finds umu-run, Proton and Wine, picks the Proton build for the GPU, sets up each runner's own prefix from the catalog's `linux` block once, gives a Windows runner its paths on Wine's `Z:` drive, and wraps its start at Play and Warm-up; docs/launcher-linux.md), `NativeWindow`, `Protocol` (the launcher protocol's lines, v1 and v2's settings), `ProgressParsers`, `LaunchConfig`, `TitleConfig` (top-level scalars of `xcl.toml` and of the per-title Core settings file, `Paths::coreSettingsToml`). Game details' Per-game overrides: `GameOverrides` (the rows a game's runner takes: the console, a runner's switches and choices, or the Core's declared settings). Library and art: `Library`, `GameManifest`, `CoverArtService`. Mod menu (Reloaded): `ModMenu` (the AlicuecanoV6 package carried in `<launcher folder>\mods\AlicuecanoV6`, copied there at build time from `XSEMU_MODMENU_DIR`: checking its `paquete.json` SHA-256s, installing, updating and removing it beside larp.exe, with a foreign `xinput1_4.dll` kept as `.bak`; its settings live in `<launcher data>\mods\data\AlicuecanoV6`, named to the menu by `ALICUECANOV6_DATOS`; `ModLibrary` lists it as a preinstalled mod and `ModDeploy` puts it beside larp.exe for each run). Reloaded's runner tools: `RunnerReports` (a session's frame rate from the runner's window title, its `stalls.log`, and the title's crash record and dumps), `CopyVerify` (folder and file copies proven by SHA-256, all or nothing), `SaveSnapshots` (a copy of a game's saves before each session, the newest ten kept, restored from the Saves page), `CacheTools` (the runner's cache: size, backup with its GPU and driver, restore, clear; and the driver watch), `XsemuImport` (copying what the original XSEmu launcher kept, newer file wins, the other backed up). `LarpSettingsMap` (Reloaded: the built-in `runners/larp-settings-map.json`, by larp version), `LarpIni` (larp's settings.ini and menu_style.ini, read and changed line for line as larp's file.rs does), `LarpSettingsSync` (the settings with a key there written to the file before Play instead of the environment, and read back after). `GameTuning` (Reloaded: per-game changes the launcher proposes and can take back, kept under `tuning/<source>` in the game's overrides: the crash doctor by larp's exit codes, the memory assistant by VRAM, the `ttdb_graphics.ttpf` size check before Play, a release's "Cache: NONE/PARTIAL/FULL"), `DiscordPresence` (Reloaded: Rich Presence over the Discord app's local pipe, off by default and offered once at Play while Discord is open (the Library's Now playing banner), with the built-in Discord application (`kBuiltInClientId`) or the player's own under Advanced; only the game's name, time and its cover's public SteamGridDB address (`CoverArtService::publicArtUrl`); retried every 45 s during a run; the screen kept awake during a run is `EmulatorController::sessionExtras`). Reloaded's block 2: `PcCheck` (Quick Start's "This PC": Windows, the GPU and its larp, the driver, VRAM with the memory assistant, RAM, XInput pads), `ControlsIni` (larp's controls.ini read and edited in place, comments kept, `.bak` before each write, a game's own `controls-<id>.ini` through the catalog's `controlsFile` setting), `SteamShortcuts` (Steam's binary `shortcuts.vdf`, the shortcut's app id and grid art, only while Steam is closed; `--play <id>` in `main.cpp`), `SessionScripts` (the player's start and end scripts beside the run, with `XSEMU_*` variables, a time limit and their output in launcher.log), `BugReport` (the LarpCity report: the issue text, a stored ZIP of the text logs with the user's folder and name taken out, no dumps). Reloaded's block 3: `GamepadInput` (XInput from System32 read on a timer only while TV mode, the game menu or a run needs it: presses with D-pad repeat and the Back+Start chord), `SessionLearning` (the adaptive memory budget, a ladder of `GameTuning` steps under `tuning/adaptive` moved by each larp session's stalls and exit code, history in `<launcher data>/sessions/<id>.json`; and a full warm-up's time on this PC from the recorded warm-ups), `SessionCheckpoint` ("Back to before the last session": the game's overrides, its mods' order and switches and its session save snapshot, noted at each Play in `<launcher data>/sessions/<id>.checkpoint.json`), `KnownIssues` (the runner's open GitHub issues for the GPU's model, asked only on a click), `PresetSigning` (an `XSEMU-SIG:` line under a settings code: ECDSA P-256 through Windows' CNG, this launcher's key in `<launcher data>/signing/key.bin`, trusted keys by fingerprint). `SessionReport` (Reloaded, plan 3: what larp, the game and the mods left about one session, read only from where each log stood at its start: the title's `crashes.log`, `play.log`, the mod menu's `shvi.log`; with the game's video memory and the lowest free RAM, it is saved at the end of each larp run as `<launcher data>/sessions/<id>.report.json` (the one before as `.report.prev.json`), and `describe` puts it in words for Game details' "What happened" card), `Diagnosis` (the classifier: `runners/diagnosis-rules.json`, built in, checked by `scripts/check_diagnosis_rules.py`), `GpuProcessMemory` (the game's dedicated video memory from Windows' "GPU Process Memory" counter, read in the 2 s memory poll). `TuningRules` (Reloaded, plan 5: the changes Analyze my PC proposes for a game, from `runners/tuning-rules.json`, built in, checked by `scripts/check_tuning_rules.py`: facts from the scan, the runner's switches and the last two session reports; presets and "don't propose again" by revision), `TuningLog` (what was applied, in `<launcher data>/tuning-log.json`, with its way back per change and per batch, a choice the player made since kept). `PcScan` (Reloaded, plan 4: "Analyze my PC": the monitor and HDR, the CPU, the RAM's rated and configured speed from SMBIOS, the game's and cache's disks, the power plan, Game Mode, HAGS and larp's NVIDIA profile, each read with a time limit; saved in `<launcher data>/pcscan.json` and read again only when the hardware's fingerprint changes; `PcScanner` scans on the thread pool, never during a run; `PcCheck::scanItems` puts it in words). `QuietMode` (Reloaded, plan 2: while a runner plays in its own window the launcher steps aside: a lower priority, EcoQoS and a trimmed working set, restored at Idle; the UI stops its motion, and `widgets/QuietGate` holds a page's stats refreshes while the player is in the game). `GamePause` (Reloaded: the optional pause, off by default: the run's processes frozen with ntdll's NtSuspendProcess behind `ProcessFreezer`, all or nothing, never the launcher, resumed when it goes, at a crash too, and at the longest pause; the time paused left out of the time played and the session's frame rate). Mods: `ModLibrary` (the mod library in `<launcher data>\mods`: adding from a zip or folder, mapping a mod onto the game's paths, each game's load order), `ModDeploy` (a game's enabled mods for one run as the runner's catalog `mods` says: a linked folder of the game with the mods' files, plugins copied where the runner loads them, every step recorded and undone after the run). Saves: `SaveStore`, `SaveTransfer`, `SaveSync` (automatic conversion between runners at Play and at a new Runs with: the plan, the conflict rule and the per-title sync record), `SaveArchive`, `SaveImport`, `SaveNativeZip`, `SaveWgs`. Settings: `AppSettings`, `SettingsProfile`, `Paths`. Hardware: `HardwareInfo` (memory, the GPU and its driver version: DXGI on Windows; on Linux the Vulkan loader's devices, else sysfs). Updates: `UpdateService`, `Release`. |
| `src/pages/` | The pages: Library, Game details, Runners (and `RunnerUi`, `RunsWithPicker`, `CustomRunnerDialog`, `FoundInstalls`: the installs a scan found, in Runners' dialog and in Quick Start; `XsemuImportDialog`: Import from XSEmu, from both), Warm-up (pre-cache), Saves, Mods (`ModsPage`, and `ModsCard`, one game's mods in load order, also on Game details), First launch (Quick Start), the settings share/import dialogs, `ControlsDialog` (Reloaded: the controls.ini editor, from Runners), `TuningPanel` (Reloaded, plan 5: "Reloaded has analyzed your PC" in Analyze my PC's dialog), `KnownIssuesDialog` (Reloaded: the GPU's known problems, from Runners). `src/pages/settings/` holds one file per Settings section (`LinuxSection`: the Linux builds' compatibility tool; `SessionSection`: While playing, Reloaded; `AccessibilitySection`: text size, fewer animations, TV mode at start, Reloaded). |
| `src/shell/` | The frameless main window, sidebar, floating bar, in-game view (`InGameView`), launch-error dialogs (`LaunchErrors`, with the runner setup steps Play runs first), and Reloaded's TV mode (`TvMode`) and the gamepad's game menu over a run (`PauseMenu`). |
| `src/widgets/` | The component kit (Button, Badge, Card, Dialog, SegmentedControl, CoverTile, ProgressBlock, …). |
| `src/theme/` | Design tokens, light and dark palettes, the style sheet. |
| `src/app/` | Service wiring (`Services`) and the screenshot lever (`DevLever`, dev builds only). |
| `resources/` | Icons (SVG), the Qt resource file, Windows branding (`.rc`, icon). |
| `packaging/linux/` | The AppImage's desktop entry (`scripts/build-linux-appimage.sh`). |
| `cmake/` | `EmbedFile.cmake`: builds `runners/catalog.json` into the launcher as its offline runner list. |
| `tools/fake-xsemu/` | A stand-in program that speaks the launcher protocol and plays runners in tests (`FAKE_XSEMU_SCENARIO`; `settings` speaks protocol v2's settings; `FAKE_XSEMU_AWAY=1` puts a runner's window off every screen without focus, `FAKE_XSEMU_FPS_TITLE=1` gives larp's window a frame-rate title; `larp_crash` writes larp's `play.log` and an entry in `FAKE_XSEMU_CRASHES_LOG`, then exits with an access violation's code). |
| `third_party/miniz/` | Vendored miniz (MIT) for save ZIPs; provenance in its `PROVENANCE.md`. |
| `tests/` | Qt Test programs (`tst_*.cpp`, registered in `tests/CMakeLists.txt` with `xsemu_test(name [catalog])`: upstream XSEmu's runner list by default, `xsemu_catalog_real` (`runners/catalog.json`) for `tst_runnerdetect`; `tst_winelauncher` and `tst_hardwareinfo` are Linux only; `tst_tuning`, `tst_block3` and `tst_runnerfix` (an uninstall keeps the player's data, the UPDATE archive, larp's experimental switches in the crash doctor) use the real catalog too; `tst_block3ui` covers TV mode, the game menu and the text size; `tst_gamepause` the pause, with a fake freezer and one real freeze of the stand-in runner; `tst_sessionreport` covers `SessionReport` with a real run of fake-xsemu as larp (`FAKE_XSEMU_SCENARIO=larp_crash`), `tst_tuningrules` the proposed changes and their log, `tst_tuningpanel` their panel (with the setup-step stand-in), `tst_diagnosis` the rules and `tst_whathappened` the card and Analyze my PC; `tst_pcscan` the PC scan (made-up SMBIOS tables and a real read); `tst_quiet` covers `QuietMode` with a real run of fake-xsemu as larp and the whole launcher's CPU while it plays), stand-ins (`fake-wine-tool.cpp`: umu-run, proton, wine and winetricks by the name it is started as; `fake-vulkan.cpp`: a Vulkan loader listing made-up GPUs for `tst_hardwareinfo`, Linux only; `fake-cargo.cpp`, `fake-custom-runner-tools.cpp`, `fake-setup-step.cpp`, `reparent-helper.cpp`) and fixtures (`fixtures/games`, `fixtures/xcl-data`). |

Games run with runners only. A game runs with its own **Runs with** choice while that names a runner,
else the default runner, else the first installed runner; with none, Play shows "Pick a runner"
(`RunnerManager::runnerFor`, `EmulatorController::LaunchCheck::Problem::NoRunner`). The protocol Core
(`Runners::kProtocolCore`) is in the runner list only while `XSEMU_EMULATOR` names a program: that is
how the tests run `fake-xsemu` and how a Core in development is tried.

## core/ — the XSEmu Core

**Discontinued (2026-12-07) and unmaintained:** its code stays here, and nothing new is built on it.

A general Xbox Series X|S → Windows translation layer: the title's x64 code runs natively, and the
Core supplies the console's OS, memory, graphics, audio, input and storage on Windows and D3D12.
No title-specific code, ever. [docs/core/ARCHITECTURE.md](docs/core/ARCHITECTURE.md) is the design;
this table lists the crates, and each crate's own AGENTS.md says what each of its files owns and
where its tests are. Phase 1 is built (telemetry, the F3 overlay, live settings, the
harness); the crates marked "empty" hold only a `lib.rs` saying what they will own.

`xsemu-core.exe` is its own process. The launcher starts it like any protocol Core
(`run --host-hwnd <hex> --control-pipe <name> <game folder>`) and it draws into a child window of
the in-game view. F3 goes to the launcher as a `key` event and comes back as `overlay`. Settings
use protocol v2's `settings`/`setting`/`set` lines (docs/launcher-protocol.md): the launcher saves
each changed value in the title's `core-settings.toml` and passes it back with `run --settings`. The
game's Console choice is written there as `console.profile` before each run, and a `console.profile`
changed in F3 becomes the game's Console choice (`LaunchConfig::prepareCoreSettings`, `followCoreSetting`). Game details' Per-game overrides offers the settings of the last schema the Core sent (Ray tracing until one has) and writes them to the same file.

| Crate | What it is for |
|---|---|
| [`core/crates/core/`](core/crates/core/AGENTS.md) | `xsemu-core.exe`: the command line, `inspect` and `shaders`, the title's start, the Windows main loop, the list of all settings and everything a title's imports bind to. |
| [`core/crates/telemetry/`](core/crates/telemetry/AGENTS.md) | The contract every module reports into: memory owners and the ledger, named threads, frames, GPU time, the sampler and the bottleneck verdict. |
| [`core/crates/settings/`](core/crates/settings/AGENTS.md) | Live settings: the schema, the lock-free store, typed keys, TOML profiles and the protocol's JSON forms. |
| [`core/crates/overlay/`](core/crates/overlay/AGENTS.md) | The F3 overlay: its panels, the frame-time graph and its own D3D12 renderer. |
| [`core/crates/shell/`](core/crates/shell/AGENTS.md) | The child window, the launcher's control pipe and protocol lines, and the crash handler. |
| [`core/crates/gpu/`](core/crates/gpu/AGENTS.md) | D3D12.X to D3D12: the device and presentation, the console's d3d12 (`src/xs/`) and the console GPU's formats (`src/formats/`). |
| [`core/crates/harness/`](core/crates/harness/AGENTS.md) | The synthetic workload and the synthetic title that stand in for a title. |
| [`core/crates/memory/`](core/crates/memory/AGENTS.md) | The console address space: reserved regions, page protections and write tracking. |
| [`core/crates/loader/`](core/crates/loader/AGENTS.md) | Title loading: the package, PE images, relocations, imports, TLS, exports and the import census. |
| [`core/crates/kernel/`](core/crates/kernel/AGENTS.md) | The console OS surface: where each import is answered, starting the images and their TLS, and the Core's own Windows functions. |
| [`core/crates/shader/`](core/crates/shader/AGENTS.md) | Console shaders to DXIL: containers, the GFX10 instruction set, the IR, DXIL out, the translator and the census. |
| [`core/crates/input/`](core/crates/input/AGENTS.md) | GameInput: the PC's behind the console's interface, or the Core's own with no devices; scripted input (`--input-script`): a gamepad and keyboard of the Core's own, pressed by a script on the run's clock. |
| [`core/crates/audio/`](core/crates/audio/AGENTS.md) | Audio (Phase 7): the console's audio hardware in software: the APU heap, SHAPE's contexts, the audio coprocessor, XMA2 decoding, `xapu` (Opus and rate conversion), `chad` (the DSP's convolution), the title's audio endpoint with spatial sound, and the mixer and output. |
| [`core/crates/storage/`](core/crates/storage/AGENTS.md) | The console's DirectStorage (`xcrdapi`): the Core's own, reading title files and memory on its own I/O threads. |

Rules for the Core:
- Every allocation has an owner (`xsemu_telemetry::Owner`): explicit memory holds a `Charge`, heap
  work that belongs to a module runs under `owner_scope`. Every thread starts through
  `xsemu_telemetry::thread::spawn` with a name and role. A new owner or role is a reviewed change.
- Settings are declared as `Def`s by the module that reads them and read through a `Key`. Heavy
  optional features (ray tracing first) are a setting, off by default, with their code in one folder.
- Windows-only code sits behind `cfg(windows)`; logic that can be tested on Linux is kept out of it.
- Diagnostics-only counters are behind a setting or switch that's off by default.
- A panic in `xsemu-core run` ends the process: the crash handler reports it to the launcher, then aborts. Return errors for anything recoverable.

Build and test (from `core/`; CI is `.github/workflows/core.yml`):

```sh
cargo fmt --all --check
cargo test --workspace
cargo clippy --workspace --all-targets -- -D warnings
rustup target add x86_64-pc-windows-msvc
cargo clippy --workspace --all-targets --target x86_64-pc-windows-msvc -- -D warnings
```

On Windows: `cargo build --release -p xsemu-core` gives `core\target\release\xsemu-core.exe`.
`xsemu-core harness --overlay` opens it in a window of its own; to see it inside the launcher, start
the launcher with `XSEMU_EMULATOR` set to that exe and play a game with the "XSEmu Core" runner.
`run --input-script <file>` presses the Core's own gamepad (and keyboard) as the file says, one step a line (`5s pad A`, `+2s pad dpad_down hold 0.5`, `present 900 pad menu`), beside `--grab-at` so a run can press through menus and grab each screen; the format is in [core/crates/input/AGENTS.md](core/crates/input/AGENTS.md). Never input through the OS. `run` runs the game's own code until it calls a function the Core lacks, which stops it with that
function's name; a folder with no `MicrosoftGame.config` runs the harness instead. Every run records the pipelines it builds in the title's pipeline record in the sandbox, and
`xsemu-core warm-up [--progress-json] <game folder>` builds them from it into the caches the next run reads, before Play. With
`harness.title = true` in the settings file, the harness runs its synthetic title instead and the window shows that title's frames at its own frame rate.

## Build and test

Launcher, Linux (Ubuntu 24.04; what CI's `ubuntu` job runs):

```sh
sudo apt-get install -y --no-install-recommends cmake ninja-build g++ qt6-base-dev qt6-svg-dev qt6-qpa-plugins libvulkan-dev libgl-dev libxcb1-dev pkg-config xvfb xauth unzip
cmake -S launcher -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_COMPILE_WARNING_AS_ERROR=ON
cmake --build build
cd build && QT_QPA_PLATFORM=offscreen ctest --output-on-failure --timeout 120
```

Launcher, Windows (Qt 6.8 MSVC 2022, from a Developer PowerShell; what CI's `windows` job runs):

```powershell
cmake -S launcher -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXSEMU_LAUNCHER_TESTS=ON -DXSEMU_FAKE_EMULATOR=ON -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
cmake --build build
cd build; ctest --output-on-failure --timeout 120
```

Scripts: `python3 -m unittest discover -s scripts -p 'test_*.py'`.
SteamGridDB proxy: `cd tools/sgdb-proxy && bun install && bun run typecheck && bun run test`.

A design state of the launcher, headless (dev builds):
`QT_QPA_PLATFORM=offscreen ./build/XSEmuLauncher --theme dark --state <state> --grab out.png`
(`--list-states` lists them).
