## Chiron 0.2.6

Bug-hunt release fixing 8 real stability, launcher-ranking, playtime, and cache issues across Linux game launching and GOG/Dark1HGL integration.

### What’s fixed

- **No crash when a launched game crashes or is killed (`SIGKILL`/`SIGSEGV`)**: Fixed a null-pointer crash in `ProcessLauncher` when Qt emits `errorOccurred(QProcess::Crashed)` right before `finished(CrashExit)`, and ignored duplicate launch requests while a process is already running
- **Fix playtime database race & use-after-free**: `PlaytimeStats::run()` no longer spawns a background SQLite writer thread while the read connection is still open (or when there are no migrations), prevents concurrent write/migration threads, and resets active queues on DB errors
- **Fix older Dark1HGL AppImage beating a newer build**: Replaced the lossy integer score in `GogGamelist` (where `mtime % 1000` swamped version and `gog.N` revision numbers) with a structured version comparison tuple `(dark1hgl, appimage, major, minor, patch, gog_rev, mtime)` and added `dark1hgl-*` version parsing
- **Auto-heal stale cached launchers**: `GameDataCache` now fingerprints Heroic/Dark1HGL AppImages and `.desktop` entries and validates cached absolute launch executables on load, automatically rescanning if a cached AppImage is upgraded, moved, or deleted
- **Normalize GOG install paths, symlinked configs, `.desktop` paths & collection membership**:
  - Strip trailing slashes via `QDir::cleanPath()` so unmounted/info-less games show their folder name instead of raw numeric IDs and deduplicate properly
  - Deduplicate symlinked config roots (such as `~/.config/dark1hgl -> ~/.config/heroic`) by canonical path
  - Properly unescape freedesktop `\ ` escaped spaces in `.desktop` `Exec=` lines
  - Ensure games already registered by another provider still get added to the `GOG` collection
- **Fix GOG metadata parsing**: Don't corrupt `https://` image URLs into `https:https://`, parse GOG product IDs as 64-bit integers instead of 32-bit `int`, and skip network lookups for non-numeric GOG IDs
- **Clean AppImage environment for user hook scripts**: `ScriptRunner` now strips Chiron's AppImage env vars (`LD_LIBRARY_PATH`, `APPDIR`, `APPIMAGE`, `QT_PLUGIN_PATH`, etc.) before running `game-start` / `game-end` / `quit` scripts on Linux

### Download

`Chiron-0.2.6-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.6-x86_64.AppImage
./Chiron-0.2.6-x86_64.AppImage
```
