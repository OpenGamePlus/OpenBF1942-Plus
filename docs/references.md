# External references

Third-party work on Battlefield 1942 that we read, reviewed 2026-11-13. A fact taken from any of them is **unverified** until checked against retail data or our own captures ([AGENTS.md](../AGENTS.md) rule 6).

How each source may be used:

- **Port**: the licence lets us carry code over (GPLv3 combines with our AGPL-3.0, GPLv3 §13); keep its copyright notice and name the source in the commit and in the file.
- **Read**: facts only. Write the format or behaviour in our own words and code; never copy code or paste excerpts.
- Decompiled game code and files derived from the game executables (IDA/Ghidra databases, decompiled functions) are always *read*, never committed, in whole or in part (rule 1). A local copy sits outside the repository at `<RE_DIR>`.

## Sources in use

| Source | Licence | Use | What it gives | Roadmap step |
|---|---|---|---|---|
| [JayBiggsGMG/bf1942reverseengineering](https://github.com/JayBiggsGMG/bf1942reverseengineering) | none; decompiled game code | read | Ghidra output of four builds. The Linux dedicated server and the Mac client keep DICE's symbol names: `dice::ref2::io::BitStream`, `GameServer` ghost manager (`assignGhostId`, `addScopableGhost`, `confirmGhost`), `BFSoldierNetworkable` and the other networkables; damage and material code; the menu classes' `onStream` layouts and game calls; the gearbox | E0, E2, D, C4 |

| [luccawulf/RefractorForge](https://github.com/luccawulf/RefractorForge) | GPLv3 | port | Map editor. Its Validated_Format_Facts and SM_Collision_RE notes: `LightmapShadowBits.lsb` (run-length coded, re-encoded byte-exact), terrain material 7 counts as outside the world even inside the combat area, COL02 is the collision that stops soldiers and vehicles, the `.sm` BSP tail, the archives each executable mounts, RFA writing. Many facts were measured on BF Vietnam | C5, D, B |
| [keowu/gamespy](https://github.com/keowu/gamespy) | GPLv3 | port | GameSpy 2002 SDK as used by BF1942: master server (TCP 28900, `\basic\secure\` challenge, enctype 2 list encryption, server list layout), server verification through `\status\`, client-side CD-key check. Its IDA databases of the game executables are *read* only. Pair with Luigi Auriemma's enctype papers | E2 |
| [Ahrkylien/BF1942-Extraction-Readout-Scripts](https://github.com/Ahrkylien/BF1942-Extraction-Readout-Scripts) | none | read | `MemeFile 2.0` menu format (type table of 196 node, action and effect types, ImHex pattern, XML round trip); reader of the dedicated server's XML event logs (`scoreEvent`, `spawnEvent` with positions, round start and end). Its test data holds game menu files | C4, D |
| [quartztester/bfmeshview](https://github.com/quartztester/bfmeshview) | AGPL-3.0 set by the archivist; the original (Martijn, bytehazard.com) states no licence | read | BfMeshView's VB6 source: `.sm` and `.tm` readers, the BF1942 `.rs` material flags (lighting, specular, envmap, transparent, two-sided, depth write, alpha test reference) | C5 |
| [Ahrkylien/BF1942-BSP-tree-generator](https://github.com/Ahrkylien/BF1942-BSP-tree-generator) | MIT, but reconstructed from DICE's `MakeBSP.exe` 1.7 | read | How the BSP tree in `.sm` collision blocks is built | only if we write `.sm` |
| [c0d3m4nc3r/OpenField42](https://github.com/c0d3m4nc3r/OpenField42) | GPLv3 | port | Another open BF1942 engine (renderer only). Shader changes said to match Refractor: fog colour quantised to 8 bits, D3D8 directional light, terrain detail ×128 | C5 |
| [Toresu45/openbf42-client](https://github.com/Toresu45/openbf42-client) (reviewed 2026-12-23) | GPLv3, but follows the disassembled Mac executable closely (its files cite addresses) | read | Native macOS client (Metal, 130,000 lines) that its author reports joining original servers and playing co-op with bots; not run by us. The order of level loading that numbers the object templates (`network_join_content`, `object_template_registry`), the challenge response and content checksums a server asks for (`network_auth*`), readers for each networked component (`*_networkable*`: hand weapons, engines, springs, kits, control points), the community server list (`server_discovery`), bot behaviour (`ai_*`) | E0, E1, E2; B1, B3 |
| [Apatosaurusss/RustBF1942](https://github.com/Apatosaurusss/RustBF1942), "Battlefield Respawn" (reviewed 2026-12-23) | `MIT OR Apache-2.0` in `Cargo.toml`, no licence file; behaviour specs written from studying the 1.61 Windows executable | read | Its spec folder: plain-language rules, each line tagged as seen in the program, in the data or inferred. Networking agrees with our transport, events, ghosts and control states, and adds which objects a client gets and in what order, rates and packet sizes per connection type; soldier movement, damage, fire timing, recoil, heat, land vehicles, effects. Its engine has no game modes or network yet | E1, E2; B, D |
| [revival-forge/bytefield](https://github.com/revival-forge/bytefield) (reviewed 2026-12-23) | GPL-3.0-or-later | read | Another open engine, in Rust, by its README with every mode, bots, aircraft, ships and mods (Desert Combat, Galactic Conquest); not run by us. Second opinion on rules and physics (`crates/sim`) and on script quirks (its con-dialect page). Its multiplayer is its own protocol, not the original's | B, D |
| Clean-room specs of Refractor 2 (10 Markdown files, Spanish; sent to the maintainer 2026-11-28, not public) | none stated; derived from the decompilation above | read | Behaviour and formats: CON language, object model, level load order, mesh footer, network handshake and reject codes, simulation (gravity, lag compensation, ticket and capture rules), AI (strategic areas and strategies, aim deviation, path-finding cell maps, LOD), input (`ControlMap`). Checked so far: gravity −14.73, the generic path-finding cell map (460 files), area-value ticket bleed, level load order, capture resets. Where our docs were measured on retail data or captures, they were right and the specs wrong (BAF scale, `.sm` material header, control-state layout, 30 Hz tick) | B1, B4, C4, C5, D, E1, E2 |

## Reviewed, not used

| Source | Why not |
|---|---|
| [c0d3m4nc3r/librfa](https://github.com/c0d3m4nc3r/librfa) | read-only RFA extractor; we already have one |
| [luccawulf/RefractorForgeLivery](https://github.com/luccawulf/RefractorForgeLivery) | skin editor on RefractorForge's libraries; nothing beyond them |
| [luccawulf/RefractorForgeArchive](https://github.com/luccawulf/RefractorForgeArchive) | RFA browser on RefractorForge's libraries; nothing beyond them |
