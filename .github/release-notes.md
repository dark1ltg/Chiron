## Chiron 0.2.11

Full-codebase bug-hunt release: stability and correctness fixes across the core runtime, gamepad input, the game cache, every provider (GOG, Steam, Lutris, EmulationStation and more), the QML frontend, and the default theme.

### What’s fixed

- **Game cache is safer and stays fresh**: Fixed a use-after-free when saving the cache, built the cache fingerprint *before* scanning so mid-scan changes force a refresh, fingerprinted Heroic/Dark1HGL, Steam (including Flatpak), Lutris, and EmulationStation files, and kept EmulationStation favorites, play counts, and last-played dates across cached startups.
- **Favorites and playtime no longer get lost**: Toggling a favorite keeps `favorites.txt` entries for games on unmounted drives or disabled providers, and playtime sessions are retried instead of dropped when the database write fails.
- **GOG / Heroic / Dark1HGL**: A native Linux GOG install now keeps the `gog:<id>` identity, so favorites and playtime from Heroic carry over; DLC `.info` files no longer win over the base game; Heroic and Flatpak Heroic save-syncs and downloads are protected from being killed mid-transfer.
- **Steam and Lutris**: Better Flatpak/VDF library discovery, Proton manifest filtering, and release-date parsing for Steam; Lutris games that share a slug are no longer merged into one entry.
- **Cleaner environment for launched programs**: Outside an AppImage your own `LD_LIBRARY_PATH`, `LD_PRELOAD` (MangoHud, GameMode), `QT_*`, and `PYTHON*` settings are passed through untouched; inside the AppImage only Chiron’s own `APPDIR` entries are removed, for games, hook scripts, and power commands alike.
- **Gamepad input**: Stable SDL2 controller IDs, user mappings override system ones, held directions and triggers are released when you start remapping a button or disconnect a pad, and holding both sticks in the same direction no longer cancels early when you release one. The Qt backend can now record and cancel mappings and keeps the controller’s real name.
- **Frontend and default theme**: Fixed dialogs that could not take focus, key auto-repeat firing menu/accept actions repeatedly, stale selections in the game-directory and gamepad editors, special characters in the title filter, and many null-guard and focus-trap edge cases. The default grid theme is now part of the Chiron source tree.
- **Core and providers**: Fixes for launch error handling, symlink-cycle scan hangs, scan cancellation, command quoting, atomic settings/memory saves, and many EmulationStation, Pegasus, Playnite, LaunchBox, Logiqx, and Android metadata edge cases.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.11-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.11-x86_64.AppImage
./Chiron-0.2.11-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.11-source.tar.gz`

```sh
tar xzf Chiron-0.2.11-source.tar.gz
cd Chiron-0.2.11
cmake -B build && cmake --build build
```
