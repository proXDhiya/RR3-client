---
name: cpp-security
description: Audit RR3-client C++ for memory safety and security bugs, buffer overflows, integer overflows, use after free, races, untrusted input from the server and the APK, the JIT's executable memory, tokens, and the build's hardening. Use when a change parses input, touches memory, the JIT, threads, the network or tokens, and before any release.
---

# C++ security

The memory safety layer under `security`. `security` owns the project rules (tokens, HTTPS,
secrets in git), this skill hunts the bug classes of native code.

## Untrusted input

Everything below is written by someone else and can be hostile:

| Source | Read by |
|---|---|
| server replies (JSON, binary sync data) | `bridge` |
| the APK, its ZIP entries and the game's files | `gamefiles` |
| saves on disk | `saves` |
| guest memory and guest arguments of native calls | `engine` |

For each, before the data is used:

- Every length, count and offset is checked against the real size of the buffer it indexes,
  before the read. Never trust a length field.
- Arithmetic on sizes cannot overflow: check `a <= max - b` before `a + b`, or use a checked
  helper. Sizes are unsigned and wide enough (`std::size_t`, `std::uint64_t`).
- Decompression has a limit on the output size (ZIP bombs).
- A path that comes from data is checked to stay inside its folder after it is joined
  (`std::filesystem::weakly_canonical`, then compare the prefix). No `..`, no absolute path.
- JSON fields are checked for type and presence before use (`contains` and `is_*`, or `value`
  with a default). `at()` on a missing key throws, so never let it escape to the game loop.
- A failure is an error shown to the player, never a crash.

## Bug classes to hunt

| Class | Look for |
|---|---|
| Out of bounds | `operator[]` on data from outside, `memcpy` with a computed size, pointer arithmetic, `std::span::subspan` without a size check |
| Integer overflow and truncation | `int` for sizes, a `std::uint64_t` narrowed to 32 bits, signed and unsigned compared, a multiplication for an allocation |
| Use after free and dangling | `string_view` or `span` of a temporary, an iterator kept over `push_back` or `erase`, a lambda capturing `this` or by reference that runs later, a callback after its owner died |
| Uninitialized memory | a struct read from bytes without every field set, a buffer sent before it is filled |
| Races | data touched from the game thread and the launcher or network thread without a lock, a check then use on a file |
| Type confusion | `reinterpret_cast` outside the guest memory boundary, a cast of a `std::variant` without `std::get_if` |
| Format and command | a user or server string in a format string, a shell command built from strings (`system`, `popen`) |
| Secrets in memory | a token kept longer than needed, or copied into a log or a crash report |

## JIT and native code

- Executable memory is never writable and executable at the same time (W^X): map writable, write,
  then switch to read and execute, through `platform`.
- Guest addresses are checked against the guest's mapped ranges before the host touches them.
- A native library is loaded only from the game data folder, by a full path, never by a bare name
  that the search path could resolve elsewhere.

## Build hardening

`CMakeLists.txt` builds the client's own targets with `RR3_HARDENING` and links its executables
with `RR3_LINK_HARDENING`:

- `-fstack-protector-strong`, `-fstack-clash-protection`
- `-D_FORTIFY_SOURCE=3` in optimized builds, `-D_GLIBCXX_ASSERTIONS` in debug builds
- position independent executables, `-Wl,-z,relro,-z,now`

A new target of the client without these flags is a finding. Check a built executable with
`readelf -h` (type `DYN`) and `readelf -d` (`BIND_NOW`).

## How to check

1. Build and run the tests under AddressSanitizer and UndefinedBehaviorSanitizer:
   `cmake --preset linux-asan && cmake --build --preset linux-asan && ctest --preset linux-asan`.
   Any report is a finding.
2. Run the clang-tidy security checks on the touched files:
   `run-clang-tidy -p out/linux -checks='-*,bugprone-*,cert-*,clang-analyzer-security*,clang-analyzer-core*' 'src/<module>/.*'`
3. For each untrusted source the change reads, follow the data from where it enters to where it
   is used, and check the rules above on that path.
4. Read the diff for every bug class in the table. A refactor is read as risky until shown
   otherwise, since refactors break checks that were there.
5. Run `security` for the project rules.
6. Report each finding with severity (critical, high, medium, low), `file:line`, the input that
   triggers it and the fix, or `cpp-security: pass`. Say what was not covered.
