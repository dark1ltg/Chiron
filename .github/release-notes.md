## Chiron 0.2.18

Heroic and Dark1HGL covers now match the artwork those launchers already show. The AppImage and source archive are the current build.

### What’s fixed

- **Edited covers.** Cover art edited in Heroic or Dark1HGL is used instead of the unedited library cover.
- **Launcher library art.** Installed GOG games from Heroic or Dark1HGL take their covers from that launcher’s library, including the launcher’s local image cache.
- **Image cache.** A remote cover that the launcher already downloaded is loaded from that cache, including the shared Heroic `images-cache` folder.
- **Cache.** The library cache schema was raised so an older listing without that artwork is rebuilt on the next start.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.18-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.18-x86_64.AppImage
./Chiron-0.2.18-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.18-source.tar.gz`

```sh
tar xzf Chiron-0.2.18-source.tar.gz
cd Chiron-0.2.18
cmake -B build && cmake --build build
```
