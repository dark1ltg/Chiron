# Chiron v0.2.12 snapshot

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
VERSION=0.2.12 ./scripts/build-appimage.sh   # → dist/Chiron-0.2.12-x86_64.AppImage
```

If you start from a release `Chiron-*-source.tar.gz`, all submodules are already included, so skip the `git submodule` step. Releases are built and published automatically by [GitHub Actions](.github/workflows/release-appimage.yml).

</details>

## About

Chiron is a Linux-focused fork of [Pegasus Frontend](https://github.com/mmatyas/pegasus-frontend), released under the GPLv3 ([LICENSE.md](LICENSE.md)). Not affiliated with Pegasus Frontend or GOG.


---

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
