---
name: 🐜 Bug report
about: Something that's supposed to work does not work or the program crashes.
---

Hi, and thanks for reporting errors! You can help us locate the bug by filling in the sections below:

### The issue

Describe what you tried to do, what you expected, and what actually happens. If necessary, give step-by-step reproduction.

### System info

Chiron’s supported release artifact is the **Linux x86_64 AppImage**. Please say which distro/version you run it on (for example “Ubuntu 24.04”, “Fedora 41”, “Steam Deck / SteamOS”), and mention relevant hardware if graphics or gamepad related (GPU, controller).

### Chiron version

Open the main menu — the version is shown in the bottom-left corner. Also say whether you tried the [latest release](https://github.com/dark1ltg/Chiron/releases/latest); it may already include a fix.

Useful build identifiers:

- AppImage file name (for example `Chiron-0.2.13-x86_64.AppImage`)
- Or a source build: git commit / `git describe`

### Chiron log

Attach `lastrun.log` if you can. Locations:

- Linux: `~/.config/chiron/lastrun.log`
- Portable mode: `<directory of the AppImage>/config/lastrun.log`
- With `CHIRON_HOME` / `PEGASUS_HOME` set: `$CHIRON_HOME/.config/chiron/lastrun.log` (or the equivalent under that home override)
