## Chiron 0.2.16

Hand-imported Heroic and Dark1HGL games are listed from the executable path stored on that record. The AppImage and source archive are the current build.

### What’s new

- **Executable path.** Chiron uses the executable Heroic or Dark1HGL stored for a hand-imported game. The game folder is the folder that contains that executable. The GamesConfig target executable is not used in its place.
- **Missing helper.** A Heroic, Dark1HGL, or Flatpak Heroic library is still listed when that helper is missing. Launch needs the helper. A Dark1HGL library is not launched with stock Heroic.
- **Version.** The version shown in the menu comes from the `VERSION` file, including source-archive builds.

### What’s fixed

- **Duplicates.** Two hand-imported records are one game when they point at the same executable. A shared folder alone does not merge two games, and a launch path that is itself a folder does not hide another game whose executable only lives inside that folder.
- **Shared sideload id.** If both launchers store the same sideload id with different executables, Chiron keeps one library entry and does not use the other path to hide a separate game.
- **Cache.** The library cache schema was raised so an older duplicate listing is rebuilt on the next start.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.16-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.16-x86_64.AppImage
./Chiron-0.2.16-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.16-source.tar.gz`

```sh
tar xzf Chiron-0.2.16-source.tar.gz
cd Chiron-0.2.16
cmake -B build && cmake --build build
```
