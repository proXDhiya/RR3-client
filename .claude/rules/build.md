# Build

## Non-negotiables

1. The client is a native desktop program: an executable built on each operating system with that
   system's own toolchain (GCC or Clang on Linux, MSVC on Windows, Clang on macOS). No container,
   virtual machine or web technology builds or runs it.
2. CMake is the one build description, with a preset per system (`CMakePresets.json`). A build is
   `cmake --preset <system>`, `cmake --build --preset <system>`, `ctest --preset <system>`.
3. Every dependency has an exact version: a library the client fetches itself is pinned to a tag or
   a commit (CMake `FetchContent`). Never a branch, never `latest`.
4. The game runs on the player's PC from the built executable.

---

## Dependencies

| Library | How it comes | Why |
|---|---|---|
| dynarmic | fetched by CMake at a pinned commit, with its bundled externals | ARM64 JIT of the engine |
| GoogleTest | fetched by CMake at a pinned tag | tests |
| nlohmann/json | fetched by CMake at v3.11.3 with its SHA-256 | the game's JSON settings files |
| SDL2 | fetched by CMake at a pinned tag (release-2.30.9) | the game's window, OpenGL ES context and input |
| zlib, Boost headers | the system's development packages | APK reading, dynarmic |
| libsecret | the system's development package, optional | the desktop's keyring for sign-in tokens (without it a file only the player can read) |

What a Linux developer installs once is listed in `README.md`. Windows and macOS get their list
with their tasks.

## Tests

- Unit tests run with `ctest --preset <system>` on the developer's PC.
- Tests that need the real game (game tests of `testing`) run with the player's own game copy in
  `game/`, never in CI.
