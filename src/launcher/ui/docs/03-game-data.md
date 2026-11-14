# Game data

The APK only contains the game engine. The cars, tracks, music and menus (about **7 GB**) were downloaded
by the game from EA's servers, which are now closed. You need a copy of them from a phone that has the
game **fully downloaded**.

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

**From a zip** that someone made of such a folder.

## 2. Put your APK next to it

A game folder holds your APK and the phone's `files` folder side by side:

```
<game folder>/<your Real Racing 3 APK>.apk
<game folder>/files/.depot/...
```

Copy your APK into the folder `com.ea.games.r3_row` you got from the phone, and it is a game folder.

## 3. Import it

In the launcher, open **Settings** and go to **Game files**. Then choose one:

| Button | Choose |
|---|---|
| **Import from folder** | The game folder. The game plays it where it is and never writes into it. |
| **Import from .zip** | A zip with the APK and `files/` at its top. It is unpacked into `~/.local/share/rr3-client/game`. |

The launcher checks the game folder at once and names any missing file. The game must be closed while
importing.

> **Tip** **Open data folder** shows the game folder in your file manager.
