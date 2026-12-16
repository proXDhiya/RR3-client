# Contributing

Thank you for helping. This file says how a change gets in.

## Before you start

- The rules are in `.claude/rules/`, one file per topic. Read the ones your change touches.
- The client is only the game and its launcher. Server code belongs in RR3-server.
- Never add a file of the game (APK, game data, libraries of the game) or a secret to the repository.

## Build and test

Install the tools listed in `README.md`, then:

```sh
cmake --preset linux          # configure
cmake --build --preset linux  # build
ctest --preset linux          # run every test
```

A change that touches memory, parsing, the engine or threads also passes the tests under
AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
cmake --preset linux-asan && cmake --build --preset linux-asan  # build with the sanitizers
ctest --preset linux-asan                                       # run every test under them
```

Every test passes before a change is sent. Every new behaviour has at least one test.

## Code

- C++20, built with the system's own compiler. Every warning is an error. The client's own code is
  built hardened (stack protector, `_FORTIFY_SOURCE=3`, PIE, full RELRO).
- Format with `clang-format` and check with `clang-tidy` (the repository's settings).
- Everything that depends on the operating system sits in `src/platform`.
- English everywhere: code, comments, UI text, logs and commits.

## Commits

One logical change per commit, with a single line message: `type(scope): description`.
Types are `feat`, `fix`, `chore`, `docs` and `refactor`.

## Security issues

Do not open a public issue. See `SECURITY.md`.
