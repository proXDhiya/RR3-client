# RR3-client

The client of the Real Racing 3 restoration. Players install it, sign in to an RR3-server and play.
[TASKS.md](TASKS.md) lists the work and its status.

## Build

The host needs Docker only. The build image (`docker/linux-x86_64.Dockerfile`) holds the compiler
and libraries, from one dated Debian snapshot.

```sh
./build          # build and run every test, output in out/linux-x86_64
./build format   # check the format (clang-format)
./build lint     # run the linter (clang-tidy)
```

## Game data

The client never ships the game. Copy your own copy into `game/`, which git ignores:

```
game/<your Real Racing 3 APK>.apk
game/files/.depot/...           the game data the game downloaded
```

Check it:

```sh
./out/linux-x86_64/rr3-client check-game        # or check-game <folder>
```

It prints the APK version when the data is complete (exit code 0), or names each missing file
(exit code 1). The game does not start with incomplete data.
