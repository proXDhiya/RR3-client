---
name: domain-driven-design
description: Check and guide the model of RR3-client, its profiles, saves, game data and server words, and keep the game's language in code, tests and TASKS.md. Use when a task adds or changes profiles, saves, the overlay or what the client keeps, and on every finished task.
---

# Domain-driven design

## The model

| Concept | Rules |
|---|---|
| Server | an address and the APK versions it supports |
| Profile | one account on one server. Several profiles per PC |
| Save | the one save of a profile, a local copy of the server's master, with the revision it is based on |
| Game data | the player's own copy of the game in `game/`, with its APK version |
| Overlay | the changed game files of one profile, built from the server's schedule and settings |
| Session | one game start, with its logs |

## Rules

- The server's copy of a save is the master. The client never keeps backups, restore points or a
  second career of the same profile.
- A save carries the revision it is based on. An upload refused as stale is followed by a download.
- Words are the game's and the server's words: driver, career, event, round, series, profile, save,
  revision. The same word means the same thing in code, tests and `TASKS.md`.
- Value objects (`ApkVersion`, `ServerAddress`, `SaveRevision`) are immutable and check themselves
  when built.
- The `bridge` translates the server's protocol and nothing else.

## How to check

Read the change and report each break as `file:line rule`, or `domain-driven-design: pass`.
