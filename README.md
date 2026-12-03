# Chiron

**Chiron is a Linux game library frontend.** Browse your collection and launch emulators, native games, and GOG titles—including Windows/Proton installs from Heroic or Dark1HGL—from one AppImage.

[Download](https://github.com/dark1ltg/Chiron/releases/latest) · [Changelog](CHANGELOG.md)

A focused GPLv3 fork of [Pegasus Frontend](https://github.com/mmatyas/pegasus-frontend). Themes stay compatible; Chiron ships a **Linux x86_64 AppImage** alongside full source archives, with GOG discovery and launch tuned for Heroic / Dark1HGL installs.

## Screenshots

![Library grid](etc/promo/screenshot-library.png)

![Game details](etc/promo/screenshot-details.png)

![Collection bar](etc/promo/screenshot-collections.png)

## Highlights

- Couch-friendly library UI with [Pegasus-compatible themes](https://pegasus-frontend.org/themes/) and SDL2 gamepad navigation
- Multi-source libraries: Emulators (Pegasus metadata/media, EmulationStation, Logiqx, LaunchBox, Playnite), Steam (including Flatpak Steam), Lutris, and GOG
- GOG via Heroic / Dark1HGL (any install path, including Proton) plus native `~/GOG Games`
- Cached game index that is fingerprinted before each scan (so edits made mid-scan are never missed), SQLite playtime tracking with retry on write failure, and atomic favorites persistence that keeps entries for games that are temporarily missing
- Launched games, hook scripts, and power commands get a clean environment: inside the AppImage only Chiron's own `APPDIR` entries are removed from `LD_LIBRARY_PATH`, `LD_PRELOAD`, and similar variables, so your own preloads (MangoHud, GameMode) still apply
- Default grid theme is vendored in `src/themes/pegasus-theme-grid`
- Config under `~/.config/chiron` and cache under `~/.cache/chiron`

## Install

```sh
chmod +x Chiron-*-x86_64.AppImage
./Chiron-*-x86_64.AppImage
```

Grab the latest AppImage or bundled source tarball (`Chiron-*-source.tar.gz`, with submodules included) from [Releases](https://github.com/dark1ltg/Chiron/releases/latest).

## GOG

Reads `~/GOG Games` (native installs that carry a GOG ID keep the same `gog:<id>` identity as their Heroic/Dark1HGL counterpart, so favorites and playtime carry over) and Heroic/Dark1HGL `gog_store/installed.json`, then launches headlessly with `heroic://launch/gog/<appName>?gui=false` while pinning Electron's `--user-data-dir` to the matching config folder and stripping Chiron AppImage environment overrides. Save-syncs and downloads that Heroic/Dark1HGL (including Flatpak Heroic) has in flight are allowed to finish before it is terminated. Chiron automatically prefers the newest **Dark1HGL AppImage** (for example `Heroic-*-gog.*.AppImage` or `dark1hgl*.AppImage` in `~/Applications`, `~/AppImages`, `~/Downloads`, `~/Games`, or `.desktop` entries) over a system-packaged Heroic, and automatically invalidates its game cache when Chiron, `settings.txt`, Heroic/Dark1HGL configs, or Steam/Lutris/EmulationStation metadata files change. Set a path explicitly in `~/.config/chiron/settings.txt` if needed:

```
providers.gog.directories: /path/to/extra/gog/root
providers.gog.launch_helper: /path/to/Heroic-2.22.5-gog.7-linux-x86_64.AppImage
```

## Themes (Pegasus-compatible)

The AppImage is read-only — do **not** put themes inside it, and do **not** use `~/.config/pegasus-frontend/…` (that’s upstream). Chiron loads themes from:

```text
~/.config/chiron/themes/<ThemeName>/
├── theme.cfg
└── theme.qml
```

1. Download a [Pegasus theme](https://pegasus-frontend.org/themes/)
2. Extract so `theme.qml` sits directly in that theme folder (no extra nesting)
3. `mkdir -p ~/.config/chiron/themes && mv /path/to/ThemeName ~/.config/chiron/themes/`
4. Restart Chiron → **Settings → Theme** → select it

Already have Pegasus themes installed? Symlink instead of copying:

```sh
mkdir -p ~/.config/chiron/themes
ln -s ~/.config/pegasus-frontend/themes/SomeTheme ~/.config/chiron/themes/SomeTheme
```

## Build

Build the Linux x86_64 AppImage (uses the static Qt 5.15 / SDL2 toolchain):

```sh
VERSION=0.2.11 ./scripts/build-appimage.sh   # → dist/Chiron-0.2.11-x86_64.AppImage
```

Build and test from source (Qt 5.15+, SDL2, CMake, Ninja/Make):

```sh
git submodule update --init --recursive
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

If building from a release `Chiron-*-source.tar.gz` archive, all submodules are already bundled—skip `git submodule update`.

CI builds both `Chiron-<version>-x86_64.AppImage` and `Chiron-<version>-source.tar.gz` and publishes them to GitHub Releases on `.github/release-request` updates, tag push (`v*`), or `workflow_dispatch` via [`.github/workflows/release-appimage.yml`](.github/workflows/release-appimage.yml).

## License

GPLv3 — see [LICENSE.md](LICENSE.md). Not affiliated with Pegasus Frontend or GOG.
