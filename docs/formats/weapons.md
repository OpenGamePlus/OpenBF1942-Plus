# Weapons and damage

Status: **damage formula checked against the retail tables' own comments and known behaviour; projectile flight unverified.** Implementation: `engine/damage.*`, `engine/physics.cpp` (projectiles, armour), `engine/mapview.cpp` (firing, hit points, wrecks).

## Weapons

`FireArms` (vehicle guns) and `HandFireArms` (soldier weapons) name a `Projectile` template:

| Property | Meaning | Examples |
|---|---|---|
| `projectileTemplate` | the projectile | `ShermanProjectile` |
| `velocity` | muzzle speed, m/s | Sherman 100, MG42 1000, M1 Garand 1000, Mustang guns 400 |
| `roundOfFire` | rounds per second | Sherman 0.35 (one shell every 2.9 s), M1 Garand 3.2, Thompson 10, MG42 15 |
| `magSize`, `numOfMag`, `reloadTime` | rounds per magazine, magazines (read as including the loaded one; unverified), reload seconds | M1 Garand 8, 4, 4.0 |
| `fireOnce` | one round per trigger pull | M1 Garand 1 |
| `ammoType` | which supply depots refill it | rifles 1 |

Projectile `radius` (29 projectiles, all explosive: grenades 15, bazooka 4, shells 10–20, bombs 20–30, depth charge 100): the explosion. We apply the projectile's `material2` damage to every soldier and vehicle within it, scaled linearly from full at the centre to 0 at the edge (unverified), and no longer add it to the direct hit. Shots with a radius whose `timeToLive` runs out explode where they are (grenade fuses).

Projectiles with `dieAfterColl 0` and `hasCollisionEffect 0` bounce instead of hitting and come to rest: grenades (3 s fuse), landmines (360 s) and explosive packs (240 s). Bombs also say `dieAfterColl 0` but `hasCollisionEffect 1`: they burst on contact. We use a restitution of 0.3 and keep 60 % of the sliding speed (guessed). Mines go off when any vehicle comes within `explodeNearEnemyDistance` (3 m) of it; friendly vehicles set them off too. The player's explosive packs go off with G; the original uses the alternate fire. `minDamage`, `distToStartLoseDamage`, `distToMinDamage` and `forceOnExplosion` are not read yet.

Kits: the player carries every kit weapon that fires (e.g. Allied assault: BAR 1918, Colt, knife, grenades), keys 1–9, each with its own magazines.

Supply depots (`SupplyDepot`, under placed objects such as `Ammobox`, `mediclocker`, the airfield ammo; 1,567 over the 78 levels): `radius`, `team` (0 both), `workOnSoldiers` / `workOnVehicles`, `addAmmoType <type> -1 <rate> 0` (Ammobox: type 1 at 15), `setHealth -1 <rate> 0` (medic locker 4.0). We read the rates as rounds and hit points per second (unverified). Soldiers in range of a `workOnSoldiers` depot get spare magazines and health, vehicles in range of a `workOnVehicles` one rounds for their seats' guns; bots out of spare magazines walk to the nearest depot of their team that stocks their ammunition and wait there until full.

Medic pack (`MedPack`, a `HandFireArms` with `magType 1`, "healing type"; `magSize 1800`, `numOfMag 1`, `roundOfFire 10`, no projectile): each round heals the first hurt teammate within the soldier's `healDistance` (10 m, 3D, CommonSoldierData.inc) by `healFactor` (0.25), else the medic itself by `selfHealFactor` (0.15) (Mac client `BFSoldier::useMedPack`, applied as negative damage; hit points per round inferred). A 30 hit-point soldier heals itself 10 → 24 in 10 s. With nobody hurt the pack is not used. Kits list it among their weapons; bots keep their first weapon with a projectile.

`Projectile`: `material` (hit), `material2` (explosion; the damage file calls it splash damage), `timeToLive CRD_NONE/<s>/…`, `damageType`.

The engine fires a vehicle's first `FireArms` with a projectile from that part's posed transform (turret and gun pitch included), along its local +z. Projectiles fly with full gravity and no drag (unverified).

Vehicle guns carry `magSize` / `numOfMag` like hand weapons (Sherman cannon 30 × 1, coaxial MG 400 × 1, B-17 bombs 8 × 10, Elco torpedoes 2 × 5; `magSize -1`: unlimited, ship and AA guns). Each seat keeps its own rounds; with more magazines it reloads on empty, with one it stays empty until a depot that `workOnVehicles` and stocks its `ammoType` puts rounds back at the depot's rate (airfield depots: guns 100, bombs 4; vehicle depots and repair pads: type 0 at 10–20). `autoReload`, the overheat values (`heatAddWhenFire`, `timeDelayOnOverheat`) and the depots' `addVehicleType` repairs are not read.

## Damage

`MaterialManager` commands, loaded from `bf1942/game/materialmanagersettings.con` (it runs `materialmanagerdefine.con` and `damage_system/*.con`; the engine runs it, assumed like `animationstates.con`):

- `material <n>` with `materialAttGroup`, `materialDefGroup`, `materialDamage`, `materialFriction`, … (158 materials).
- `attGroup <a>` / `defGroup <d>` / `damageMod <m>` (5,147 pairs). `setEffectTemplate <effect>` after a pair names the `EffectBundle` played where that attack meets that defence (4,977 lines in `game/`: ricochets, blood, explosions); used for impact sounds.

Damage of one hit = `materialDamage(m) × damageMod(attGroup(m), defGroup(target))` for the projectile's `material` and again for its `material2`, added.

The target material is the **armour face** hit: collision meshes carry a material per face, and vehicle parts with two collision blocks keep their armour materials in the second (that block is used for hits; unverified which block the original uses). A Sherman shell (236 + 206, `materialDamage` 10 each) against:

| Face | Material | Damage | Shots to kill (100 hp; Tiger 125) |
|---|---|---|---|
| Sherman rear | 50 | 100 | 1 |
| Sherman side | 51 | 50 | 2 |
| Sherman front | 52 | 40 | 3 |
| M10 | 53 | 25 | 4 |
| Tiger front | 54 | 10 | 13 |

Where no face is found the `PlayerControlObject`'s `material` is used. An M1 Garand bullet (220) does 37.5 to a soldier (material 40, 30 hit points) and nothing to tank armour.

At 0 `hitpoints` a vehicle is destroyed: it shows the last child of its `LodObject` when that is a wreck (`WillyWreck`), cannot be driven, and its driver is put out.

## Teams, kits and soldiers

A level's `Init.con` names each team's soldier (`game.setTeamSkin <team> <BFSoldier>`, El Alamein: 1 `GermanDesertSoldier`, 2 `BritishSoldier`) and five kits per team (`game.setKit <team> <0 scout | 1 assault | 2 anti-tank | 3 medic | 4 engineer> <Kit>`). A `Kit` adds `KitPart`s (helmet, packs) and `HandFireArms`; the first one with a projectile is taken as the primary (`GB_Assault`: `Bar1918`, then `Colt`, knife, grenades).

Soldier spawn points: a `SpawnPoint`'s `setGroup` matches a `ControlPoint` template's `spawnGroupId`; that control point's `team` (0 = nobody yet) owns it. A group no control point names takes its team from `spawnPointManager.group <g>` / `groupTeam <team>` (main bases, airfields; El Alamein's TDM and CTF start every flag neutral and spawn only there). Which wins when both name a group is unverified; the flag does here. A group with `onlyForHuman 1` takes only the player, one with `onlyForAI 1` only bots (Battle of Britain's single-player and conquest folders, Coral Sea, global groups 72 and 75). Spawn points may also sit inside other templates (`addTemplate`, placed by `setPosition` / `setRotation`): inside spawned objects that are not vehicles (Battle of Britain's Allied factory and airfields, `Bundle` children of a `PlayerControlObject`; Liberation of Caen and Essen's `ParatrooperSpawnObject`) they count as level spawn points; on ships they move with the ship. `setSpawnAsParaTroper 1` spawns the soldier with the parachute open (Market Garden; Caen's points 20–35 m up). shortcut: the spawn points stay when their object is destroyed (unread). The engine stands one enemy soldier on each spawn point of the other team (911 on the 78 levels; none on the Pacific maps, whose soldiers start on carriers).

Soldiers are hit through a body that follows their capsule. Body part by hit height (shortcut for `setSkeletonCollisionBone`): head above 1.45 m → material 40, chest above 0.85 m → 41, legs → 42. A BAR bullet does 14.4 to a chest: three hits kill (30 hit points). Dead soldiers play `Lb/Ub_DieChestStand` once and stay down.

## Conquest (implemented, rules unverified)

`engine/conquest.*`. Flags are the level's `ControlPoint` instances: `radius`, `team` (0 nobody), `timeToGetControl`, `timeToLoseControl`, `unableToChangeTeam` (main bases), `spawnGroupId`, `setControlPointName`. Tickets: `game.setNumberOfTickets <team> <n>`, `game.setTicketLostPerMin <team> <n>` (El Alamein: 100 each, 5 a minute).

Rules as read from those fields (the retail rules are not documented): soldiers of one team alone inside a flag's radius first neutralise an enemy flag (`timeToLoseControl`), then take a neutral one (`timeToGetControl`); the owner alone undoes progress; both teams present freeze it. Ticket bleed (the dedicated server's `gameStatusPlaying`): while the flags a team holds sum to an `areaValue` of 100 or more, the other team loses its `setTicketLostPerMin` × sum / 100 tickets a minute, one whole ticket at a time; under 100 its countdown starts over, and both teams can bleed at once (every retail control point sets `areaValue`: El Alamein's outposts 50, so two bleed; Wake's 20, so all five; bases 0). The two scale constants are unread data, taken as 60 s and 100; the faster bleed of a team with no spawn group and nobody alive is not implemented. Every death costs one ticket (the original: `ticketLosePerDeath`, conquest and co-op only); a team at 0 loses. Spawn points belong to the team holding their flag, so captured outposts move the front.

### Other game modes (TDM, CTF, co-op and objective mode implemented)

Read from the Linux dedicated server decompilation (`killPlayer`, `handleScore`, `gameStatusPlaying`, `ScoreManager`); `--mode` picks the mode, `--score-limit` stands for `game.serverScoreLimit`, `--time-limit` (minutes) for `game.serverGameTime`.

- `GamePlayMode` values: 1 CTF, 2 conquest, 3 TDM, 4 co-op, 5 objective mode. Each level runs `gametypes/<mode>.con`, which loads that mode's spawns, object spawns and control points; CTF also places the two flag bases (`sobase` / `gebase` style templates, `FlagPole` on clients). Co-op runs the level's `SinglePlayer` folder under the conquest rules (the server checks mode 2 or 4 together for tickets and the bleed); its scripts set their own tickets and bleed (Berlin: 10000 a minute for team 1). The server's `coopskill` and `coopcpu` settings (bot skill and share) are not read here; every spawn point gets a bot. 17 bf1942 levels have `gametypes/coop.con`.
- Tickets (deaths and the fewer-flags bleed) count only in conquest, co-op and objective mode. In CTF and TDM flags still change hands, as spawn points only. El Alamein's `gametypes/tdm.con` loads the CTF folder.
- Team score (`ScoreManager` defaults; no retail script changes them): kill +3 to the killer's team, death −1, team kill −3, capture +20, attack and defence +5, objective +5, objective team kill −15; `scoreManager.setKill` and siblings set them.
- TDM ends when a team's score reaches the score limit; CTF when a team's captures do (0, the retail default, means no limit). At the time limit (`game.serverGameTime`; the server compares it with the world time in seconds, the console value is taken as minutes, unverified) the higher team score wins in both (whether CTF's compared field is the score or the captures is unverified; score here). In conquest and co-op the team with the larger share of its starting tickets wins (40 of 50 loses to 90 of 100). Equal is a draw in every mode.
- Map rotation (`Setup::addLevel`, `setNextLevel`): the server keeps a list of {level, mode, mod} from `game.addLevel <level> <GPM_CQ|GPM_CTF|GPM_TDM|GPM_COOP|GPM_OBJECTIVEMODE> <mod>` (the install's `Settings/maplist.con`) and refuses a level without `gametypes/<mode>.con`. The game window's `--maplist <file>` reads those lines, starts at the entry naming the level given (else the first), and loads the next one 10 s after a round ends, wrapping; levels missing the mode are skipped. Rounds (`gameStatusEndGame`): after the end-of-round delay the server loads the next entry when under 2 rounds are left, else restarts the level and counts one down; -1 restarts for ever. `--rounds n` stands for `game.serverNumberOfRounds` (default 1; also without a map list); whether the count resets per level and whether teams swap sides are unread (ours: per level, no swap). The delay between rounds is unread (ours 10 s).
- CTF flags (`Flag::handleUpdate`, `FlagBase::handleUpdate`): a `FlagBase` instance (`team`, `flagTemplate`, `radius`, `setFlagLocation`) keeps its team's `Flag` (`radius`, `TimeToReSpawn`) at home. At home, the nearest enemy soldier on foot inside the base radius takes it; a soldier of the base's team on foot there with the enemy flag captures it, but only while his own flag is home (+20, the enemy flag goes home). A carrier who dies drops it where he was; a soldier of its team on foot within the flag radius sends it home (+5), else it goes home after `TimeToReSpawn` (10 s for most), and an enemy can take it again. Retail CTF exists on 10 bf1942 levels (those with `gametypes/ctf.con`).
- Objective mode (`Objective::handleUpdate`, the `evaluate` and `getCompletion` methods, `gameStatusPlaying`): 7 levels (Battle of Britain; Secret Weapons' Eagle's Nest, Essen, Hellendoorn, Kbely Airfield, Mimoyecques, Telemark). `ObjectSpawner` instances named by `setName` place `DestroyTargetObjective` (`setTargetName`: the object placed by the spawner instance of that name), `ANDCompositeObjective` (`addObjectiveSpawnerToComposite`) and `TimerObjective` (`timeLimit`; the server scales it by a setting, unread, taken as 1); each has `setObjectiveDelay`. One holds once its target is destroyed / all its children are done / its time has run, and is done `delay` seconds later. `objectiveManager.setRootObjectSpawner <team> <name>`: a team whose root is done wins (on all levels the attacker's root is the composite of the targets, the defender's a 900 s timer). Progress: destroy 1 − hp / max hp, composite the mean of its children, timer the share of its time; each team's tickets are its start × (1 − the enemy root's progress), no death tickets and no bleed. Targets take damage as vehicles do (`material2` splash by distance to their box, direct hits within 0.5 m; Essen's silos: 600 hp, an explosive pack 78, so 8 packs); destroyed, their LOD wreck shows. Shortcuts: the wreck's collision stays the intact one; armour effects (smoke) not shown; attackers on foot go for the nearest standing target and engineers drop packs within 4 m of it, defenders guard it from 20 m (our rule). 7 levels, 5 minutes: no errors; bots seldom reach the targets (they walk from spawns up to ~950 m away).
- Implemented: TDM, CTF, co-op, objective mode and the mode-dependent tickets; the HUD shows team scores (TDM) or captures (CTF) where tickets do not count (the original's HUD in them is unmeasured). Not yet: team-kill score (no friendly fire here); whether a carrier may ride a vehicle (ours may; bots carrying stay on foot).

## AI (implemented, placeholder)

Bots of both teams start on their team's spawn points (the player takes one place). Every 0.3 s a bot picks the nearest opponent (bot or player, on foot or in a vehicle) it can see within 120 m, checking the line of sight to the three nearest; with one it turns, waits 0.7 s and fires its kit weapon (the five classes in turn) at half the weapon's rate with ~2° of aim error. Otherwise it runs at 4 m/s for the flag it already chose (else the nearest its team does not hold), along a route on the level's infantry path-finding map ([pathfinding.md](pathfinding.md)) planned when the goal changes and again when stuck (at most every 5 s); still stuck, it sidesteps and jumps for 1.5 s. In TDM it runs for the nearest living enemy instead (to 15 m), replanning every 5 s; 16 TDM levels, 5 minutes: 36 → 75 bot deaths. In CTF a carrier runs to its base, every third bot goes for its own flag while that is away, the rest for the enemy flag; drivers head for the enemy base and get out 15 m from it. 10 CTF levels, 10 minutes: 4 flags taken, 2 captures (Kursk); on the large maps bots get within ~80 m and fall back. In a fight scouts lie down and the other classes crouch; they stand again to move. Bots whose kit has a hand grenade throw one at soldiers 12–35 m away, at most every 8 s, on the low arc that lands on the target. With no round and no magazine left for its primary weapon, a bot fires its kit's pistol (held and animated as the pistol) until a supply depot refills the primary. Engineers drop an explosive pack within 6 m of a vehicle with an enemy aboard (one every 5 s) and set it off once they are out of its blast radius (or after 20 s), and lay a landmine within 20 m of a flag their team holds, one every 30 s, at most a magazine's worth (4) lying at once; like the player's, the mines hit any vehicle. No damage from one's own team. Bots come back 10 s after dying, the player after 3 s, on a spawn point their team owns. No vehicles, no squads, no multi-storey routes; all numbers guessed.

Crews:
- **Boarding:** a bot with nothing to shoot boards a land vehicle within 10 m, checked every 3 s. It takes the driver's seat of an empty vehicle, or a free armed seat of one its team already crews.
- **Driving:** the driver heads for the nearest flag its team does not hold, along the level's tank path-finding map at 4 m cells, and stops 15 m short. It holds still while there is a target.
- **Stuck drivers:** a driver that is stuck (under 2 m in 3 s) backs up for 3 s. After four stuck checks in a row it gets out and does not board again for a minute.
- **Guns:** every armed seat turns its gun with the seat's mouse-look inputs, leading the shell's drop, and fires once within 3°.
- **Hits:** shots at the crew hit the vehicle, and a wreck kills its crew.
- **Landing craft:** troop boats (ships shorter than 16 m: LCVP, Higgins, Daihatsu) take passengers. The driver follows the landing-craft map (else the boat map; only 4 levels have either) to the flag. Everyone gets out once it is 40 m from the flag or aground.
- **Ship gunners:** larger ships (gunboats, destroyers, carriers, battleships) are never sailed. A bot within 10 m of a free armed seat (AA guns, cannons) mans it, at most 2 bots per ship (guessed, so most stay in the land fight). They see only 120 m, as every gunner, so main guns seldom fire. 78-level sweep: 1,020 → 1,067 boardings, the change on Midway, Iwo Jima and Omaha only.
- **Ship spawns:** a spawner with `teamOnVehicle 1` gives its team the spawn points inside the template it places (`FletcherSoldierSpawn`), and they move with the ship. The Allies on Omaha Beach, Wake and Iwo Jima now start on their ships, with 1,936 bots over the 78 levels instead of 1,689. Only Battle of Britain, Santo Croce and Essen still leave a team empty.
- **Pilots:** a bot with nothing to shoot walks to an empty aircraft within 80 m that no other bot has chosen and that has no vehicle in the 60 m ahead of its nose (it gives up after 30 s) and takes the pilot's seat. It runs up the runway or deck at full throttle, holding its heading with the rudder, and pulls up from 30 m/s. Once 30 m up, a bank-to-turn autopilot of our own (up to 45° of bank, more pull the steeper the bank, wings level while low or sinking) flies to the nearest flag its team does not hold, 100 m over the highest of the ground below and the ground 3 s ahead, and circles it. Pilots see 400 m. A target within 60° of the nose and 500 m away: the pilot points the nose at it (banking up to 70°) and fires the fixed guns within 6°, pulling out under 40 m. The pilot gets out when the aircraft stays within 2 m for 12 s or is not up after 40 s, and bots leave that aircraft alone for 5 minutes. Gunner seats of aircraft are boarded like a land vehicle's. Over 78 levels in 5 minutes the pilots dropped 25 bombs. Pilots with bombs left see 800 m; on a target on the ground they fly over it level, lining up tighter, and drop a bomb when its fall (no drag) lands it within 20 m. All numbers guessed; no landing.
- **Not done:** taxiing. Deck aircraft parked in a row behind another stay unused (Wake, Coral Sea); Wake's island SBDs face off their runway and the Kursk Stuka ground-loops on bumpy grass; both give up. Sailing ships larger than landing craft, `setAIEnterOnSpawn`.

Over 78 levels in 5 minutes there were 718 boardings and 15 vehicles destroyed. Flag captures rose from 57 to 78 and bot deaths fell from 368 to 173, since bots inside vehicles are nearly immune to rifles. With ship spawns and landing craft: 982 boardings, 101 captures, 285 bot deaths. With pilots (2026-11-27, against the build before them): 1,071 boardings instead of 978, and 384 bot deaths instead of 471, since pilots leave the ground fight and never crash (vehicles take no collision damage). Levels without aircraft give identical results.

El Alamein, simulated with `--sim` (before the `areaValue` bleed rule): outposts change hands from about 3 minutes in, flags go back and forth, and one team runs out of tickets after about 32 minutes. All 78 levels run a 2-minute game.

## Open questions

- Explosion radius (`material2` applies to the target hit only), effects (`e_*` templates), sounds.
- Magazines and reloading; projectile drag; `fireingForce`, `recoil*`.
- Secondary weapons and switching; held weapon drawing; soldiers spawning on vehicles (carriers); real skeleton hit boxes.
- AI: the level `ai/` strategies, vehicle use, cities (spawns inside buildings, narrow doorways); spawning on ships; spawn points of a destroyed object.
- Conquest: the real capture and ticket rules; `coopskill` / `coopcpu`; the server's faster bleed for a team left without spawn groups (`canTeamGetAnySpawnGroup`, read but not implemented).
