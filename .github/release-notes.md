## Chiron 0.2.7

Bug-hunt release fixing favorites and playtime after a cached startup, a SQLite threading hazard, fragile favorites saving, and overlapping game list reloads.

### What’s fixed

- **Favorites and playtime survive a cached startup**: When "scan on launch" is off and Chiron restores the game list from its cache, Steam and Lutris games were rebuilt as plain file paths instead of `steam:`/`lutris:` URIs. Their favorites didn't show up and new playtime was recorded under the wrong key. They are now restored by URI.
- **No more shared SQLite connection across threads**: Every database handle now gets its own Qt SQL connection, so the playtime writer (after a game exits) and a game list scan (Lutris, playtime) can't trample each other's connection. Failed opens no longer leak a registered connection.
- **Safer favorites saving**: `favorites.txt` is written atomically, so a crash or full disk mid-write no longer wipes your list. One failed write also no longer blocks every later save.
- **Reloading during a scan is ignored**: Pressing "Reload game list" while a scan is still running no longer starts a second, overlapping scan that could corrupt the game list.

### Download

`Chiron-0.2.7-x86_64.AppImage`

```sh
chmod +x Chiron-0.2.7-x86_64.AppImage
./Chiron-0.2.7-x86_64.AppImage
```
