## Chiron 0.2.13

Bundled community themes land in the AppImage, plus a round of Heroic/Dark1HGL, Steam/Lutris/GOG, and scan polish on top of 0.2.12.

### What’s new

- **Community themes ship in the AppImage.** Reprise, RetroidFlix, Flixnet, refiOS, clean-covers, clearOS, Vapour, EasyLaunch, Ludens, gameOS-fire-sKye, PlayHub, and 9999999-in-1 Polystation are under Settings → Theme — no source build required.
- **Theme paths survive AppImage remounts.** Settings store a stable `share/chiron/themes/<name>/` key instead of a transient `/tmp/.mount_…` path; user theme copies still win over bundled ones.

### What’s fixed

- **Safer Heroic/Dark1HGL close & watchdog.** Games named like store tools (`Legendary.exe`) are no longer killed as helpers; Ren'Py/Python and Electron games count correctly; Flatpak close refuses kill when PIDs are missing; busy sessions never arm `PROCESS_STARTED`; transfer wait is capped; fallback kills clean store-runner children.
- **Steam / Lutris / GOG / ES2.** Prefer Lutris dirs that have `pga.db`; refuse dead `lutris`/`flatpak`/`steam` launch prefixes; escape Flatpak CLI paths; use real `$HOME` for `~/.steam`; expand `~` in ES2 `installdir`; warn when Flatpak Heroic titles are skipped; keep multiple usable GOG installs of the same id.
- **Game-index cache v9.** Fingerprint Flatpak CLI path and ES2 emulator binaries; validate cached `steam` and relative PATH launch commands.
- **No more NoGames flash on reload.** `scanner.running` is set before the library is cleared.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.13-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.13-x86_64.AppImage
./Chiron-0.2.13-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.13-source.tar.gz`

The AppImage and source archive on this release were rebuilt after the README, changelog, and snapshot were aligned with the 0.2.13 launch and config behavior.

```sh
tar xzf Chiron-0.2.13-source.tar.gz
cd Chiron-0.2.13
cmake -B build && cmake --build build
```
