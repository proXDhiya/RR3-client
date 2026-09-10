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

## Checks of a task

Run each skill on the task's change, in this order. A failure sends the task back to `In progress`.

1. `testing`: every scenario of the task has a passing test, the whole suite passes.
2. `architecture`: the layer and module rules hold.
3. `domain-driven-design`: the domain model follows the rules.
4. `design-patterns`: the patterns used are the agreed ones.
5. `code-quality`: format, lint, structure.
6. `security`: logins, input, secrets, dependency and image vulnerabilities.
7. `run-and-test`: the client starts and the task works against a running RR3-server.

## Writing a task

- A heading `## <number>. <name>`, then `Status:` and `Depends on:` lines, then one `gherkin` block.
- Scenarios describe what a player, an admin or the game sees, never classes or tables.
- A new need found while working becomes a new task, never an extra inside the current one.
