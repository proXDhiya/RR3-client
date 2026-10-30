# RR3-client

The client of the Real Racing 3 restoration. Players install it, sign in to an RR3-server and play.
[TASKS.md](TASKS.md) lists the work and its status.

## Build

The client is a native program, built with the system's own compiler. On Linux (Ubuntu 24.04 or
Debian 12), install the tools once:

```sh
sudo apt install build-essential cmake ninja-build git zlib1g-dev libboost-dev clang lld \
  clang-format clang-tidy libxext-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev \
  libxss-dev libxkbcommon-dev libegl-dev libgles-dev libpulse-dev libasound2-dev libssl-dev \
  qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls \
  qml6-module-qtquick-layouts qml6-module-qtquick-dialogs qml6-module-qtquick-templates \
  qml6-module-qtquick-window qml6-module-qtqml-workerscript qml6-module-qtcore
```

Then build and test (the first build also fetches dynarmic and GoogleTest at pinned versions):

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
```

The executable is `out/linux/rr3-client`. Without the X11, EGL and sound packages it builds without
its game window: `play` then says so.

## Game data

The client never ships the game. Copy your own copy into `game/`, which git ignores:

```
game/<your Real Racing 3 APK>.apk
game/files/.depot/...           the game data the game downloaded
```

Check it:

```sh
./out/linux/rr3-client check-game        # or check-game <folder>
```

It prints the APK version when the data is complete (exit code 0), or names each missing file
(exit code 1). The game does not start with incomplete data.

## Run

```sh
./out/linux/rr3-client start-game      # load and start the game without a window, and report
./out/linux/rr3-client play            # play it in a window (mouse presses are touches)
```

`--trace` lists every system call the game makes, for diagnostics.
