<p align=center><img src="docs/icon.jpg" width=256 alt=""></p>

<h1 align=center>ac1-nx</h1>

<p align=center>Assassin's Creed (Xbox 360) on the Nintendo Switch, as homebrew.<br>
Version 1.0.0 by Iqbalriz.</p>

## Install

Use the web installer with your own copy of the game (the disc, as an `.iso` or its extracted folder):
**https://iqbalriz.github.io/ac1-nx-installer/**

It makes the whole `switch/ac1-nx/` folder for your SD card, in your browser: nothing is uploaded. The NRO alone is on the
[releases page](https://github.com/iqbalriz/ac1-nx/releases), for updating an installed copy.

## Features

- The game recompiled for the Switch, made from the USA / Europe disc (Rev 1; English, French, German, Spanish and Italian).
- A native Switch renderer (Renut on deko3d), with every shader made from your own copy by the installer.
- 30 frames a second on foot in a crowded town, handheld and at the console's normal clocks, every picture on the screen
  for the same time. No overclocking needed.
- Two causes of pauses in the towns taken out: textures are unpacked without stopping the frame, and the autosave writes
  to the SD card in the background.
- The game menu (hold A+B+X+Y+L+R): language, frame cap, resolution for each mode, crowd size, distant shadows, MSAA and
  SMAA, brightness, rumble, the button layout, sideways Joy-Cons and the menu's own look.
- **Frame generation (LSFG)**, off by default: one generated picture between each two real ones, so 30 frames a second show as 60.
  Needs shaders made from your own copy of Lossless Scaling (`Lossless.dll`, chosen on the installer page); turn it on in the
  game menu. Measured on the console: 2.4 ms more of the graphics chip's 33 ms a frame. In the heaviest places that can cost
  frames, and text over a moving picture shows double.
- Smaller on the SD card: the movies as H.265 (played by the Switch's video hardware) when the installer re-encodes them.
  The game's archives and its sound are already compressed and stay as they are.
- Built with profile-guided and link-time optimisation (PGO + LTO), with the hot functions as machine copies; logging off.

## Buttons

The game shows the Xbox 360's button names, and the buttons sit where they do on an Xbox pad. The names on the Switch differ:

| The game says | Press on the Switch |
| --- | --- |
| A (bottom) | **B** |
| B (right) | **A** |
| X (left) | **Y** |
| Y (top) | **X** |

So a message with "A Continue" is closed with the Switch's **B**: it holds the game until then, which can look like a freeze.
The game menu can switch the buttons to go by their letters, or give each button another one.

## What differs from the Xbox 360

Keeping 30 frames a second in the towns takes a few cuts. Each one can be set back:

| Setting | Here | On the Xbox 360 | Where |
| --- | --- | --- | --- |
| Crowd size | Automatic: as many people as leave 30 frames a second, at least a quarter of the game's own number | 100 % | game menu |
| Distant shadows (more than 24 m away) | drawn again every 3rd frame | every frame | game menu |
| Resolution, handheld | the 3D image at 1024x576, the HUD and the menus at 1280x720 | 1280x720 | game menu |
| The game's test of what is hidden behind walls | every 3rd frame | every frame | `ac1_hidden_test_every` in `ac1.toml` |

Everything else is meant to look as on the Xbox 360. MSAA and SMAA are there, off by default.

## Not tried yet, and known limits

- **Docked mode has not been tried on a docked console**, only in an emulator (720p, no crash, right pictures). It should work;
  tell me if it does not.
- Riding or walking into another part of the world holds the picture for up to a third of a second while the game loads.
- A place met for the first time can stutter for a moment when it needs a shader the installer did not make.
- The whole story has not been played through on this port yet.

Found something? Please open an [issue](https://github.com/iqbalriz/ac1-nx/issues): where in the game, handheld or docked, and
the file `switch/ac1-nx/logs/rex/rex_crash.log` if there is one.

## Building

This repository holds no game files: the build makes the recompiled code and the shaders from your own copy. See
[docs/building.md](docs/building.md) (the base's build, which this port follows); every finding of this port is in
[docs/ac1-notes.md](docs/ac1-notes.md), what is not exact and why in [docs/ac1-near-exact.md](docs/ac1-near-exact.md), and
its day-by-day log in [docs/progress-log.md](docs/progress-log.md).

## Credits

- **Iqbalriz**: this port.
- **ChanseyIsTheBest**: the base it is built on,
  [renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base), and the ports whose fixes and
  tools it carries ([docs/ultimate-fixes.md](docs/ultimate-fixes.md)), among them
  [pgr4-nx](https://github.com/ChanseyIsTheBest/pgr4-nx) (the Direct3D device layout of this XDK and, with blur-nx, the
  Bink movie hook and its H.265 path), [pgr3-nx](https://github.com/ChanseyIsTheBest/pgr3-nx) (the installer's shaders and
  README) and sasrt-nx and ssasr-nx (the recorder's narrow marks and other work on the renderer's speed).
- **[lemasterxar5](https://github.com/lemasterxar5/blacklight_reswitch)**: the LSFG frame generation of blacklight_reswitch and its
  installer step, from [celosia-nx](https://github.com/lemasterxar5/celosia-nx); **PalindromicBreadLoaf**: lsfg-deko3d (through
  [Cemu-nx](https://github.com/NaGaa95/Cemu-nx)); **KazekiKitten** (fh1-nx): its light form.
- **reNut and [masterspike52](https://github.com/masterspike52/reNut)**: Renut's Direct3D-level renderer (reused with its
  author's permission).
- **[Tom Clay](https://github.com/rexglue/rexglue-sdk)**: the ReXGlue SDK, built on the work of the
  **[Xenia](https://xenia.jp)** team.
- **renut-nx**, **sa2-nx**, **NetherSX2_nx**, **battd_nx** and the **bejeweled3-nx** / **zuma** ports, whose fixes the
  base carries.
- **[StevensND](https://github.com/StevensND/nfsmw-nx)**, **[nebadasSwifty](https://github.com/nebadasSwifty/masseffect-nx)**,
  **[hedge-dev](https://github.com/hedge-dev/XenosRecomp)**, **[plume](https://github.com/renderbag/plume)**,
  **[deko3d](https://github.com/devkitPro/deko3d)** and **[uam](https://github.com/devkitPro/uam)** by fincs,
  **[devkitPro](https://devkitpro.org)**, **[switchbrew](https://github.com/switchbrew/libnx)**,
  **[KhronosGroup](https://github.com/KhronosGroup/SPIRV-Cross)**, **[FFmpeg](https://ffmpeg.org)**, and the other
  libraries in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Legal

No affiliation with Ubisoft, Microsoft or Nintendo. Assassin's Creed is a trademark of Ubisoft Entertainment. You must
provide your own legally obtained copy of the game. Running homebrew requires custom firmware, which violates Nintendo's
terms of service and can get a console banned.

The source code is under the GPL-3.0 License ([LICENSE](LICENSE)), like the ports it builds on; the SDK keeps its
BSD-3-Clause license ([THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).
