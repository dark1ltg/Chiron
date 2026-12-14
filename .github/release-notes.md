## Chiron 0.2.14

Documentation and command-line help now match the current 0.2.13 launch and config behavior. The AppImage and source archive are the current build.

### What’s updated

- **GOG launch docs.** Dark1HGL libraries ignore a stock Heroic `providers.gog.launch_helper`. Flatpak Heroic libraries launch through Flatpak. An already-open helper is closed before launch unless a game, download, or cloud save sync is still running.
- **Portable logs.** Portable mode keeps `lastrun.log` beside the AppImage or binary, and turns on with `--portable` or `portable.txt`.
- **Gamepad help.** `--help` now says Chiron when describing automatic gamepad layout detection.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.14-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.14-x86_64.AppImage
./Chiron-0.2.14-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.14-source.tar.gz`

```sh
tar xzf Chiron-0.2.14-source.tar.gz
cd Chiron-0.2.14
cmake -B build && cmake --build build
```
