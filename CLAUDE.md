# CLAUDE.md: RR3-client

The client of the Real Racing 3 restoration: players install it, sign in to an RR3-server and play.
Its server is RR3-server.

**This file is a router, not the rules.** The rules live in `.claude/rules/`, one file per topic.
Read the ones your task touches, every time.

| Rule file | Read it when the task touches |
|---|---|
| [agent-behavior.md](.claude/rules/agent-behavior.md) | **Always.** Ask vs proceed, short answers, surgical changes |
| [workflow.md](.claude/rules/workflow.md) | Commits, merge requests, the README |
| [platforms.md](.claude/rules/platforms.md) | Anything that touches the operating system: files, folders, processes, window, audio, JIT memory, packaging |
| [build.md](.claude/rules/build.md) | Building the client natively on each system, its dependencies, where a test runs |
| [tasks.md](.claude/rules/tasks.md) | `TASKS.md`, starting or finishing a task, the checks of a task |

When a change adds a new area, its rule file is added in the same change and listed here. A rule
not reachable from this table is a rule nobody reads.

## Skills

Each finished task runs them in the order of [tasks.md](.claude/rules/tasks.md).

| Skill | Checks |
|---|---|
| `testing` | every scenario of the task has a passing test |
| `architecture` | modules and layers, the direction of dependencies |
| `domain-driven-design` | the model and the game's language |
| `design-patterns` | the agreed patterns, none of the rejected ones |
| `code-quality` | format, lint, structure |
| `security` | tokens, input, secrets, vulnerabilities |
| `run-and-test` | the task working on the running client |

## Layout

| Path | What |
|---|---|
| `CLAUDE.md` | this router |
| `.claude/rules/` | the rules, one file per topic |
| `.claude/skills/` | the checks every task passes |
| `.claude/settings.json` | what Claude may run without asking, what it must ask for, what it never runs |
| `TASKS.md` | every task as a Gherkin feature with its status |
| `README.md` | what the repository is, for someone opening it the first time |
