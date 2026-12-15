# Building RR3-client

RR3-client is built with CMake and the system's own compiler. Libraries that distributions do not
ship at the versions we need (dynarmic, SDL2, FreeType, HarfBuzz, stb, nlohmann/json, GoogleTest) are
fetched at pinned versions by the first configure. Everything else comes from the system.

## Linux

### 1. Install the dependencies

Ubuntu 24.04 or Debian 12:

```sh
sudo apt install build-essential cmake ninja-build git clang lld \
  zlib1g-dev libboost-dev libssl-dev libsecret-1-dev \
  libx11-dev libxext-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libxss-dev \
  libxkbcommon-dev libegl-dev libgles-dev libpulse-dev libasound2-dev \
  qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls \
  qml6-module-qtquick-layouts qml6-module-qtquick-dialogs qml6-module-qtquick-shapes \
  qml6-module-qtquick-window qml6-module-qtqml-workerscript qml6-module-qtcore
```

Optional, for development: `clang-format clang-tidy`.

### 2. Build and test

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
```

The programs are `out/linux/rr3-launcher` and `out/linux/rr3-client`.

### 3. Package (optional)

```sh
cd out/linux && cpack
sudo apt install ./rr3-client-*.deb
```

## Windows and macOS

Not supported yet.

## Notes

- Without `libsecret-1-dev`, sign-in tokens are kept in a file only you can read instead of the
  desktop keyring.
- Without the X11, EGL or sound packages, the client builds without its game window.
- `rr3-client --version` prints the version. `rr3-client check-game` checks your game files.
