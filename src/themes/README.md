# Bundled themes

- **`pegasus-theme-grid`** — default theme, embedded in `themes.qrc` (`:/themes/...`).
- **Filesystem themes** below ship in the **0.2.13+ AppImage** / install tree under
  `share/chiron/themes/<name>/` and show up in **Settings → Theme**.

| Folder | Upstream |
|---|---|
| `RetroidFlix` | [basvroegop/RetroidFlix](https://github.com/basvroegop/RetroidFlix) |
| `clearOS` | [PlayingKarrde/clearOS](https://github.com/PlayingKarrde/clearOS) |
| `EasyLaunch` | [VGmove/EasyLaunch](https://github.com/VGmove/EasyLaunch) |
| `gameOS-fire-sKye` | [HomeStarRunnerTron/gameOS-fire-sKye](https://github.com/HomeStarRunnerTron/gameOS-fire-sKye) |
| `Ludens-Pegasus` | [ZagonAb/Ludens-Pegasus](https://github.com/ZagonAb/Ludens-Pegasus) |
| `PlayHub` | [ZagonAb/PlayHub](https://github.com/ZagonAb/PlayHub) |
| `Vapour-Pegasus` | [ZagonAb/Vapour-Pegasus](https://github.com/ZagonAb/Vapour-Pegasus) |
| `pegasus-theme-9999999-in-1-poly` | [carloslmar/pegasus-theme-9999999-in-1-poly](https://github.com/carloslmar/pegasus-theme-9999999-in-1-poly) |
| `pegasus-theme-clean-covers` | [mlumeau/pegasus-theme-clean-covers](https://github.com/mlumeau/pegasus-theme-clean-covers) |
| `pegasus-theme-flixnet` | [mmatyas/pegasus-theme-flixnet](https://github.com/mmatyas/pegasus-theme-flixnet) |
| `pegasus-theme-refiOS` | [eleo95/pegasus-theme-refiOS](https://github.com/eleo95/pegasus-theme-refiOS) |
| `pegasus-theme-reprise` | [ilyasturki/pegasus-theme-reprise](https://github.com/ilyasturki/pegasus-theme-reprise) |

Each theme keeps its own upstream license/attribution files when present.
See `THIRD_PARTY_NOTICES.md` for the full attribution table.

Helper scripts under a theme's `tools/` directory are **not** installed into
`share/chiron/themes` (dev-only packaging). Theme selection stores a stable
`share/chiron/themes/<name>/` key so AppImage remount paths under `/tmp/.mount_…`
do not break the chosen theme after an upgrade.
