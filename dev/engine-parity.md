# Engine parity with the reference port

The owner's reference port runs Real Racing 3 fully on Linux (graphics effects, texture packs,
audio, gameplay, online, up to 600 FPS). The client's engine is done only when every row below is
`done` and checked on screen against the reference. A row is never skipped: what the reference
does, the client does, or the row says why not.

States: `done` (built, tested, seen working), `partial`, `to do`.

## Start-up

| Reference step | Client | State |
|---|---|---|
| Load the 7 libraries, relocate | `engine/loader`, `LoadGame` | done |
| Initializers, then JNI_OnLoad, library by library | `StartGame` | done (365 of 365) |
| UnpackAssetsActivity: res/xR.zip into `<external>/apk` | `gamefiles/infrastructure/UnpackResources` | done (1516 files) |
| SetRunningOnAndroidTv, onCreate, Firebase callbacks on the UI queue, onStart, onResume | `app/Session` | partial: no Firebase callbacks, no UI queue |
| onViewCreated, onViewChanged (w, h, landscape, rotation 90), onWindowFocusChanged | `app/main` play | done |
| Frame loop: onViewRender, swap, fixed cadence (RR3_FPS, default 60), vsync | `app/main` play | partial: no cadence, no FPS setting |
| Touch: onTouchBegin/Move/End, keys, text input | `app/main` play | partial: touch only |

## Java classes (reference `lib/rr3/engine/java/*.py`)

| Reference module | What it covers | State |
|---|---|---|
| `lang.py` | java.lang, Class, ClassLoader, String, Thread, System | partial |
| `util.py` | HashMap, ArrayList, Iterator, Date... | to do |
| `android.py` | Platform, MainActivity, Input, notifications, device values | partial |
| `app.py` | the activity driver, UI queue, dialogs | partial |
| `font.py`, `glyph.py` | Font, GlyphVector: the game's text drawn to bitmaps | to do (blocks the UI) |
| `textinput.py` | the on-screen keyboard and text fields | to do |
| `controls.py` | ControllerManager: keyboard and gamepad | to do |
| `opensl.py` | OpenSL ES audio | to do |
| `nimble.py` | EA Nimble: identity, components | to do |
| `cloudcell.py` | CloudCell: HTTP to the server (through the bridge, task 4) | to do |
| `services_off.py`, `ads.py` | Glu services, ads: answered as off | to do |
| `unpack.py` | base resources | done |

Unknown Java calls are logged once by the client (`[java] Java method not provided yet`): that list
must be empty at the home screen, in a race and in every menu.

## Runtime (reference `libc.py`, `system.py`, `threads.py`, `net.py`, `gles.py`)

| Area | State |
|---|---|
| libc families: strings, memory, math, printf/scanf, locale, threads, futex, time, files, stdio, pipes, signals, setjmp, dl | done for start-up |
| Path map: internal, external with overlay, APK | done |
| mkdir of the ancestors of the game's folders answers EEXIST | to do |
| /proc files the game reads (cpuinfo, meminfo) | to do |
| Sockets and select/poll: only through the bridge (task 4) | to do |
| GLES 2.0 forwarding | done |
| GLES extensions, MSAA (RR3_MSAA), texture handling, upscaling (RR3_UPSCALE), quality profile | to do |
| OpenSL ES audio through SDL audio, volume, mute (RR3_VOLUME, RR3_MUTE) | to do |
| Performance: the reference's hot-path hooks (RR3_PERF_HOOKS, fastpath) | to do |

## Settings of the reference (environment switches)

Every RR3_* switch of the reference is either a launcher setting of the client, a server setting
(RR3-server), a test aid of the client, or dropped with its reason. Classify each before task 3 is
done: RR3_FPS RR3_VSYNC RR3_MSAA RR3_UPSCALE RR3_QUALITY_PROFILE RR3_VOLUME RR3_MUTE RR3_OFFLINE
RR3_OVERLAY RR3_OVERLAY_DIR RR3_PLAYER_NAME RR3_PLAYER_PICTURE RR3_SAVE_SLOT RR3_MULTIPLAYER RR3_MP_*
RR3_SERVER_DATE RR3_HOST_CLOCK RR3_REMOTE_CONFIG RR3_SERVER_VARS RR3_SALES RR3_REWARDED_ADS
RR3_EVENTS_FILE RR3_EVENTART RR3_TT_SEASONS RR3_GPU_NAME RR3_MEM_MB RR3_MEM_LIMIT_GB RR3_THROTTLE
RR3_AUTODRIVE* RR3_TAPS RR3_KEYS RR3_CONTROL RR3_PROBE RR3_SHOT_EVERY (test aids) and the trace and
profile switches.

## How a row becomes done

1. Read the reference module, port it to the client's architecture (platform for the system).
2. Unit test it; run `play` in the test profile; compare screenshots with the reference port at the
   same point.
3. The unknown-Java list and the missing-import list stay empty for that screen.
