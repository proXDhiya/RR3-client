---
name: security
description: Check RR3-client for security problems and known vulnerabilities, tokens, the connection to the server, files it writes, secrets and dependencies. Use on every finished task and before any release.
---

# Security

## Rules

- Tokens are kept in the system's secret store through `platform` (Secret Service on Linux), never in a plain file or a log.
- The client talks to a server over HTTPS only, and checks its certificate. Plain HTTP only to
  `localhost`.
- Everything from the server is untrusted: size limits, every field checked, a bad reply shows an
  error and never crashes the game.
- Files are written only inside the client's own folders. Paths from the server are never used as
  file paths without a check.
- No game file, no secret and no token in git or in a package.
- Logs never hold a token, a password or a save's content.

## How to check

1. `gitleaks detect --no-banner` finds no secret.
2. `git ls-files` lists no game file.
3. The dependency scanner of each language reports no vulnerability of high or critical severity.
4. Read the diff against the rules.
5. Report each finding with its severity and `file:line`, or `security: pass`.
