# Reprise

A gamepad-first theme for [Pegasus Frontend](https://pegasus-frontend.org). The
home rail picks up where you left off, the library is a wall of covers you cycle
by collection, and search is an on-screen keyboard over whatever you were
looking at. Every binding is a Pegasus default, so there is nothing to
configure.

![The home screen: a hero for the last game played, and a rail of the rest](docs/screenshots/home.png)

![Home, library and a game's details, in motion](docs/demo.gif)

## Install

Clone into your themes directory, then pick Reprise in Pegasus's settings menu.

```sh
git clone https://github.com/ilyasturki/pegasus-theme-reprise \
  ~/.config/pegasus-frontend/themes/reprise
```

On Windows and macOS the themes directory sits elsewhere; Pegasus's
[config directories](https://pegasus-frontend.org/docs/user-guide/config-dirs/)
page lists them.

Reprise needs nothing beyond what Pegasus already ships: Qt 5.15,
QtGraphicalEffects, QtMultimedia for the interface sounds, and
SortFilterProxyModel.

## Controls

| Button | Does |
| --- | --- |
| D-pad or left stick | Navigate |
| A | Launch, or act on whatever is focused |
| Hold A | Game menu: play, details, favourite |
| B | Back |
| X | Details |
| Y | Favourite, or sort on the Library tab |
| LB / RB | Move between tabs |
| LT / RT | Cycle collection on the Library tab |

![The library: eight columns of covers, with the collection and sort in the header](docs/screenshots/library.png)

Search sits at the right end of the tab bar. The Library sorts by last played,
title, playtime or release date, and remembers both the sort and the collection
between runs.

![Search: an on-screen keyboard over the results, filtering as you type](docs/screenshots/search.png)

A launches on release, so holding it opens the game menu instead: nothing
starts until you let go.

## Artwork

Reprise reads the standard Pegasus asset fields and degrades when they are
missing, so a thinly scraped library still works:

- Covers come from `assets.boxFront`. A game with none gets its title set on
  the card rather than a blank rectangle.
- The home rail prefers `assets.tile` and falls back to the box.
- The backdrop takes `assets.background`, then the first screenshot, then the
  box blurred and darkened, since a 2:3 cover across a wide band is mostly crop.
- The hero shows `assets.logo`, or the game's title when there is none.

It looks best with the full set, which is what SteamGridDB scrapers produce.

![A game's details: its logo over its own artwork, then playtime, description and credits](docs/screenshots/detail.png)

A collection is labelled by the mark matching its `shortname`, and shows its
name as text when there is none. Reprise ships seventeen, covering Windows,
macOS, Linux, Steam and most PlayStation and Nintendo hardware. Retro shortnames
like `snes` or `genesis` show their collection name instead, since no free icon
set carries those marks. To add your own, drop `<shortname>.svg` into
`assets/platforms/`.

## The home rail

The rail lists what you have played, most recent first. Until five games have a
play count, it shows the twelve most recently released titles instead and says
so above the rail, so the first launch is not an empty screen.

## Launch splash (optional, Linux)

Launching a game is a handover between two processes. The theme fades its poster
down to plain ground, Pegasus tears its window down, and a separate `qml`
process fades the same poster back up until the game maps its own window. The
dip through black is deliberate: it is the only handover a compositor animating
both windows cannot expose.

The theme works without it. To turn it on:

```sh
tools/install-splash          # writes both hooks into Pegasus's config
tools/install-splash print    # shows them instead, for a hand install
tools/install-splash remove
```

It needs `qml` from Qt 5 qtdeclarative on PATH, plus qtgraphicaleffects. Under a
gamescope session `xdotool` and `xprop` let the splash know exactly when the game
takes the screen; everywhere else it holds until Pegasus reports the game over,
which costs nothing since the rebuilt frontend maps on top of it.

## Known limits

- Laid out at 1920x1080 and scaled by height. A very wide or very tall screen
  will stretch the margins.
- The library grid is eight columns of 2:3 covers. Square or 4:3 artwork gets
  cropped.
- The on-screen keyboard is QWERTY only.
- The interface is English only.

## Development

`tools/` holds the scripts, each with a `--help`:

```sh
tools/shot --tab 1 --out /tmp/library.png  # render offscreen to a PNG
tools/sample run                           # a fake game, for the launch flow
tools/sounds final                         # regenerate assets/sounds
```

`tools/shot` copies the tree to a scratch directory before injecting its probe,
so a run never touches the working tree or the live `stats.db`.

It also records, which is where `docs/demo.gif` comes from:

```sh
tools/shot --tab 0 --key-gap 1000 --fps 10 --size 640x360 --settle 2000 \
  --warmup 15000 --gif docs/demo.gif \
  --keys "Right Right Right E Wait Wait Wait PgDown Wait Wait Right Right Down I Wait Wait"
```

The numbers read high because offscreen has no vsync: the QML clock runs near
three times wall time, and `--warmup` buys the artwork the wall-clock seconds it
needs to decode before recording starts.

## Licence

MIT, see [LICENSE](LICENSE). Fonts and platform marks carry their own terms:
[CREDITS.md](CREDITS.md).
