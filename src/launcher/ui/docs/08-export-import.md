# Export and import careers

## Export

Open **Careers**, select a career and press **Export**. It is saved as a `.zip` file, in *Downloads* by
default. Use it to keep a copy somewhere safe, or to move the career to another PC that runs RR3 Launcher.

The zip contains:

| Inside the zip | What it is |
|---|---|
| `slot.json` | The name, notes and dates |
| `data/fs/` | The career's progress files, by their place in the game's file system |
| `data/device/` | The virtual phone's answers and device ID |

> **Note** Backups are not included. The export is the career as it is now.

## Import

Open **Careers**, press **Import** and choose an exported `.zip`. It becomes a **new career**. It never
replaces an existing one. Select it and press **Use this career** to play it.

For your safety, the import checks the zip first:

1. It must contain `slot.json`, which RR3 Launcher writes.
2. Every file must stay inside the career. Paths that point anywhere else are refused.
3. Unreasonably large files are refused.

## From the terminal

```
bin/rr3-saves list
bin/rr3-saves export <career-id> ~/Downloads/my-career.zip
bin/rr3-saves import ~/Downloads/my-career.zip
```
