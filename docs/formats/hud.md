# HUD and fonts

Status: **`.font` decoded and drawn (`font/bf1942.font` and its gray TGA, checked in a screenshot); `.dif` decoded and drawn by the menus (column meanings our reading); `lexiconAll.dat` decoded. The HUD's layout is measured on maintainer captures of the original client, element by element as noted below; of `menu/InGame`, which holds the original's layout, only the kit panel is drawn, on the [spawn screen](#spawn-screen-and-large-map).** Code: `engine/hud.*` (drawn by `Renderer::hud`), `.dif` in `engine/menu.*`.

## `.font` (text, CRLF)

`font/bf1942.font` and `font/copy of bf1942.font`.

```
Texture = font/BF1942.tga
TextureWidth = 128
TextureHeight = 128
BetweenWidth = 1
SpaceWidth = 1
Height = 11
AlphaTest = 0
AlphaBlend = 1
-------
<char> x0 y x1        one line per glyph
```

- `<char>` is the first byte of the line, Latin-1; it can be a space.
- Each glyph spans texels `x0..x1` (inclusive) by `Height` rows from `y`, so glyph width is `x1 − x0 + 1`. Neighbouring glyphs start at `x1 + 1`.
- Characters advance by width + `BetweenWidth`.
- `SpaceWidth = 1` is too narrow for a space. We use a third of `Height` (unverified).
- The texture is a TGA of type 3: 8-bit gray, read as alpha.

## `.dif` (decoded, used by the menus)

The `font/<language>/` folders hold `trebuchet ms8/11/14/18` and `standard6`, each in a plain and a ` - latin` variant, with a TGA per `.dif` (type 3, 8-bit gray: coverage). The `.dif` files are text, lines padded with tabs: a `header` line, a version (`2`), the face name, the texture width (256), a texture height, the line height (8 for `standard6`, 11 for `trebuchet ms8`, 19 for `trebuchet ms14`), then `glyphs <count>` and one tab-separated row per glyph: code, left bearing, width, right bearing, top above the baseline, then `x0 y0 x1 y1` in the texture (`x1`, `y1` exclusive). A character advances by left + width + right. Rows of three numbers follow (`65 84 -2`): kerning pairs, by their look (not used). The texture height in the header is not always the image's (`standard6.dif` says 256, its TGA is 72 rows), so the engine takes the TGA's. The engine loads the `.dif` files directly under `font/` (the English ones). Read from the files and checked by drawing the menus (`engine/menu.*`); the meaning of the columns is our reading.

## `lexiconAll.dat` (texts, loose in `Mods/<mod>/`)

uint32 record count, uint32 strings per record (9 in bf1942), then UTF-16LE zero-terminated strings: per record a key and one text per language. The first record is `LANGUAGE` with the language names: English, French, Italian, Spanish, German, Japanese, Korean, Chinese. bf1942 has 1,693 records, 1,655 distinct keys. The radio uses `RADIO_HEADING_<x>` for menu entries and `RADIO_<x>` for sent messages (`RADIO_HEADING_LOCAL_FIRE_IN_HOLE` = "FIRE IN THE HOLE!", `RADIO_LOCAL_FIRE_IN_HOLE` = "Fire in the hole!").

## Radio menu (`menu/RadioMenu`, a MemeFile)

Key layout from the Mac client decompilation (`Radio::handleRadioInput`; F1 as the first key is inferred). Closed, F1–F7 open a category; F8 shows / hides the category list. In a category, F1–F7 send:

| Category | Keys |
|---|---|
| F1 radio confirm | F1 roger, F2 negative |
| F2 request | F1 pickup, F2 reinforcement, F3 anti-tank, F4 naval, F5 air, F6 artillery ready, F7 APC |
| F3 spotted | F1 armor, F2 infantry, F3 unit, F4 ship, F5 submarine, F6 airplane, F7 scout |
| F4 game (conquest) | F1–F3 control points 1–3, F4 the closest, F5–F7 points 4–6: "defend" if the sender's team holds it, else "attack" (CTF: F4–F7 flag messages, not done) |
| F5 local confirm | F3 defending, F4 attacking, F5 roger, F6 negative |
| F6 local alarms | F1 wait, F2 fire, F3 hold fire, F4 fire in the hole, F5 medic (in a vehicle: need repairs), F6 take cover (aircraft: check your six), F7 bail out (ship: abandon ship) |
| F7 local tactics | F1 cover me, F2 hold position, F3 go for enemy flag, F4 fall back, F5 stick together (in a vehicle: get in), F6 follow me, F7 go |

The maintainer's captures of the original client show the same layout (each category opened once) and how it is drawn: a row of buttons at the top left, each a 64 × 32 texture from `menu/texture/radio/` holding the frame and icon (`icon_f1`–`icon_f8` for the categories, `icon_roger`, `icon_pickup`, `icon_controlpoint_1`–`7` and `_closest`, `icon_cancel`…), with the key ("F1") written on it and a label below (`RADIO_HEADING_<x>`; `RADIO_HEADING_ON_OFF` for F8). Closed: the eight categories in slots at x 31, 96, 160, 225, then 331, 396, 461, 526 (800 × 600 units), labels at y 30. Open: the category's button above its slot, its messages and F8 CANCEL in the row below (y 29), labels on two alternating lines (y 56, 67). Some buttons are drawn greyed; the rule is not known (we draw all lit). F8 shows or hides the closed row.

Each message has a number, which is what travels ([network.md](network.md)); by reading `handleRadioInput`, `translateRadioMessage` and `translateLocalMessage`:

| Numbers | Messages |
|---|---|
| 1, 2 | roger, negative |
| 8–14, 15–21 | F2 request and F3 spotted, F1 to F7 |
| 22–28 | the control points in order; F4, the closest, sends its number. Who hears it works out "attack" or "defend" from who holds the point |
| 29–32 | F5 local confirm, F3 to F6 |
| 36–42, 43–49 | F6 alarms and F7 tactics, F1 to F7 |
| 51–54 | in a vehicle: get in, check your six, abandon ship, need repairs |
| 55–59 | CTF: go for the enemy flag, protect the flag, get the flag back, protect the carrier; artillery support |

Numbers up to 28 and from 55 on are the team's radio, the others local. They reach the whole team; local ones **everyone** within 70 m, but only teammates read them, the enemy just hears the voice (`GameServer::radioMessage`, `Radio::outputLocalMessage`). The line is the sender's name and the text (the original puts the map square before it, ours does not). Seven messages may be sent, then none until 4 s have gone by without trying. That our order of control points is the original's is unverified. The AI only receives (`AIRadio`); bots send nothing.

## Use in the engine

A screen-space overlay drawn after the 3D scene:
- crosshair, as measured on maintainer captures at 1920 × 1080: opaque ticks in the profile's `game.setCrossHairColor` (255 255 0 there) 2 px thick, 24 × 18 px long, 10 / 7 px off the centre (10 and 4 units of the 800 × 600 layout, stretched per axis), and a 3 × 2 px centre dot. It opens with the weapon's deviation (running: 37 / 28 px), stretched the same way; our deviation-to-gap scale (deviation over the view's half height × 300 units) is unverified. (`Game.setCrossHairRadius 5`, `setCrossHairSize 5` in `menu.con`: meaning unread.)
- the mark of a hit on the crosshair: four strokes of 3 × 1 units round the centre, turned 0.8 rad into an X with its middle open, in the crosshair's colour, fading evenly over 1 s (`menu/InGame`, `CrossHair/HitIndicationTime`; time from the Mac client's `BFPlayer::update`; not compared with a capture);
- the [weapon bar](#weapon-bar) while a weapon is chosen;
- tickets per team with their flags, above the minimap (top right), 20 units high, not the original's 13 (the maintainer's choice);
- health bar and weapon, bottom left, with the soldier's figure right of the bar: the soldier template's `setSoldierStandingIcon` / `setSoldierCrouchIcon` / `setSoldierProneIcon` (`menu/texture/soldier/`) by posture, standing in a vehicle, 64 × 64 units at (89, 522.5) as on maintainer captures;
- the vehicle's hit points, bottom right;
- a 6-second feed of deaths and captures, top left, as measured on maintainer captures (1920 × 1080): a line every 13.3 units from y 105, text 9 units high at x 40, a white bar 1.25 units wide at x 5 along the lines. Ours is larger, by the maintainer's choice: text 14 units high, flags 24 × 15.75, a line 4 units higher than its text. The font grows by whole steps of its 11 pixels, so at 720 lines both the feed and the tickets had come out at 11, smaller than measured; they are 22 now. A kill reads `Killer [weapon] Victim` in the killer's team colour (axis 255 89 89, allies 102 153 255) after its national flag (16 × 10.5 units at x 10); the weapon is the hand weapon's template name or, fired from a vehicle (or a run-over), the vehicle's, looked up in the lexicon (`Panzershreck` → `Panzerschreck`, `WalterP38` → `Walther P38`). The other lines, from the original's code (Mac client `GameServer::handleScore`, `GamePlay::controlPointChange`; brackets and spaces from `BF1942.exe`) and lexicon: `Killer killed a teammate` (`TEAM_KILL`) and `Victim is no more` (`DEATH`), white; `[Control point] Axis captured the control point` (`AXIS_CAPTURED`, `ALLIES_CAPTURED`) in that team's colour. A flag that becomes nobody's and a destroyed vehicle have no line. Bots are named from the lists the level's `singleplayer/bots.con` runs (`game/common/<nation>names.con`: `game.addFirstNameOnTeam` / `addSecondNameOnTeam <team> <name>`, a random first and second name); the player from the profile (`Settings/Profile.con` `game.setProfile`, then `Profiles/<p>/GeneralOptions.con` `game.setPlayerName`). Only kills have a flag; our own notes are white;
- teammates' names, `[Name]`, over their heads (2 m up) in the font at its own size (9 px at 1920 × 1080, not stretched), allies blue (34, 56, 214) as on maintainer captures. Ours, by the maintainer's choice: 14 units high within 25 m and 9 beyond, in the feed's blue and red, and a name that would lie over a nearer one's is left out. It shows those in sight within 100 m (the original's range unread);
- in a tank (tracked vehicle, a seat with a gun), the turret dial at the bottom centre, as on a maintainer capture: `icon_tank_turn_back_64x64` (the disc, 50 units across centred at 425, 565), `icon_tank_turn_body_32x32` (the hull, fixed) and `icon_tank_turn_pipe_16x32` (the gun) turned about the turret by the gun's angle to the hull (which part turns is unverified: the capture has the gun ahead);
- dead, the respawn panel at the top centre in place of the radio bar, as on a maintainer capture: two boxes 256 units wide from x 305 (y 6.7, 21 high; y 32.2, 31 high), a black edge and an opaque grey (69) fill, "TIME TO SPAWN:" with the seconds to the respawn wave right-aligned, then whether a spawn point is chosen (lexicon `RESPAWN_SPAWN_POINT_SELECTED`, `_NOT_SELECTED`, `_LOST`; two lines when long), in pale (213, 220, 196) text. The captured letters are 8 units high and the seconds 12; ours 14 and 20, by the maintainer's choice, and the lower box grows with a second line. The game has textures for these boxes (`menu/texture/ingame/respawn/ingame_respawn_long_512x64`, `_small_256x64`); unused, as their grey frame does not match the black edge captured;
- VICTORY / DEFEAT.

Where the captures' letters came out at the font's own 11 pixels, ours are larger by the maintainer's choice (2027-01-02): rounds and magazines 15 units high, the radio bar's labels 14, or as large as the place between two lets the longest of the row, the second line of labels further down with them.

The pixel scale is height / 480, rounded. The weapon line shows rounds / spare magazines and RELOADING.

## HUD textures (`menu/texture/ingame/`)

- `healthbar_empty_<kit>_64x64` / `healthbar_full_<kit>_64x64` (`assault`, `at`, `engineer`, `medic`, `scout`): a segmented bar in columns 0–21, rows 2–61 (12 segments), and the kit's icon bottom right. We draw the empty one, then the full one's bar from the bottom up to the hit points. The kit is told by its template name (`GB_Assault`).
- Weapons name their magazine: `setAmmoBar` / `setAmmoBarFill "Ingame/Magbar_Pistol_full_32x64.tga"` and `setAmmoBarSize` (41 for the pistol: the magazine's height in texels from the bottom, matching the art). We fill `setAmmoBarSize × rounds / magSize` rows. `setAmomBarPosX/Y` and `setAmomBarTextPosX/Y` (sic; some files spell `Ammo`) place it in the panel; not read.
- Their placement is in `menu/InGame` (a MemeFile: `Soldier/SoldierHealthBarIcon`, `Ammo/SoldierAmmo/SoldierAmmoBar…`), readable with `tools/meme.py` ([meme.md](meme.md); the health icon reads (47, 525), as measured). Measured first on maintainer captures of the original client at 1920 × 1080 (El Alamein): the HUD is laid out for **800 × 600 and stretched on each axis** (× 2.4, × 1.8 there). In those units: health texture at (47.5, 525), 64 × 64; ammunition panel (`ammobar_soldier_panel_64x64`) at (691, 527), 64 × 64, rounds at its top right in a large font, spare magazines in its tab; the magazine at x = panel + `setAmomBarPosX`, its bottom at 600 + `setAmomBarPosY` (the BAR's 5 and −11 match the capture within 2 units); minimap 173 × 171 at (621, 32); above it three boxes from y 5.5 to 26: allies' flag and tickets (blue) at 621, an empty box at 691, axis (red) at 727; kill messages top left, under a row of radio buttons (F1–F8 with icons, see the radio section).

## Vehicle HUD

Each seat's `PlayerControlObject` names it: `setVehicleIcon "Vehicle/Icon_sherman.tga"` (a 128 × 128 picture, `menu/texture/vehicle/`), `setVehicleIconPos 54/103` (the seat's spot on it, texels; the gunner's seat of the same tank says 32/61), `setNumberOfWeaponIcons`, `setPrimaryAmmoIcon` / `setSecondaryAmmoIcon` (`menu/texture/ammo/icon_cannon`…, 64 × 64, art in the lower half) and `setPrimaryAmmoBar` / `setSecondaryAmmoBar` (`ABAmmoBarReloadBar`, `ABAmmoBarHeatBar`).

Measured on the captures (800 × 600 units): the soldier's health bar stays; the vehicle's green bar (`vehicle_healthbar_*_32x64`) at (174, 525.5); the picture at (199, 450), 128 × 128, with a blue dot at the icon position (matches within a unit); per weapon, primary from x 550 and secondary from 670: a small bar (reload: green and segmented; heat: dark) at y 547, the ammunition bar (`ammobar_*_32x64`) 19 to the right, then the panel (`ammobar_vehicle_panel_64x64`) with the icon 40 to the right, the count at its top left (we show the rounds and fill the bar by rounds / `magSize`: the primary from the seat's weapon, the secondary from its alternate one, a tank's coaxial gun or an aircraft's bombs). A single weapon icon goes in the right slot (guessed). The soldier's posture figure and the turret dial are listed above.

## Icon weapons, healing and depots

`setHudAmmoType` says what the ammunition panel shows: 0 `ATNone` nothing (knives), 1 `ATAmmoBar` the magazine, 2 `ATIcon`, 3 `ATIconAndStrengthBar` (grenades), 4 `ATIconAndReloadBar` (wrench), 5 `ATIconNoText`, 6 `ATIconAndHeatBar` (medic pack) (Mac client's reader of the type). From 2 on: `setAmmoIcon`, 64 × 32 at (694, 552); the rounds, but not for 4–6; the magazines with `setHasMag 1`; a bar at (736, 527) in its top 42 rows, `reloadtimebar_*` for 4 and `heatbar_*` for 3 and 6, filled by the rounds left (3: by the throw's strength). **Checked** against original captures with the wrench, the medic pack and explosives.

While the medic pack or the wrench heals, and a second after, a bar at (668, 527) shows its patient: `medicbar_*` or `vehicle_healthbar_*`, a vehicle's counted from its `criticalDamage` up (`Recover/ShowRecover` 1 and 2). In a depot's reach the right side shows what it gives: `icon_heal` (720, 302), `icon_repair` (720, 372) in a vehicle it repairs, `icon_reload` (720, 442) for ammunition one carries. Positions from `menu/InGame`.

## Weapon bar

A row of the kit's weapons along the bottom while one is chosen. Layout from `menu/InGame` (the `CullNode` on `Weapon/SelectingWeapon`), behaviour from the Mac client (`menu::Weapon`, `BFSoldier::enableItem`, `Setup::processPlayerInput`); checked by eye in our window, not against a capture.

- `ingame_weaponbar_512x64` at (210, 525), six cells of 64 units. Cell *n* shows the kit template's *n*th `addWeaponIcon` (`menu/texture/weapon/`), which goes by `itemIndex`; the chosen one's ground, 61 × 58 at (1, 3) in the cell, is lit in `Weapon/Color` (0.71, 0.82, 0.47, alpha 0.4), under the picture.
- A number key takes the weapon at once and shows the bar for 1.5 s. Another weapon coming to hand while it is open closes it.
- The wheel (`c_PINextItem` up, `c_PIPrevItem` down) opens it for 3 s, counted again from each turn, and moves the light round the kit's items; the weapon stays in hand. The trigger then takes the lit one, without a shot; left alone, nothing changes. In a bar a key opened, the wheel moves the light but the trigger fires.
- Sounds: `menu/menusound.ssc` patch 1 (`toggleItem`) for the wheel, 2 (`selectItem`) for a weapon taken.

On the spawn screen, and while dead, the wheel goes through the kits, as in the original.

## Minimap

Templates name their marker with `setMinimapIcon "Minimap/minimap_icon_tank_16x16.tga"` (read as `menu/texture/minimap/<name>`, `.dds` in `menu.rfa`) and its size with `setMinimapIconSize` (16 when absent; 32 and 64 for ships). Soldier templates set their national flag (`flag_us.tga`, `menu/texture/flag_us`). `menu/texture/minimap/` also holds `map_circle`, `map_dot`, class icons and `Objectives/Objective000`–`100` (capture progress, not drawn).

Every level ships its map, `bf1942/levels/<level>/textures/ingamemap.dds` (512 × 512, DXT1; **checked**: present in all 36 levels of the three mods, and on eight of them, with and without a combat area, the coast of the heightmap falls on the painted one; Mac client `BfMenu::setInGameMap`): north up, the combat area of `game.setActiveCombatArea` where the level sets one and else the whole world, with the water, the 8 × 8 grid and the red hatching outside the playing area painted in. We draw it as it is. Without one (a mod's level) the level's colour tiles are shrunk into a 512² texture (nearest texel, as the terrain shader samples them: tile `Tx<a>x<b>` covers x from a, z from b), what lies under the water level is tinted, and the grid and the hatching below are ours.

Drawn top right as measured above, north up, or turned with the player when the profile's `game.setStaticMinimap` is 0 (Mac client `MenuMapNode::update`; there the original turns it smoothly, ours at once), 2 × 200 m around the player (estimated from the grid lines in a capture; the original's zoom levels are not read), with the grid and the player's cell written bottom left at (627, 189), 10 units high: columns A–H along x, rows 1–8 from the north, of what the level's map covers (Omaha Beach captures: `D5` on the ships, `D4` in the draw, `E3` inland; El Alamein `G6`). Markers, as on the maintainer's captures: control points (the owner's flag, else a grey circle), vehicles with an icon turned to their heading (crew colour, empty ones grey), teammates on foot as `minimap_icon_soldier_16x16` arrows turned to their heading in the team colour, and the player as `minimap_icon_ring_32x32` (a dark disc with an arrow, 32 units) turned to the view, with the vehicle's icon over it when driving. Markers are square on screen, sized by the width scale (the ring measures ~77 px round at 1920 × 1080, the arrows ~19 px). Enemies are not shown. Ground outside the world (past `game.setActiveCombatArea` or on material 7, [terrain.md](terrain.md#material-map-materialmapraw)) is hatched red; without the level's own map we draw it as the original's looks: stripes rising to the right about 10 px apart at 1080 lines, in screen space (the minimap texture's alpha marks it; stripe colour and duty are estimated from a capture).

Under the minimap, a dark strip (621, 207.5; 173 × 10.5 units) holds one bar per control point in level order, 12 × 4.4 units, every 22.5 units from x 634, y 211: blue (107, 142, 206) for the allies, red (173, 44, 41) for the axis (measured); ours draws neutral ones grey (the captures had none).

## Spawn screen and large map

The large map is the minimap's own node grown (Mac client `MenuMapNode::update`): 512 × 512 at (280, 30) of the 800 × 600 layout, where the small one is 175 × 175 at (620, 30), sliding between both at 1 − e^(−9 t) (ours switches at once). The world shows through it: its picture's alpha is 0.8 × the small one's (`MenuMapNode::onPaint`; 0.64 with the retail profiles' `game.setMinimapTransparency 20`), on the spawn screen too. `c_PIMap` (M in the retail profiles) toggles it. On levels with `game.setActiveCombatArea` it covers that area, else the whole world. Its place on the map, the markers and the red hatching are the minimap's.

The kit panel, its flag and the buttons under the map are part of `menu/InGame`: the `TransformNode` around the `CullNode` whose data is `Kit/ShowKit` (0 hidden, else the player's side). The engine draws that subtree with the menu code ([meme.md](meme.md#drawing-the-menus-c-engine)) and sets its variables:

| Variable | Holds |
|---|---|
| `Kit/ShowKit` | side: 1 axis, 2 allies |
| `Kit/SelectedKit` | 0 scout, 1 assault, 2 anti-tank, 3 medic, 4 engineer; a click on a card sets it and calls `Kit/OnKitSelect` |
| `Kit/Icons/KitIcon<1-5>`, `Kit/Strings/KitName<1-5>`, `Kit/Strings/ActiveKitName<1-5>` | the kit template's `setKitIcon`, `setKitName`, `setKitActiveName <place> "<value>"` |
| `Kit/NrOfScout`, `Assault`, `AT`, `Medic`, `Engineer` | living team mates with that kit, the player left out |
| `Kit/IsAlive` | the buttons: CLOSE and DONE when dead, SUICIDE and RESUME when alive |
| `ChangeTeam/ShowChangeTeam` | the tabs to change sides: the original hides them in the campaign and in instant battle (Mac client `SpawnInterface::update`), so ours shows them on a server |
| `ChangeTeam/NewTeam` | the side of the tab clicked, before it calls `ChangeTeam/ChangeTeam`, which asks the server for it and clears the chosen spawn group |
| `ChangeTeam/AllowTeamChange`, `NrOfAllowedTeamChanges` | the changes made, and the files' limit of 1; ours does not count them, as where the original starts anew was not found (unverified) |
| `ChangeTeam/AxisTeamFlag`, `AlliedTeamFlag` | `icon_flag_*` of the side's soldier flag |

A click on the map takes the side's active spawn group nearest to it, within 0.15 of the map's width (`MenuMapNode::onButtonPress`). Groups are drawn as rings 16 units across, the chosen one twice (`onPaint`); unverified: which two pictures, ours are `map_circle` and `map_dot`. The choice stays for later lives until the group is lost. While the screen is open the original hides the soldier's and vehicle's displays and the radio bar.

`c_GIInGameMenu` (Enter) opens and closes it. Ours also opens it on death and at the start, where DONE is needed the first time and there is no wave to wait for; later the player comes back with the wave to whatever is chosen by then (all four unverified). Keys 1–5 choose the kit too (ours). Not done: changing sides, SUICIDE on a server.

## Scoreboard

Shown while `c_PIShowScoreBoard` or `c_GIShowScoreBoard` (Tab in the retail profiles) is held, from the spawn screen's SCORE BOARD button until DONE, and once the round is over. It is another subtree of `menu/InGame`, the `TransformNode` around the `CullNode` on `Scoreboard/SpawnScoreBoard`; the engine draws it over the HUD (`engine/spawnscreen.*`) and fills it as the Mac client's `Scoreboard::paintScoreboard`:

| Variable | Holds |
|---|---|
| `Scoreboard/AxisScoreboardList`, `AlliedScoreboardList` | the players: a 16 × 16 picture, then the name at 25, score 175, kills 210, deaths 245, ping 280 |
| `Scoreboard/<Axis\|Allied>PlayerTotal`, `ScoreTotal`, `KillsTotal`, `DeathsTotal`, `PingTotal` | the team's; ping is the mean |
| `<Axis\|Allied>TicketFlag` | `flag_ticket_*` |
| `Scoreboard/MapName`, `ServerName`, `ServerIp` | the box under the lists |
| `Scoreboard/FromSpawnScoreboard`, `GameStatusEndGame`, `GameStatusSinglePlayer` | DONE instead of LOCK; no buttons; no votes, buddies or admin buttons |

Players go by score, then kills, then fewer deaths, then time of joining (ours: place). The picture is `Debriefing/classes/class_<kit>_16x16` (`class_bot_…` for bots), `dead_16x16` or `bot_dead_16x16`, and after the round `ToolTip/<1–10>_16x16` for the ten best. Text is blue for the allies and red for the axis, darker when dead, paler for the player, whose row has a black ground at half strength.

Not done: LOCK (ours shows no button while Tab is held), votes, buddies, medals and the players' numbers. Rounds won count on a server, for as long as it stays on the level.
