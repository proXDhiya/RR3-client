# Engine parity plan

The reference port runs Real Racing 3 completely on Linux and was verified again on 2026-12-05 in a
test career: start to home screen in 50 s, menus, the daily race on a night track, a steady 60 FPS
at the default cap, an empty error log and no missing Java call. The client's engine is done when it
does everything below and the same test gives the same result. Nothing is skipped: what the
reference does, the client does, unless a row says why not.

States: `done` (built, tested, seen working on screen), `partial`, `to do`.

## Where the client is (2026-12-05)

`rr3-client play` runs offline, with no server: start, asset lists all up to date, consent answered,
Daily Rewards, the home screen and the Round Hub, driven by taps. Menus run at 20 FPS (reference: 60):
the frame rate is the next work, then a race, sound and the server bridge.

## How every phase is checked

1. Port the behaviour into the client's architecture (OS-facing code in `platform`).
2. Unit tests for the rule.
3. `rr3-client play` in the test profile, screenshots at the same points as the reference test:
   first frame, home screen, daily race menu, car select, race, result.
4. The client's two diagnostic lists stay empty for those screens: `Java method not provided yet`
   and `the game called ... which the engine does not provide yet`.
5. Frame rate within 10 % of the reference at the same settings.

## Phase 1: start-up the reference does before the first frame

| Behaviour | State |
|---|---|
| Libraries loaded, relocated, initializers then JNI_OnLoad per library | done |
| Base resources: res/xR.zip into `<external>/apk`, checksum `res/-v.md5` | done |
| Asset cache repair: `asset_list_updates.txt` lines whose file has the listed MD5 set in `asset_list_base.txtCache.txt`, sorted, written through `.tmp`, never through a symlink | done |
| Overlay tweaks: `GluCentralServicesConfigProd.json` copy with `csdk.gluCentralServices.consent.timeoutMS = 500`; the overlay serves a file only when it exists as a regular file there | done |
| Missing-file repair for the 57 stand-ins (Tracks, vehicles, audio; same MD5 first, else best name match >= 0.6; plan cached in `.depot/.repairs.json`) | done (plan identical to the reference's on this game copy) |
| Event copies of championships, events.dat, lud.dat, retired cars, LTS layouts, event pictures into the overlay (the server's schedule drives them) | to do |
| Folders made under the Android file system: internal files, cache, shared_prefs; external files; obb; /system/fonts | to do |
| Device id: 16 hex characters made once per career | done |
| Quality swap: `/eds/AndroidHigh.plist` served as `/eds/<profile>.plist` | done |

## Phase 2: runtime behaviours that differ from a plain forward

| Behaviour | State |
|---|---|
| Path aliases: `/sdcard`, `/storage/self/primary` = `/storage/emulated/0`; `/data/user/0` = `/data/data`; relative paths under the package folder | done |
| Pass-through: `/dev/urandom`, `/dev/random`, `/dev/null`, `/proc/cpuinfo`, `/proc/meminfo` | done |
| System properties: sdk 33, release 13, model "RR3 Desktop", device desktop, cpu abi arm64-v8a, unknown = "" | partial |
| getauxval HWCAP 0xFF (no LSE), sysconf values (4 CPUs, 8 GiB), uid 10123 | partial (HWCAP done) |
| getenv sees only HOME, PATH, ANDROID_ROOT, ANDROID_DATA, EXTERNAL_STORAGE, TMPDIR of the app | to do |
| statfs, readdir with the 296-byte block, realpath, getcwd in the package folder | partial (statfs, statvfs done) |
| Network: HTTP never opens a socket; `*-mp*.cloudcell.com` resolves to the multiplayer host; every other name fails; non-blocking socket emulation, select and poll | done (PC sockets, real threads block) |
| Clocks: realtime and monotonic as the reference (no server offset in the device clock) | done |
| Android log filters ("[expected offline]", "[not a problem]") | to do |
| Crash report: thread, library+offset, fault kind, backtrace from x29 | to do |

## Phase 3: Java side (every answer the reference gives)

| Area | State |
|---|---|
| Platform, MainActivity, Input, notifications, AudioStreamManager, dialogs | done |
| Font and GlyphVector on FreeType: metrics, bitmaps, paragraphs with ellipsis modes, textures in the texture's own format | done (same pixels as the reference, tested) |
| Offline services on the PC: /time, CC_Sync.php with the login block and every sub-sync, achievements kept | done |
| loadTextureFromMemory (decode, flip, upload) | done |
| CloudCell GetInfo, CC_Component, HttpRequest (routes to the server bridge, unreachable after 1.5 s), GooglePlayWorker, FacebookWorker | partial (all unreachable until the bridge, task 4) |
| Nimble: component sequence on the UI queue, startup broadcasts, identity, MTX empty | done |
| Glu: AndroidPlatform (consent answer with the birth date, timers, properties, HTTP), ads (rewarded videos per the server's setting), analytics and support off | done |
| UI queue run between frames (6 ms budget), Firebase callbacks after onCreate | done |
| java.lang and java.util collections, Date, Enum, Thread | done |
| ControllerManager (keyboard and gamepads), text input fields, deep links | to do |

## Phase 4: graphics

| Behaviour | State |
|---|---|
| GLES 2.0 forwarding | done |
| glGetString answers: wanted extensions only, vertex array object always, multisampled render to texture unless off, version "OpenGL ES 2.0", renderer from the driver | to do |
| Extension names mapped to ES 3 core (vertex arrays, instancing, program binary never offered, 3D textures, draw buffers, multisample storage) | partial |
| MSAA emulation for framebuffers with multisampled textures | to do |
| Upscaler: FSR1 EASU + RCAS below 1, supersampling above 1, the game told the game size, mouse mapped | to do |
| Window: minimum 960x540, vsync setting, F11 fullscreen, resize re-tells the game | partial |

## Phase 5: audio

| Behaviour | State |
|---|---|
| OpenSL ES engine, player, buffer queue and volume objects | to do |
| Audio thread feeding SDL audio (60 ms queued), FMOD callback, volume and mute settings | to do |

## Phase 6: input and frame loop

| Behaviour | State |
|---|---|
| Touch from the left mouse button, scaled to the game size | done (taps test aid drives the menus) |
| Escape is Android back; keyboard and gamepad map of ControllerManager | to do |
| Frame pacing: cap 30/60/120/144/unlimited, fixed cadence, sleep then spin | to do |
| Performance memo hooks (quest rewards, text measure) with their byte checks | to do |

## Phase 7: server bridge (task 4) and the rest of the client tasks

CloudCell sync with its envelope (checksum, zlib, XOR), the login block, every sub-sync the server
answers and the ones that must stay empty (10688 never answered, 10449 and 80 kept empty), the
`/time` route, multiplayer on the server's UDP host, avatars, saves and ghosts routes. Then
profiles and saves (task 5), the overlay (task 6), the launcher with every setting of the reference
(task 7), logs and sessions (task 8), packaging (task 9).

## Settings the reference has, and where each lives in the rebuild

Launcher settings: FPS cap, quality, size, fullscreen, vsync, upscale, volume, mute, FPS in title,
log level, sessions kept, appearance. Server settings (RR3-server): clock, offline, rewards, game
settings, server variables, sales, multiplayer bots. Test aids of the client: taps, keys, deep
links, control folder, screenshots, autopilot. Each one is a row of a task before task 3 is done.
