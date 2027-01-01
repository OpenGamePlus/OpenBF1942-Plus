# SM static mesh format

Status: **verified** — `tools/sm.py` parses all 2,527 `.sm` files in bf1942, XPack1 and XPack2; every index is in range. Visually checked on a bunker and the Willys jeep. C++: `engine/sm.*` (render LODs, `.rs`, collision blocks; the physics takes the last block and reverses its winding for Jolt).

Little-endian. Strings are `u32 length` + bytes, no terminator.

## Layout

| Field | Notes |
|---|---|
| `u32 version` | 9 or 10 |
| `u32` | always 0 |
| `f32 bbox[6]` | min xyz, max xyz |
| `u8` | **v10 only**: 1 when the mesh has an object lightmap (its materials carry lightmap UVs, stride 40): true of all 344 such v10 meshes, 0 in the other 1,141 |
| `u32 ncol` | collision meshes: 0, 1 or 2 |
| `ncol × { u32 size, size bytes }` | collision blocks, see below |
| `u32 nlod` | LOD count; trailing LODs can be empty (`nmat = 0`) |
| per LOD | `u32 nmat`, then `nmat` material headers, then the data of each material in header order |

Material header:

| Field | Values seen |
|---|---|
| name | `<mesh>_MaterialN`, matches a `subshader` in the `.rs` file |
| `3 × u32` | always 0 |
| `u32 primitive` | Direct3D primitive type: 4 = triangle list, 5 = triangle strip (first-person and face meshes) |
| `u32 fvf` | `0x411` (stride 32) or `0x2411` (stride 40) |
| `u32 stride` | 32: pos, normal, uv · 40: pos, normal, uv, lightmap uv (all `f32`; lightmap use verified, see [terrain.md](terrain.md#object-lightmaps-mapobjectlightmaps)) |
| `u32 nverts`, `u32 nindices` | |
| `u32 alpha` | 0, 1, 2, 4, rarely 9, 12; meaning unknown |

Material data: `nverts × stride` bytes, then `nindices × u16`.

### Distance

`GeometryTemplate.setLodDistance <lod> <metres>`; the original takes the last LOD whose distance², times the view's and `renderer.globalLodPercent`'s factors, is under (distance² / a scale) − radius² (Mac client `BStandardMesh::getLod`; the factors are unread). Meshes smaller than `renderer.globalLodRadius` vanish 50 m (added in squares) past their last one.

Ours, on Android or with `--lod`, takes those factors as 1 and the radius from the mesh's box (the small ones: those with a radius under 1 m, `VideoDefault.con`'s `globalLodRadius`); otherwise LOD 0 always. The lightmap uv of every LOD but the first is 0 (all 6,990 materials that have one, bf1942), so the far ones are lit as what has no lightmap; how the original lights them is unread.

After the last LOD (verified on all 2,458 `.sm` of the three mods, every file read to its end; layout from a received spec, see references.md):

| Field | Notes |
|---|---|
| `u32 shadow` | 0 or 1 |
| shadow LODs | if `shadow` is 1: a LOD list as the render one (`u32 nlod`, materials); 184 meshes, one LOD each |
| `u32 size`, `size` bytes | portal block, starting with class id `0x99C3C2FC`; in every file, 54 bytes in 2,361 (contents not decoded; the 62-byte footer is `shadow` 0 plus this) |

## Collision block

Verified on all 1,718 `.sm` blocks and the 97 `.tm` blocks of the three mods (`tools/sm.py` `parse_collision`).

| Field | Notes |
|---|---|
| `u32 magic` | `0xEB97C2FA` (bytes `fa c2 97 eb`) |
| `u32 version` | 5 |
| `u32 nverts`, `nverts × 16 bytes` | `f32 x, y, z`, `u16 material`, 2 bytes padding (stale data) |
| `u32 nfaces`, `nfaces × 8 bytes` | `u16 a, b, c`, `u16 material`. Outward faces are wound clockwise (`(b − a) × (c − a)` points into the solid): the signed volume is negative for 77–99 of the 85–107 collision meshes placed in Battle_of_Britain, El_Alamein, Berlin and Market_Garden, positive for 0–4, the rest open shells. The physics reverses the order for Jolt |
| tree | spatial index over the faces, ends with an embedded `<mesh>.sgf` name; not decoded |

Materials are `MaterialManager` ids (92 distinct values in use). 473 base-game meshes have two blocks. In 220 of the 230 two-block meshes the bf1942 mod loads, the first is far coarser than the second (the `suburbhouse_*` AI meshes: 2 faces against about 550). The second is the one that stops soldiers and vehicles (RefractorForge's in-game test in BF1942 and BF Vietnam, [references.md](../references.md); not checked by us in the game), so static collision uses the last block. What the first is for is open.

## Coordinates

Direct3D convention, left-handed. The OBJ export negates z and reverses the winding.

## Shader file (`.rs`)

Text, next to the mesh (`standardMesh/x.sm` → `standardMesh/x.rs`):

```
subshader "<material name>" "StandardMesh/Default"
{
	lighting true;
	materialDiffuse 1 1 1;
	texture "texture/defgun_Stuff_s";
}
```

`texture` has no extension; the file is `.dds` or `.tga` in the VFS. Other keys seen: `lightingSpecular`, `materialSpecular`, `materialSpecularPower`, `envmap`, `twosided`, `transparent`, `textureFade`, `depthWrite`, `alphaTestRef`, `blendSrc`, `blendDest`.

How the original draws a material (`StandardMeshShaderBuilder::endShader`, `StandardMeshShader::beginPass`, Mac client); names in any case:

| Setting | Default | Use |
|---|---|---|
| `lighting` | true | false: the texture as it is, only dimmed in the [shadow](terrain.md#objects-in-the-shadow-lightmapshadowbitslsb) |
| `materialDiffuse` | 1 1 1 | times the sun's part of the light, not the ambient one |
| `lightingSpecular`, `materialSpecular`, `materialSpecularPower` | false, 1 1 1, 20 | a shine, `renderer.specularColor` × `materialSpecular` × (N · half vector)^power at each vertex, added after the texture, so no shadow dims it; none on meshes with a lightmap or a skin |
| `alphaTestRef` | 0 | texels whose alpha is not above it are left out; 0 where `transparent` |
| `transparent`, `blendSrc`, `blendDest`, `depthWrite` | false, source alpha, 1 − source alpha, true | blended over the solid parts |
| `envmap` | false | true (538 materials of the base game: planes, guns, glass): mirrors the level's surroundings where the texture's alpha is low, lit texture × alpha + mirror × (1 − alpha); not in the [shadow](terrain.md#objects-in-the-shadow-lightmapshadowbitslsb), nor on meshes with a lightmap |
| `textureFade` | false | true (71 buildings, always the black `texture/black_o`): a panel in a doorway or window, opacity = distance² / `GeometryTemplate.textureFadeMaxDist`² (200 m unless set; 70 to 100 where it is), at most 1: dark from afar, open from near |
| `twosided` | false | not used by the viewer, which draws both sides of everything |

The surroundings are a cube: the level's `ShaderManager.setTextureParam envmap` names a `.rcm`, a text of six lines, `PositiveX = <picture>` and so on. The cube is turned 180° about y: read in the code, and its brightest spot lies 178° to 180° from the sun in El Alamein, Gazala, Kursk and Omaha Beach. Coral Sea's names a folder that does not exist (`corall_sea`), so nothing mirrors there.

The tip of a tank stopper in Berlin shines as in an original capture taken from the same place. Unverified: that the shine needs N · L above 0, and that transparent parts come after the water.
