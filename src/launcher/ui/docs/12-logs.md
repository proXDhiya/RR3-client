# Logs

Every time the game runs, a **session** is recorded in its own folder in `var/log/sessions/`.

| File | Contents |
|---|---|
| `game.log` | Everything that happened, with time and thread |
| `errors.log` | Only warnings and errors |
| `console.log` | Raw output, including crash reports |
| `metrics.csv` | One row per second of performance data |
| `session.json` | Settings, career, PC, version and how the session ended |
| `network/` | Every request the game made to its servers, which are offline |

## Using the Logs page

1. Pick a session on the left. In a narrow window, use the list at the top.
2. Choose a tab: **Game log**, **Errors**, **Console**, **Network** or **Details**.
3. Narrow it down with **All**, **Warnings + errors** or **Errors**, and with **Search**. The counter shows
   how many lines match.

## The viewer

The viewer works like an editor, but read only.

| To | Do this |
|---|---|
| Scroll | Mouse wheel. Hold Shift to scroll sideways. |
| Select text | Drag with the mouse |
| Copy | Ctrl+C, or right click and choose *Copy*, *Select all* or *Copy all* |
| Copy everything shown | The copy button above the viewer |
| See long lines | The wrap button, or scroll sideways |
| See the date on each line | The clock button |
| Keep the newest lines in view | The follow button, while the game runs |

**Export report** saves the whole session folder as a `.zip`, which is useful when asking for help.

> **Note** Some messages are errors only because EA's servers are closed. They are marked
> *[expected offline]* and are not counted as errors.
