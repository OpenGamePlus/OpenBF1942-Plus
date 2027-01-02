# OpenBF1942-Plus

<p align="center"><img src="docs/banner.svg" alt="OpenBF1942-Plus" width="100%"></p>

![Status: alpha](https://img.shields.io/badge/status-alpha-orange)
![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)
![Platform: Linux | Windows | Android (experimental)](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20Android%20(experimental)-lightgrey)
![C++17 | OpenGL 3.3](https://img.shields.io/badge/C%2B%2B17-OpenGL%203.3-lightgrey)
![Battlefield 1942](https://img.shields.io/badge/Battlefield-1942-8a7a52)
[![Docs](https://img.shields.io/badge/docs-online-f2b766)](https://opengameplus.github.io/OpenBF1942-Plus/)

[Español](README.es.md) · **English** · [Português](README.pt.md) · [Français](README.fr.md) · [Deutsch](README.de.md) · [Русский](README.ru.md)

**Battlefield 1942 on a new engine.** OpenBF1942-Plus is an independent reimplementation of Refractor 1, the engine of Battlefield 1942, written from scratch: it reads the game's own files from your installation and runs them on modern systems. The goal is to play with and against the original game: original clients on our server, our client on original servers.

<p align="center"><img src="docs/images/original_client.jpg" alt="The original Battlefield 1942 client playing on our server: a street in Berlin with bots and a T-34" width="100%"></p>
<p align="center"><sub>The original game, unmodified, playing on our server: the soldiers and tanks around are moved by OpenBF1942-Plus.</sub></p>

<table>
  <tr>
    <td><img src="docs/images/first_person.jpg" alt="El Alamein in first person, choosing a weapon in the bar at the bottom"></td>
    <td><img src="docs/images/landing.jpg" alt="Soldiers wading ashore at Omaha Beach, a Sherman on the sand"></td>
  </tr>
  <tr>
    <td><img src="docs/images/aircraft.jpg" alt="A Spitfire over El Alamein with its landing gear up"></td>
    <td><img src="docs/images/tanks.jpg" alt="A Tiger at Kursk, crewed by bots"></td>
  </tr>
  <tr>
    <td><img src="docs/images/stalingrad.jpg" alt="A T-34 crewed by bots at Stalingrad"></td>
    <td><img src="docs/images/menu.jpg" alt="The original instant battle menu, drawn by our engine"></td>
  </tr>
  <tr>
    <td><img src="docs/images/spawn.jpg" alt="The original's spawn screen: kits, large map and spawn points"></td>
    <td><img src="docs/images/scoreboard.jpg" alt="The original's scoreboard in Berlin"></td>
  </tr>
</table>
<p align="center"><sub>El Alamein, Omaha Beach, Stalingrad and the original's menu, drawn by OpenBF1942-Plus from the retail game files. Vehicles and teammates are driven by its bots.</sub></p>

## What works today

- **All 78 levels of Battlefield 1942, Road to Rome and Secret Weapons of WWII load and render**: terrain, buildings, trees, water, sky, fog and lighting from each level's own settings.
- **Five game modes against bots**: conquest, capture the flag, team deathmatch, co-op and objective, each on the levels that ship it, with tickets, time limits, rounds and map rotation. Teams are filled evenly up to 64 players, and the dead come back in spawn waves.
- **Infantry**: the five kits with magazines and reloads, pistols, grenades, mines, explosive packs and medic packs, supply depots, crouch and prone, ladders, swimming and parachutes, in first person, with the game's animations.
- **Vehicles**: cars, tanks, aircraft and boats to drive, with seats for gunners and passengers, landing gear, guns with limited ammunition rearmed at vehicle depots, repairs with the engineer's wrench or at repair points, and wrecks. Destroyed ones come back, and the player can land a boatload of bots by lowering the ramp.
- **Bots with a plan**: each team picks a strategy from the level's own AI scripts and sends its bots to attack or defend areas, a simplified version of the original's strategic AI (conquest and co-op). They follow each level's path-finding maps, crew tanks and landing craft, man ship guns, fly and bomb, take cover, throw grenades, lay mines, heal the wounded, mend damaged vehicles, leave burning ones and fall back to their pistols.
- **Rules read from the original's server**: capture and ticket rates, respawn waves, friendly fire, weapon spread on foot and on vehicles, vehicle respawn times and gravity; what could not be read is marked as a guess in the documentation.
- **The original main menu**, drawn from the game's own menu files with their fonts, fades, animations and sounds: SINGLEPLAY → INSTANT BATTLE → a level → START plays it, and the profile panel uses, creates and deletes your game's profiles. CREATE GAME opens a server for friends on your network, CUSTOM GAME switches mods and OPTIONS changes keys, video and sound, by mouse or keyboard.
- **Your own controls**: keys, mouse axes, sensitivity and inversion come from your Battlefield 1942 profile; the mouse flies aircraft, as in the original.
- **Effects, sound and HUD from the game's own data**: muzzle flashes, explosions, impacts, smoke and fire on damaged vehicles, burning wrecks, dust, exhaust and wakes; weapons, engines, footsteps, voices, radio and ambient sound; a HUD laid out as the original's (health and magazine, tickets, minimap, kill messages, radio buttons, vehicle panels).
- **Compared with the original client** at the same spots on Berlin and El Alamein: buildings, haze, sky, vehicles and sand within about 15 %; the HUD measured on captures of the original.
- **Network research**: two sessions between an original client and server recorded; transport, server query, master server, 51 game events and every recorded object update decoded ([network.md](docs/formats/network.md)); our own server, `obf_server`, runs a level with its bots and several people can join it from the game's window (`--connect`) over the original's protocol (an original client joins it and plays on Berlin, El Alamein, Midway and Kursk; early, with known gaps).

> [!NOTE]
> **Alpha.** It can be played from start to finish, against bots and over a network, but one person has tried it, on a few levels, and many values are still guesses. The original main menu works but for the campaign; its internet list shows the players' own servers, and the CD key of your installed game lets you into them (tried on one); top speeds and gears of tanks and the soldier's run are calibrated on a recording of the original, cars are not yet. The original game plays on our server (tried by one person on Berlin, El Alamein, Midway and Kursk), but not with two of its players at once; ours has been on it from a PC and a phone together, on Berlin. Bots still get stuck in places.

> [!IMPORTANT]
> **No game content is included — bring your own data.** This repository is source code only: no executables, archives, maps, models, textures or sounds. The engine reads them from a copy of Battlefield 1942 that **you legally own**, referred to here as `<BF1942_DIR>`.

## How to play

**Windows:** download the zip from [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases), unzip it and run `play.bat`; the first time it asks for your Battlefield 1942 folder, the one with `Mods/`. It opens the original main menu: SINGLEPLAY → INSTANT BATTLE → a level → START. From v0.8.0 the menu asks you when a newer version is out and, on YES, installs it, here and on Linux; on Android it only tells you. The zip's `README.txt` shows how to start a level directly. Problems: [open an issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) with the `play.log` it writes.

**Linux** (x86-64; from v0.5.1): unpack the `linux-x86_64.tar.gz`, install SDL2 and libepoxy from your distribution (`sudo apt install libsdl2-2.0-0 libepoxy0`) and run `./play.sh`, or `./server.sh` for the server; the rest is as on Windows. Not yet tried by a person on a Linux desktop: tell us.

**Android** (experimental; 64-bit ARM, Android 8 or newer; from v0.7.0): copy your Battlefield 1942 folder to the phone, install the `.apk` from [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases) (Android asks you to allow apps from outside its store) and, the first time, choose that folder. The app copies `Mods` for itself, so it needs as much room again; afterwards you can delete yours. It opens the same menu, and is played with buttons on the screen, which EDIT moves. Tried on one phone: [tell us about yours](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose).

**The original game on our server** (testers wanted): run `server.bat` from the zip, then, in a command prompt in your Battlefield 1942 folder, `BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0` (from another PC, the server PC's address). Use it at home or with people you trust, not as a public server. One person has played it on Berlin, El Alamein, Midway and Kursk, with aircraft and ships; other levels and several players at once have not been tried: [tell us how it goes](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose), with the `server.log` it writes.

**From source** (Linux, Windows): build the engine (see [Building](#building)) and point it at that folder:

```sh
build/obf_mapview "<BF1942_DIR>" bf1942 --menu                   # the original main menu
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --play 2      # conquest on team 2, assault kit
build/obf_mapview "<BF1942_DIR>" bf1942 Omaha_Beach --play 2 --mode coop   # co-op with the strategic AI
build/obf_mapview "<BF1942_DIR>" bf1942 Wake                     # free camera
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --drive Willy  # a vehicle in front of the camera
build/obf_sim "<BF1942_DIR>" bf1942 El_Alamein --play 2 --sim 600 # headless: 10 minutes of conquest, printed
```

| Controls | |
|---|---|
| Move, look | WASD, mouse (captured; F10 frees it), shift walks, space jumps, 9 opens the parachute in a fall |
| Weapons | left mouse fires, right mouse zooms, R reloads, 1–9 kit weapons (or the wheel: fire takes the one lit in the bar), with explosive packs the right mouse button takes the detonator, fire sets them off; grenades fly at full strength with the left button, with the right one the harder the longer it is held; in a vehicle the right mouse button (or keypad 0) drops bombs or fires the coaxial gun |
| Posture, view | left ctrl crouches, Z lies down, C or V in a vehicle: from inside or outside |
| Spawning, map | choose a spawn point on the map and a kit (mouse or 1–5), then DONE; Enter opens that screen at any time, M shows the large map, Tab held the scoreboard |
| Vehicles | E gets in / out, 1–8 change seat, WASD drives, mouse aims turrets |
| Radio | F1–F7 opens a menu, then F1–F7 sends a message; F8 shows or hides the radio buttons |
| Aircraft | W / S throttle, mouse or arrows pitch and roll, A / D rudder |
| Landing craft | arrow up lowers the ramp (ashore, the bots get out), arrow down raises it |
| Free camera | right mouse looks, WASD / QE move, shift fast; C shows collision meshes; Esc quits |

These are the defaults; on foot, in vehicles and in aircraft the keys of your game profile are used.

## Roadmap

The order, with the reasons and exit checks, is in [docs/roadmap/roadmap.md](docs/roadmap/roadmap.md):

1. **Consolidate** (done): the game as a library, a renderer and thin executables; CI.
2. **Network protocol research** (two sessions recorded, most of the traffic decoded): alongside the steps below.
3. **AI** (navigation and strategic AI in place; bots still get stuck in places), **audio** (most sounds in), **HUD** (laid out as the original; a few pieces open).
4. **Complete soldiers and weapons** (mostly done), **vehicle crews** (land, sea and pilots done), **effects** (particles and burning wrecks done).
5. **Fidelity**: measure the original and calibrate (tank and soldier speeds done).
6. **Game modes** (done: the five modes, time limit, rotation), **menus** (the main menu works but for the campaign).
7. **Network**: our own server and client (the original game joins our server and plays on four levels), then our client on original servers (it joins and plays on six levels, on foot and with tanks, aircraft and boats; over the internet it has entered one, with the CD key of the installed game; only servers without the content check, so far).
8. **Rendering**, **distribution** (Windows, Linux and experimental Android packages on every release; widescreen, mods).

## For contributors

Every kind of help counts: trying it and reporting what is wrong, comparing against the original game, or code. [Issues](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues) are labelled by area (rendering, vehicles, bots, menus, network, platform); `good first issue` marks a place to start. The technical documentation, in English, starts at [docs/README.md](docs/README.md): file formats, architecture decisions and known debt. [AGENTS.md](AGENTS.md) is the entry point for AI coding agents.

## Building

C++17, CMake, SDL2, OpenGL 3.3 (libepoxy) and Jolt Physics, which CMake downloads on the first configure. On Debian or Ubuntu:

```sh
sudo apt install cmake g++ git libsdl2-dev libepoxy-dev
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
# -> build/obf_mapview (window), build/obf_sim (headless), build/obf_server (server)
```

On Windows: MSVC (Visual Studio 2019 Build Tools or later) with vcpkg; the exact commands are in [SYSTEM_SUMMARY](docs/ai/SYSTEM_SUMMARY.md#commands). The Android app is built by `android/build.sh`; what it needs is there too.

<details>
<summary><b>Python tools</b></summary>

Readers for the game's formats, Python 3 standard library only.

```sh
python3 tools/rfa.py list    "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa"
python3 tools/rfa.py extract "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa" out/
python3 tools/conscript.py "<BF1942_DIR>" bf1942 Wake    # load a level, print a summary
python3 tools/sm.py "<BF1942_DIR>" bf1942 standardMesh/willy_hul_m1 out/jeep   # OBJ + textures
python3 -m unittest discover tools     # tests
python3 tools/check_docs.py            # documentation checks
```

</details>

<details>
<summary><b>What is where</b></summary>

| Path | Contents |
|---|---|
| `engine` | The C++ engine: archives, scripts, meshes, terrain, animation, physics, game rules, AI, audio, HUD, renderer, and the executables |
| `android` | The Android app: its screens in Java, and the script that builds it |
| `tools` | Python readers for the formats, the documentation checker and their tests |
| `docs/formats` | The file and network format specifications |
| `docs/architecture` | Layers, boundaries and the architecture decisions (ADRs) |
| `docs/roadmap` | The roadmap and the known debt |
| `docs/ai` | The memory layer for AI agents |

</details>

## Transparency

- **Who maintains this:** OpenGamePlus. I like old games, and I want to keep playing Battlefield 1942 with friends on today's systems, with an open engine the community can keep alive.
- **How the work is done:** I work with [Claude Code](https://claude.com/claude-code), Anthropic's coding assistant. The code and documentation, this README and its translations included, are written with its help. Commits made this way carry a `Co-Authored-By: Claude` line in their message, so they can be identified in the history with `git log`.
- **Original code:** no code of the original engine is copied into this repository. The engine is written from the game's data files, from observing the original game run, and from facts read in third-party research, including published decompilations of the Linux dedicated server and the Mac client, read for facts and never copied ([references](docs/references.md)).
- **What it is not:** it is not an official project and is not affiliated with Electronic Arts or DICE. It contains no game files.

## Notice

This is an independent reimplementation of the Refractor 1 engine. It is not affiliated with, authorized by, sponsored by, or endorsed by Electronic Arts Inc., EA Digital Illusions CE (DICE), or any of their affiliates.

"Battlefield" and "Battlefield 1942" are trademarks of Electronic Arts Inc. They are used in this repository only for identification and interoperability, to describe what the engine runs. No claim is made to those marks.

This project does not provide or help obtain copyrighted game data. To use it with real game content, you must supply data files from a copy of Battlefield 1942 that you legally own.

If you are a rights holder and believe something here should not be distributed, please open an issue or contact the maintainer and it will be addressed promptly.

The screenshots show content of Battlefield 1942, property of Electronic Arts Inc., for identification only.

## License

[GNU Affero General Public License v3.0](LICENSE). Whoever distributes the engine, or runs a modified version as a network server for others, must offer its source under the same license. Third-party libraries keep theirs: SDL2 (zlib), libepoxy (MIT) and Jolt Physics (MIT).

## Credits

- [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [SDL](https://www.libsdl.org/) and [libepoxy](https://github.com/anholt/libepoxy)
- Electronic Arts / DICE, for the game
