# Careers

A **career** is a separate save game: your garage, money, progress and events. You can have as many as
you like and switch between them. Each career plays offline, or online on one server (see *Playing
online*).

The **active** career is the one the game plays when you press Play. It is marked **Active**, or **In
game** while you play. Only one career is active at a time.

## How it works

Each career has its own folder in `~/.local/share/rr3-client/profiles/`. The game reads and writes the
active career's folder directly, so switching is instant and nothing is copied around.

A career on a server keeps its save on that server. The game takes the server's save when it starts and
sends its progress back when it closes.

> **Note** Nothing is ever lost by switching careers.

## Actions

| Action | What it does |
|---|---|
| **New career** | A brand new career from zero. It plays offline until you connect it to a server. |
| **Use this career** | Makes the selected career the active one. |
| **Use and play** | Makes it active and starts the game. |
| **Connect to a server** | In the Server card: puts the career on a server (see *Playing online*). |
| **Sign in**, **Sign out**, **Disconnect (play offline)** | In the Server card of a career on a server (see *Playing online*). |
| **Rename and notes** (pencil) | Changes the name and the notes. |
| **Duplicate** | Makes a separate copy you can play without touching the original. The copy plays offline: the account stays with the original. |
| **Export** | Saves the career's progress as a `.rr3save` file (see *Export and import careers*). |
| **Delete** | Removes the career from this PC for good. The active career cannot be deleted. Use another one first. |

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

A career's page has three tabs under its name: **Overview** (its server and its driver), **Backups**
and **Files**. The buttons to play, duplicate, export and delete the career are always at the top,
next to its name.

The **Files** tab is a folder browser. Click a folder to open it and a file to look inside (read
only). The path above the list shows where you are: click a part of it, or the arrow, to go back up.
**Open folder** shows the career in the system's file manager.

What the folders hold:

| Kind | What it holds |
|---|---|
| **Progress** | The game's save files. The game encrypts them, so the viewer shows their raw bytes. |
| **Liveries** | Your car paint jobs |
| **Device** | Answers the game stored on this virtual phone (consent, age check) and its device ID |
| **Online sync cache** | Data the game keeps for its online sync |
| **Game's own backups** | The previous copy the game keeps of each progress file |

Click a file to open it in the viewer. It is read only. JSON is shown formatted, and everything else is
shown as text or bytes.

## Play time

**Last played**, **Play time** and **Sessions** come from the session logs (see *Logs*).
