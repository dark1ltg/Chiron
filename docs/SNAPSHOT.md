# Chiron v0.2.18 snapshot

Source: https://github.com/dark1ltg/Chiron
Synced from `main` for tools that cannot fetch live GitHub pages.

---

# Chiron

**All your games, one beautiful library, one click away.**

Chiron brings your emulators, Steam games, Lutris games, and GOG collection together in a single couch-friendly launcher for Linux. Pick up a controller, scroll through your library, and play. No juggling launchers, no hunting for install folders.

**Current release: 0.2.18** · [Download the AppImage](https://github.com/dark1ltg/Chiron/releases/latest) · [What's new](CHANGELOG.md)

## Screenshots

![Library grid](etc/promo/screenshot-library.png)

![Game details](etc/promo/screenshot-details.png)

![Collection bar](etc/promo/screenshot-collections.png)

## Why Chiron

- **One library for everything.** Retro emulators (EmulationStation), Steam (native and Flatpak), Lutris (native and Flatpak), and GOG all show up side by side, with box art, descriptions, and videos when you have them.
- **Made for the big screen.** Navigate the whole thing with a gamepad or keyboard. Remap any button to suit you.
- **GOG that just works.** Chiron finds your GOG games whether they were installed natively or through Heroic or Dark1HGL, and launches them straight into the game without opening a launcher window. Games you added by hand in Heroic or Dark1HGL show up in the GOG collection too, with the descriptions, covers, and other metadata those launchers already have. Your favorites and play time follow the game, no matter how it was installed.
- **Always up to date.** Chiron notices when your games or settings change and refreshes your library on its own. Favorites for games on a drive that is not plugged in are kept safe until it comes back.
- **Tracks your play time.** See how long you have spent in every game, and what you played last.
- **Make it yours.** Chiron ships a curated set of community themes in the AppImage, and still works with the huge catalog of [Pegasus themes](https://pegasus-frontend.org/themes/).
- **Nothing to install.** Download one file, make it executable, and run it. Your settings live in `~/.config/chiron`, and Chiron stays out of the rest of your system.

## Get started

```sh
chmod +x Chiron-0.2.18-x86_64.AppImage
./Chiron-0.2.18-x86_64.AppImage
```

Grab the latest AppImage (and the matching full source archive) from [Releases](https://github.com/dark1ltg/Chiron/releases/latest).

<details>
<summary><strong>Technical details</strong> (settings, themes, logs, building from source)</summary>

### GOG settings

Chiron picks up GOG games from `~/GOG Games` and from Heroic or Dark1HGL automatically, including Flatpak Heroic. A Flatpak Heroic library is still listed when the host `flatpak` command is missing; launch needs that command. Games imported by hand into Heroic or Dark1HGL are read from that profile’s `sideload_apps/library.json`. Chiron uses the executable path stored on that record, and the game folder is the folder that contains that executable. The GamesConfig target executable is not used in its place. Those games are listed in the GOG collection and launched through the same helper. They can live on any drive, including an external drive. If that drive is unplugged, the game stays in the library and its favorite and play time are kept until the drive comes back.

For those hand-imported games, Chiron also pulls the metadata Heroic or Dark1HGL already has: description, summary, developer, publisher, genres, release date, rating, cover, logo, background, and screenshots. Missing fields are filled from that profile’s wiki cache when present. When the same game exists in both launchers, Chiron keeps the usable launch path and merges the richer metadata.

Chiron uses the cover art Heroic or Dark1HGL already shows. A cover edited in that launcher wins over the library cover. When the launcher has already downloaded a remote cover into its image cache, Chiron loads that local file, including the shared `images-cache` folder under the Heroic config directory. Installed GOG games from Heroic or Dark1HGL get that same artwork from the launcher library, so a cover can still appear when the remote image cannot be fetched again.

Two hand-imported records are one game when they point at the same executable. A shared folder alone does not merge two games, and a launch path that is itself a folder does not absorb another game whose executable only lives inside that folder. If the same sideload id is stored in both launchers with different executables, Chiron keeps one library entry and does not treat the other path as that same game. A hand-imported executable that sits inside a GOG install already in the library is listed as that GOG game. A hand-imported library is still listed when the Heroic or Dark1HGL helper is missing; launch needs that helper. A Dark1HGL library is not launched with stock Heroic.

Launch of a sideloaded game uses the same helper, Proton prefix, and runner rules as other GOG installs from that profile. A browser game stays in the Chiron session until its browser window closes. A launch-URL game is handed off by the helper, and Chiron stays in that session until the program the launch started exits.

Before a Heroic or Dark1HGL launch, Chiron closes an already-open helper for that profile so the headless launch owns the session and returns you to Chiron when the game exits. If that helper is still busy with a running game, a download, a cloud save sync, or an open browser sideload, Chiron refuses the launch and leaves the helper alone.

If you keep your games somewhere unusual, add the extra folder in `~/.config/chiron/settings.txt`:

```
providers.gog.directories: /path/to/extra/gog/root
```

`providers.gog.launch_helper` can point at a launcher binary or AppImage. For a Dark1HGL library, Chiron uses that path only when the file name looks like Dark1HGL (`dark1hgl`, `dark1-hgl`, or `Heroic-*-gog.*`). A stock Heroic path is ignored for those libraries, and Chiron uses the Dark1HGL it found instead. Flatpak Heroic libraries always launch through Flatpak.

```
providers.gog.launch_helper: /path/to/Heroic-2.22.5-gog.7-linux-x86_64.AppImage
```

### Steam, Lutris, and EmulationStation

- **Steam** — native `~/.local/share/Steam` / `~/.steam/steam` and Flatpak `com.valvesoftware.Steam` when `flatpak` is on the host.
- **Lutris** — prefers a data directory that actually contains `pga.db` (so an empty native stub does not hide Flatpak Lutris under `~/.var/app/net.lutris.Lutris/…`).
- **EmulationStation** — set a custom config root with `providers.es2.installdir` (leading `~` is expanded).

Optional portable/home override: set `CHIRON_HOME` (or legacy `PEGASUS_HOME`). Flatpak host library paths still use the real `$HOME`.

### Themes

Chiron ships the default **Pegasus Grid** theme plus curated community themes in the AppImage under `share/chiron/themes/` (Reprise, RetroidFlix, Flixnet, refiOS, clean-covers, clearOS, Vapour, EasyLaunch, Ludens, gameOS-fire-sKye, PlayHub, and 9999999-in-1 Polystation). Pick them under **Settings → Theme**. See [`src/themes/README.md`](src/themes/README.md) and [`src/themes/THIRD_PARTY_NOTICES.md`](src/themes/THIRD_PARTY_NOTICES.md).

You can still add more:

1. Download a theme from [pegasus-frontend.org/themes](https://pegasus-frontend.org/themes/)
2. Extract it so `theme.qml` sits directly inside its own folder
3. Move that folder into `~/.config/chiron/themes/`
4. Restart Chiron and choose it under **Settings → Theme**

Already use Pegasus themes? Link them instead of copying:

```sh
mkdir -p ~/.config/chiron/themes
ln -s ~/.config/pegasus-frontend/themes/SomeTheme ~/.config/chiron/themes/SomeTheme
```

### Logs and config

- Config: `~/.config/chiron/`
- Cache: `~/.cache/chiron/`
- Last-run log: `~/.config/chiron/lastrun.log`
- Portable mode: `<directory of the AppImage>/config/lastrun.log` (or `<directory of the binary>/config/lastrun.log` for a source build). Portable mode turns on with `--portable` or a `portable.txt` file beside the AppImage or binary.

### Building from source

Chiron is open source and built with Qt 5.15, SDL2, and CMake.

```sh
git submodule update --init --recursive
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

To build the AppImage yourself:

```sh
VERSION=0.2.18 ./scripts/build-appimage.sh   # → dist/Chiron-0.2.18-x86_64.AppImage
```

If you start from a release `Chiron-*-source.tar.gz`, all submodules are already included, so skip the `git submodule` step. Releases are built and published automatically by [GitHub Actions](.github/workflows/release-appimage.yml).

</details>

## About

Chiron is a Linux-focused fork of [Pegasus Frontend](https://github.com/mmatyas/pegasus-frontend), released under the GPLv3 ([LICENSE.md](LICENSE.md)). Not affiliated with Pegasus Frontend or GOG. Supported artifact: **Linux x86_64 AppImage** (plus the bundled source archive on each GitHub Release).

UI translations live in the `lang/` git submodule (upstream Pegasus locale sources); see that submodule’s README for the translation workflow.

---

# Changelog

All notable changes to **Chiron** are documented here.

## [Unreleased]

## [0.2.18] — 2026-12-23

Heroic and Dark1HGL covers now match the artwork those launchers already show.

### Fixed

- Cover art edited in Heroic or Dark1HGL is used instead of the unedited library cover.
- Installed GOG games from Heroic or Dark1HGL take their covers from that launcher’s library, including the launcher’s local image cache.
- A remote cover that the launcher already downloaded is loaded from that cache, including the shared Heroic `images-cache` folder.
- The library cache schema was raised so an older listing without that artwork is rebuilt on the next start.

## [0.2.17] — 2026-12-15

Hand-imported Heroic and Dark1HGL games bring their launcher metadata into Chiron.

### Added

- Descriptions, summaries, developers, publishers, genres, release dates, ratings, logos, backgrounds, and screenshots are read from each Heroic or Dark1HGL sideload library entry.
- Missing fields are filled from that profile’s wiki cache when present.
- When the same hand-imported game exists in both launchers, Chiron keeps the usable launch path and merges the richer metadata.

### Fixed

- The library cache schema was raised so an older listing without sideload metadata is rebuilt on the next start.

## [0.2.16] — 2026-12-13

Hand-imported Heroic and Dark1HGL games are listed from the executable path stored on that record.

### Changed

- The game folder for a hand-imported game is the folder of the absolute executable Heroic or Dark1HGL points at. A relative path is not treated as a folder under Chiron’s working directory.
- Two hand-imported records collapse only when they point at the same executable. A shared folder, or a launch path that is itself a folder, does not hide another game whose executable only lives inside that folder.
- If the same sideload id is stored in both launchers with different executables, one library entry is kept and the other path is not used to hide a separate game.
- A Heroic, Dark1HGL, or Flatpak Heroic library is still listed when that launcher’s helper is missing. Launch needs the helper. A Dark1HGL library is still not launched with stock Heroic.
- The app version shown in the menu comes from the `VERSION` file, including source-archive builds.

### Fixed

- Duplicate hand-imported games that point at the same executable are listed once, including copies added in both launchers.
- The library cache schema was raised so an older duplicate listing is rebuilt on the next start.

## [0.2.15] — 2026-12-13

Heroic and Dark1HGL games added by hand are imported into the GOG collection.

### Added

- Sideloaded Heroic and Dark1HGL games, including browser games and launch-URL games, appear in the GOG collection.
- A sideloaded game stays listed when its drive is unplugged, and launch uses the same Heroic or Dark1HGL helper, Proton prefix, and runner rules as other GOG installs.

### Fixed

- Browser sideloads stay open until the browser window closes, and a later launch leaves an already-open browser game running.
- Launch-URL sideloads wait for the game they started, without treating unrelated processes or Wine’s leftover server as the game.
- When a sideload is the same install as a GOG game, the GOG entry is kept and the sideload’s favorite and play time stay with it.
- The library cache keeps a dropped sideload’s old identity, so those favorites and play time still resolve after a cache restore.
- Documentation describes sideloaded GOG imports, drive state, Proton launch rules, browser and launch-URL sessions, and the helper left running when a browser sideload is open.

## [0.2.14] — 2026-12-13

### Changed

- Documentation now matches the current GOG launcher rules: Dark1HGL libraries ignore a stock Heroic `providers.gog.launch_helper`, Flatpak Heroic libraries launch through Flatpak, and an already-open helper is closed before launch unless a game, download, or cloud save sync is still running.
- Portable-mode log location is documented as beside the AppImage or binary, enabled by `--portable` or `portable.txt`.
- Command-line help for `--disable-gamepad-autoconfig` now says Chiron.

## [0.2.13] — 2026-12-09

Bundled community themes in the AppImage, plus Heroic/Dark1HGL, Steam/Lutris/GOG/ES2, and scan polish on top of 0.2.12.

### Added

- Curated community themes under `share/chiron/themes/` (shipped in the AppImage)
- `src/themes/THIRD_PARTY_NOTICES.md` for bundled theme attribution

### Fixed

- **Theme selection survives AppImage remounts**: settings store a stable `share/chiron/themes/<name>/` key (and still accept old absolute mount paths by folder name) instead of a transient `/tmp/.mount_…` path
- **Bundled themes visible without `cmake --install`**: themes are mirrored into `build/share/chiron` and discovered by walking up from the binary
- **Duplicate theme folders**: same folder name is deduped; a user copy under the writable config dir wins over the bundled copy
- **`~/.local/share/chiron/themes` is no longer treated as install/AppImage share**: AppData overrides keep priority and their real path in settings
- **Build-tree theme sync is build-time**: bundled themes re-copy on `cmake --build` when sources change (not configure-only)
- **PlayHub**: drop unused `QtQuick.Particles` import
- **Headless Heroic watchdog**: Electron/CEF games count as the running game; post-game cloud save-sync/downloads block force-close; abort cleans store-runner children
- **Pre-launch Heroic close**: leave the profile alone when a game is still running (native + Flatpak)
- **Legendary `sync-saves`**: treated as cloud save sync (same as gogdl `save-sync`)
- **Watchdog 120s budget**: restarts after cloud sync so long pre-launch syncs do not abort before the game starts
- **Electron games under `~/Games/Heroic/`**: no longer misclassified as Heroic helpers; ignore bash/wineboot/python store wrappers
- **GOG launch routing**: Dark1HGL roots ignore stock `launch_helper`; prefer Dark1HGL (with `--user-data-dir`) over forcing stock Heroic for `~/.config/heroic`
- **Flatpak CLI**: resolve `/usr/bin/flatpak` when AppImage PATH is stripped; Lutris Flatpak library indexed; Lutris binary presence fingerprinted in the game-index cache
- **9999999-in-1 Polystation**: Linux case-correct `select.wav` reference; picker name no longer ends in `-dev`
- Reprise packaging no longer installs its `tools/` helper scripts into the AppImage/data dir
- **Store-helper matching**: exact basename/token checks so games like `Legendary.exe` are not SIGKILL'd as Legendary CLI helpers
- **Flatpak Heroic close**: refuse `flatpak kill` when PIDs are unavailable; use absolute Flatpak CLI for ps/kill
- **Busy Heroic launch**: never emit `PROCESS_STARTED` / enable TerminalKbd when the session lock is still held
- **Heroic watchdog**: cap transfer wait at 10 minutes; bound non-`--no-gui` waits; kill store-runner children on fallback SIGKILL paths
- **Ren'Py / Python games**: count as the running game (only python+store-CLI wrappers are ignored)
- **Heroic Electron helpers**: detect via `--user-data-dir` / profile path even when argv0 is `electron`
- **Scan NoGames flash**: set `scanner.running` before clearing the library
- **Lutris**: prefer the datadir that has `pga.db`; refuse dead `lutris`/`flatpak` launch prefixes; escape Flatpak CLI paths
- **Steam**: use real `$HOME` for `~/.steam/steam`; escape Flatpak CLI; skip bare `steam` when not on PATH
- **Game-index cache v9**: fingerprint Flatpak CLI path + ES2 emulator binaries; validate cached `steam` / relative PATH launch commands
- **ES2**: expand `~` in `installdir`
- **GOG**: warn when Flatpak Heroic games are skipped for a missing CLI; keep multiple usable installs of the same product id

## [0.2.12] — 2026-12-08

GOG / Heroic / Dark1HGL and AppImage launch hardening on top of 0.2.11.

### Fixed

- **Flatpak GOG launches no longer close native Dark1HGL/Heroic sessions** (`ProcessLauncher`): Flatpak launches skip native `~/.config/{heroic,Dark1HGL}` SingletonLock sweeps and only `flatpak kill` the sandbox
- **Busy Heroic aborts cleanly**: if a download or cloud save-sync still holds the session lock after close, Chiron emits a launch error instead of starting a second `--no-gui` instance that immediately exits
- **Stuck headless Heroic wait is bounded**: after game-like descendants disappear for 10s (or no game appears within 120s), the helper is force-closed so the UI returns
- **Close Heroic before allocating `QProcess`**, with a re-entrancy guard while preparing the launch
- **AppImage child env** (`LinuxChildEnv`): strip `APPDIR` entries from `PATH` and `XDG_DATA_DIRS`; treat `PYTHONHOME` as a single prefix; do not wipe `LD_*`/`PYTHON*` when `APPIMAGE` is set without `APPDIR`
- **Flatpak detection** (`ProviderUtils`): detect installed Flatpak apps via install dirs without requiring the `flatpak` CLI; resolve `.var/app` roots via real `$HOME` (not `CHIRON_HOME`/`PEGASUS_HOME`)
- **GOG** (`GogGamelist`): keep `launch_helper` from cross-launching Dark1HGL libraries with stock Heroic; discover `dark1-hgl` config dirs; require a Heroic/Dark1 stem for `-gog.` Dark1HGL naming; require Heroic-looking binaries from `.desktop` Exec=; stop DLC `.info` names from renaming the base game; merge native installs onto Heroic numeric ids for the same folder; fingerprint array-shaped `installed.json`
- **Misc**: scan full argv for transfer tools; refuse empty-hostname SingletonLocks; narrow forced child kills to Heroic/store runners; fingerprint every Lutris data root; fail fast on missing AppImage icon; pin linuxdeploy release URLs; accept `CHIRON_HOME` as well as `PEGASUS_HOME`

## [0.2.11] — 2026-12-03

Full-codebase bug-hunt release covering the core runtime, gamepad input, game cache, all providers (GOG, Steam, Lutris, EmulationStation, and others), the QML frontend, and the default theme.

### Added

- Vendor the default `pegasus-theme-grid` theme directly into the Chiron source tree (`src/themes/pegasus-theme-grid`) instead of an external git submodule, so default-theme fixes ship with Chiron and source archives no longer depend on that submodule
- `platform::sanitized_linux_child_environment()` (`src/backend/platform/LinuxChildEnv.*`): one shared child-process environment sanitizer used by `ProcessLauncher`, `ScriptRunner`, and `PowerCommands`
- Cache schema v8 persists EmulationStation-sourced `<favorite>`, play count, play time, and last-played values
- Regression tests for the cache save use-after-free, pre-scan fingerprinting, ES2 favorites/playstats and fingerprint invalidation, native GOG `gog:<id>` registration, preserved unmatched favorites, Linux child-environment sanitization, and dual-stick gamepad navigation

### Fixed

- **Game cache (`GameDataCache`, `SearchContext`, `ProviderManager`)**:
  - Fix a use-after-free of `GameFile*` entries in `GameDataCache::save()` when parentless games were dropped during finalization
  - Compute the cache fingerprint *before* scanning (and pass it to both `load()` and `save()`) so files that change mid-scan invalidate the cache on the next start instead of being stamped as fresh
  - Persist filepath aliases and fingerprint Heroic/Dark1HGL, Steam (including the Steam binary and Flatpak Steam), Lutris DB, and EmulationStation (`es_systems.cfg`, per-system and `gamelists/*` `gamelist.xml`) metafiles; skip saving the index when Steam/GOG metadata downloads fail; make cache writes deterministic and atomic
  - Preserve collection/game extra metadata, `verify_files`, and `show_missing_games` in the cache
- **Favorites & playtime (`Favorites`, `PlaytimeStats`)**:
  - Toggling a favorite no longer erases `favorites.txt` entries for games that are temporarily absent (unmounted drives, disabled providers); unmatched entries are preserved and rewritten
  - Playtime sessions are re-queued instead of dropped when the SQLite write or `commit()` fails
  - Guard against null games/files and invalid paths
- **GOG / Heroic / Dark1HGL (`GogGamelist`, `GogMetadata`, `ProcessLauncher`)**:
  - Native Linux GOG installs that carry a GOG ID now also register under `gog:<id>` (with `start.sh` and install-dir aliases), so favorites and playtime recorded while the game was launched via Heroic are not orphaned when a native install takes over
  - Fix Linux GOG/Heroic discovery, URI identity, and DLC `.info` selection (prefer the base `goggame-<rootGameId>.info`); cache launcher and metadata state
  - Protect Heroic/Dark1HGL (including Flatpak Heroic) save-sync and downloads before terminating, and prevent launch deadlocks
- **Steam & Lutris**:
  - Steam: Flatpak and VDF path discovery, ACF parsing, Proton 8/9/10 manifest filtering, US/EU release-date parsing, `steamapps/` directory preference, and store-metadata fixes
  - Lutris: installed games that share a slug no longer collapse into one entry (`lutris:<slug>`, then `lutris:<slug>-<id>`)
- **Other providers**: EmulationStation (media subdirectory exclusion, date/rating validation, case-insensitive asset matching), Pegasus metadata/assets, Playnite, LaunchBox (working directory), Logiqx (intro/year parsing), and `MediaProvider` ordering; throttle provider metadata downloads, support cancelling in-flight downloads and scans, isolate the scan network cache, and fix symlink-cycle scan hangs
- **Child process environment (`ProcessLauncher`, `ScriptRunner`, `PowerCommands`)**: outside an AppImage, user-set variables (`LD_LIBRARY_PATH`, `LD_PRELOAD`, `QT_*`, `PYTHON*`, `PERLLIB`) are now passed through untouched; inside an AppImage, only entries under Chiron's own `APPDIR` are stripped from those variables, so user preloads such as MangoHud or GameMode survive. Nested AppImage launches still get `APPIMAGE_EXTRACT_AND_RUN=1`
- **Core runtime & launcher**: avoid nested event loops while waiting on launched processes, bound Heroic output buffering, forward launch runtime errors to the API, fix Linux AppImage portable-path and cache-dir detection, restore the Qt message handler on `Log::close()`, save `Memory` atomically, harden `ScriptRunner` against symlink cycles and hung scripts, fix power command error handling and VT keyboard restoration, and fix `CommandTokenizer` mid-token quoting, quoted whitespace, and mixed-quote escaping
- **Gamepad input (`GamepadManager`, `GamepadManagerSDL2`, `GamepadManagerQt`, navigation)**:
  - Key SDL2 gamepads by stable joystick instance ID, preserve axis modifiers in custom mappings, give user `gamecontrollerdb` entries precedence over system ones, and handle UTF-8 names
  - Release held navigation keys on `stopAll()`, on disconnect, and when button/axis recording begins (including held analog triggers), so a held direction cannot keep repeating through a recording prompt
  - Track dual-stick navigation per `(device, axis)` so releasing one stick no longer cancels a direction still held on the other
  - Qt backend: honor `stop()`, support starting and cancelling button/axis recording, and stop overwriting a resolved controller name with `generic`
- **Frontend QML & default theme**:
  - Fix the dialog focus deadlock (`enabled: activeFocus` → `enabled: focus`) in the generic OK / OK-Cancel dialogs and the multi-file selector
  - Ignore key auto-repeat for Cancel/Menu in `main.qml` and Accept in the key editor
  - Fix the gamepad editor after a hot-unplug, stale game-directory selections after the list changes or a directory is added, and focus traps and cancel/accept handling across settings, key editor, gamepad recorder, help screen, `MultivalueBox`, and `FilePicker`; guard `AutoScroll` against empty ranges
  - Default theme: guard null collections/games, fix video preview audio/cleanup, filter focus/reset, and platform-bar bounds, escape regular-expression characters in the title filter, and always finish restoring the last collection/game even when the saved game no longer exists
- **Models & settings**: bounds checks across list models, `Themes`, `Providers`, and `Locales`; better locale fallback; keybinding serialization with `QKeySequence::PortableText`; clamp scan progress to `[0, 1]`

## [0.2.10] — 2026-12-02

### Fixed

- **Heroic / Dark1HGL launch & exit hardening (`ProcessLauncher`, `FrontendLayer`, `Backend`)**:
  - Detect Dark1HGL/Heroic fatal pre-launch errors (`Could not receive game data`, `No appName in protocol URL`, `Was not possible to launch using ...`, `not installed`) in headless `--no-gui` output (while forwarding all logs to `stderr`) and abort a stuck headless process cleanly instead of deadlocking invisibly
  - Sanitize AppImage environment overrides (`LD_LIBRARY_PATH`, `LD_PRELOAD`, `APPDIR`, etc.) for `flatpak ps` / `flatpak kill`, enforce bounded timeouts, and wait for the Flatpak sandbox to exit before launching
  - Pump non-input Qt events while waiting for Heroic/Dark1HGL processes to exit so Chiron's UI does not freeze
  - Tighten `/proc/<pid>` verification to check `/proc/<pid>/exe`, `/proc/<pid>/comm`, `argv[0]`, and explicit `--user-data-dir=` flags instead of matching arbitrary command-line substrings (eliminating recycled-PID false positives such as editors or log tailers)
  - Verify the hostname prefix in Chromium/Electron `SingletonLock` symlinks against the local hostname to avoid foreign locks on shared/NFS `$HOME`
  - Treat `State:\tX` (dead) processes as exited, handle `ESRCH` races cleanly, warn and extend the `SIGTERM` grace period when an active Heroic/Dark1HGL download or save sync is running, and clean up Electron child helpers plus stale `SingletonLock`/`SingletonSocket` files on `SIGKILL` fallback
  - Support query-style `heroic://launch?appName=...&runner=...` URLs in addition to `heroic://launch/gog/...` (while ignoring `heroic://ping`)
  - Un-minimize minimized Chiron windows in `FrontendLayer::bringToFront()` and run the post-rebuild focus pass only when returning from a game (with a managed `QTimer` cancelled on teardown)

## [0.2.9] — 2026-12-02

### Fixed

- **Heroic / Dark1HGL post-game exit & return to Chiron (`ProcessLauncher`, `FrontendLayer`)**:
  - Detect `heroic://launch/` game launches on Linux and gracefully close any pre-existing Heroic / Dark1HGL instance holding Electron's `SingletonLock` (across `--user-data-dir`, `~/.config/dark1hgl`, `~/.config/heroic`, and Flatpak `com.heroicgameslauncher.hgl`) before spawning the `--no-gui` launch, ensuring the spawned headless instance owns the session for the entire game and exits automatically when the game closes
  - Run the same verified `SingletonLock` / Flatpak cleanup after the game exits so Heroic / Dark1HGL never stays open or lingers in the system tray
  - Explicitly show, raise, and activate Chiron's window when rebuilding the frontend after a game closes (plus a short post-map focus pass for Linux window managers) so the user is dropped straight back into Chiron

## [0.2.8] — 2026-12-02

### Added

- Publish complete bundled source archives (`Chiron-<version>-source.tar.gz`, including initialized git submodules) alongside the Linux x86_64 AppImage in GitHub Releases

### Fixed

- **Shutdown & background worker lifecycle (`Favorites`, `PlaytimeStats`, `ProviderManager`, `Log`)**:
  - Track background `QFuture<void>` tasks in `Favorites` and `PlaytimeStats` and call `waitForFinished()` in destructors and before spawning new tasks, eliminating use-after-free on exit
  - Move the `PlaytimeStats` worker exit check inside `m_queue_guard` to prevent queued playtime updates from being silently dropped on race
  - Deliver `scanFinished` onto the main thread via `QMetaObject::invokeMethod` (`Qt::QueuedConnection`), move game/collection finalization cleanly across threads without cross-thread `setParent`, wait for any in-flight scan worker in `~ProviderManager`, clamp progress floats, and eliminate `ProviderManager` progress data races
  - Serialize `Log` sink access with a mutex so worker threads cannot race with main-thread logging
- **SDL2 & Qt gamepad crashes and navigation (`GamepadManagerSDL2`, `GamepadManager`, `GamepadButtonNavigation`, `GamepadAxisNavigation`)**:
  - Fix out-of-bounds line read and inverted comma check in `load_user_gamepaddb()`, inverted null check (`if (!mapping)`) in `add_controller_by_idx()`, and unchecked `m_iid_to_idx.at()` crashes across six SDL2 event handlers
  - Deduplicate gamepad registrations on restart/relaunch, reset axis state on disconnect/stop, stop button auto-repeat when the gamepad manager stops during a launch, and restart the single-shot repeat timer *before* emitting the key event so launch-triggered stops cannot be undone
- **Memory leaks & UI focus (`ApiObject`, `SearchContext`, `FrontendLayer`, `main.qml`)**:
  - Free previous `model::Game` and `model::Collection` objects in `ApiObject::clearGameData()` on reload and guard `m_launch_game_file` with `QPointer`
  - Delete entryless `model::Game` objects dropped by `SearchContext::finalize_cleanup_games()`
  - Clean up `SearchContext` `QNetworkReply` objects on finish and fix `FrontendLayer` `QQmlNetworkAccessManagerFactory` leak on reload
  - Add missing `onAccept()` handler on `MultifileSelector` in `src/frontend/main.qml` so the file picker closes properly after launching a multi-file game
- **BlurHash decoding (`BlurhashProvider`)**:
  - Write rows via `QImage::scanLine(img_y)` instead of assuming tightly packed strides (fixes corruption on non-4-byte-aligned widths)
  - Clamp `linear_to_srgb()` to `[0, 255]` to eliminate white-to-black `uint8_t` wraparound (`256 -> 0`) and fix the 10x-wrong sRGB threshold (`0.4045f` -> `0.04045f`)
- **Playtime, favorites, settings & cache persistence (`PlaytimeStats`, `Favorites`, `Settings`, `SettingsFile`, `Memory`, `GameDataCache`, `SettingsMain.qml`)**:
  - Make `PlaytimeStats` schema checks, negative-duration guards, `last_played` updates, and thread handoffs safe
  - Preserve URI games (`steam:`, `lutris:`) when writing `favorites.txt` and skip blank lines when reading
  - Sort before `std::unique` in `Settings::removeGameDirs()`, write `settings.txt` atomically with `QSaveFile`, bounds-check `Providers::setData()`, persist theme `Memory` even when the last key is unset, and serialize `GameDataCache` slugs properly
  - Fix `SettingsMain.qml` settings UI edge cases
- **Metadata, providers, launcher & packaging (`Es2Metadata`, `Es2Systems`, `LogiqxProvider`, `PegasusFilter`, `PegasusMetadata`, `PegasusAssets`, `Assets`, `MediaProvider`, `GogMetadata`, `SteamMetadata`, `PlayniteProvider`, `PlayniteLaunchHelper`, `PlayniteMetadataParser`, `ProviderUtils`, `ProcessLauncher`, `AppSettings`, `Game`, `.travis/script__create_deb.sh`)**:
  - Guard `Es2Metadata::apply_metadata()` and `Assets::add_file()` against empty asset paths and empty playstats
  - Make `MediaProvider` extension filtering case-insensitive (supports `.PNG`, `.JPG`, `.MP4`, and `.jpeg`)
  - Fix `ProcessLauncher::replace_env_vars()` replacement offset bug
  - Fix `GogMetadata`, `SteamMetadata`, `Es2Systems`, `LogiqxProvider`, `PegasusFilter`, `PegasusMetadata`, `PegasusAssets`, `ProviderUtils`, and `PlayniteMetadataParser` parsing and lookup edge cases
  - Fix `PlayniteProvider` progress reporting interval, unchecked `.at()` lookup, and `{ImagePath}` quoting in `PlayniteLaunchHelper`
  - Fix `.travis/script__create_deb.sh` version regex for `vX.Y.Z` tags

## [0.2.7] — 2026-12-02

### Fixed

- **Cache restore dropped game URIs (`GameDataCache`)**: Restore files that have a URI (`steam:`, `lutris:`) with `game_add_uri()` instead of `game_add_filepath()`, so favorites and playtime keep matching Steam/Lutris games after a cached startup
- **Shared SQLite connection across threads (`SqliteDb`)**: Give each handle a unique connection name, bind every `QSqlQuery` to it, and always remove the connection (including after a failed `open()`), so the playtime writer thread and scan-time readers never share `qt_sql_default_connection`
- **Fragile favorites writes (`Favorites`)**: Write `favorites.txt` with `QSaveFile` and clear the active task after a failed write so later saves still run
- **Overlapping rescans (`Backend`)**: Ignore reload requests while a scan is still running instead of starting a second concurrent scan

## [0.2.6] — 2026-12-02

### Fixed

- **Crash on child process crash (`ProcessLauncher`)**: Only treat `QProcess::FailedToStart` as a launch error calling `afterRun()`; let `onProcessFinished()` clean up and restore the frontend on `QProcess::Crashed` instead of nulling `m_process` prematurely and dereferencing null
- **Playtime DB thread race & use-after-free (`PlaytimeStats`)**: Close the read `SqliteDb` handle before spawning background migrations, only start the worker thread when pending migrations actually exist, prevent concurrent write/migration threads, and clear active queues if DB open/init fails
- **Dark1HGL AppImage version ranking (`GogGamelist`)**: Replace lossy `int` score (where `mtime % 1000` could override `gog.N` and patch version) with structured tuple ranking `(dark1hgl, appimage, major, minor, patch, gog_rev, mtime)` and support `dark1hgl-X.Y.Z` filenames
- **Game index cache invalidation (`GameDataCache`)**: Fingerprint Dark1HGL/Heroic AppImages and `.desktop` entries and reject cached entries whose absolute launch executable no longer exists
- **GOG path, symlink, `.desktop`, and collection edge cases (`GogGamelist`)**: Clean trailing slashes in `install_path`, deduplicate symlinked config directories by canonical path, unescape `\ ` in `.desktop` `Exec=` lines, and add reused game entries to the `GOG` collection
- **GOG metadata URLs & IDs (`GogMetadata`)**: Only prepend `https:` to protocol-relative `//` URLs, use 64-bit `qint64` for GOG product ID matching, and skip network fetches for non-numeric GOG IDs
- **Hook script environment (`ScriptRunner`)**: Strip Chiron AppImage env vars (`LD_LIBRARY_PATH`, `APPDIR`, `APPIMAGE`, `QT_PLUGIN_PATH`, etc.) before running Linux hook scripts

## [0.2.5] — 2026-12-02

### Fixed

- GOG games showing "Currently not installed" when launched from Chiron with Dark1HGL present:
  - Invalidate the game index cache (`GameDataCache`) on Chiron version changes, `settings.txt` edits, and Heroic/Dark1HGL `gog_store/installed.json` or `config.json` changes so upgrades never replay stale launch commands
  - Pin Electron's `--user-data-dir` to the exact config folder whose `gog_store/installed.json` Chiron read
  - Separate Dark1HGL, stock Heroic, and Flatpak Heroic launcher detection and never cross-launch Flatpak or Dark1HGL installs with the wrong binary
  - Search for Dark1HGL AppImages case-insensitively across `~/`, `~/Games`, nested folders, and `.desktop` entries (including Gear Lever / AppImageLauncher)

## [0.2.4] — 2026-11-23

### Fixed

- GOG/Dark1HGL launch from Chiron: run helper AppImages with `--appimage-extract-and-run`, pass `heroic://…?gui=false`, start Dark1HGL with `$HOME` as cwd, and strip Chiron AppImage env vars in `ProcessLauncher` so Proton prefixes from Dark1HGL actually get used instead of a silent no-op

## [0.2.3] — 2026-11-23


### Changed

- Prefer Dark1HGL AppImages (`Heroic-*-gog.*`, `dark1hgl*`) over system-packaged Heroic for GOG launch
- Prefer Dark1HGL config dirs when reading `gog_store/installed.json` so Chiron and Dark1HGL share the same install list

## [0.2.2] — 2026-11-22

### Changed

- Boot/splash screen uses Chiron branding (centaur mark + wordmark) instead of Pegasus
- Window title and common UI strings say Chiron (exit, about, settings, empty/theme errors)

## [0.2.1] — 2026-11-22

### Fixed

Linux GOG import / launch (second pass):

- Sanitize AppImage env for native `~/GOG Games` `start.sh` launches, not only Heroic
- Give each unmounted Heroic install a unique filepath identity (no more one shared `installed.json`)
- Match Flatpak vs native/Dark1HGL launch helpers to the config root the game came from
- Ignore wrapper tokens (`env`, `sh`, …) when reading Heroic `.desktop` Exec lines
- Use a real workdir (`$HOME`) when the Heroic install path is missing
- Prefer a working native `start.sh` over Heroic when both exist for the same GOG ID; replace missing/broken installs with usable ones
- Validate `providers.gog.launch_helper` exists and is executable
- Prefer Dark1HGL / newer AppImages when several Heroic-like AppImages are found
- Prefer numeric GOG product IDs from `goggame-*.info` for metadata; percent-encode `appName` in `heroic://` URLs

## [0.2.0] — 2026-11-22

### Added

- Linux x86_64 AppImage packaging (`scripts/build-appimage.sh`) and GitHub Actions release workflow
- Product README with real Chiron UI screenshots
- Heroic / Dark1HGL GOG discovery via `gog_store/installed.json` (any install path / drive)
- Headless launch through `heroic://launch/gog/<appName>` (PATH, `.desktop`, AppImage dirs, or Flatpak)
- `providers.gog.launch_helper` for a custom Dark1HGL / Heroic binary or AppImage

### Fixed

Linux GOG import / launch (bug hunt):

- Shallow `goggame-*.info` scan — no longer crawls Proton/Wine `pfx` / `drive_c` trees
- Strip AppImage library overrides (`LD_LIBRARY_PATH`, `APPDIR`, Qt plugin vars) when launching Heroic/Proton
- Resolve Dark1HGL/Heroic AppImages outside PATH; skip Heroic import with a clear warning if none found
- Escape `launch_helper` paths that contain spaces
- Prefer `goggame-<appName>.info` and root-level infos over nested DLC metadata
- One library entry per GOG ID (Heroic/Proton launch preferred over native `start.sh` when both exist)
- Keep entries when an install path is missing (unmounted drive) instead of dropping them silently
- Prefer native/AppImage helpers before Flatpak
- Harden JSON edge cases (`is_dlc` strings, backslash paths, array-shaped `installed.json`)

### Notes

- Supported artifact: **Linux x86_64 AppImage only**
- Config/cache use the `chiron` app name (for example `~/.config/chiron`, `~/.cache/chiron`)

## [0.1.0] — 2026-11-22

### Added

- Initial Chiron fork: rebrand (app id `chiron`, desktop id `org.dark1ltg.Chiron`), Linux AppImage focus, and first-pass Heroic/Dark1HGL GOG import
