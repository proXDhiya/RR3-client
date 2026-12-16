---
name: architecture
description: Check that a change to RR3-client keeps the architecture, separate modules for the platform, game files, engine, saves, server bridge, offline server, diagnostics, launcher and app with one direction of dependencies. Use on every finished task, and before adding a module or a link between modules.
---

# Architecture check

## The architecture

Linux x86-64 is the only build today, and the code stays ready for Windows and macOS (see
`.claude/rules/platforms.md`). Modules under `src/`, each with one job:

| Module | Job | May depend on |
|---|---|---|
| `platform` | everything that depends on the operating system or the host CPU, one implementation per system | nothing |
| `gamefiles` | the game data in `game/`: checks it, reads the APK version, its archives and data files, builds the overlay copies | nothing |
| `offline` | the game's online services answered on the player's PC, for play with no server | nothing |
| `engine` | runs the game's library: CPU (dynarmic JIT), loader, C library, Java classes, OpenGL ES, text | `platform` |
| `diagnostics` | session logs and telemetry | `platform` |
| `saves` | a profile's save, the game's progress files packed in one block, and its sync | `platform` |
| `bridge` | the only way to the server: CloudCell calls with token and APK version, the offline server when there is no server | `platform`, `offline` |
| `launcher` | the Qt Quick desktop UI: profiles, server, sign-in, version check, Play, settings, logs | `platform`, `bridge`, `gamefiles`, `saves` |
| `app` | the composition root: one run of the game, builds every module and wires them | every module |

- No module outside `platform` calls the operating system.
- Dependencies go one way. The engine never knows accounts or servers. The launcher never reads or
  writes game files itself.
- Inside a module with layers, `domain` includes only itself, `application` never includes
  `infrastructure`.
- Only `bridge` opens a connection to a server. EA host names never reach the internet.
- `game/` is read only for every module. Changes go to the overlay of the profile.
- The launcher is native desktop UI. No HTML, CSS, JavaScript or browser engine inside it.

## How to check

1. Run the dependency check: `ctest --preset linux -R '^architecture$'`. It encodes the table
   and the layer rules above (`tests/architecture/check.sh`). A new module or a new rule is added
   there in the same change.
2. Read the diff for what it cannot see: game rules in the launcher, network calls outside `bridge`,
   writes into `game/`, hard-coded paths or system `#ifdef` outside `platform`.
3. Report each finding as `file:line rule broken`, or `architecture: pass`.
