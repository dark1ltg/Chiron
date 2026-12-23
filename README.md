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
