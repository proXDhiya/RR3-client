# RR3-client

The client of the Real Racing 3 restoration. Players install it, sign in to an RR3-server and play.
[TASKS.md](TASKS.md) lists the work and its status. [CONTRIBUTING.md](CONTRIBUTING.md) says how to
send a change, [SECURITY.md](SECURITY.md) how to report a vulnerability and [CHANGELOG.md](CHANGELOG.md)
what each release holds.

## Build

The client is a native program, built with the system's own compiler. On Linux (Ubuntu 24.04 or
Debian 12), install the tools once:

```sh
sudo apt install build-essential cmake ninja-build git zlib1g-dev libboost-dev clang lld \
  clang-format clang-tidy libxext-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev \
  libxss-dev libxkbcommon-dev libegl-dev libgles-dev libpulse-dev libasound2-dev libssl-dev \
  qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls \
  qml6-module-qtquick-layouts qml6-module-qtquick-dialogs qml6-module-qtquick-templates \
  qml6-module-qtquick-window qml6-module-qtqml-workerscript qml6-module-qtcore qml6-module-qtquick-shapes \
  libsecret-1-dev
```

Then build and test (the first build also fetches dynarmic and GoogleTest at pinned versions):

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
```

The executable is `out/linux/rr3-client`. Without the X11, EGL and sound packages it builds without
its game window: `play` then says so. Without `libsecret-1-dev` the sign-in tokens are kept in a file
only the player can read instead of the desktop's keyring, and the launcher says so.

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
`--version` prints the version of `rr3-client` or `rr3-launcher`.

The launcher (`./out/linux/rr3-launcher`) is the player's way in: choose the game data folder in
Settings, add a career (it plays offline), connect it to a server and sign in in your browser to play
online, then Play. Keys in the game: arrows or WASD drive, Enter and Backspace confirm and go back, P pauses,
Escape is the Android back key.

## Package

```sh
cd out/linux && cpack          # rr3-client-<version>-linux-x86_64.deb and .tar.gz
sudo apt install ./rr3-client-*.deb
```

The package holds the client, the launcher, its menu entry, icon and AppStream metainfo, never a file of
the game: each player brings their own copy (see Game data).

## Continuous integration and releases

GitHub Actions builds and tests every push to `main` and every pull request (`.github/workflows/ci.yml`).
A pushed tag `vX.Y.Z` matching the version in `CMakeLists.txt` builds, tests and packages the client,
checks that the `.deb` holds no game file and publishes it with its `CHANGELOG.md` section
(`.github/workflows/release.yml`).
