## Chiron 0.2.5

Fixes GOG games showing up as “Currently not installed” when launched from Chiron while Dark1HGL is installed.

### What’s fixed

- **No more stale cached launch commands across updates**: Chiron’s game index cache now automatically refreshes when you update Chiron, edit settings, or install/import games in Dark1HGL or Heroic
- **Always uses the matching config folder**: Chiron passes `--user-data-dir` matching the exact `gog_store/installed.json` folder it read the game from, so Dark1HGL and Heroic no longer look in the wrong config directory and report installed games as not installed
- **Strict launcher matching**: Separates Dark1HGL, stock Heroic, and Flatpak Heroic instead of mixing one launcher’s install list with another launcher binary
- **Broader Dark1HGL AppImage discovery**: Searches case-insensitively (`*.AppImage` / `*.appimage`), checks `~/` and `~/Games` plus nested folders (up to 2 levels deep), and picks up Gear Lever / AppImageLauncher `.desktop` entries

### Download

`Chiron-0.2.5-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.5-x86_64.AppImage
./Chiron-0.2.5-x86_64.AppImage
```
