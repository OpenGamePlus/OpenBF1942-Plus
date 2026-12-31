# Roadmap

Goal: a modern engine that plays Battlefield 1942 from the user's retail install and **interoperates with the original game: original clients on our server, our client on original servers** ([ADR 0005](../architecture/adr/0005-network-compatibility.md)). Order set 2026-11-10; each step closes when its exit check passes and its docs are updated.

## Where we are

| Original step | State |
|---|---|
| 1–4 Archives, scripts, meshes, terrain + map objects | done, verified on all 78 levels |
| 5 Skinned meshes, animation | done: soldiers, held weapons, first person, fire / reload, seated soldiers, tank tracks, blending between states |
| 6 Physics, vehicles | cars, tanks, aircraft, boats, moving parts, crews and seats; land top speeds, gearbox and tank turns calibrated on a recording, aircraft on a take-off, two boats on an original server; cars uncalibrated |
| 7 Gameplay | conquest against bots with full kits, explosions, supply depots, postures, parachutes, bot crews and pilots, sound and HUD; look compared with the original client |
| 8 Networking | two sessions recorded; query, master server (from research), transport, game events and all object updates of the recording decoded ([network.md](../formats/network.md)); original clients play on `obf_server` (Berlin, El Alamein, Midway, Kursk, one person at a time), and `obf_mapview --connect` on it and on original servers in LAN mode |

## Order and why

Network compatibility makes fidelity a requirement, not a polish step: an original client runs its own simulation and trusts the server for object state, so our rules, object identities and replicated values have to match Refractor's. The protocol is undocumented and the riskiest item, so its research starts right after the code is reorganised, and its findings shape the game layer built in B.

Third-party research feeds several steps ([references.md](../references.md)). Plan set 2026-11-13: E0 reads the payload through the symbol-named Linux server and Mac client decompilations; then small fidelity checks (terrain material 7 is outside the world, COL02 collision, non-power-of-two textures, textures resolved by file name); the GameSpy master server goes into the network spec for E2; the rest waits for its step (C5 `.lsb` and `.rs` flags, D server event logs, C4 `MemeFile` menus).

| # | Phase | Steps | Exit check |
|---|---|---|---|
| 1 | **A. Consolidate** (done 2026-11-10) | A1 split `mapview.cpp` (~1,500 lines: rendering, game, AI, demos) into a game library (world: soldiers, vehicles, projectiles, rules, AI) with no SDL/GL, a renderer, and thin executables; A2 CI on GitHub (build + all tests); A3 headless game runner (the `--sim` checks as a tool) | same outputs as today on the 78-level sweeps; CI green |
| 2 | **E0. Protocol research** (runs alongside 3–5; payload decoded: actions, 51 game events, every object update of the recording; the server's template numbers; object layouts built from templates; open: a recorded session with aircraft, ships and a map change) | capture traffic between an original client and server on the maintainer's machine; transport, connection handshake, packet framing, compression; map the `NetworkableInfo` templates (`setNetworkableInfo WillyBodyInfo`, `ControlPointInfo`, …) to replicated fields; game-server query protocol | a network format spec (docs/formats, new) with a parser that decodes recorded sessions (tool + tests on synthetic packets) |
| 3 | **B1. AI navigation** (level 0 used, generated where a level has none; 1 m fallback routes; bots leave blocked cells by a visible exit and swim ashore from decks; city captures still rare, Midway's carrier bots stranded) | read `<Map>/Pathfinding/` maps; bots route around obstacles | bots reach their flag on all levels; firefights per minute up sharply |
| 4 | **C1. Audio** (weapons, impacts, explosions, vehicle parts, shells in flight, footsteps, jumps, landings, posture changes, parachutes, falls, swimming, landing gear, depot refills, hit and death voices, radio menu and messages, team announcements, medic healing, ladders and ambient play; [ADR 0006](../architecture/adr/0006-audio.md)) | `.wav` playback, `.ssc` sound scripts on templates (engines, weapons, impacts, radio) | every vehicle and weapon of bf1942 makes its sound |
| 5 | **C2. HUD and text** (`.font` text, crosshair, health and magazine textures, tickets, feed, minimap; layout, radio bar, vehicle panels, kill messages, respawn panel, turret dial, posture figure, name tags and out-of-bounds hatching the level's own map, weapon bar, spawn screen, scoreboard, measured on captures or read in the Mac client; `.dif` fonts in the menus) | fonts (`.dif`, `.font`), crosshair, hit points, ammo, tickets, minimap, kill messages | window-title HUD retired |
| 6 | **B2. Complete soldier and weapons** (magazines, reload, supply depots, explosion radius, kit weapons, grenades, mines, explosive packs, crouch / prone, parachutes, ladders, held weapons, first person, swim / ladder / fall / jump animations, bot pistols / mines / packs, zoom and scopes done) | magazines and reload, secondary weapons and switching, grenades, explosions with radius, held weapon, first person, crouch / prone, ladders, swimming, parachutes | every kit usable as in the original |
| 7 | **B3. Vehicle crews** (seats for the player, bot drivers and gunners on land, seated soldiers, landing craft, ship spawns, vehicle ammunition and rearming, bot pilots and bombs, ship gunners, engineers that mend, crews that leave a burning vehicle done; taxiing, landing open) | entry points, driver / gunner / passenger seats (`SeatObject`, sub-`PlayerControlObject`s), gunner weapons, bots driving and flying | a bot-crewed tank fights; players switch seats |
| 8 | **C3. Effects** (sprite particles: muzzle flashes, explosions, impacts, vehicle damage smoke and fire, dust, exhaust, wakes, mesh particles, first-person muzzle flash done) | emitters and particles (`e_*` templates): muzzle flash, explosions, smoke, dust, wakes, damage fires | destroyed vehicles burn |
| 9 | **D. Fidelity** (running soldier and T34 / T34-85 speeds measured on the Berlin recording; land top speeds, gearbox and tank turns calibrated; acceleration jumps as recorded; the Omaha climb, cars, aircraft, capture times and ticket bleed open; [measure-original.md](../guides/measure-original.md)) | measure the original (speeds, turn rates, climb, damage, capture times, ticket bleed, respawn) and calibrate every value marked unverified in [debt.md](debt.md) | side-by-side measurements within tolerance, documented |
| 10 | **B4. Game modes** (TDM, CTF, co-op, objective mode, mode-dependent tickets, time limit, map rotation and rounds done) | conquest rules verified, CTF, team deathmatch, co-op; round end and map rotation | each mode playable on its levels |
| 11 | **C4. Menus** (main menu drawn from the original files with `obf_mapview --menu`; buttons switch screens with their fades; pointer and show / hide events, animations and menu sounds run; SINGLEPLAY → INSTANT BATTLE → level → START starts the game as with `--play` (exit check met for skirmish; `play.bat` opens the menu since v0.2.0); the profile panel lists, uses, creates and deletes profiles and edit boxes take typing; the skirmish sliders work and are kept in the profile, a game returns to the menu; sound and mouse options, the local network's servers and joining by address work; menu keys and the other game calls open) | decode `MemeFile 2.0` menus or rebuild them: map, team, kit, options, server browser | start a game without command-line options |
| 12 | **E1. Our server, our client** (done: `obf_server` runs the game with people in bots' places, `obf_mapview --connect` joins, draws it and predicts its own soldier, round after round; open: two people playing it for real, over a network) | authoritative server, client prediction, replication modelled on E0's object state | two of our clients play conquest together |
| 13 | **E2. Original interoperability** (an original client pointed at `obf_server`: [test-original-client.md](../guides/test-original-client.md), joins, spawns and plays on Berlin since 2026-12-24, on El Alamein and Midway with aircraft and ships since 2026-12-26, on Kursk since 2026-12-29; our client joins an original server in LAN mode without the content check and plays there on foot and in tanks since 2026-12-26 (Berlin, El Alamein): [network.md](../formats/network.md#joining-an-original-server)) | our server accepts original clients; our client joins original servers; server query for browsers | a mixed game: original and our clients on each kind of server |
| 14 | **C5. Rendering** (water, terrain detail, fog and light by the original's rules, objects dimmed in the terrain's shadow, shadows of what moves done) | performance on weaker cards; distance LOD only if they need it | 60 fps on a mid-range GPU on every level |
| 15 | **F. Distribution and "Plus"** (Windows zip on GitHub Releases, v0.1.0 to v0.5.1, Linux tar.gz from v0.5.1; OpenGL ES renderer towards Android, `--gles`) | launcher pointing at the install, widescreen / high resolution / FOV, key binding, mod stacks (Desert Combat, Forgotten Hope) | release build plays bf1942, XPack1, XPack2 and one community mod |

## Maintainer actions needed

- **E0, D:** run the original game (client and dedicated server) for captures and measurements; the agent prepares exact scripts of what to record: [record-network.md](../guides/record-network.md) (E2 recording session) and [measure-original.md](../guides/measure-original.md) (D measurements).
- **E2:** point an original client at `obf_server` ([test-original-client.md](../guides/test-original-client.md)).
- Decisions taken: audio ([ADR 0006](../architecture/adr/0006-audio.md)), sockets ([ADR 0007](../architecture/adr/0007-udp-sockets.md)), menus decoded from the original files (C4).


## Risks

| Risk | Effect | Mitigation |
|---|---|---|
| Protocol obfuscation, encryption or anti-cheat | E2 blocked or partial | research first (E0); fall back to our own protocol (E1) |
| Simulation divergence from the original | original clients desync on our server | D before E2; replay captured sessions through our simulation |
| Data-driven behaviour we misread | wrong handling, rules | every reading marked unverified until measured (D) |
