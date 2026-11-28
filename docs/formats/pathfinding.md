# AI path-finding maps

Status: **cell maps decoded and verified: all 460 `<name>level<k>map.raw` and `<type>info.raw` of the three mods parse to their end with the generic layout below (4 odd XPack2 boat maps excepted); level 0 lines up with the level's objects (El Alamein, Berlin). The 104 strategic `<type>.raw` have the expected size; their records are not decoded.** Reader: `tools/pathfinding.py` (`cells`, `parse`), `engine/nav.*` (level 0).

## Files

Per level in `<Map>/Pathfinding/`, one set per search map declared in `AIPathFinding.con` (`ai.addSearchMap <name> <waterHeight> <waterDepth> <maxSlope> <brush> <lowClip> <hiClip> <considerAITypes>`, parameters named in the file's own comment): `Infantry1`, `Tank0`, `Car4`, `Boat2`, `LandingCraft3` (names vary by level). 13 levels (e.g. Aberdeen, Coral Sea, Liberation of Caen, Invasion of the Philippines) ship no level-0 map.

| File | Contents |
|---|---|
| `<name>level<k>map.raw` | blocked map at 2^k world units a pixel (level 0: 1 m), 1 bit a pixel, in square cells (below) |
| `<type>info.raw` | cell map of 2 bits a pixel (79 at 2 m pixels, 22 at 8 m): per the received spec, the index of the connected region a pixel belongs to inside its 64 m strategic cell (unverified) |
| `<type>.raw` | i32 nX, nZ (world size / 64), then nX × nZ records of 16 bytes, z rows: the strategic map of 64 m cells (connectivity between regions; layout not decoded) |

## Cell map

Found by checking every file against a received spec of the original (`docs/references.md`); our level-0 reading was this layout with fixed values.

| Offset | Type | Meaning |
|---|---|---|
| 0 | i32 × 2 | log2 of cells along x, along z |
| 8 | i32 | log2 of a cell's side, world units |
| 12 | i32 | log2 of a pixel's side (the level k of `level<k>map`) |
| 16 | i32 | log2 of bits a pixel (0: 1 bit, 1: 2 bits) |
| 20 | i32 n | patterns in the table of uniform cells (2 in every file: 0, 0xFFFFFFFF) |
| 24 | u32 × n | the patterns |
| … | cells | 2^x × 2^z, row-major (z rows, x columns): an i32; ≥ 0 is that pattern repeated over the cell, −1 is followed by the cell's 2^(bits + 2·(cell − pixel) − 5) words (at least 1) |

Level 0 in these terms: 1 m pixels, 1 bit, cells of 2^5 or more. A stored cell is rows of pixels from the lowest z, each row from the lowest x, bit 0 of each word first; `1` blocked. Cell size = `worldSize` / pixels per side (1 m on every retail level). Blocked covers steep ground, buildings, rocks and water (Wake: 96 % for infantry, an island in a 2 km square). The odd XPack2 files: Hellendoorn `boat2level5map` has −1 cells a side (its 2 km cell is larger than the 1 km world), and three `boatinfo.raw` do not match their header.

## Use in the engine

Bots plan on the infantry map at 2 m (a coarse cell is blocked when at least half of its 2 × 2 cells are), A* with 8 neighbours and no corner cutting, then string pulling. 5-minute games on all 78 levels: stuck sidesteps 38,592 → 26,154, bot deaths 364 → 494 (more fights), flag captures about equal. Cities (Berlin, Stalingrad) were weak because bots start or end up in cells the map marks blocked: Berlin's Soviet base has spawn points inside blocked footprints, and 111 of 134 stuck events there happened in blocked cells. From a blocked cell, A* snapped to the nearest free cell and the bot walked into the wall between. Now the bot first heads for the nearest free cell it can see (a physics ray at eye height, within 15 m), then follows the path from there. 5-minute games: Berlin stuck 134 → 72, Stalingrad 204 → 91; all 78 levels in 2 minutes: 7,010 → 6,427, captures 51 → 54. A 1 m planning grid was tried: better on Gazala, Tobruk and Battleaxe, worse on both cities, not kept. Also tried and rejected (2026-11-14): opening blocked cells next to free ones where five vertical rays at 0.4–1.6 m hit nothing. With slopes up to ~40° it opened ~80,000 cells on open maps; limited to flat ground, ~1,000–6,000 per level. Either way Stalingrad (63 → 227–258) and Battleaxe (1,065 → 1,493–1,695 stuck) got worse and Berlin did not gain: the rays miss low rubble and thin fences that physics still blocks. Also rejected (2026-11-14): a bot stuck in a blocked cell walking back to its last free position and replanning from there. Captures unchanged over 78 levels (52 → 51) while stuck events doubled (6,437 → 13,627, counting the walks back): the new path led into the same trap.

Static collision uses the last (detailed) collision block (2026-11-13). Tried and rejected on 2026-11-10, when it tripled stuck counts on open maps (El Alamein 33 → 474). Re-measured on 2026-11-13, 5-minute games, first → last block: El Alamein 39 → 29, Gazala 631 → 451, Battleaxe 1,468 → 1,064, Stalingrad 360 → 204, Tobruk 201 → 244, Wake 141 → 153, Berlin 111 → 134. Over all 78 levels in 2 minutes: 9,810 → 7,010. The original stops movement with the last block too ([sm.md](sm.md#collision-block)).

Coarse rule (2026-11-28): with "more than half", a wall one 1 m cell thick fills only 2 of a coarse cell's 4 and vanished, so paths went through walls (Tobruk's spawn bunkers: bots pressed against a wall the map has but the coarse grid lost). "At least half" keeps it; a 1 m door in such a wall stays open. 78 levels, 5 minutes, with the strategic AI: stuck sidesteps 30,386 → 16,218, bot deaths 597 → 856, captures 92 → 93; Tobruk 2,610 → 676. Worse on Omaha Beach (≈ +50 %) and Kharkov (× 2): the rule closed narrow gaps, sealing some spawn areas (Omaha's bots planned no path at all), and on the 4 m vehicle maps it sent a bot's vehicle onto Kharkov's river bank, where the bot got out into a pit the infantry map blocks. Now the vehicle maps keep the majority rule, and a route the infantry grid cannot find is planned on a second copy with the majority rule. 78 levels, 5 minutes: captures 93 → 131, stuck sidesteps 16,218 → 17,182, wrecks 57 → 92; 10 minutes: Kharkov 565 → 159, Omaha Beach 1,286 → 606, Tobruk 1,249 → 1,595.
