---
name: cpp-implement-review
description: Implement a change or a refactor in RR3-client step by step with tests first, then review it like a senior C++ reviewer before it is committed. Use when starting any C++ task or refactor, and when reviewing a diff, a branch or a commit.
---

# C++ implement and review

The working loop of a change. It feeds the checks of `.claude/rules/tasks.md`, it does not replace
them.

## Implement

1. **Read first.** Read the code the task touches, its tests and the git history of those files
   (`git log --oneline -- <file>`). State the facts in a few lines before changing anything.
2. **Plan small.** Cut the task into steps that each build, pass the tests and make sense alone.
   A refactor is a list of such steps, never one big rewrite.
3. **Test first.**
   - New behaviour: write the GoogleTest case, run it, watch it fail for the right reason.
   - Bug: write the test that shows the bug, watch it fail.
   - Refactor: make sure tests cover the behaviour that moves. If not, add them and watch them pass
     on the old code first.
4. **Make it pass** with the smallest change, following `cpp-engineering`.
5. **Clean** while the tests stay green: names, duplication, long functions.
6. **Verify with fresh output**, never from memory:
   `cmake --build --preset linux && ctest --preset linux`
   plus `ctest --preset linux-asan` (after building that preset) when memory, parsing, the JIT or
   threads changed.
7. Repeat from step 3 for the next step of the plan.

A claim that something works comes with the command that proves it and its result. "Should work"
is not a result.

## Review

Review the diff, not the intent. Get it with `git diff` for work in progress, or
`git diff <base>...HEAD` for a branch.

Read each changed file in this order and note findings:

1. **Correctness.** Does it do what the task asks, on every path? Edge cases: empty input, the
   largest input, a failed call, a second call, a call from another thread.
2. **Lifetime and memory.** Who owns each new object? Can any view, reference, iterator or
   captured `this` outlive what it points to? (`cpp-security`)
3. **Errors.** Is each failure handled where it can be acted on? Nothing swallowed, nothing thrown
   across a C or JIT boundary.
4. **Tests.** Does each behaviour have a test that would fail without the change? Are tests
   independent of time, order and the internet? (`testing`)
5. **Design.** Right module, right direction of dependencies, no third-party type in a public
   header. (`cpp-architecture`)
6. **Craft.** `cpp-engineering` rules, names from the game's language, size of functions.
7. **Scope.** Every changed line traces to the task. Unrelated changes are split out.

## Severity

| Severity | Meaning | Action |
|---|---|---|
| Critical | crash, memory bug, data loss, security hole, wrong result | fix before anything else |
| Important | missing test, broken rule, design that will hurt the next change | fix before commit |
| Minor | naming, small style point | fix if cheap, else note it |

A review finding is checked before it is acted on. A finding that is wrong is answered with the
code or test that shows it, never silently ignored.

## Report

Each finding as `severity file:line problem, fix`, most severe first, or
`cpp-implement-review: pass`. End with what was verified and the commands that ran.
