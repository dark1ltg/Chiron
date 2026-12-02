## Chiron 0.2.10

Hardens the Heroic / Dark1HGL lifecycle and window-return flow introduced in 0.2.9, resolving all edge cases in headless error recovery, process verification, Flatpak cleanup, and window focus restoration.

### What’s fixed

- **Headless pre-launch deadlock recovery**: Monitors `--no-gui` Dark1HGL/Heroic output (while forwarding logs to `stderr`) and cleanly terminates a stuck headless launcher if it hits a fatal pre-launch error (`Could not receive game data`, invalid Wine/Proton, missing game), dropping the user back into Chiron instead of hanging invisibly.
- **Safer process & lock verification**: Matches `/proc/<pid>/exe`, `/proc/<pid>/comm`, `argv[0]`, and explicit `--user-data-dir=` flags (preventing recycled-PID false positives), checks `SingletonLock` hostname prefixes on shared `$HOME`, handles `State:\tX` and `ESRCH` cleanly, warns with an extended `SIGTERM` grace window if a Heroic download/sync is active, and cleans up Electron child helpers and stale `SingletonLock`/`SingletonSocket` files on `SIGKILL`.
- **Non-blocking cleanup & Flatpak fixes**: Strips Chiron’s AppImage environment before calling `flatpak ps` / `flatpak kill`, bounds all Flatpak commands with timeouts and waits for the sandbox to exit, and pumps non-input Qt events during cleanup so the UI stays responsive.
- **Query-style URLs & window restoration**: Recognizes both `heroic://launch/gog/...` and `heroic://launch?appName=...` URLs, restores minimized Chiron windows in `bringToFront()`, and scopes the post-rebuild focus timer exclusively to returning from a game.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.10-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.10-x86_64.AppImage
./Chiron-0.2.10-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.10-source.tar.gz`

```sh
tar xzf Chiron-0.2.10-source.tar.gz
cd Chiron-0.2.10
cmake -B build && cmake --build build
```
