---
name: cpp-engineering
description: Write, refactor and clean RR3-client C++ to the level of a senior C++ engineer, modern C++20 idioms, the C++ Core Guidelines, ownership, error handling, clang-tidy and sanitizers. Use when writing new C++, refactoring or modernizing existing C++, or cleaning a module.
---

# C++ engineering

The craft of the code. `code-quality` checks the result, this skill is how the code gets there.

## Ground rules

- C++20 is the standard of the build (`CMakeLists.txt`). No C++23 feature (`std::expected`,
  `std::print`, deducing `this`) until the standard is raised in its own task.
- GCC 13 and Clang 18 both compile the client. Code builds on both with no warning.
- A refactor never changes behaviour. A test pins the behaviour before the code moves
  (`cpp-implement-review`).

## Ownership and lifetime

| Instead of | Write | Why |
|---|---|---|
| `new` and `delete` | `std::make_unique`, a value, a container | the owner frees it, on every path |
| raw owning pointer | `std::unique_ptr`, `std::shared_ptr` only for real shared ownership | ownership is in the type |
| pointer and length | `std::span<T>` or `std::span<const T>` | one argument, bounds known |
| `const std::string&` for read only text | `std::string_view` | no copy, any string fits |
| handle closed by hand (`fd`, `dlopen`, `mmap`, SDL) | a small RAII type, move only | closed once, even on error |
| C array | `std::array` | value semantics, `.size()` |

- Rule of zero: a class that owns through members writes no destructor, copy or move. A class that
  owns a raw resource writes all five, or deletes copy.
- A raw pointer or a reference never owns. It observes, and the owner outlives it.
- A `std::string_view` or `std::span` member, or one returned from a function, points into
  something that outlives it. Say what in the type's comment.

## Types and values

- `enum class`, never a plain `enum`.
- `constexpr` constants, never `#define` for a value. Magic numbers of the game are named
  constants with the place they were found (`code-quality`).
- A strong type for a value that is easy to swap: `GuestAddress`, `ByteOffset`, not two
  `std::uint32_t`.
- Every variable is initialized where it is declared. `const` by default.
- `std::variant` for a closed set of alternatives, never a `union` with a tag.
- `[[nodiscard]]` on a function whose result is an error or a resource.
- Fixed width integers (`std::uint32_t`) for anything with a guest or file layout.
- Conversions are explicit: `static_cast`, and `std::bit_cast` for reinterpreting bytes. No C
  cast. `reinterpret_cast` only at the guest memory boundary of `engine`.

## Functions

- One job, fits on one screen, at most four parameters. More becomes a struct with designated
  initializers.
- Parameters: cheap types by value, read only big types by `const&` or a view, sink parameters by
  value then `std::move`. No output parameter when a return value works.
- Early return over nested `if`.
- Algorithms and ranges (`std::ranges::find_if`, `std::views::filter`) over a raw loop that
  searches, counts or copies.
- Concepts and `requires` over `enable_if`.

## Errors

- A failure that the caller expects (bad server reply, missing file, wrong APK version) is a
  return value: `std::optional` when the reason does not matter, a result type with the reason
  when it does. Follow the type the module already uses.
- An exception is for what cannot go on. Never thrown across the engine's JIT frames or a C
  callback.
- An error is never swallowed. It is handled where it can be acted on and reaches the player in
  plain words (`code-quality`).

## Concurrency

- `std::jthread` and `std::stop_token` over `std::thread` with a manual join.
- `std::scoped_lock` over `lock()` and `unlock()`. Several mutexes are taken in one
  `std::scoped_lock`.
- Shared state is owned by one object with the mutex next to it. No global mutable state.
- `std::atomic` only for a single flag or counter. Anything more takes a mutex.

## Headers and build

- `#pragma once`. A header includes what it uses and nothing more. Forward declare in headers
  when a pointer or reference is all it needs.
- No `using namespace` in a header.
- Each module is its own CMake target with `target_*` commands. No global `include_directories`
  or `add_definitions`.

## Tooling

1. `clang-format` on every changed file.
2. `clang-tidy` with the repository's `.clang-tidy`, on the build of the `linux` preset (it exports
   `compile_commands.json`):
   `run-clang-tidy -p out/linux -quiet 'src/<module>/.*'`
3. A modernizing refactor runs one check at a time with `-fix`, builds, tests, and is one commit:
   `run-clang-tidy -p out/linux -checks='-*,modernize-use-override' -fix 'src/.*'`
4. Tests under AddressSanitizer and UndefinedBehaviorSanitizer when the change touches memory,
   parsing, the JIT or threads, with the `linux-asan` preset:
   `cmake --preset linux-asan && cmake --build --preset linux-asan && ctest --preset linux-asan`
5. clang-tidy's settings: `.clang-tidy` at the root, and `src/engine/.clang-tidy` which allows
   pointer arithmetic, `reinterpret_cast` and variadic calls at the guest memory boundary only.

## Refactoring order

When cleaning a module, fix in this order and commit each step on its own:

1. Memory and lifetime (ownership, dangling views, unchecked indexes).
2. Error handling (swallowed errors, exceptions across C boundaries).
3. Types (strong types, `enum class`, casts, initialization).
4. Structure (long functions, duplication, nesting).
5. Style (names, ranges, `constexpr`).

## Excuses to reject

| Excuse | Answer |
|---|---|
| "It compiles with no warning" | Warnings only show what the flags ask for. Run clang-tidy and the sanitizers. |
| "Just a refactor, no test needed" | A refactor without a test is a rewrite. Pin the behaviour first. |
| "`unique_ptr` is slower" | It costs nothing over a raw pointer. Measure before claiming. |
| "I will clean it later" | Later never comes. Clean it in this change or leave it untouched. |

## How to check

Read the diff against this file and report `file:line rule`, or `cpp-engineering: pass`.
