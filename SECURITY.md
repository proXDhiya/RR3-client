# Security

## Reporting a vulnerability

Report it privately through the repository's **Security** tab, **Report a vulnerability**. Do not open a
public issue. Say what is affected, how to reproduce it and what an attacker gains.

You get an answer within a week. A fix is released as a new version and named in `CHANGELOG.md`.

## Supported versions

Only the newest release gets security fixes.

## What the client keeps

- Sign-in tokens are kept in the desktop's keyring, or in a file only the player can read when the
  system has no keyring.
- Session logs mask secrets before they are written.
- The client talks to the server the player chose over HTTPS, with the server's name checked against
  the system's certificate authorities.
