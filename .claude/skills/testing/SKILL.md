---
name: testing
description: Write and run the tests of RR3-client so every behaviour is proven. Use while building any change, and as the first check of every finished change.
---

# Testing

## Rules

- Every behaviour of the change has at least one test named after it. A behaviour without a
  test means the change is not done.
- Tests never need the real game data or a real server unless they are marked as game tests. They
  use small fixtures and a fake server.
- No test touches a real profile or save. Tests run in a temporary profile folder.
- No test depends on another, on time of day or on the internet.

## Kinds of tests

| Kind | Proves |
|---|---|
| Unit | one module's rules, with fakes for the others |
| Native core | the JIT and the C library pieces, against expected guest results |
| Bridge | requests and replies against a fake RR3-server, byte for byte |
| Game | the real game in a temporary profile reaches the screen the scenario names |
| Architecture | the dependency table of `architecture` |

## How to run

1. Run the whole suite with the command in `README.md`. Game tests run when the task touches the
   engine, the overlay or the bridge.
2. Report: the scenarios of the task with their test, the totals, and any failure with its output.
