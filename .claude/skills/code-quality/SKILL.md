---
name: code-quality
description: Check the structure and quality of RR3-client code, formatting, naming, size of units, error handling and dead code. Use on every finished task and before any commit.
---

# Code quality

## Rules

- The formatter and linter of each language in the client pass with no warning, run by the
  commands in `README.md`.
- Names come from the game's language (`domain-driven-design`), in full words. No `Manager`,
  `Helper`, `Util` or `Data` units.
- A unit does one thing. A function fits on one screen. Deep nesting becomes early returns or a
  new function.
- No global mutable state outside the engine's guest memory.
- Errors are handled where they can be acted on and shown to the player in plain words. Never
  swallowed.
- No dead code, no commented-out code, no `TODO`. Comments only at the top of a file or unit.
- Every magic number of the game (addresses, sub-sync ids, file offsets) is a named constant with
  the place it was found.

## How to check

1. Run the formatter and linter.
2. Read the diff against the rules and report `file:line rule`, or `code-quality: pass`.
