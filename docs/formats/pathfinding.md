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

Bots plan on the infantry map at 2 m (a coarse cell is blocked when at least half of its 2 × 2 cells are; routes it cannot find on the 1 m map), A* with 8 neighbours and no corner cutting, then string pulling. 5-minute games on all 78 levels: stuck sidesteps 38,592 → 26,154, bot deaths 364 → 494 (more fights), flag captures about equal. Cities (Berlin, Stalingrad) were weak because bots start or end up in cells the map marks blocked: Berlin's Soviet base has spawn points inside blocked footprints, and 111 of 134 stuck events there happened in blocked cells. From a blocked cell, A* snapped to the nearest free cell and the bot walked into the wall between. Now the bot first heads for the nearest free cell it can see (a physics ray at eye height, within 15 m), then follows the path from there. 5-minute games: Berlin stuck 134 → 72, Stalingrad 204 → 91; all 78 levels in 2 minutes: 7,010 → 6,427, captures 51 → 54. A 1 m planning grid was tried: better on Gazala, Tobruk and Battleaxe, worse on both cities, not kept. Also tried and rejected (2026-11-14): opening blocked cells next to free ones where five vertical rays at 0.4–1.6 m hit nothing. With slopes up to ~40° it opened ~80,000 cells on open maps; limited to flat ground, ~1,000–6,000 per level. Either way Stalingrad (63 → 227–258) and Battleaxe (1,065 → 1,493–1,695 stuck) got worse and Berlin did not gain: the rays miss low rubble and thin fences that physics still blocks. Also rejected (2026-11-14): a bot stuck in a blocked cell walking back to its last free position and replanning from there. Captures unchanged over 78 levels (52 → 51) while stuck events doubled (6,437 → 13,627, counting the walks back): the new path led into the same trap.

Static collision uses the last (detailed) collision block (2026-11-13). Tried and rejected on 2026-11-10, when it tripled stuck counts on open maps (El Alamein 33 → 474). Re-measured on 2026-11-13, 5-minute games, first → last block: El Alamein 39 → 29, Gazala 631 → 451, Battleaxe 1,468 → 1,064, Stalingrad 360 → 204, Tobruk 201 → 244, Wake 141 → 153, Berlin 111 → 134. Over all 78 levels in 2 minutes: 9,810 → 7,010. The original stops movement with the last block too ([sm.md](sm.md#collision-block)).

Coarse rule (2026-11-28): with "more than half", a wall one 1 m cell thick fills only 2 of a coarse cell's 4 and vanished, so paths went through walls (Tobruk's spawn bunkers). The infantry map now uses "at least half" (a 1 m door in such a wall stays open); the vehicle maps keep "more than half"; a route the infantry grid cannot find was planned on a copy with "more than half" (replaced on 2026-12-20, below). Each part alone, 36 distinct levels, 5 minutes, seeds 1942, 1 and 2, means over the seeds:

| Variant | Captures (per seed) | Bot deaths | Stuck sidesteps |
|---|---|---|---|
| more than half everywhere | 47 (40, 45, 55) | 338 | 13,572 |
| at least half everywhere | 42 (41, 40, 46) | 405 | 7,067 |
| + vehicle maps more than half | 46 (46, 47, 45) | 426 | 7,577 |
| at least half + fallback copy | 44 (43, 45, 43) | 398 | 7,261 |
| both (kept) | 49 (45, 55, 46) | 418 | 7,654 |

Halving the stuck sidesteps is clear; the capture differences are within the spread between seeds. 10 minutes, stuck sidesteps per seed: Tobruk 5,053 / 4,854 / 4,933 → 1,595 / 1,489 / 1,285 (without the fallback 1,278 / 1,260 / 1,157); Omaha Beach 988 / 882 / 1,026 → 606 / 531 / 529 (without the fallback 1,286 / 685 / 994); Kharkov 284 / 74 / 713 → 159 / 265 / 348 (too noisy to tell). That the rule seals some of Omaha's spawn areas is inferred from empty paths, not checked. Earlier single-seed figures counted levels the three mods share three times and are dropped.

Fallback on the 1 m map (2026-12-20): a route the 2 m grid cannot find is planned on the level-0 map itself, not on the "more than half" copy. At 2 m, "at least half" seals 1 m doors and corridors, and "more than half" opens 2 m walls that straddle two coarse cells, so the fallback led straight through walls: Tobruk's bunker at about (1711, 556) has a 1 m door north and a 2 m east wall; its bots planned through the wall and pushed into it for the whole game. Instrumented 2-minute games on the five worst levels: 55 % of all stuck events were a soldier on foot with a path whose next step hit a static mesh, 16 % a soldier swimming against a ship's hull with no path (Wake, Omaha Beach, Midway: bots that walked off a destroyer or carrier deck), and the three levels without a map (Liberation of Caen, Invasion of the Philippines, Aberdeen) about 4 %. 36 distinct levels, 2 minutes, seeds 1942, 1 and 2: stuck sidesteps 2,361 / 2,342 / 2,512 → 1,625 / 1,717 / 1,743, kills 305 / 278 / 327 → 318 / 283 / 325, flag captures 35 / 35 / 36 → 38 / 39 / 37; bots stuck within 15 m from 60 s to the end of the game (seed 1942) 67 → 37 (Tobruk 10 → 0, Market Garden 6 → 0). All 78 levels, 2 minutes: stuck 6,310 → 4,224, kills 634 → 661, captures 79 → 86. Cost: Tobruk's 2,048-cell map peaks at 283 MB instead of 128 MB (the second grid and its search state); run time unchanged. Rejected the same day: a stuck bot that keeps its sidestep side and doubles its length (to 6 s) while it stays stuck; the count fell 23 %, but only because each event lasted longer: bots stuck to the end 67 → 72.

Over water (2026-12-20): a bot with no route whose ground lies below the water level (on a ship's deck, which the infantry map does not cover, or swimming) heads for the nearest cell, within 300 m, of the goal's connected area (on the 2 m grid, else on the 1 m map) and follows the path from there; before, it sidestepped off the deck and swam against the hull for the rest of the game. All 78 levels, 2 minutes: stuck sidesteps 4,224 → 3,398, kills 661 → 653, bot deaths 712 → 697, flag captures 86 → 89. 36 distinct levels, seeds 1 and 2: stuck 1,717 / 1,743 → 1,441 / 1,400, kills 283 / 325 → 283 / 321, captures 39 / 37 → 39 / 37. Wake 188 → 13, Omaha Beach 191 → 74 (the rest on land); Omaha's bots running for a flag 11–19 → 5–11 because the ones that swam at the fletcher now reach their strategic AI area on the beach and wait there. Unchanged: Midway, whose carriers lie over 300 m from any land (its deck bots still swim; they would need boats or aircraft), and Invasion of the Philippines, one of the 13 levels without a map (bots run straight). Not tried: manning ship guns or boarding boats first (bots already man up to 2 guns a ship within 10 m of the seat).

Hopelessly stuck vehicles (four stuck checks in a row): the whole crew gets out and no bot drives that vehicle for 5 minutes (before, only the driver did; it kept its team, so nobody drove it again, or bots boarded the same sunken one over and over). Bots within 8 m of where they got out 30 s later and still trying to move, 36 levels × 3 seeds: 116 → 51 (in water 69 → 20), out of 654 → 439 abandonments. The rest mostly fell off a bridge (Bocage, Baytown) or a river bank. Rejected: a terrain search for the nearest shore (51 → 50).

Drivers only head for flags their vehicle map connects to (same area as the vehicle); with enemy flags left but none reachable, the crew goes on foot and nobody drives that vehicle for 5 minutes. Before, a failed route meant driving straight at the flag, off cliffs (Eagles Nest, Telemark). 36 levels × 3 seeds, 5 minutes: half-second samples of a bot-driven vehicle dropping over 3 m 105 → 71, flag captures 47 → 47, bot deaths 584 → 561, stuck sidesteps 9,231 → 9,061.

Unreachable goals: the coarse grids number their connected free areas once, and A* between two areas fails at once. Before, a bot in a blocked cell ran a full failing search from every free cell it could see (Peenemunde: 58 routes, 2,378 failed searches in 40 s). Same output on 9 levels compared before and after; 60 s of Peenemunde 102 → 6 s of run time, worst AI step Mimoyecques 2,113 → 39 ms, Berlin 182 → 34 ms, Tobruk 203 → 137 ms. The search state is now kept between calls and reset only where a search touched it (before, every call allocated and filled two arrays of the whole grid, 32 MB on Tobruk's 2,048 cells): Tobruk, 300 s, all searches 5,286 → 482 ms, slowest 12 → 1.7 ms; the same games to the last number on Tobruk, Berlin and El Alamein.
