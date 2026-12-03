# Chiron v0.2.11 snapshot (commit 55ba2067)

Source: https://github.com/dark1ltg/Chiron

---

# Chiron

**All your games, one beautiful library, one click away.**

Chiron brings your emulators, Steam games, Lutris games, and GOG collection together in a single couch-friendly launcher for Linux. Pick up a controller, scroll through your library, and play. No juggling launchers, no hunting for install folders.

[Download the AppImage](https://github.com/dark1ltg/Chiron/releases/latest) · [What's new](CHANGELOG.md)

## Screenshots

![Library grid](etc/promo/screenshot-library.png)

![Game details](etc/promo/screenshot-details.png)

![Collection bar](etc/promo/screenshot-collections.png)

## Why Chiron

- **One library for everything.** Retro emulators, Steam (including Flatpak Steam), Lutris, and GOG all show up side by side, with box art, descriptions, and videos when you have them.
- **Made for the big screen.** Navigate the whole thing with a gamepad or keyboard. Remap any button to suit you.
- **GOG that just works.** Chiron finds your GOG games whether they were installed natively or through Heroic or Dark1HGL, and launches them straight into the game without opening a launcher window. Your favorites and play time follow the game, no matter how it was installed.
- **Always up to date.** Chiron notices when your games or settings change and refreshes your library on its own. Favorites for games on a drive that is not plugged in are kept safe until it comes back.
- **Tracks your play time.** See how long you have spent in every game, and what you played last.
- **Make it yours.** Chiron works with the huge catalog of community [Pegasus themes](https://pegasus-frontend.org/themes/), so you can change the whole look in a minute.
- **Nothing to install.** Download one file, make it executable, and run it. Your settings live in `~/.config/chiron`, and Chiron stays out of the rest of your system.

## Get started

```sh
chmod +x Chiron-*-x86_64.AppImage
./Chiron-*-x86_64.AppImage
```

Grab the latest AppImage from [Releases](https://github.com/dark1ltg/Chiron/releases/latest). Every release also includes the full source code.

<details>
<summary><strong>Technical details</strong> (settings, themes, building from source)</summary>

### GOG settings

Chiron picks up GOG games from `~/GOG Games` and from Heroic or Dark1HGL automatically. If you keep your games somewhere unusual, or want to choose a specific Heroic or Dark1HGL for launching, add this to `~/.config/chiron/settings.txt`:

```
providers.gog.directories: /path/to/extra/gog/root
providers.gog.launch_helper: /path/to/Heroic-2.22.5-gog.7-linux-x86_64.AppImage
```

### Installing themes

Chiron comes with a clean grid theme, and you can add more:

1. Download a theme from [pegasus-frontend.org/themes](https://pegasus-frontend.org/themes/)
2. Extract it so `theme.qml` sits directly inside its own folder
3. Move that folder into `~/.config/chiron/themes/`
4. Restart Chiron and choose it under **Settings → Theme**

Already use Pegasus themes? Link them instead of copying:

```sh
mkdir -p ~/.config/chiron/themes
ln -s ~/.config/pegasus-frontend/themes/SomeTheme ~/.config/chiron/themes/SomeTheme
```

### Building from source

Chiron is open source and built with Qt 5.15, SDL2, and CMake.

```sh
git submodule update --init --recursive
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

To build the AppImage yourself:

```sh
VERSION=0.2.11 ./scripts/build-appimage.sh   # → dist/Chiron-0.2.11-x86_64.AppImage
```

If you start from a release `Chiron-*-source.tar.gz`, all submodules are already included, so skip the `git submodule` step. Releases are built and published automatically by [GitHub Actions](.github/workflows/release-appimage.yml).

</details>

## About

Chiron is a Linux-focused fork of [Pegasus Frontend](https://github.com/mmatyas/pegasus-frontend), released under the GPLv3 ([LICENSE.md](LICENSE.md)). Not affiliated with Pegasus Frontend or GOG.

---

# Changelog

All notable changes to **Chiron** are documented here.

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

