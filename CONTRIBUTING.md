# Contributing

Thank you for helping. This file says how a change gets in.

## Before you start

- `TASKS.md` is the one list of work. A change belongs to a task there. A new need becomes a new task.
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

Every test passes before a change is sent. Every scenario of a task has at least one test.

## Code

- C++20, built with the system's own compiler. Every warning is an error.
- Format with `clang-format` and check with `clang-tidy` (the repository's settings).
- Everything that depends on the operating system sits in `src/platform`.
- English everywhere: code, comments, UI text, logs and commits.

## Commits

One logical change per commit, with a single line message: `type(scope): description`.
Types are `feat`, `fix`, `chore`, `docs` and `refactor`.

## Security issues

Do not open a public issue. See `SECURITY.md`.
