# Careers

A **career** is a separate save game: your garage, money, progress and events. You can have as many as
you like and switch between them.

The **active** career is the one the game plays when you press Play. It is marked **Active**, or **In
game** while you play. Only one career is active at a time.

## How switching works

The game reads and writes its progress in its own file system, like on a phone. The active career's
files are there while you play. Each career also has its own folder in `var/lib/saves/`.

1. When the game closes, the progress is copied into the active career's folder and a backup is taken.
2. When you switch careers, the current progress is first stored in its own career. Then the other
   career's files are put in place.

> **Note** Nothing is ever lost by switching careers.

## Actions

| Action | What it does |
|---|---|
| **New career** | Stores the current career, then starts a brand new one from zero and makes it active. |
| **Use this career** | Makes the selected career the active one. |
| **Use and play** | Makes it active and starts the game. |
| **Rename and notes** (pencil) | Changes the name and the notes. |
| **Duplicate** | Makes a separate copy you can play without touching the original. Its backups stay with the original. |
| **Export** | Saves the career as a `.zip` file (see *Export and import careers*). |
| **Delete** | Removes the career and its backups for good. The active career cannot be deleted. Use another one first. |

These actions are unavailable while the game is running. Point at a greyed out button to see why.

## Driver

Each career has its own driver: the name and the picture the game shows for this career. Set them in
the **Driver** card of the career.

| Action | What it does |
|---|---|
| **Set a name** | Up to 24 letters. Without a name the game shows *Guest*. |
| **Choose a picture** | A PNG or JPEG. It is cropped to a square and made 256 × 256 pixels. |
| **Remove picture** | Back to no picture. |

The game picks up a new name or picture the next time it starts. The name appears on the profile
screen. The picture appears where the game shows players, such as leaderboards and event pages.

> **Note** The game links the career to its driver with a fixed player id, made once when you first
> name the driver. Renaming keeps the same id.

## Files

A career's page has three tabs under its name: **Overview** (the driver), **Backups** and **Files**.
The buttons to play, duplicate, export and delete the career are always at the top, next to its name.

The **Files** tab is a folder browser. Click a folder to open it and a file to look inside (read
only). The path above the list shows where you are: click a part of it, or the arrow, to go back up.
**Open folder** shows the career in the system's file manager.

What the folders hold:

| Kind | What it holds |
|---|---|
| **Progress** | The game's save files, `doc/*.2.dat`. The game encrypts them, so the viewer shows their raw bytes. |
| **Liveries** | Your car paint jobs |
| **Device** | Answers the game stored on this virtual phone (consent, age check) and its device ID |
| **Online sync cache** | Data the game keeps for its online sync |
| **Game's own backups** | The previous copy the game keeps of each progress file |

Click a file to open it in the viewer. It is read only. JSON is shown formatted, the small database is
shown as tables, and everything else is shown as bytes.

## Play time

**Last played**, **Play time** and **Sessions** come from the session logs (see *Logs*).
