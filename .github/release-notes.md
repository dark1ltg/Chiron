## Chiron 0.2.17

Hand-imported Heroic and Dark1HGL games bring their launcher metadata into Chiron. The AppImage and source archive are the current build.

### What’s new

- **Sideload metadata.** Descriptions, summaries, developers, publishers, genres, release dates, ratings, logos, backgrounds, and screenshots are read from each Heroic or Dark1HGL sideload library entry.
- **Wiki cache.** Missing fields are filled from that profile’s wiki cache when present.
- **Merged copies.** When the same hand-imported game exists in both launchers, Chiron keeps the usable launch path and merges the richer metadata.

### What’s fixed

- **Cache.** The library cache schema was raised so an older listing without sideload metadata is rebuilt on the next start.

### Downloads

- **Linux x86_64 AppImage**: `Chiron-0.2.17-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.17-x86_64.AppImage
./Chiron-0.2.17-x86_64.AppImage
```

- **Full source archive (with submodules)**: `Chiron-0.2.17-source.tar.gz`

```sh
tar xzf Chiron-0.2.17-source.tar.gz
cd Chiron-0.2.17
cmake -B build && cmake --build build
```
