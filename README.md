# Hotshots Golf 1 and 2

![The launcher](screenshots/launcher.jpg)

Unofficial native Windows ports of two PSP games, in one package with one launcher:

| | Game | Disc needed |
| --- | --- | --- |
| **1** | Hot Shots Golf: Open Tee | North American `UCUS-98614`, disc version **2.00** |
| **2** | Hot Shots Golf: Open Tee 2 | North American `UCUS-98693` |

They are not emulated: each game's code was translated ahead of time into a Windows program by static recompilation, on [PortableKit](https://github.com/TeamGDB/PortableKit).

> **No game disc is included, and none can be provided.** You need an `.iso` image of your own copy of each game you want to play. You can play one without having the other.

## Features

- Up to eight times the PSP's resolution (3840×2176), windowed or fullscreen
- Open Tee: 60 pictures a second, blended from the game's own 30. Open Tee 2 runs at its own steady 30. Both have the shot meter at 60
- Enhanced lighting: soft shading, glow and richer colour, on or off
- Crisp artwork: firmer edges on enlarged 2D art and text
- Xbox and PlayStation gamepads, or the keyboard

## Playing

1. Download the zip from [Releases](../../releases) and unpack all of it into a folder.
2. Start **HotshotsGolf.exe** and pick a game: mouse, `1`/`2`, arrows and Enter, or a gamepad.
3. The first time, choose your `.iso` for that game. It is checked and set up once.

In a game, **Esc** (L3+R3 on a gamepad) opens the menu, **F11** switches fullscreen and **F10** quits, back to the launcher.

Saves and settings are in `%APPDATA%\Mulligan` (game 1) and `%APPDATA%\Fairway` (game 2).

**Needs** 64-bit Windows 10 or 11, a processor with AVX2 and a graphics card with an up-to-date Vulkan driver. The programs are not signed, so Windows may warn before the first start.

## Screenshots

| Open Tee | Open Tee 2 |
| --- | --- |
| ![](screenshots/open-tee-title.jpg) | ![](screenshots/open-tee-2-title.jpg) |
| ![](screenshots/open-tee-course.jpg) | ![](screenshots/open-tee-2-challenge.jpg) |
| ![](screenshots/open-tee-tee.jpg) | ![](screenshots/open-tee-2-tee.jpg) |
| ![](screenshots/open-tee-shot.jpg) | ![](screenshots/open-tee-2-flight.jpg) |

## Status

- **Open Tee**: a full 18-hole round has been played from start to finish.
- **Open Tee 2**: menus and shots on the first hole have been tested in this build. Saving has been tested from 1.0.1 on: a first save, saving again, and loading after a restart. Other courses and modes have not all been checked.
- The **Delete** button in either game's save menu does nothing: it opens a list on a PSP that these ports do not have. To remove a save, delete its folder in the game's saves folder below `%APPDATA%`.
- **Not tested**: wireless multiplayer in either game. Some of the PSP network functions it uses are missing.
- Tested on one PC only: Windows 11 with an NVIDIA RTX 4070 Ti.

## Building

`portablekit/` is a modified copy of PortableKit, `games/` holds what it has to be told about each game, and `launcher/` is the front end. The code generated from a game is not in this repository; you make it from your own disc.

You need Visual Studio Build Tools (C++), CMake, Ninja, the Vulkan SDK, Python and SDL3's VC development package. From an x64 developer prompt, in a short path (Windows' 260-character limit breaks the build in a deep folder):

```bat
cmake -S games\open-tee -B out\1 -G Ninja -DCMAKE_BUILD_TYPE=Release -DPORTABLEKIT_RELEASE=ON -DCMAKE_PREFIX_PATH=<SDL3>\cmake
cmake --build out\1 --target psp_recomp
out\1\portablekit\psp_recomp.exe <BOOT.BIN from your disc> --auto games\open-tee\generated
cmake -S games\open-tee -B out\1
cmake --build out\1 --target MulliganNative -j 4
```

The same with `games\open-tee-2`, `out\2` and `FairwayNative` for the second game. It also loads code overlays, one command for each `PSP_GAME\USRDIR\*.ovl` (the base address is the 32-bit word at offset 8 of the file):

```bat
python portablekit\tools\add_overlay.py --no-build --profile-dir games\open-tee-2 out\2 <file.ovl> <base>
```

`launcher\build.bat <folder>` builds the launcher, which expects the games in `game1\` and `game2\` beside it.

## Legal

This is a fan project. It is not affiliated with, endorsed by or supported by Sony Interactive Entertainment or Clap Hanz. *Hot Shots Golf* and the games' characters, artwork and other content belong to their owners; the screenshots show the games running.

The code in this repository is under the [MIT licence](LICENSE). That licence does not cover the games or anything derived from them. Third-party components are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
