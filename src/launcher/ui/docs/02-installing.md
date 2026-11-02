# Installing the game

The launcher never modifies or uploads your APK. It reads the game's native libraries and its icon from
it, and builds the parts that run them.

## Install

```
bin/rr3-install /path/to/real-racing-3-14-0-1.apk
```

The first install takes about 5 minutes. It does the following:

1. Checks the system tools it needs: `python3`, `gcc`, `g++`, `git`, `curl`, `unzip` and `tar`. If one is
   missing, it prints the exact `sudo apt install` command to run.
2. Copies the APK to `var/lib/apk/`.
3. Creates the Python environment in `.venv/`.
4. Extracts the game's libraries to `var/lib/extracted/` and its icon to `var/lib/icon.png`.
5. Downloads and builds the ARM64 translator (dynarmic) in `third_party/`.
6. Builds the native runtime, `lib/librr3core.so`.
7. Adds **RR3 Launcher** to your applications menu.

Running it again is safe. Finished steps are skipped. Run `bin/rr3-install` without a path to rebuild
with the APK that is already installed.

## Moving the folder

Everything inside the project folder is relative, so you can move or rename the folder. Afterwards,
update the menu entry once:

```
bin/rr3-install --menu
```

## Checking the installation

> **Note** The bottom of the side rail shows **Game ready** and the size of the game data when both the
> APK and the game data are in place. **Settings** and then **Game files** show the details.
