# PROJECT_CONTEXT

## Identity

Clean-room reimplementation of the Refractor 1 engine (Battlefield 1942, 2002). The game is no longer sold or supported; the goal is to keep it playable and moddable on modern hardware.

Visual identity (README, docs, anything we draw ourselves — not the in-game HUD, which follows the original): [banner](../banner.svg); titles in Stardos Stencil Bold, text in Oswald Medium (both SIL OFL, embedded subset in the banner); colours desert-dusk — navy `#24324f`, sand `#c9935e` / `#7a5434`, accent amber `#f2b766`, cream text `#fff6e2`, dark silhouettes `#221a15`.

## Goals

- Run retail BF1942 content (base, XPack1, XPack2, mods) on a new engine.
- Document every file format so others can build on it.
- Play with original BF1942 clients and servers ([ADR 0005](../architecture/adr/0005-network-compatibility.md)); order in [roadmap.md](../roadmap/roadmap.md).

## Non-goals

- Shipping, recreating or replacing game content.
- Patching or wrapping the original executable (the retail exe still runs; this is a new engine).

## Anti-goals

- Any game data in the repository ([ADR 0001](../architecture/adr/0001-no-game-data.md)).
- Format claims not checked against retail data.

## Stack

| Part | Choice |
|---|---|
| Research tools | Python 3, stdlib only |
| Engine | C++17 / CMake / SDL2 / OpenGL 3.3 or ES 3.0 ([ADR 0003](../architecture/adr/0003-engine-stack.md)); Jolt Physics ([ADR 0004](../architecture/adr/0004-jolt-physics.md)); own mixer and UDP sockets ([ADR 0006](../architecture/adr/0006-audio.md), [ADR 0007](../architecture/adr/0007-udp-sockets.md)) |
| Platform | developed on Linux (WSL); Windows zip and, since v0.5.1, Linux package released; an experimental Android APK since v0.7.0; target: modern desktop OSes, phones as an experiment |


## Constraints

- Input data: a retail install at `<BF1942_DIR>`, version 1.61 (`Mods/bf1942/init.con`).
