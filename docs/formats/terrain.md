# Terrain format

Status: **verified** — `obf_mapview` loads all 78 levels of bf1942, XPack1 and XPack2. Height formula and axes fitted against placed objects on all 21 base maps.

## Settings (`<Map>/Init/Terrain.con`)

`GeometryTemplate.create patchTerrain terrainGeometry`, then:

| Key | Use | Values seen |
|---|---|---|
| `file` | heightmap path, no extension (`.raw`) | |
| `worldSize` | map side in metres | 1024, 2048, 4096 |
| `yScale` | height scale | 0.35–1 |
| `waterLevel` | water plane height in metres | |
| `texBaseName` | colour tile prefix (`.../Textures/Tx`) | |
| `materialMap`, `materialSize` | material map, side in samples | read by the engine: impact effects and footsteps (the ground material under a hit or a foot), the outside-the-world test (material 7, below) |
| `texOffsetX`, `texOffsetY` | | meaning unknown; ignoring them shows no visible misalignment |
| `detailTexName` | detail texture, one per level (Berlin: grey gravel, 512 × 512 DXT5, mean ≈ 0.55 on every level checked) | multiplied into the colour tiles, normalised to its mean, one repeat per 4 m, faded out by 200 m. The scale was matched by eye to the original and the blend is guessed |
| `targetTriCount`, `lodDistance`, `seaFloorLevel`, `waveHeight` | | not used yet |

Values can carry junk (`0.6\``); parse the numeric prefix, as `atof` does.

## Heightmap (`.raw`)

- `n × n` little-endian `u16`, no header; `n` = 256, 512 or 1024. Always 4 m per sample (`worldSize / n`).
- Sample at row `r`, column `c` lies at world `x = c × 4`, `z = r × 4`.
- `height = value × yScale / 256` metres.

Check: 57–90 % of placed objects per map sit within 0.5 m of the nearest sample (the rest are bridges, roofs, elevated props); with x/z swapped the match drops to 0–18 % on all but two flat city maps.

## Colour tiles (`<texBaseName>AAxBB.dds`)

- DXT1, `1024²` with mipmaps on the maps checked.
- `ntiles × ntiles` grid over the whole map; `AA` along x, `BB` along z; texture u along x, v along z. Verified visually: only this mapping is seamless.
- Neighbouring tiles share 2 texels: a tile's rows 0 and 1 repeat the previous tile's last two rows, and the same for columns (measured on Omaha Beach: those pairs differ by 1.2–2.0 in mean brightness, against 2.8–5.4 between neighbouring rows inside a tile). So a tile of n texels spans n − 2 texels of the map; we sample texel centres 0 to n − 2 (which of the two shared texels the original uses is unverified). Mapping the whole tile over its square, plus mip selection from the jumping `fract()` coordinate, showed a light line along every seam on the maintainer's GPU.
- Grids can be sparse (Battle of Britain, Tobruk): tiles over open sea are missing; the grid size is the highest index + 1.

## Sky, sun, fog, light (`Init.con`, `Init/SkyAndSun.con`)

| Setting | Use in the viewer | Verified |
|---|---|---|
| `GeometryTemplate.create StandardMesh SkyBox` + `file` | sky box `.sm` (±2000 m, 6 faces), centred on the camera, no depth write | visually |
| `Sky.setRotAngle` | sky box yaw in degrees | Kursk: the painted sun where original captures show it |
| `sky.sunLightDirectionVec` | direction towards the sun for mesh lighting (the original lights along its negative) | yes: the shadows baked into the colour tiles fall away from it (Kursk 317° against 314°, El Alamein 120° / 122°, Kharkov 34° / 31°, Market Garden 338° / 333°; Berlin, Gazala unclear) |
| `renderer.globalAmbientColor` + `renderer.ambientColor`, `renderer.diffuseColor` | mesh light = 2 × min(ambient + diffuse · N·L, 1), with the stored normals; a colour written as one value (`0.08`, 9 levels across the three mods, Battle_of_Britain among them) is grey | ×2 read in the Mac client (`StandardMeshShader::beginPass`, `D3DTOP_MODULATE2X`); one value read as grey (as r/0/0 it lit every shadow red) |
| `renderer.fogColorVec`, `Game.setViewDistance`, `renderer.fogStart` / `fogEnd` | linear fog by distance. In the script's order: a view distance *v* sets it from v/4 − 50 to v − 50 (from v/4 to v up to 200 m); a later `fogStart` counts if below the view distance and the end, a later `fogEnd` if below the view distance. Given before `setViewDistance` they are lost (Coral Sea, Omaha Beach, Caen and six expansion levels). The sky is drawn without fog | read in the Mac client (`RenderSetup::setViewDistance`, `setFogStart`, `setFogEnd`, `renderWorld`); Kursk's haze and sky compared with original captures |
| `GeometryTemplate.detailTexName` | terrain colour = tile + detail − 0.5 per channel (`D3DTOP_ADDSIGNED`), mip bias −1.5, at every distance; one repeat per 4 m | the sum read in the Mac client (`PatchTerrain::draw`), Kursk's ground within 10 % of original captures; the repeat matched by eye (`detailTexScale`, default 0.5, unit unknown) |

Nothing beyond the view distance is drawn: it is the far plane, counted from the near one (read in the Mac client: `RenderView::updateProjectionMatrix`, `getFrustum`); the sky keeps its own here.

Values seen: view distance 500 m (Wake, El Alamein), 200 m (Bulge), 100 m (Berlin). Lens flares and clouds (`Sky.addCloud`) are not used yet; `renderer.specularColor` is the light of the materials' [shine](sm.md#shader-file-rs).

## Water (`Water.*` in `Init.con`)

Read in the Mac client (`WaterPatch`, `PatchShaderBuilder`, `PatchTerrainShader::beginPass`); the names behind the colour settings in the Windows client. A plane at `waterLevel` (none at level 0) with a vertex every 16 m, drawn after the solid objects:

- Colour = `texLayer1` × `texLayer2` × vertex colour. `color` and `shallowColor` are one setting (default 1), `deepColor` (0.3) is reached at `waterColorDepth` metres (5).
- Opacity = depth / `waterAlphaDepth` (1.7 m; 0: opaque at once), at most 1. Over dry ground it is `waterShallowAlpha` (0), which the 16 m grid blends into the shore.
- With `specularEnable`, added on top: `specularColor` × (`normalMap` · half vector), weighed by the same opacity. The half vector lies between the mirrored view and `lightDirection`, whose height is multiplied by `specularStreakFactor`: near 0, the glitter is a streak towards the sun. It falls below the painted sun on Wake and Berlin.
- `tile…` repeats per 16 m, `scroll…` repeats per second along `scrollDirection…` (normalised). The normal maps are R5G6B5 DDS files with green up.
- Not used by the viewer: `envmapColor` and the `envmap` cube (the original's path for cards without `DOTPRODUCT3` or a third mode, not traced), `addBlendEnable` (0 wherever set), `Water.baseTex`. The seconds as the scroll's unit are an assumption.

## Object lightmaps (`<Map>/ObjectLightmaps/`)

- One TGA per placed static mesh: `<geometry file>_<x>-<y>-<z>.tga`, position of the placed instance **truncated** to integers (all 67 files on Wake match; none needs rounding). Children of a bundle use the root instance's position. `_m1`/`_m2` variants belong to the detail levels.
- TGA type 1: 8-bit indices with an embedded 24-bit palette, 128² or 256².
- Sampled with the mesh's second UV set (`.sm` stride 40). Lightmaps average 0.13–0.21 in brightness (Wake, El Alamein, Berlin, Bocage), and the texture is multiplied by 2 × lightmap instead of the sun term (`D3DTOP_MODULATE2X`, Mac client `StandardMeshShader::beginPass`).
- Their colours come from `palette.pal` next to them: RIFF `PAL `, 256 entries of red, green, blue, unused from byte 24 (`StandardMeshRenderer::loadLightmapPalette`, Mac client). The TGA's own palette is a gray ramp, so the pixel is the index. Every level with lightmaps in the three mods has one; Berlin's goes from violet shadows to warm light. Berlin, same place as an original capture: a pillar in the shadow 46/41/40 against 46/41/41 (45/44/41 with the gray ramp), a facade 54/49/47 against 53/48/45.
- `Texture/ObjectLightmaps/<geometry file>.tga` belongs to the mesh wherever it stands, before any of the level's: used by the four ship hulls whose mesh says it has a lightmap (Fletcher, Hatsuzuki, Prince of Wales, Shokaku); Enterprise and Yamato have the file but not the coordinates. No palette of the level's applies: it keeps its own grays (`BStandardMeshTemplate::load`, Mac client).

## Objects in the shadow (`LightmapShadowBits.lsb`)

`Textures/LightmapShadowBits.lsb` says which spots of the terrain lie in the baked shadow. One record per terrain patch until the end of the file, patch = column (x) + row (z) × patches per side:

| Field | Type | Meaning |
|---|---|---|
| width | `u32` | cells per row; 0: no more fields for this patch |
| height | `u32` | rows |
| extra runs | `u32` × height | runs of each row after its first |
| runs | `u16` each | bits 0–12: length, a row's sum to the width; bit 13: in the shadow |

Berlin, Kursk, El Alamein and Battle of Britain read to their last byte with every row summing to the width. The colour tiles are darker where the bit is set (mean brightness Berlin 22 against 54, El Alamein 75 against 161, Kursk 33 against 53, Stalingrad 43 against 61) and less so with the axes swapped.

How the original dims objects by it, read in the Mac client (`PatchTerrain::getIntensity`, `ObjectDrawer::objectsVisualUpdate`, `ObjectManager::getObjectIntensity`, `BStandardMesh::drawMesh`, `AnimatedMesh::realDraw`):

- Intensity = 255 in the sun or higher over the ground than `Terrain.ShadowSamplingCullY` (15 m), else the brightness (0.3 R + 0.59 G + 0.11 B) of the colour tile's 4 × 4 block at that point.
- What moves takes it where it stands, reaching a new value within `Terrain.ShadowBorderFadeTime` seconds (0.5). What does not: if below 100, five points towards the sun vote and the mean of the dark ones counts if they are the most; large objects are left out.
- Shade = (intensity + `Terrain.ShadowAmbient` (10)) / 255 per channel, at most 1, times the whole light of a mesh without a lightmap. Skinned meshes take `renderer.animatedMeshAmbientColor` for `globalAmbientColor` and have their sun term dimmed once more.
- Unverified in the viewer: large means a side over 5 m (the constructor's default for what looks like `shadowStaticObjectsCullBox`) and an object's radius is half its box's diagonal. Not used: `renderer.animatedMeshDiffuseFactor`, the random tint of trees.

Berlin, same place as an original capture: a tank stopper in the shadow is 32/29/30 against the original's 34/32/31 (63/58/56 before); a soldier's back 25/23/20 against 15/14/11 (52/47/37 before), another soldier in another street.

## In the scripts but never drawn

- Clouds: every level says `Sky.addCloud`, whose layer needs a geometry template named `Cloud`; none of the three mods creates one (the lines are commented out).
- The sun's flares: 18 levels describe `LensFlare TSun` with `ring3` to `ring5`, `sunflare7` and `sunflare9`; none of the three mods has those textures.

## Shadows of what moves

Drawn, not stored. Read in the Mac client (`fx::ShadowManager`), drawn by the viewer:

- Who: objects whose template says `ObjectTemplate.hasDynamicShadow 1` (planes, land vehicles, soldiers' bodies and weapons; no ship), within 50 m of the camera, 10 at most (`numberOfActiveShadows`).
- Each gets a 128 × 128 picture of its outline seen from the sun, projected on the terrain alone: roofs, bridges and decks take none. The sun is raised to at least 0.8 in y first, so evening shadows stay short.
- Black, opacity `Shadow.shadowColor` (0.3 to 0.6, one per level) × (1 − height over the ground / 10 m), fading over the last 5 m of distance.
- Unverified: that a `shadowColor` of one number is an opacity (its reader is not in the decompiled code; two levels write three numbers, the viewer takes the first), and no original capture shows a shadow close enough to compare. The viewer takes the 10 nearest, the original the first it finds, and leaves out the player's own in first person, parachutes and thrown weapons.

## Material map (`Materialmap.raw`)

`materialSize²` bytes, one `MaterialManager` id per cell (4 m on the maps checked), same row/column orientation as the heightmap: row = z, column = x (verified: on all 21 base maps none of the 791 spawn points and control points lies on material 7, while with the axes swapped up to all of them do). Every value on Wake, El Alamein and Berlin is a defined material: Wake is mostly 11 "Wet sand", El Alamein 10 "Dry sand" and 12 "Rock", Berlin 7 "Reserved (Outside map)".

**Material 7 is outside the world.** The original counts a point as outside the world when it is past the combat area (`game.setActiveCombatArea x z width height`, else the whole terrain) *or* its material-map cell is 7, even inside that rectangle; after 10 s outside in a row a player, or the vehicle it is in (once for each of its crew), loses 5 hit points a second, until back inside (`timeAllowedOutSideWorld`, `damageForBeingOutSideWorld`: `GameServer::init` and `gameStatusPlaying` in the Mac client; implemented). An empty vehicle there is destroyed ([weapons.md](weapons.md#damage)). The use of material 7 was first read from BF Vietnam's executable by RefractorForge ([references.md](../references.md)). Material 7 covers up to 99 % of a map (Berlin; Stalingrad 93 %, Tobruk 92 %): the void around the playable area. No BF1942 template sets either value, so these engine defaults apply.

Materials are defined in `bf1942/game/materialManagerdefine.con` (`MaterialManager.material <id>` then `materialFriction`, `materialElasticity`, `materialResistance`, `materialDamage`, `materialAttGroup`, `materialDefGroup`; 155 ids, 0–257); `materialManagerSettings.con` holds the attack × defence `damageMod` matrix. Collision faces use the same ids.
