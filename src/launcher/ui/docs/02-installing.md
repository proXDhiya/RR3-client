# Installing the game

The client never ships the game and never modifies or uploads your APK. It reads the game's native
library and its icon from it.

## Install

Install the package once:

```
sudo apt install ./rr3-client-*.deb
```

It installs two programs and a menu entry:

| Program | What it does |
|---|---|
| `rr3-launcher` | The launcher, **RR3 Client** in your applications menu |
| `rr3-client` | The game itself. The launcher starts it when you press **Play**. |

A `.tar.gz` of the same programs is there for systems without `apt`.

## Then bring the game

Give the launcher your APK and the game data (see *Game data*). The bottom of the side rail shows **Game
ready** and the size of the game data when both are in place. **Settings** and then **Game files** show
the details.

## Checking the game data from a terminal

```
rr3-client check-game /path/to/your/game/folder
```

It prints the APK version when everything is there, or names each missing file.
