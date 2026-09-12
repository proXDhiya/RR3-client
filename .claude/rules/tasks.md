# Tasks

## Non-negotiables

1. `TASKS.md` is the one list of work. Nothing is built that is not a task there.
2. Every task is a Gherkin feature with a status. Every scenario becomes at least one test.
3. A task is checked when it is finished, never at the end of the project. It is `Done` only when
   every check below passes.
4. The status changes in the same commit as the work.

---

## Statuses

| Status | Meaning |
|---|---|
| `To do` | not started |
| `In progress` | being built. One task at a time |
| `In review` | built and checked, waiting for the owner |
| `Done` | accepted and committed |

## The loop of a task

Every task, in both repositories, goes through this loop. Nothing is committed before the end.

```
implement
  -> 1. syntax: it compiles, format and lint pass        fail -> back to implement
  -> 2. code-quality                                     fail -> back to implement
  -> 3. architecture                                     fail -> back to implement
  -> 4. domain-driven-design                             fail -> back to implement
  -> 5. design-patterns                                  fail -> back to implement
  -> 6. security                                         fail -> back to implement
  -> 7. testing: every scenario has a test, all pass     fail -> back to implement
  -> 8. run-and-test: the client starts and the task works against a running RR3-server   fail -> back to implement
  -> all pass: status updated, commit
```

- After going back to implement, the loop starts again at step 1, never where it failed.
- Each step is a real run of its skill, with its result written in the task's report. A step is
  never assumed to pass.
- The commit message is written only after step 8 passes.

## Writing a task

- A heading `## <number>. <name>`, then `Status:` and `Depends on:` lines, then one `gherkin` block.
- Scenarios describe what a player, an admin or the game sees, never classes or tables.
- A new need found while working becomes a new task, never an extra inside the current one.
