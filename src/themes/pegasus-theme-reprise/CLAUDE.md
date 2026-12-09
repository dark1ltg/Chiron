# Reprise

A gamepad-first Pegasus Frontend theme. `tools/` holds the scripts — `shot`
renders the theme offscreen to a PNG, `sample` fakes a game for the launch
flow, `install-splash` writes the hooks, `sounds` regenerates `assets/sounds`.
Each takes `--help`.

Facts the tree does not confess:

- Offscreen has no vsync, so the QML clock runs near three times wall time and
  every `--delay`, `--settle`, `--warmup` and `--key-gap` reads high.
- The dip to plain ground before `launch()` is deliberate, not a flicker: under
  GNOME the compositor animates Pegasus closing and the splash opening, and
  black on black is the only handover it cannot expose.
- The splash's Qt has no QtMultimedia and no wayland plugin, so what
  `launch/Splash.qml` imports must stay clear of both.
- `pegasus-sync` wipes `pegasus-library` and `game_dirs.txt` of anything it did
  not write, which is why the sample game lives in its own tree.
- Pegasus repeats a held button as release/press pairs flagged auto-repeat, and
  samples the L2/R2 axis into a burst of presses with one release, so key
  handlers skip the repeats and act on the release.
