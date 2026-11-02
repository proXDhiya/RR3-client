# Backups

Each career keeps its own **backups**. They are restore points you can go back to.

| Kind | When it is made | How long it is kept |
|---|---|---|
| **After playing** | Automatically, every time the game closes | The last 5 |
| **Manual backup** | When you press **Back up now**, with an optional note | Until you delete it |
| **Before a restore** | Automatically, just before a restore | Until you delete it |

## Restoring a backup

1. Open **Careers** and select the career.
2. In **Backups**, press **Restore** next to the backup you want.
3. Confirm.

The career goes back to that moment. If it is the active career, the game starts from the restored
state next time.

> **Tip** A restore can always be undone. The career's state just before the restore is kept as a
> *Before a restore* backup.

## Where backups are kept

In `var/lib/saves/`, inside each career's folder, under `backups/`. Backups are not included when you
export a career.
