# Game data

The APK only contains the game engine. The cars, tracks, music and menus (about **7 GB**) were downloaded
by the game from EA's servers, which are now closed. You need a copy of them from a phone that has the
game, version 14.0.1, **fully downloaded**.

## 1. Get the folder from a phone

On the phone, the folder is `Android/data/com.ea.games.r3_row` in the internal storage. There are three
ways to get it.

**With a USB cable and a file manager.** Connect the phone, allow file transfer, and copy the folder
`Android/data/com.ea.games.r3_row` to your PC.

> **Note** Android 11 and newer hide `Android/data` from some file managers. If you cannot see it, use adb.

**With adb** (Android Debug Bridge). Turn on USB debugging on the phone, connect it, then run:

```
adb pull /sdcard/Android/data/com.ea.games.r3_row ~/Downloads/
```

**From a zip** that someone made of that folder. Keep the zip as it is. The launcher reads it directly,
so there is nothing to extract.

## 2. Import it

In the launcher, open **Settings** and go to **Game files**. Then choose one:

| Button | Choose |
|---|---|
| **Import from .zip** | The zip file |
| **Import from folder** | The folder `com.ea.games.r3_row`. Its `files` folder or its `.depot` folder also work. |

From a terminal, the same works with a folder or a zip:

```
bin/rr3-import ~/Downloads/com.ea.games.r3_row
bin/rr3-import ~/Downloads/phone-backup.zip
```

The title bar shows the progress. The game must be closed while importing.

## What the import does

1. Finds the `files` folder inside what you chose. That is the folder that contains `.depot`.
2. Checks that there is enough free disk space.
3. Copies the game files into the game's file system, in
   `var/lib/android/fs/storage/emulated/0/Android/data/com.ea.games.r3_row/files/`.
4. Keeps any **player progress** found in the copy apart. It becomes a separate career called
   *Imported: name of the copy*. Your own careers are never touched.

> **Tip** Importing again is safe. The files are simply replaced with the copy's version.
