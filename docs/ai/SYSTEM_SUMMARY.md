# SYSTEM_SUMMARY

Last updated: 2026-12-23

## Tree

```
AGENTS.md            agent entry point
CMakeLists.txt       engine build (libraries obf, obf_render; obf_mapview, obf_sim, obf_server, test_engine)
.github/workflows/   ci.yml: build, engine tests, tool tests, doc checks; pages.yml: docs site; release.yml: Windows zip, draft release on a v* tag
.github/ISSUE_TEMPLATE/ bug report form
dist/                release packaging: windows/play.bat + README.txt (in the zip), release-notes.md
README.md            English; README.{es,pt,fr,de,ru}.md translations; LICENSE AGPL-3.0
docs/                formats/, guides/, architecture/adr/, roadmap/, ai/, Doxyfile (docs site)
engine/              C++ engine: rfa, vfs, dds, terrain, conscript, sm, tm, anim, scene, physics, damage, conquest, sai, nav, effects, controls, audio, sound, hud, net, udp, netconn, replica, netgame, meme, menu, profile, game (+ game_net), render, mat.h, mapview.cpp, sim.cpp, server.cpp, test_engine.cpp
tools/rfa.py         RFA archive reader (list, extract)
tools/conscript.py   CON interpreter + virtual file system (mod/level loader)
tools/sm.py          static mesh reader, .rs shader parser, OBJ export
tools/tm.py          tree mesh reader
tools/anim.py        skeleton, skin and animation readers, pose and skinning reference
tools/pathfinding.py AI path-finding map reader (level 0)
tools/meme.py        MemeFile 2.0 menu reader (every class layout in the files; tree and stats CLI)
tools/bfnet.py       game traffic: transport and payload reader, recording relay, session summary, tracks, tickets
tools/check_docs.py  documentation checker
tools/test_*.py      unit tests (synthetic data only)
```

## State per subsystem

| Subsystem | State | Reference |
|---|---|---|
| RFA archives | done, verified on the full retail install | [rfa.md](../formats/rfa.md) |
| CON scripts | interpreter done; all 78 levels load with every placed object resolved | [conscript.md](../formats/conscript.md) |
| Static meshes (`.sm`, `.rs`) | done; all 2,527 meshes parse, OBJ export with textures; collision triangles + materials decoded, drawn with `--collision` | [sm.md](../formats/sm.md) |
| Tree meshes (`.tm`) | done; all 130 parse (Python + C++), drawn with sprite billboards | [tm.md](../formats/tm.md) |
| Textures (`.dds`/`.tga`) | C++: DDS DXT1/3/5, uncompressed TGA (24/32-bit, colour-mapped, gray); anisotropic filtering; cut-outs tested at full resolution | — |
| Terrain | heightmap, colour tiles, detail texture (`detailTexName`), water plane, sky box, per-level fog (`renderer.fogStart/End`), sky fogged as at 250 m, sun light (`sunLightDirectionVec`, x and z negated); all 78 levels open. Matched against the original client on Berlin and El Alamein except Berlin's street brightness | [terrain.md](../formats/terrain.md) |
| Map objects in the viewer | static and tree meshes, child templates, spawned vehicles, animated meshes, object lightmaps; first LOD only, no effects | [conscript.md](../formats/conscript.md#object-placement) |
| Skeletons, skins, animations | Python + C++. `.baf` quaternions conjugated, biped roots turned from Max space. CPU skinning with smooth posed normals; state animations, per-weapon arm states (`copyState`, `copyState2`), fire / reload (fitted to `reloadTime`), held weapons on their skeleton, first-person arms, seated soldiers | [anim.md](../formats/anim.md) |
| Physics + vehicles | Jolt world: terrain height field, static `.sm` collision; drivable cars, tanks, aircraft and boats (`--drive`); land top speeds, a gearbox and tank turn rates calibrated on the original (soldier and T34 measured; cars, aircraft and boats not); collision damage from ground, static and water impacts | [vehicles.md](../formats/vehicles.md), [ADR 0004](../architecture/adr/0004-jolt-physics.md) |
| Weapons and damage | vehicle guns from their posed barrel, the soldier kit (keys 1–9) with magazines and reload; ballistic projectiles; damage from MaterialManager tables and the armour face hit; explosions with radius; supply depots for soldiers and vehicles (vehicle guns have rounds); wrecks | [weapons.md](../formats/weapons.md) |
| Soldier on foot | `--play 1` or `2`: team soldier with the whole kit, first / third person, crouch / prone, parachute and fall damage; bots of both teams (see, shoot, crouch, throw grenades, fall back on pistols, lay mines and packs, run for flags on path-finding routes: the level's map, or a grid generated from terrain and collision meshes on the 13 levels without one; board and crew vehicles); conquest flags and tickets, TDM team scores, CTF flags (`engine/conquest.*`, `--mode`, `--score-limit`), ship spawn points, deaths and respawns | [vehicles.md](../formats/vehicles.md#soldiers-on-foot-implemented-unverified) |
| Vehicle crews | seats from nested `PlayerControlObject`s (weapon, mouse-look parts, `SeatObject`, exit); player number keys 1–8 (as the original's `c_PIMenuSelect`; F1–F8 are the radio); bot drivers on the tank / landing-craft maps, gunners aiming through the seat's look inputs, troop boats that land their passengers, gunners on larger ships (never sailed), pilots that take off, fly to the flags on an autopilot and strafe what is ahead | [vehicles.md](../formats/vehicles.md), [weapons.md](../formats/weapons.md#ai-implemented-placeholder) |
| Strategic AI | the level's `ai/` areas and strategies: per team a strategy chosen by its prerequisites, bots sent to attack and defend areas (co-op and conquest; `engine/sai.*`) | [ai.md](../formats/ai.md) |
| Controls | the window's keys, mouse axes, sensitivity and inversion from the original's `ControlMap` profile scripts, per map (foot, land / sea, air); defaults without them (`engine/controls.*`) | [conscript.md](../formats/conscript.md#controls-implemented-in-the-game-window) |
| Audio | SDL2 device, own mixer; `.ssc` patches by role: weapons (shot, reload, distant, automatic loop), effects, soldier sounds, running vehicle parts and engines, voices and radio, menu sounds | [sound.md](../formats/sound.md), [ADR 0006](../architecture/adr/0006-audio.md) |
| Effects | C++. `EffectBundle` / `Emitter` / `SpriteParticle` simulated on the CPU, drawn as sorted sprites: muzzle flashes, shot end effects, impacts, vehicle damage smoke and fire, destruction | [effects.md](../formats/effects.md) |
| Menus | `--menu`: the original front end drawn from `menu/Battlefield` (MemeFile tree in C++, `.dif` fonts, lexicon texts): background, navigation, the profile screen, dialogs; buttons switch screens (with their fades) and set variables; pointer and show / hide events run their actions; `BfAddSub…EffectNode` animations run over their times; `Sound/…` calls play `menu/menusound.ssc`; list boxes show the game's rows; the skirmish screen's calls are bound (level list, sliders, settings kept in the profile, start; the level plays with its single player scripts and Esc or the round's end returns to the menu); the profile panel lists, uses, creates and deletes the install's profiles (written through temporary files); edit boxes take typing (caret, Backspace, Enter, Esc); menu keys, rotation and the other game calls (`Function`) are open | [meme.md](../formats/meme.md#drawing-the-menus-c-engine), [profiles.md](../formats/profiles.md) |
| HUD | `.font` text and the original health bar and magazine textures: crosshair, tickets and flags, health, weapon and rounds, vehicle and seat, kill / capture feed, radio menu; minimap from the colour tiles with `setMinimapIcon` markers | [hud.md](../formats/hud.md) |
| Network (research) | two original client/server sessions recorded through a WSL relay; GameSpy LAN discovery and query documented; game transport and payload structure decoded (`tools/bfnet.py`): player actions, the 51 game events and ghost entries walk every packet of a 14-minute recording, every object update is read with component lists built from the templates; the engine reads and writes all of it (`replica`), actions and control states included. Our transport connection, both roles (`engine/netconn.*`: handshake, keep-alive, data numbering and acknowledgements, timeout, disconnect), runs in `obf_server`, which plays a level with bots and shows it to our headless test clients (`engine/netgame.*`): they join, spawn, walk, shoot and ride, and get the server's exact state under packet loss. No networked game in `obf_mapview` yet; not yet against an original client | [network.md](../formats/network.md) |
| Engine (C++) | `obf` (game, headless) + `obf_render` (GL) libraries; the renderer runs on desktop GL 3.3 core or, with `--gles`, OpenGL ES 3.0 (the phone API; shader header swapped at compile time, screenshots within 2 / 255 of desktop on El_Alamein and Wake; Linux and Android only: on Windows libepoxy looks for ES functions in ANGLE's `libGLESv2.dll`, so `--gles` stops with an error there); `obf_mapview` (window), `obf_sim` (headless runs), `obf_server` (transport-level server and test client) | [boundaries.md](../architecture/boundaries.md) |
| Release | Windows zip built by `release.yml` on a `v*` tag (latest v0.2.0); `dist/windows/play.bat` opens the menu with no arguments, or passes a level and options | [DEVELOPMENT_GUIDE](DEVELOPMENT_GUIDE.md#releases) |

## Commands

| Task | Command |
|---|---|
| Tests | `python3 -m unittest discover tools` |
| Build engine | `cmake -S . -B build && cmake --build build -j` |
| Engine tests | `ctest --test-dir build` |
| Build engine (Windows) | MSVC x64 prompt (VS 2019+ Build Tools) and vcpkg: `vcpkg install sdl2 libepoxy pkgconf --triplet x64-windows`, then `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DPKG_CONFIG_EXECUTABLE=<vcpkg>/installed/x64-windows/tools/pkgconf/pkgconf.exe && cmake --build build` (DLLs copied next to the exes) |
| Menus | `build/obf_mapview <BF1942_DIR> <mod> --menu [--path layer screen]... [--profiles settings_dir] [--shot out.ppm [--click x y]... [--type text] [--menu-time s]] [--gles]`: the original front end; `--path` shows a screen in a layer at the start; profiles are read from and written to `Mods/<mod>/Settings` (bf1942's without `Profile.con`), or `--profiles` (a copy, for tests); `--shot` saves it after 4 s at 10 frames a second, once the opening has run (each `--click`, a click at x y of the 800 × 600 menu, one a second from 4 s, the shot 1 s after the last; each `--type`, text typed a frame after the click before it; `--menu-time s` puts the shot s seconds after the last click, or after 4 s, to catch an animation half-way); `Exit/Exit` (quit, then yes) closes it; the skirmish START plays the selected level as `<level> --play <team> --mode singleplayer… --skirmish …` (a new window, then back to the menu; with `--shot` the game's demo and shot) |
| Map viewer | `build/obf_mapview <BF1942_DIR> <mod> <level> [--shot out.ppm] [--cam x y z yaw pitch] [--mode conquest|ctf|tdm|coop|objectivemode|singleplayeraxis|singleplayerallied] [--skirmish skill ratio lives bots%] [--score-limit n] [--time-limit min] [--friendly-fire percent] [--max-players n] [--maplist file] [--rounds n] [--soldier <template>] [--drive <vehicle>] [--play <team or soldier>] [--kit 0-4] [--sim s] [--fire-ahead] [--collision] [--no-objects] [--gles]` |
| Headless game run | `build/obf_sim <BF1942_DIR> <mod> <level> (--play <team or soldier> [--kit 0-4] \| --drive <vehicle> [--fire-ahead]) [--cam x y z yaw pitch] [--mode …] [--skirmish …] [--score-limit n] [--time-limit min] [--friendly-fire percent] [--max-players n] [--sim s] [--nav-check]` — the `--shot` demo without a window; `--net <loss %>` instead of `--play`: a server and two clients in one process over a link that loses packets, fails when a client's picture differs from the game; `--nav-check` compares a generated grid with the level's map |
| Server | `build/obf_server <BF1942_DIR> <mod> <level> [--mode m] [--name s] [--max-players n] [--no-bots] [--port 14567] [--password p] [--seconds n]` runs a level, round after round; without a game it only holds connections and logs them, for [test-original-client.md](../guides/test-original-client.md). `build/obf_server [<BF1942_DIR> <mod>] --connect a.b.c.d:port [--name s] [--team 1\|2] [--password p] [--seconds n]` is a test client: with a game it joins, spawns, walks and logs what it is shown |
| Doc checks | `python3 tools/check_docs.py` |
| Docs site | GitHub Pages from `docs/Doxyfile`, built by `.github/workflows/pages.yml` on every push to main |
| List archive | `python3 tools/rfa.py list <archive.rfa>` |
| Extract archive | `python3 tools/rfa.py extract <archive.rfa> <out_dir>` |
| Load mod + level | `python3 tools/conscript.py <BF1942_DIR> <mod> [level] [mode]` |
| Export mesh | `python3 tools/sm.py <BF1942_DIR> <mod> standardMesh/<name> <out_dir>` |
| Record game traffic | `python3 tools/bfnet.py record <port> <server_ip> <server_port> <out.jsonl> <seconds>` (holds personal data: never commit) |
| Summarise a recording | `python3 tools/bfnet.py summary <in.jsonl> [<BF1942_DIR> <mod>]` (with the game, all object updates are read); `track <in.jsonl> [--from t] [--to t] [--csv]` (control position and speed per packet); `tickets <in.jsonl>` |
| Menu files | `python3 tools/meme.py tree <BF1942_DIR> <mod> menu/<name> [name filter]` (object tree with fields);
 `python3 tools/meme.py stats <BF1942_DIR> <mod>...` |

## Contracts

- `rfa.read_dir(data) -> (compressed: bool, [(name, stored_size, size, offset)])`; `rfa.read_index(f)` same from an open file, reading only the directory.
- `rfa.read_file(data, compressed, size, offset) -> bytes` — raises `ValueError` on size mismatch.
- `rfa.safe_path(out_dir, name)` — raises `ValueError` if an archive name escapes `out_dir`.
- `conscript.load_mod(game_dir, mod) -> Con`; `conscript.load_level(vm, level, mode="conquest")`.
- `Con.templates[subsystem][lower name] = {type, name, props}`; `Con.instances = [{template, props}]`; `props = [(method, args)]`, method lower-cased.
- `Vfs.files`: lower-cased path -> bytes or archive pointer; `Vfs.read(path) -> bytes`.
- `meme.parse(data) -> (string table, root Node{cls, name, at, size, kids, own, fields, decoded, role})`: fields by name (objects as child Nodes, lists as lists); `Node.walk()` yields (depth, node), `Node.as_dict()` nested dicts, `meme.layout(cls)` the field list; raises `ValueError` on a bad header.
- `sm.parse(bytes) -> {version, bbox, collision: [bytes], lods: [[{name, prim, fvf, stride, alpha, vertices, indices}]], end}`; vertices are float tuples in file order.
- C++ (`namespace obf`): `lzo1x_decompress`, `rfa_index`, `rfa_read`; `Vfs::mount_mod/add/has/read/paths/key`; `dds_decode`, `tga_decode -> Image{w,h,rgba}`; `parse_terrain_con -> TerrainInfo`; `load_heightmap -> Heightmap::height(row, col)`; `Con::load_level/run/execute` with `templates`, `instances`, `settings`; `sm_parse` (with `collision`), `collision_parse`, `sm_triangles`, `rs_parse`; `tm_parse`; `ske_parse`, `skn_parse`, `baf_parse`, `pose`, `skin_map`, `skin_apply` (`pose` also takes one frame per animation); `build_scene(con, vfs, skipped, hide, spawns) -> + [SpawnPoint{name, world}]`, `build_object(con, vfs, name, world, skipped, joint, hide, wreck) -> [DrawItem{mesh, world, skin, skeleton, states, lightmap, owner, spawned, spawn, bone}]`; `vehicle_def(con, vfs, name) -> VehicleDef`; `Physics(hm, world_size, water_level)` with `add_scene`, `add_static`, `add_vehicle`, `drive(v, throttle, yaw, pitch, roll)`, `look(v, x, y, seat)`, `VehicleDef::seats`, `joint(v, name, occurrence)`, `set_velocity`, `fire -> id`, `shot_position`, `explode`, `add_character`, `walk`, `place_character`, `set_character_active`, `set_posture`, `open_parachute`, `parachute_open`, `take_landing`, `character_position`, `character_velocity`, `character_on_ground`, `fire`, `take_hits`, `take_crashes`, `projectiles`, `kill_character`, `line_of_sight`; `weapon_def(con, name)`; `damage_table(commands) -> DamageTable::damage(attacker, target)`; `conquest_from(con) -> Conquest{flags, tickets, mode, score, score_limit, time_limit, ctf, captures, update(dt, present), update_ctf(dt, alive), objectives, root, update_objectives(dt, health), progress(spawner, health), carrying(id), death(team, killer), winner (-1 a draw)}`; `nav_parse(data, world_size) -> NavGrid`, `nav_build(hm, world_size, water_level, meshes) -> NavGrid`, `nav_coarse(grid, factor, half)`, `nav_path(grid, ax, az, bx, bz) -> [x, z]`, `nav_area(grid, x, z)`; `pathfinding.parse(bytes) -> (n, grid)`; `wav_parse`, `ssc_parse(path, read, level) -> SoundPatch`, `Mixer(rate).play/update/release/mix`, `Sounds(vfs, con, rate).shot/reload/effect/soldier/loops`
; `Game(vfs, con, hm, info, scene, spawns, GameOptions, Camera, objects)` with `step(t, dt, GameInput)`, `sounds` (shots this step), `driving(pos, control)`, `demo(sim_seconds)`, `pose()`, `soldiers` (SoldierView), `cam`, `hud_info() -> HudInfo`; `Ammo::full(weapon)`, `take`, `reload`, `tick`, `supply`; `font_parse`, `hud_text`, `hud_layout(font, info, w, h) -> [HudQuad]`; `Meme(loader).file(name) -> MemeObject*{cls, name, fields}`, `named(name)`, `records`; `dif_parse(text, texture) -> DifFont`, `menu_layout(root, MenuInput&, w, h) -> MenuFrame{quads, calls}` (`MenuInput` typed, keys, focus, caret); `con_arg(body, cmd)` (controls.h), `Profiles{settings, current, list}.load/use/remove`, `profile_call(call, Profiles&, meme, list)`, `menu_sound_patch(call)`; `net::parse/encode(Packet)`, `net::BitReader/BitWriter`, `net::Acks`, `net::Address::parse/resolve`, `net::Socket(bind).send/receive`, `net::Server/Client.receive/update/send/disconnect`, `net::pump(socket, conn, now)`;
 `Renderer(vfs, con, hm, info, scene, objects).draw(scene, cam, w, h, seconds, collision, projectiles, soldiers)`, `Renderer(vfs)` (no level), `.clear(w, h)`, `.hud(quads, w, h, font_texture)`; `step`, `transform`, `speed`. All throw `std::runtime_error` on bad data.
- `anim.parse_ske/parse_skn/parse_baf(bytes)`; `anim.pose(skeleton, [baf], frame, biped_root) -> {bone: 4x4}`; `anim.skin(vertices, records, names, world) -> [pos]`.
- `tm.parse(bytes) -> {bbox, groups: [[(first, count, texture)] x 3], vertices, indices}`.
- `sm.parse_collision(block) -> {vertices: [(x, y, z, material)], faces: [(a, b, c, material)], tree}`.
- `sm.triangles(material) -> [(a, b, c)]` for lists and strips; `sm.parse_rs(text) -> {material lower: {shader, key: value}}`.
