---
name: architecture
description: Check that a change to RR3-client keeps the architecture, separate modules for game data, engine, overlay, server bridge, profiles and launcher with one direction of dependencies. Use on every finished task, and before adding a module or a link between modules.
---

# Architecture check

## The architecture

Linux x86-64 is the only build today, and the code stays ready for Windows and macOS (see
`.claude/rules/platforms.md`). Modules, each with one job:

| Module | Job | May depend on |
|---|---|---|
| `platform` | everything that depends on the operating system or the host CPU, one implementation per system | nothing |
| `gamedata` | the game data in `game/`: checks it, reads the APK version, never writes it | nothing |
| `engine` | runs the game's library: CPU (dynarmic JIT), C library, Java classes, OpenGL ES, audio, input | `platform` | everything that depends on the operating system or the host CPU, one implementation per system | nothing |
| `gamedata` |
| `overlay` | changed copies of game files built from what the server sends | `platform` | everything that depends on the operating system or the host CPU, one implementation per system | nothing |
| `gamedata` |
| `bridge` | the only way to the server: CloudCell calls and multiplayer traffic, with token and APK version | nothing inside the client |
| `profiles` | profiles (one account on one server each), the one save of each, its sync | `bridge` |
| `launcher` | the Qt Quick desktop UI: server, sign-in, version check, Play, settings, logs | `profiles`, `bridge`, `gamedata` |
| `diagnostics` | sessions, logs, crash reports | nothing |

- Every module may depend on `platform`. No module outside `platform` calls the operating system.
- Dependencies go one way. The engine never knows accounts or servers. The launcher never reads or
  writes game files itself.
- Only `bridge` opens a connection to a server. EA host names never reach the internet.
- `game/` is read only for every module. Changes go to the overlay of the profile.
- The launcher is native desktop UI. No HTML, CSS, JavaScript or browser engine inside it.

## How to check

1. Run the dependency check of the test suite. It encodes the table above. A new rule found in
   review is added there in the same change.
2. Read the diff for what it cannot see: game rules in the launcher, network calls outside `bridge`,
   writes into `game/`, operating system code, hard-coded paths or system `#ifdef` outside `platform`.
3. Report each finding as `file:line rule broken`, or `architecture: pass`.
