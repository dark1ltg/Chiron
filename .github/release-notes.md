## Chiron 0.2.12

GOG / Heroic / Dark1HGL and AppImage launch hardening on top of 0.2.11. Safer Flatpak coexistence, no more silent failed launches against a busy Heroic lock, and cleaner child-process environments from the AppImage.

### What’s fixed

- **Flatpak GOG launches no longer kill native Dark1HGL/Heroic.** Launching a Flatpak-sourced game only touches the Flatpak sandbox — your separate Dark1HGL AppImage session stays running.
- **Busy Heroic is honest.** If Heroic is downloading or cloud-syncing and still holds its session lock, Chiron refuses the launch with a clear error instead of starting a second instance that immediately fails.
- **Stuck headless helpers get closed.** After the game process tree goes away (or never starts), a headless Heroic/Dark1HGL that refuses to exit is shut down so Chiron’s UI comes back.
- **Safer AppImage child environment.** `PATH` and `XDG_DATA_DIRS` under Chiron’s own `APPDIR` are stripped for launched games; unusual `APPIMAGE`-without-`APPDIR` setups no longer wipe your `LD_PRELOAD` (MangoHud, GameMode).
- **Flatpak discovery without the CLI.** Steam/Heroic Flatpak installs are detected from their install directories even when `flatpak` is missing from PATH; Flatpak data roots use the real `$HOME`.
- **GOG library correctness.** `launch_helper` can no longer cross-launch a Dark1HGL library with stock Heroic; DLC `.info` files no longer rename the base game; native and Heroic entries for the same folder merge on a stable numeric `gog:` id; `dark1-hgl` config dirs are discovered.
- **Smaller edges.** Full-argv transfer detection, empty-hostname SingletonLock refusal, narrower forced child kills, every Lutris DB root fingerprinted, AppImage icon fail-fast, pinned linuxdeploy URLs, and `CHIRON_HOME` as a home override.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.12-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.12-x86_64.AppImage
./Chiron-0.2.12-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.12-source.tar.gz`

```sh
tar xzf Chiron-0.2.12-source.tar.gz
cd Chiron-0.2.12
cmake -B build && cmake --build build
```
