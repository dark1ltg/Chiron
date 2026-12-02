## Chiron 0.2.9

Ensures Heroic / Dark1HGL closes cleanly when a launched GOG game exits and drops the user straight back into Chiron with window focus restored.

### What’s fixed

- **Close Heroic / Dark1HGL when the game closes**: Before launching a `heroic://launch/` game on Linux, Chiron closes any pre-existing Heroic / Dark1HGL instance holding Electron’s `SingletonLock` (covering `--user-data-dir`, `~/.config/dark1hgl`, `~/.config/heroic`, and Flatpak Heroic) so the headless `--no-gui` session owns the launch, tracks the full game lifecycle, and exits cleanly when the game ends. After the game finishes, Chiron runs a verified cleanup pass so Heroic / Dark1HGL never lingers open or in the system tray.
- **Drop straight back into Chiron**: When rebuilding the frontend after a game closes, Chiron now explicitly shows, raises, and activates its window (with a short post-map focus pass for Linux window managers) so keyboard and gamepad focus return directly to Chiron.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.9-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.9-x86_64.AppImage
./Chiron-0.2.9-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.9-source.tar.gz`

```sh
tar xzf Chiron-0.2.9-source.tar.gz
cd Chiron-0.2.9
cmake -B build && cmake --build build
```
