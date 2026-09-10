---
name: design-patterns
description: Check that RR3-client uses the agreed design patterns in the agreed places and none of the rejected ones. Use when a task adds a handler, an adapter, a Java class stand-in, a UI page or a sync step, and on every finished task.
---

# Design patterns

## Agreed patterns

| Pattern | Where |
|---|---|
| Adapter | `bridge` to the server, the engine's stand-ins for Android libraries and Java classes |
| Registry of handlers | Java classes, C library functions and native calls the game makes, one handler each, never a `switch` |
| Strategy keyed by APK version | anything that differs between game versions (addresses, formats) |
| Model and view | launcher: a backend object with properties and actions, Qt Quick pages bound to it |
| State machine | sign-in, version check and save sync |
| Observer | game state and logs shown live in the launcher |

## Rejected

- Service locator, hidden singletons, God objects that span modules.
- Inheritance for code reuse. Composition first.
- A pattern added "for later" with one use.

## How to check

Read the change and report each misuse or missing pattern as `file:line`, or `design-patterns: pass`.
