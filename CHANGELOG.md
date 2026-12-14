# Changelog

Every release of the client, newest first. Versions follow `MAJOR.MINOR.PATCH`.

## 0.1.0

The first release.

- Plays the player's own copy of Real Racing 3 in a desktop window, with keyboard, mouse and gamepads.
- Checks the game data and names each missing file.
- Careers that play offline, or on an RR3-server after signing in through the browser.
- Saves kept in step with the server, uploaded every 5 minutes and when the game closes.
- Sign-in tokens in the desktop's keyring.
- Native launcher: careers, settings (frame rate, render scale with AMD FSR 1, quality, MSAA, window,
  sound, logs), the controls, performance, session logs and help.
- A session folder with the log, the errors and the frame times for every start.
- `rr3-client --version` and `rr3-launcher --version`.
- A `.deb` and a `.tar.gz` that hold no file of the game.
