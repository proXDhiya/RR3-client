# CLAUDE.md: RR3-client

The client of the Real Racing 3 restoration: players install it, sign in to an RR3-server and play.
Its server is RR3-server.

**This file is a router, not the rules.** The rules live in `.claude/rules/`, one file per topic.
Read the ones your task touches, every time.

| Rule file | Read it when the task touches |
|---|---|
| [agent-behavior.md](.claude/rules/agent-behavior.md) | **Always.** Ask vs proceed, short answers, surgical changes |
| [workflow.md](.claude/rules/workflow.md) | Commits, merge requests, the README |

When a change adds a new area, its rule file is added in the same change and listed here. A rule
not reachable from this table is a rule nobody reads.

## Layout

| Path | What |
|---|---|
| `CLAUDE.md` | this router |
| `.claude/rules/` | the rules, one file per topic |
| `.claude/settings.json` | what Claude may run without asking, what it must ask for, what it never runs |
| `README.md` | what the repository is, for someone opening it the first time |
