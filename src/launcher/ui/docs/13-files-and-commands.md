# Files, folders and commands

## Folders

The client keeps everything in your home folder, in the usual Linux places.

| Folder | Contents |
|---|---|
| `~/.config/rr3-client/launcher.json` | Your settings, the game folder and the active career |
| `~/.config/rr3-client/launcher.ini` | The launcher window's size and place |
| `~/.local/share/rr3-client/profiles/` | One folder per career: its progress, driver and server sign-in |
| `~/.local/share/rr3-client/game/` | The game data unpacked by **Import from .zip** |
| `~/.local/state/rr3-client/logs/sessions/` | One folder per play session (see *Logs*) |
| `~/.local/state/rr3-client/live.json` | The running game's live figures, for **Performance** |

Your game folder stays where you chose it. The client only reads it. Changed copies of game files,
such as the event dates of a career, go into the career's own folder.

> **Note** A career on a server holds the sign-in token of that server in its folder. Do not share a
> career folder. Use **Export** instead.

## Commands

| Command | What it does |
|---|---|
| `rr3-launcher` | Opens the launcher |
| `rr3-client play [folder]` | Plays the game in a window, with the career and settings the launcher passes |
| `rr3-client check-game [folder]` | Checks a game folder and prints the APK version, or names each missing file |
| `rr3-client start-game [folder]` | Loads and starts the game without a window, and reports, for diagnostics |
| `rr3-client load-game [folder]` | Loads the game's libraries and lists what the client does not provide yet, for diagnostics |

`--trace` after `play` or `start-game` lists every system call the game makes. Without a folder, the
commands use `game/` in the current folder.
