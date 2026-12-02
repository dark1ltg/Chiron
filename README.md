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
- Multi-source libraries: Emulators (Pegasus metadata/media, EmulationStation, Logiqx), Steam, Lutris, and GOG
- GOG via Heroic / Dark1HGL (any install path, including Proton) plus native `~/GOG Games`
- Cached game index, SQLite playtime tracking, and atomic favorites persistence
- Config under `~/.config/chiron` and cache under `~/.cache/chiron`

## Install

```sh
chmod +x Chiron-*-x86_64.AppImage
./Chiron-*-x86_64.AppImage
```

Grab the latest AppImage or bundled source tarball (`Chiron-*-source.tar.gz`, with submodules included) from [Releases](https://github.com/dark1ltg/Chiron/releases/latest).

## GOG

Reads `~/GOG Games` and Heroic/Dark1HGL `gog_store/installed.json`, then launches headlessly with `heroic://launch/gog/<appName>?gui=false` while pinning Electron's `--user-data-dir` to the matching config folder and stripping Chiron AppImage environment overrides. Chiron automatically prefers the newest **Dark1HGL AppImage** (for example `Heroic-*-gog.*.AppImage` or `dark1hgl*.AppImage` in `~/Applications`, `~/AppImages`, `~/Downloads`, `~/Games`, or `.desktop` entries) over a system-packaged Heroic, and automatically invalidates its game cache when Chiron, `settings.txt`, or Heroic/Dark1HGL configs change. Set a path explicitly in `~/.config/chiron/settings.txt` if needed:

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
VERSION=0.2.8 ./scripts/build-appimage.sh   # → dist/Chiron-0.2.8-x86_64.AppImage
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
