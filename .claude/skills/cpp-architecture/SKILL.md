---
name: cpp-architecture
description: Design and review the structure of RR3-client C++ code, modules as CMake targets, interfaces, dependency direction, headers, ownership across modules and decision records. Use before adding a module, a class that crosses modules or a new dependency, when a module grows too big, and when planning a refactor of more than one file.
---

# C++ architecture

How the code is cut into pieces. The module table and its allowed dependencies live in
`architecture`, this skill is how to design inside that table and how to judge a design.

## Principles

- A module is a CMake target (`rr3-<module>`) with one job. Its public headers are its interface,
  everything else stays in its `.cpp` files.
- Dependencies point one way, towards `platform`. A cycle is a design error, never a
  forward-declaration trick.
- A module depends on an interface (an abstract class or a concept), not on another module's
  concrete class, when the other side has more than one implementation or must be faked in a test.
- Data crosses a module boundary as values or views, never as a pointer into another module's
  internals.
- Each long lived object has one owner. The owner is written down in the type: `std::unique_ptr`
  member, value member, or reference to something the composition root owns.
- One composition root (`src/app`) builds the objects and wires them together. No module looks up
  another one through a global or a singleton.

## Physical design

- A header compiles alone. Each `Foo.h` is the first include of its `Foo.cpp`, which proves it.
- Headers hold declarations. Code in a header only for templates, `constexpr` and one-line
  accessors.
- Pimpl (`std::unique_ptr<Impl>`) when a class would otherwise pull a heavy third-party header
  (Boost, SDL, OpenSSL, dynarmic) into its public header.
- Third-party types never appear in a module's public header. They stay behind an adapter
  (`design-patterns`).
- A file holds one class or one cohesive set of free functions. Above about 500 lines, look for
  the second job hiding in it.

## Interfaces

- Small: one role per interface. A fake for a test implements it in a few lines.
- Virtual destructor, no data, copy and move deleted.
- Named after the role in the game's language (`domain-driven-design`), never `IManager`.
- Compile time polymorphism (a concept) when the choice is fixed at build time and speed matters,
  as in the engine's hot paths. Runtime polymorphism everywhere else.

## Signs a design needs work

| Sign | Likely fix |
|---|---|
| A header includes ten others | split the class or add a pimpl |
| A test needs the whole program to build one object | inject the interface it uses |
| A change in one module recompiles all of them | a type leaks through a public header |
| A class has `Manager`, `Helper` or `Util` in its name | name its one job, or split it |
| Two modules include each other's headers | extract the shared value type, or invert one side |
| A `switch` on a type or version spreads over files | registry or strategy (`design-patterns`) |

## Decisions

A decision that is hard to undo (new module, new dependency, a public interface between modules,
a threading model) gets a short record in the merge request or commit body:

- Context: the problem and its constraints.
- Decision: what was chosen.
- Options: what else was looked at, and why not.
- Consequences: what becomes easier, what becomes harder.

## How to check

1. Run the architecture tests: `ctest --preset linux -R architecture`.
2. For the module the change touches, list its includes from other modules:
   `grep -rhoE '#include "[a-z]+/' src/<module> | sort | uniq -c`
   Every module named must be allowed by the table in `architecture`.
3. Read the change against the principles and signs above.
4. Report each finding as `file:line principle broken` with the fix, or `cpp-architecture: pass`.
