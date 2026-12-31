# Format coverage

Every file type in the retail archives (bf1942 + XPack1 + XPack2) and how far it is understood. Counts and sizes are totals across the three mods.

| Type | Files | Size | State | Notes |
|---|---|---|---|---|
| `.rfa` | archives | 2.2 GB | done | [rfa.md](rfa.md) |
| `.con`, `.inc` | 5,298 | 18 MB | done | interpreter, [conscript.md](conscript.md) |
| `.dds` | 5,246 | 1.4 GB | done for DXT1/3/5 and R5G6B5 | public format; C++ decoder |
| `.tga` | 3,591 | 223 MB | uncompressed 24/32-bit, 8-bit colour-mapped, 8-bit gray | public format; object lightmaps are colour-mapped |
| `.rs` | 2,619 | 1 MB | done | shader text, [sm.md](sm.md#shader-file-rs) |
| `.sm` | 2,527 | 191 MB | geometry, collision triangles and footer done | collision tree, portal block contents, `alpha` open, [sm.md](sm.md) |
| `.baf` | 1,593 | 8 MB | done | [anim.md](anim.md) |
| `.raw` | 643 | 53 MB | heightmap, material map, path-finding cell maps and `info` done | [terrain.md](terrain.md), [pathfinding.md](pathfinding.md); the strategic `<type>.raw` records open |
| `.tm` | 130 | 3 MB | done | [tm.md](tm.md) |
| `.skn`, `.ske` | 120 / 86 | 1 MB | done | [anim.md](anim.md) |
| `.wav` | 5,808 | 422 MB | standard | RIFF PCM 16-bit in every file; played, [sound.md](sound.md) |
| `.ssc` | 1,801 | 4 MB | partly | [sound.md](sound.md): patches, layers, curves, `trigger Volume` / `Release`, `randomPlay`, `randomStartPitch`, `dopplerOff`; `relativePosition`, `addGroup` open |
| `.sfk` | 7 | — | not decoded | `SFPK` sound pack index |
| `.lsb` | 36 | 23 MB | decoded | `LightmapShadowBits.lsb`: which spots of the terrain lie in shadow ([terrain.md](terrain.md#objects-in-the-shadow-lightmapshadowbitslsb)) |
| `.pal` | 75 | — | object lightmaps' decoded | RIFF `PAL `: the colours of the object lightmaps ([terrain.md](terrain.md#object-lightmaps-mapobjectlightmaps)); the terrain's `terrainpalette.pal` is not used |
| `.dif`, `.font` | 40 / 2 | 1 MB | `.font` done (HUD), `.dif` done (menus); kerning rows unused | [hud.md](hud.md) |
| `.rcm` | 38 | — | trivial | cube map: INI text listing six face textures |
| `.vso`, `.vs`, `.pso` | 12 | — | not needed | compiled Direct3D 8 shaders; the engine uses its own GLSL |
| `.dat` | 50 | — | not decoded | e.g. `loadcounter.dat` (4 bytes) |
| `ai/*.con` (strategic AI) | 4 per AI level | — | areas, strategies, conditions read; first SAI | [ai.md](ai.md) |
| no extension | 94 | 1 MB | container and all class layouts in the files decoded (63,730 objects) | menus: `MemeFile 2.0` (DICE serialisation, `dice::meme::*` classes), [meme.md](meme.md) |
| `.bik` | movies, music | — | standard | Bink video, outside the archives; pictures and sound read, [bink.md](bink.md) |
| `Settings/` scripts (install) | — | — | profiles read and written | player profiles outside the archives, [profiles.md](profiles.md) |
| `lexiconAll.dat` (install) | — | — | done | menu and radio texts, loose in `Mods/<mod>/`, [hud.md](hud.md#lexiconalldat-texts-loose-in-modsmod) |
