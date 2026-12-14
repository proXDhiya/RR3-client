# Settings

Settings are saved in `~/.config/rr3-client/launcher.json`. Game settings apply the **next time the game starts**. The
launcher's own theme applies at once.

Changes are kept as a draft until you press **Save changes** or Ctrl+S. **Revert** throws the draft
away. **Restore defaults** fills in the default values, and you still decide whether to save them.

## Appearance

| Setting | What it does |
|---|---|
| **Theme** | System follows your desktop's light or dark mode. Dark and Light choose one. |

## Performance

| Setting | What it does |
|---|---|
| **Frame rate cap** | 30, 60, 120 or 144 fps, or Unlimited. Unlimited stops at 1000 fps so loading screens do not waste power. |
| **Render scale** | The resolution the game draws at, against the window's. **Sharper 2x** and **1.5x** draw more (up to 3840 × 2160 in a 1080p window) and filter the picture down: smooth edges and fine detail, for a strong graphics card. **Native** draws at the window's size. **Quality** draws 67% of the width and height, **Balanced** 59%, **Performance** 50% (never under 960 × 540), and the picture is enlarged with the edge-adaptive pass of AMD FSR 1 and sharpened with its sharpening pass. Drawing less is faster only when the graphics card is the limit (a 4K screen, a weaker card). |
| **VSync** | Waits for your monitor. Smooth, but the frame rate is limited to the monitor's refresh rate. |
| **FPS in window title** | Shows the current frame rate in the game window's title. |

## Graphics

**Quality** picks one of the game's own device profiles: **Low**, **Medium**, **High** or **Ultra**.
The difference shows most in a race. The menus use the same simple scene on every profile.

| Profile | What you get |
|---|---|
| **Low** | Reduced detail and textures, no shadows. For weak graphics cards. |
| **Medium** | The game's mid range phone profile. |
| **High** | The high end phone profile. Sharp, without anti aliasing. |
| **Ultra** | Everything the game can do: 4x anti aliasing (smooth edges), HDR with tone mapping, real time car shadows, reflections, ambient occlusion and sharper distant textures. |

> **Note** On phones, Ultra's anti aliasing comes from a feature of phone graphics chips. The client
> provides the same feature on a PC graphics card, so Ultra looks as intended.

## Anti-aliasing

| Setting | What it does |
|---|---|
| **MSAA** | On by default. Gives the game the 4x multisample anti-aliasing its Ultra profile uses, for smooth edges. Off is faster on a weak graphics card. The other profiles do not use it. |

## Display

| Setting | What it does |
|---|---|
| **Display mode** | Window or Fullscreen. Fullscreen uses your screen's resolution. F11 switches while playing. |
| **Window size** | *Match my screen*, a standard 16:9 size that fits your screen, or *Custom size*, from 640 × 360 up to 7680 × 4320. Not used in fullscreen. |

## Audio

| Setting | What it does |
|---|---|
| **Volume** | From 0 to 100 % |
| **Mute** | Silences the game |

## Logs

| Setting | What it does |
|---|---|
| **Log detail** | How much each session writes: Debug, Normal, Warnings or Errors |
| **Keep sessions** | How many session logs to keep: 10, 30 or 100. Older ones are deleted. |

## Controls

Lists the keyboard keys and gamepad buttons the game reads (see *Playing*).

## Game files

Shows the APK and the game data, imports game data and opens the game folder (see *Game data*).

### Why not DLSS

NVIDIA DLSS needs the game's renderer to hand it motion vectors and depth, and it works with Vulkan and
Direct3D. Real Racing 3 draws with OpenGL ES and makes no motion vectors, so DLSS cannot be added to it.
The render scale above works on any graphics card.
