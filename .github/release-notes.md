## Chiron 0.2.15

Heroic and Dark1HGL games that were added by hand now show up in the GOG collection. The AppImage and source archive are the current build.

### What’s new

- **Sideloaded games.** Manually imported and externally installed Heroic or Dark1HGL games are listed under GOG, including browser games and launch-URL games.
- **Drives and Proton.** A sideloaded game stays in the library when its drive is unplugged, and launch still goes through the same Heroic or Dark1HGL helper, Proton prefix, and runner rules as other GOG installs.

### What’s fixed

- **Launch sessions.** A browser sideload stays open until its window closes. A launch-URL sideload waits for the game it started, and a later launch leaves an already-open browser game running.
- **Favorites and play time.** If a sideload is the same install as a GOG game, the GOG entry is kept and the sideload’s favorite and play time stay with it. The library cache keeps the old sideload identity so that history still resolves after a cache restore.
- **Documentation.** README, the snapshot, release notes, and the AppStream description now match the sideload import, drive, Proton, and launch-session behavior in this build.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.15-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.15-x86_64.AppImage
./Chiron-0.2.15-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.15-source.tar.gz`

```sh
tar xzf Chiron-0.2.15-source.tar.gz
cd Chiron-0.2.15
cmake -B build && cmake --build build
```
