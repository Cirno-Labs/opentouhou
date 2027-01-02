# opentouhou

Unofficial cross-platform ports of the Touhou Project games.

Downloads, release notes and help: <https://opentouhou.org/>

## Games

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth01.webp">
<b>TH01</b> <a href="https://opentouhou.org/oth01">東方靈異伝 ~
Highly Responsive to Prayers</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth02.webp">
<b>TH02</b> <a href="https://opentouhou.org/oth02">東方封魔録 ~
the Story of Eastern Wonderland</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth03.webp">
<b>TH03</b> <a href="https://opentouhou.org/oth03">東方夢時空 ~
Phantasmagoria of Dim.Dream</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth04.webp">
<b>TH04</b> <a href="https://opentouhou.org/oth04">東方幻想郷 ~
Lotus Land Story</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth05.webp">
<b>TH05</b> <a href="https://opentouhou.org/oth05">東方怪綺談 ~
Mystic Square</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth06.webp">
<b>TH06</b> <a href="https://opentouhou.org/oth06">東方紅魔郷 ~
the Embodiment of Scarlet Devil</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth07.webp">
<b>TH07</b> <a href="https://opentouhou.org/oth07">東方妖々夢 ~
Perfect Cherry Blossom</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth08.webp">
<b>TH08</b> <a href="https://opentouhou.org/oth08">東方永夜抄 ~
Imperishable Night</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth09.webp">
<b>TH09</b> <a href="https://opentouhou.org/oth09">東方花映塚 ~
Phantasmagoria of Flower View</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth095.webp">
<b>TH095</b> <a href="https://opentouhou.org/oth095">東方文花帖 ~
Shoot the Bullet</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth10.webp">
<b>TH10</b> <a href="https://opentouhou.org/oth10">東方風神録 ~
Mountain of Faith</a>
</p>

<p>
<img align="middle" width="48" height="48" hspace="8" alt=""
src="https://opentouhou.org/icons/oth11.webp">
<b>TH11</b> <a href="https://opentouhou.org/oth11">東方地霊殿 ~
Subterranean Animism</a>
</p>

Each game plays the same as the original, from the title screen to
the ending. The ports are built from a faithful reconstruction of the
original source code, and every port is checked against the original
game frame by frame: the same picture on screen and the same thing
happening in play.

The games run natively on Windows, Linux and macOS, with no emulator,
and in the browser. You need your own copy of each game: this
repository contains no game code or data.

othpatch, which comes with each game, updates the games and itself. For
the Windows games it also downloads the English and other translations
of thpatch.net.

Next: more games, and the fixes and optional changes known from the
community's patches.

## Playing

Download the zip of your game for your system from
<https://opentouhou.org/>, `oth<NN>-<version>-<system>.zip`. It holds the
game, `oth<NN>.exe`, `oth<NN>.AppImage` or `oth<NN>.app`, and othpatch.
Put both into the folder of your copy of the game. The name starts with
an "o" so that it never replaces the original's `th<NN>.exe`, and the
data folder is only read.

To play in the browser instead, open
`https://opentouhou.org/play/oth<NN>` and give it the zip of your game's
folder, or a PC-98 game's .hdi.

Each game's manual, linked above and also in the zip as
`oth<NN>_readme.txt`, tells where your files go and describes portable
mode, the keys, the settings and othpatch.

## Features

- Native builds for Linux, macOS and Windows
- A web version that plays in the browser, requiring no download
- SDL3 in place of DirectX and the PC-98 hardware
- Game logic at the original's frame rate
- Smooth motion on fast displays, turned on or off with F4
- Sharp, smooth or integer scaling, switched with F3
- Window or fullscreen, switched with F11 or Alt+Enter
- Rebindable keyboard, gamepad and joystick controls
- Screenshots in PNG or JPEG
- Scores and replays in the original's formats
- Original replays of the Windows games play back exactly on every
  platform
- Translations of the Windows games from thpatch.net through othpatch
- Updates of the games and othpatch through othpatch
- Portable mode
- The game's data from its folder, a zip of it, or a PC-98 game's .hdi
- Optional fixes for known bugs of the originals, set in config.ini

## Layout

```
src/core/      shared by every game: rendering, input, audio, text,
               file IO, settings, folders, log file, and the host that
               runs a game: window, main loop, frame pacing
src/pc98/      shared by the PC-98 games: MDRV and PMD music on the
               OPNA sound chip, VSync timing, ZUN's archives and images
src/stg/       shared by the Windows shooting games: archives, random
               numbers
src/th<NN>/    one directory per game
src/othpatch/  the patch downloader and updater
tests/         unit tests
replay/        tools that capture cases from the original game and
               compare the port against them
tools/         build, packaging and release tools
docs/          documentation: ARCHITECTURE.md, BUILDING.md, a TH<NN>.md
               per game and a changelog per program
```

## Building

You need Docker, just and Python 3.11 or newer:

```sh
just build-linux                 # build every game and othpatch
just test                        # run the unit tests
just run th06 --data <folder>    # build th06 and start it
```

[docs/BUILDING.md](docs/BUILDING.md) describes how to build, test and
release. [CONTRIBUTING.md](CONTRIBUTING.md) describes how to send a
change and the rules that it follows.

## Credits and license

opentouhou stands on years of work by people who took these games apart
long before it and shared what they found. Each of them has earned a
thank-you, and each game's page at <https://opentouhou.org/> credits
them in full. The ports themselves, and the hand-drawn icons, are the
work of Dash.

Touhou Project is by ZUN / Team Shanghai Alice. This is an unofficial
fan project, not affiliated with or endorsed by them, and it contains
none of the original games' assets or code.

The source is licensed under the GPL, version 3 only (`GPL-3.0-only`,
see [`LICENSE`](LICENSE)). It covers the code in this repository, not
the original games or their data.
