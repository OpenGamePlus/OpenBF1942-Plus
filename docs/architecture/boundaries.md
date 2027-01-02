# Boundaries

## Modules

| Module | Role | May use |
|---|---|---|
| `engine/rfa.*` | archives, LZO1X | std only |
| `engine/text.h` | names and paths in lower case, for every module | std only |
| `engine/vfs.*` | mod stack, path lookup | `rfa`, `text` |
| `engine/dds.*` | texture decoding | std only |
| `engine/terrain.*` | terrain settings, heightmap | `vfs` (key normalisation) |
| `engine/conscript.*` | CON interpreter (port of `tools/conscript.py`) | `vfs`, `text` |
| `engine/sm.*` | static meshes, `.rs` shaders | `conscript` (`lower`) |
| `engine/tm.*` | tree meshes | std only |
| `engine/anim.*` | skeletons, skins, animations, pose, skinning; the animation states from the scripts and how one leads to the next | `mat` |
| `engine/mat.h` | 4x4 matrices, game rotation convention | std only |
| `engine/scene.*` | instances → mesh paths + world matrices | `conscript`, `vfs`, `mat` |
| `engine/damage.*` | MaterialManager damage table | std only |
| `engine/conquest.*` | flags, tickets and the rules of every game mode | `conscript`, `scene` (`parse_vec3`) |
| `engine/physics.*` | Jolt world, vehicle parts as forces ([ADR 0004](adr/0004-jolt-physics.md)) | `scene`, `sm`, `terrain`, `conscript`, `mat`, Jolt |
| `engine/nav.*` | path-finding maps, grids generated from terrain and collision meshes, A*, and the two threads it runs on (`PathFinder`); they only read the grids. `Feeler` searches on the spot through callbacks, without knowing physics | `terrain`, `sm` (types) |
| `engine/shake.*` | the camera's shaking, from the animation states | std only |
| `engine/bink.*` | the sound and the pictures of Bink files (music, movies) | std only |
| `engine/audio.*` | `.wav`, `.ssc`, software mixer ([ADR 0006](adr/0006-audio.md)) | `text` |
| `engine/hud.*` | `.font`, HUD layout as quads | std only |
| `engine/touch.*` | on-screen stick, buttons and looking for touch screens, and moving those buttons; namespace `touch`, no other module's types, to be reused elsewhere | std only |
| `engine/meme.*` | MemeFile 2.0 menus (port of `tools/meme.py`); a reference by name loads `menu/<name>` through a loader callback | `text` |
| `engine/menu.*` | `.dif` fonts; the menu tree laid out as quads, its actions (screen switches, variables, timeouts) | `meme`, `hud` (types), `conscript` (`menu_texture`) |
| `engine/spawnscreen.*` | the scoreboard, and the spawn screen: the original's kit panel from `menu/InGame` over the HUD's large map, clicks to the game's choice | `game`, `menu`, `hud`, `vfs` |
| `engine/net.*` | the original's UDP transport packets and payload bit stream, in and out; no sockets ([network.md](../formats/network.md)) | std only |
| `engine/udp.*` | non-blocking IPv4 UDP sockets and addresses, and one TCP question and answer (`tcp_ask`); the only module touching sockets ([ADR 0007](adr/0007-udp-sockets.md)) | std, OS sockets (POSIX / Winsock) |
| `engine/query.*` | GameSpy queries: splitting answers, reading them, the search for servers on the local network, a master server's list | `udp` |
| `engine/cdkey.*` | the player's own CD key (registry, or `BF1942_CDKEY`) and the proof of it a server asks for; never logged or stored | std, OS registry |
| `engine/update.*` | is a newer release out: GitHub's answer, asked with the system's `curl` (the launchers' `dist/*/update.*` install it) | std, `curl` as a program |
| `engine/netconn.*` | transport connections in both roles, pure state machines with an injected clock; `pump` moves their datagrams through a socket | `net`, `udp` |
| `engine/replica.*` | what a payload carries: actions, game events, object updates; component lists from the templates | `net`, `conscript` |
| `engine/netgame.*` | networked play: the server's game as objects and events for each client (what changed, what was lost), people's actions into the game; the client's copy of it; `Follower` plays a client's game on it | `game`, `netconn`, `replica`, `cdkey` |
| `engine/sound.*` | template → sound script, file cache, plays on the mixer | `audio`, `conscript`, `vfs`, `text` |
| `engine/effects.*` | effect templates, particle simulation, sprites to draw | `conscript`, `scene` (`parse_vec3`), `mat` |
| `engine/game.*` | game layer: `Level` (what every executable loads for a game), vehicles, soldiers, bots, weapons, damage, conquest, AI, demos, camera, HUD data | `physics`, `scene`, `sm`, `damage`, `conquest`, `sai`, `cover`, `nav`, `effects`, `hud` (types), `conscript`, `terrain`, `vfs`, `mat` |
| `engine/game_net.cpp` | part of `game`: people in the bots' places, driven by input, the state a server shows, and a client's game that shows it; knows nothing of the network | as `game` |
| `engine/workers.h` | a few threads that run one function over a range and wait (the renderer's skinning) | std only |
| `engine/render.*` (library `obf_render`) | OpenGL renderer: terrain, meshes, skinning, sky, tracers, effect sprites, HUD and menu quads (a level-less renderer for the menus) | `game` (views), `hud`, `scene`, `sm`, `tm`, `anim`, `dds`, `conscript`, `terrain`, `vfs`, `mat`, `workers`, epoxy |
| `engine/cover.*` | what bots take cover behind, from the AI templates, and where | `conscript`, `scene`, `sm`, `nav`, `text`, `vfs` |
| `engine/sai.*` | strategic AI: areas, strategies, bot orders from the level's `ai/` scripts | `conscript` |
| `engine/controls.*` | ControlMap key bindings from the profile scripts | `text` |
| `engine/playerinput.*` | keys, mouse and touch screen into the game's input (`GameInput`), and what acts once per press; no SDL: the window says which keys are down | `controls`, `touch`, `game` (`GameInput`) |
| `engine/profile.*` | player profiles in the install's `Settings` (read, created, used, deleted through temporary files) and the menu's `Profile/…`, sound and mouse option calls | `controls` (`con_arg`), `text`, `meme`, `menu` (types), `std::filesystem` |
| `engine/hostgame.*` | the menu's CREATE GAME: its lists, `ServerSettings.con` and `maplist.con`, the options `obf_server` is started with (`obf_mapview` starts it) | `menu`, `profile`, `controls`, `vfs`, `text` |
| `engine/mapview.cpp` | executable: arguments, window, input, audio device, loop; `--menu` the front end; `--connect` a game on a server | `game`, `netgame`, `netconn`, `query`, `render`, `sound`, `bink`, `controls`, `playerinput`, `touch`, `menu`, `spawnscreen`, `hostgame`, `profile`, `update`, the loaders (`vfs`, `conscript`, `terrain`, `scene`), SDL2 |
| `engine/sim.cpp` | executable `obf_sim`: the game without window or GL; `--net` a server and clients in one process | `game`, `netgame`, `conscript` |
| `engine/server.cpp` | executable `obf_server`: dedicated server and test client, headless | `game`, `netgame`, `netconn`, `vfs`, `conscript` |
| `tools/*.py` | Python reference implementations | `rfa` ← `conscript` ← `sm`, `tm`, `anim`, `pathfinding`, `meme`, `bfnet` |

## Rules

- No module includes SDL except `mapview.cpp`; only `render.cpp` and `mapview.cpp`'s window code touch GL; only `udp.cpp` touches sockets. The game layer (`obf`) runs headless (`obf_sim`, tests).
- Our sources build with `-ffp-contract=off`: no fused multiply-add, so a simulation gives the same bits in every file and build (needed for replays and networking, [ADR 0005](adr/0005-network-compatibility.md)).
- Only `physics.cpp` includes Jolt headers; the rest of the engine sees `physics.h` only.
- No cycles between modules.
- The C++ engine never depends on `tools/`; the tools are a reference, not a build input.
- Every reader treats file data as untrusted: bounds-check before reading, check sizes against the file before allocating, reject non-finite numbers that feed indices, throw `std::runtime_error`.
- No `std::regex` on file data (recursive matcher, stack overflow on large input); recursion driven by data (script `run`, template children) has a depth or call budget.

## Accepted exceptions

- `terrain` scans `Terrain.con` lines directly instead of running `conscript` (marked `shortcut:` in code); move it onto `conscript` when terrain needs more settings.

