# Platforms

## Non-negotiables

1. Only Linux x86-64 is built and tested today. Windows and macOS come later.
2. Everything that depends on the operating system sits behind an interface of the `platform`
   module. Every other module calls that interface, never the operating system.
3. Each operating system is one implementation of `platform`, today only `platform/linux`. Adding
   Windows or macOS adds one implementation and its build, with no change in any other module.
4. No Windows or macOS code, stub or build file is written before its task exists.

---

## What belongs to `platform`

| Need | Linux today |
|---|---|
| Folders for data, settings, logs | XDG folders |
| Secret store for tokens | Secret Service |
| Executable memory for the JIT, loading native libraries | `mmap`, `dlopen` |
| Threads, signals, crash backtraces | POSIX |
| Window, OpenGL context, input | the windowing library of the build |
| Audio output | the audio library of the build |
| Starting and watching the game process | POSIX processes |
| Packaging and install | the Linux package |

The host CPU is part of the platform too. Code tied to x86-64 sits behind the same kind of
interface, so an ARM64 host (Apple Silicon) is one more implementation.

## Writing code outside `platform`

- Paths are built with the language's path functions, never by joining strings with `/`. No
  hard-coded `/home`, `~/.local`, `/tmp` or drive letter.
- No `#ifdef` for an operating system and no check of the operating system's name.
- Prefer libraries that already run on all three systems (Qt for the launcher) over code of one system.
- Text files are written as UTF-8 with `\n`, whatever the system.

## Verifying

- The architecture test finds no call to an operating system API outside `platform`.
- `grep` of the change finds no hard-coded path, no system `#ifdef` and no system name check
  outside `platform`.
