# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- The package shows its publisher, homepage, bug tracker, requirements and a full description.
- Each release has `SHA256SUMS` and a GitHub attestation that CI built it from this repository.

### Fixed

- The package version carries the pre-release label (`0.1.0~alpha.1`), not only `0.1.0`.

### Security

- The client and launcher are built hardened: stack protector, `_FORTIFY_SOURCE=3`, PIE and full
  RELRO.

## [0.1.0-alpha.1] - 2026-12-15

First public alpha.

### Added

- Native engine that runs your own copy of Real Racing 3 (ARM64) on Linux x86_64.
- Offline play: the game's online services are answered locally, no server needed.
- Online careers on an RR3-server, with browser sign-in (OAuth 2.0 with PKCE), device-code fallback
  and cloud saves.
- Sign-in tokens stored in the desktop keyring, with a private file as fallback.
- Desktop launcher: careers, settings, performance, session logs and built-in help.
- Several careers side by side, each with its own progress, backups, and export and import.
- New careers start from zero; one game at a time per career.
- Keyboard, mouse and gamepad input, and typing into the game's text fields.
- Graphics settings: resolution, fullscreen, FPS cap, quality, anti-aliasing (MSAA) and AMD FSR 1
  upscaling.
- Offline event rounds with past and later rounds open, and repaired older series.
- Game data check that names every missing file.
- Session logs with errors and frame times, and crash reports.
- `--version` for `rr3-client` and `rr3-launcher`.
- `.deb` and `.tar.gz` packages that contain no game files.
