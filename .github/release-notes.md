## Chiron 0.2.8

Major stability and bug-fix release resolving threading and shutdown crashes, SDL2 gamepad issues, BlurHash image corruption, reload memory leaks, favorites/playtime persistence bugs, and provider/metadata edge cases. This release also publishes a complete bundled source archive (with submodules included) alongside the Linux x86_64 AppImage.

### What’s fixed

- **Shutdown, scanning & thread safety**: Fixed use-after-free hazards when exiting during background favorites or playtime writes, prevented dropped queued playtime entries, moved scan finalization cleanly onto the main thread without cross-thread `setParent`, waited for active scans before shutdown, and serialized log sink writes across threads.
- **Gamepad & navigation stability**: Fixed SDL2 `gamecontrollerdb.txt` parsing out-of-bounds/comma bugs, inverted null check when adding controllers, and unchecked map lookups on hotplug/disconnect; deduplicated gamepads on relaunch, reset axis navigation on disconnect, and fixed button auto-repeat sticking across game launches.
- **Memory leaks & UI polish**: Freed previous game and collection objects on library reload, deleted dropped entryless games and finished network replies, fixed `FrontendLayer` network factory leaks, and made the multi-file selector dialog close cleanly when launching a game.
- **BlurHash rendering**: Fixed scanline stride corruption on non-4-aligned widths, white-to-black pixel wraparound (`256 -> 0`), and the sRGB linearization threshold.
- **Favorites, playtime, settings & cache**: Kept Steam/Lutris URI games when saving `favorites.txt`, wrote `settings.txt` atomically with `QSaveFile`, fixed `removeGameDirs()` deduplication, persisted theme settings when clearing the last key, fixed playtime negative-duration/`last_played` handling, and serialized collection slugs in the game cache.
- **Providers, launcher & metadata**: Fixed `ProcessLauncher` environment variable substitution offsets, case-insensitive media extensions (`.PNG`, `.JPG`, `.jpeg`, `.MP4`), empty asset/playstats guards in EmulationStation metadata, GOG/Steam/Logiqx/Pegasus filter & metadata edge cases, Playnite progress and launch-helper safety, and `vX.Y.Z` tag parsing in the `.deb` script.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.8-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.8-x86_64.AppImage
./Chiron-0.2.8-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.8-source.tar.gz`

```sh
tar xzf Chiron-0.2.8-source.tar.gz
cd Chiron-0.2.8
cmake -B build && cmake --build build
```
