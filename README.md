# RR3-client

A desktop client for Real Racing 3. It runs your own copy of the game on your computer, with a
launcher for careers, settings and online play.

Linux today. Windows and macOS are planned.

## Features

- Plays offline, no server needed
- Online careers on an RR3-server, with browser sign-in and cloud saves
- Several careers, each with its own progress, backups, and export and import
- Keyboard, mouse and gamepad
- Resolution, fullscreen, FPS cap, anti-aliasing and AMD FSR 1 upscaling

## Getting started

1. Build the client: see [BUILDING.md](BUILDING.md).
2. Put your own game files in `game/`:
   ```
   game/<your Real Racing 3 APK>.apk
   game/files/...
   ```
3. Start the launcher, add a career and press Play:
   ```sh
   ./out/linux/rr3-launcher
   ```

The launcher's Help page covers careers, online play, backups, settings and troubleshooting.

## Installing a release

Each [release](https://github.com/proXDhiya/RR3-client/releases) has a `.deb`, a `.tar.gz` and
their `SHA256SUMS`. Check the download, then install it:

```sh
sha256sum --check --ignore-missing SHA256SUMS                 # the file is the one CI published
gh attestation verify rr3-client-*.deb --repo proXDhiya/RR3-client  # CI built it from this repository
sudo apt install ./rr3-client-*.deb                           # install it
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Report security issues as described in
[SECURITY.md](SECURITY.md).

## Legal

RR3-client is an independent, non-commercial community project made for preservation and
interoperability.

- It is not affiliated with, endorsed by or sponsored by Electronic Arts, Firemonkeys or any of their
  partners.
- "Real Racing 3", "EA" and related names and logos are trademarks of their respective owners and are
  used here only to describe what the software works with.
- This repository and its releases contain no game code, game data or other copyrighted assets of the
  game. You need your own legally obtained copy.
- The project does not support or condone piracy. Issues or requests about obtaining game files will
  be closed.
