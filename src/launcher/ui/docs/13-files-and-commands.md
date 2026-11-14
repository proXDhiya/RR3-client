# Files, folders and commands

## Folders

| Folder | Contents |
|---|---|
| `bin/` | The commands below |
| `lib/rr3/` | The launcher and the game runtime, in Python |
| `lib/*.so` | The native runtime |
| `src/` | The C and C++ sources of the native runtime. `src/build` rebuilds it. |
| `share/rr3-launcher/` | The launcher's interface and this documentation |
| `etc/settings.json` | Your settings |
| `etc/events.json` | Rescheduled events (see *Events*) |
| `var/lib/overlay/` | The game's event data with your dates |
| `etc/server.json` | The built-in server's settings (see *Server*) |
| `var/log/launcher.log` | The launcher's own warnings, from its last start |
| `var/lib/apk/` | Your APK |
| `var/lib/extracted/` | The game's libraries, read from the APK |
| `var/lib/android/` | The game's file system: the game data and the active career's live files |
| `var/lib/saves/` | Careers and their backups |
| `var/log/sessions/` | One folder per play session |
| `var/run/` | Files used while the game runs |
| `third_party/` | The ARM64 translator, downloaded and built by `rr3-install` |

> **Note** Your APK, game data, careers, settings and logs are never committed to git.

## Commands

| Command | What it does |
|---|---|
| `bin/rr3-launcher` | Opens the launcher |
| `bin/rr3-play` | Starts the game directly with the launcher's settings |
| `bin/rr3-saves list` | Lists careers. The active one is marked with `*`. |
| `bin/rr3-saves new NAME` | Starts a new career from zero and makes it active |
| `bin/rr3-saves use ID` | Makes a career active |
| `bin/rr3-saves backup ID NOTE` | Backs up a career. The note is optional. |
| `bin/rr3-saves backups ID` | Lists a career's backups |
| `bin/rr3-saves restore ID BACKUP` | Restores a backup |
| `bin/rr3-saves export ID FILE` | Exports a career to a zip |
| `bin/rr3-saves import FILE` | Imports a career from a zip |
| `bin/rr3-import FOLDER` | Imports game data from a folder or a zip |
| `bin/rr3-install APK` | Installs or rebuilds. `--menu` creates the menu entry again. |
