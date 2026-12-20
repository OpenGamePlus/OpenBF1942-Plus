# Vehicle templates (research for roadmap step 6)

Status: **structure surveyed; physical meaning of the parameters unverified.** Counts are `ObjectTemplate` types after loading the bf1942 mod (`tools/conscript.py`).

A vehicle is a tree of templates joined by `addTemplate` + `setPosition`/`setRotation` (see [conscript.md](conscript.md#object-placement)). Spawners place the root.

## Example: Willys jeep

```
Willy [PlayerControlObject]   mass 2500, drag 1.5, hitpoints 50, material 45
└ lodWilly [LodObject]        lodSelector WillyLodSelector
  ├ WillyComplex [Bundle]                     ← detail level 0
  │ ├ lodWillyCockpit [LodObject] → hull mesh (external / 1P)
  │ ├ WillyCamera [Camera], WillySeat [SeatObject], WillyEntry [EntryPoint] ×2
  │ ├ WillyPassengerPCO [PlayerControlObject] (passenger seat, camera, entries)
  │ ├ WillyEngine [Engine] @ 0/0.35/-0.25     torque 10.5, differential 7, 5 gears, gearUp 0.95, gearDown 0.4,
  │ │                                          input c_PIThrottle on roll, maxSpeed/acceleration 0/0/55000
  │ │ ├ WillyFrontWheelR/L [RotationalBundle] @ ±0.6/0.11/1.0   steer ±30° on c_PIYaw, speed/accel 200
  │ │ │ └ WillyFrontSpringR/L [Spring] @ 0/-0.599/0              wheel mesh, grip c_PGFRollGrip, strength 25, damping 5
  │ │ └ WillyBackSpringR/L [Spring] @ ±0.6/-0.472/-1.21          grip c_PGFEngineGrip, strength 25, damping 5
  │ └ WillySteeringDummy [AnimatedBundle] (hand IK) → WillySteering [RotationalBundle] ±60° roll on c_PIYaw
  ├ WillySimple [SimpleObject]                ← detail level 1 (Willy_Hull_L1)
  └ WillyWreck [SimpleObject]                 ← wreck
```

Reading of the tree (unverified): driven wheels hang under the `Engine`; front wheels steer through a `RotationalBundle`; each wheel is a `Spring` with stiffness, damping and a grip model (`c_PGFRollGrip` free-rolling, `c_PGFEngineGrip` driven).

## Physics-related types

| Type | Count | Typical properties |
|---|---|---|
| `PlayerControlObject` | 122 | `mass`, `drag`, `hitpoints`, `material`, vehicle category/type, exit location, HUD icons |
| `Engine` | 54 | `setEngineType` (`c_ETCar`, …), `setTorque`, `setDifferential`, `setNumberOfGears`, `setGearUp/Down`, input mapping (`setInputToRoll c_PIThrottle`), min/max rotation, speed, acceleration |
| `RotationalBundle` | 197 | rotating joints: wheels, turrets, guns, steering; `setMinRotation`/`setMaxRotation` (degrees, yaw/pitch/roll), `setMaxSpeed`, `setAcceleration`, `setInputToYaw/Pitch/Roll`, `setAutomaticReset` |
| `Spring` | 166 | wheels and track rollers: `geometry`, `grip`, `setStrength`, `setDamping` |
| `Wing` | 144 | aircraft surfaces: `setWingLift`, `setFlapLift`, `setPositionOffset`, `setPitchOffset`, regulator settings, input mapping |
| `LandingGear` | 39 | aircraft gear |
| `FloatingBundle` | 20 | boats |
| `SeatObject`, `EntryPoint`, `Camera` | 62 / 69 / 90 | crew positions, entry radius, camera limits |

Cockpits: 49 `LodObject`s have two children whose second one's geometry is `1P_…` (tanks' gunner sights, aircraft cockpits: `lodShermanCockpit` = `ShermanCockpitExternal` `Sherman_Canon2_M1` + `ShermanCockpitInternal` `1P_Sherman_Gunner_M1`). Their selectors are `DistCompareSelector` / `DistanceSelector` with 1–20 m: read as "the inside when the eye is in it" (unverified). Each seat's eye is the first `Camera` template below its `PlayerControlObject` (not inside another seat's): the Sherman's `ShermanCamera` sits in `ShermanGunBase` at −0.304 / 0 / 0.06, so it turns with the turret and pitches with the gun.

Our vehicle camera: first person by default, as the original (maintainer captures: the Sherman's sight frame with the barrel through it). The eye is the seat's `Camera` node; the cockpit inside within 3 m is drawn last over the scene (like the 1p arms), and of the vehicle itself only the seat's weapons (the barrel) — we have no back-face culling, so the outside would wall the eye in. Seats with no `Camera` look from just behind their weapon. V switches to the chase view: behind the hull; in a seat with an aimed weapon behind and above that weapon, along its horizontal direction, pitched with its elevation and tilted so the barrel's line crosses the screen centre 60 m out. Aircraft chase their hull.
| `LodObject` | 176 | detail levels as children, chosen by a `lodSelector`; the viewer draws the first child |

All physical parts carry `hasMobilePhysics`, `hasCollisionPhysics`, `hasResponsePhysics` flags. Collision shapes come from the meshes' collision blocks ([sm.md](sm.md#collision-block)); surface behaviour from `MaterialManager` ids ([terrain.md](terrain.md#material-map-materialmapraw)).

## Engine model (implemented, partly verified)

`engine/physics.cpp` reads a vehicle tree into wheels + hull ([ADR 0004](../architecture/adr/0004-jolt-physics.md)). Every interpretation below is a working assumption, except land top speed and tank power: those are checked against the original ([Measured](#measured-on-the-original), Omaha climb).

| Part | Reading |
|---|---|
| Root `PlayerControlObject` | `mass` in kg; `drag`: force = drag · mass · v² / 150 for boats and amphibians (placeholder). Cars and tanks: quadratic drag scaled so the top-gear push balances it at the gear-table top speed (below); their template `drag` is unused. The original's simple drag (`PhysicsNode::updatePositionalDragSimple`) is linear and divided by the mass, so it hardly slows a vehicle; the box-shaped advanced drag is unread |
| Hull | convex hull of the collision vertices of every mesh except running gear (bounding boxes only if no part has a collision block). Running gear = an `AnimatedBundle` / `RotationalBundle` / `Engine` with `Spring` children, and everything below it: tank track meshes reach the wheel bottoms and would scrape. Centre of mass lowered to wheel-centre height (arcade stability) |
| `Spring` | a ray-cast wheel at the spring's position; radius = half the wheel mesh height; `setStrength` / `setDamping` per unit of the mass each wheel carries (s⁻², s⁻¹), pushing along the ground normal. A Willys (25, 5) then rests with its wheels at the model position, at 0.8 Hz and damping ratio 0.5, which is why this reading was chosen. Springs with strength 0 (tank "dummy" rollers, grip `c_PGFEngineDummyGrip`) carry nothing |
| Under `Engine` | driven wheel; drive acceleration = torque · differential / 20 m/s² at top speed (placeholder), split over driven wheels. **Top speed (cars and tanks) = 3.5 × `setDifferential` / 0.94 m/s**, see [Measured](#measured-on-the-original). Gears: below top speed the push follows a constant power, up to first gear = (`setGearUp` / `setGearDown`)^(`setNumberOfGears` − 1) times (Sherman 0.95 / 0.45, 5 gears: 20×; Willys 32×); wheel grip caps it; from 90 % of top speed it fades to the top-gear push. Power: tanks 1.64 × (top-gear push × top speed), from a measured climb: a Sherman climbs the Omaha draw to the bunker in 17.2 s in the original (maintainer's stopwatch) and took 57.4 s with 1 ×; calibrated as 3.33 × while the Sherman's top speed was 7.7 m/s, and 1.64 × keeps its climb on 12–20° slopes within 5 % (probe, 2026-12-20). Cars 1 × (uncalibrated). Without gears a Sherman (0.8 m/s²) could not climb more than 3° under the world gravity of 14.73. `setMaxSpeed` 55000 not used |
| `RotationalBundle` with `setInputToYaw c_PIYaw` | steering: ± `setMaxRotation` yaw at `setMaxSpeed` °/s |
| `Engine` `c_ETTank` with `setInputToYaw c_PIYaw` | tracked: turns the hull on the spot at yaw `setMaxSpeed` × 8 °/s (placeholder; 4 for tanks, 1 for Priest and Sexton); side grip ignores the commanded turn |
| Grip | friction coefficient 1 for every wheel, sideways slip cancelled within the friction circle, applied at 80 % of the centre-of-mass height so cornering rarely rolls a vehicle; idle wheels brake and hold |

### Measured on the original

Method: the 2026-11-13 Berlin recording (three conquest rounds, the player on the Soviet side) read with `bfnet.py track`: the player's control object, its horizontal speed over 0.5 s of server ticks. Ids map to templates by `CreateObject`: 531 is template 2982 placed by the heavy-tank spawner at the Soviet T34's position (T34), 532 template 2949 (T34-85), 519 template 2827 at a light-tank spawner that places a T34-85 or a Panzer IV (same engine values, 4 × 4, 5 gears). Streets are short, so top speeds come from the best few seconds on flat ground (height constant to 0.1 m); 0.5 s averages lag about 0.25 s. Ours: full throttle from a standstill on flat ground, same averaging (scratch probe on `vehicle_def`, `add_vehicle`, `drive`).

| Object | Original | Ours before | Ours now |
|---|---|---|---|
| Soldier running | 6.13 m/s: a flat plateau over thousands of samples (3 lives; 99th percentile 6.14–6.20) | 5 m/s | 6.13 |
| T34 (3.5 × 3.5) top | 12.9 m/s (12.6–12.9 for 3 s, still rising 0.2 m/s a second) | 6.8 | 13.0 |
| T34-85 / Panzer IV (4 × 4) top | ≥ 13.9 m/s: three runs peaked at 13.6–13.9, each still accelerating when braked | 7.7 | 14.9 |
| T34, 0 → 5 / 0 → 10 m/s | 1.7 / 3.2 s (one clean start) | never reached 10 | 1.25 / 4.6 s |
| T34-85, 0 → 5 / 0 → 10 m/s | 1.3 / 2.5 s (one clean start; others 1.2–2.0 / 4.9–6.1 s in traffic) | never reached 10 | 0.9 / 3.05 s |

Where the top speed comes from (Mac client decompilation, facts only; `PhysicsEngine::getCurrentRatio`, `ResponsePhysics::addFriction`, `Engine::handleUpdate`, `EngineTemplate` constructor): a wheel with engine grip pulls its contact point towards (engine state) × `setDifferential` × 3.5 / G, where G is a gear table indexed by gear / `setNumberOfGears`: 3.5, 2.2, 1.5, 1.1, 0.94 at 20 / 40 / 60 / 80 / 100 % (linear between; no retail script changes it). Top gear is always 0.94, so top speed ∝ the differential only; `setTorque` (× a throttle curve 0.7 → 1.0 → 0.7) enters through the load feedback and sets the pull. The engine state follows throttle minus load (up to 1.2); gears shift up above `setGearUp` and down below `setGearDown` of it. The T34 settles at state ≈ 1 (12.9 against 13.0), so ours uses 1. Verified on two tanks; cars and half-tracks follow the same code but are unmeasured (Willys now 24 m/s, Hanomag 17.6; both reach 93–95 % of the formula because their wheels lose some grip at speed). Soldier speeds are the defaults of `BFSoldierTemplate::setForwardSpeed` / `setStrafeSpeed` / `setWalkSpeedFactor` (per pose); no script sets them and their values are static data the decompilation does not show, so only running is measured.

Open: acceleration. Ours starts faster (the original's engine state builds up over about a second) and is slower from 5 to 10 m/s (constant power; the original pulls ~4–5 m/s² there, gear by gear). Raising the power to match would break the measured Omaha climb, so the original's per-gear pull needs reading first. Crouch, prone, strafe and walk speeds are not identifiable in the recording (a second speed cluster near 4.0 m/s is unexplained; the client's action values are not decoded); bots drove the vehicles too little for their own speeds.

All 122 / 142 / 172 `PlayerControlObject`s of bf1942 / XPack1 / XPack2 build and simulate without error, except passenger seats and `Destroyable_Bridge`, which have no geometry of their own. On flat ground every `setVehicleCategory VCLand` vehicle with wheels (7 cars, 13 tracked; Sherman and others declare their category elsewhere and were checked separately) settles upright and drives; the M3A1 half-track and the Sexton still touch the ground with their hull and accelerate at about two thirds of the others.

Under the terrain (our rule): the terrain collision is a one-sided height field, so a vehicle pushed under it (a parked light tank shoving a Kübelwagen at Gazala) fell forever. BF1942 terrain has no holes, so a vehicle whose centre of mass is 1 m under the terrain is lifted until its bounds rest 0.2 m above it, with no downward speed. 36 levels, 5 minutes: bot-driven vehicles under the ground 139 → 0 half-second samples.

## Gravity

The world gravity is **14.73 m/s²** (about 1.5 g): the default of the server's `BasicPhysicsSystem` in the Linux decompilation; no retail script sets it. Soldiers, vehicles, projectiles and (inferred) particles fall at it; wing and float lift scale by g / 9.82, so lift values in the templates hold a 9.82 world. Until 2026-11-28 we used 9.81.

## Aircraft (implemented, unverified)

An aircraft is a `PlayerControlObject` whose `Engine` is `c_ETPlane`, plus `Wing` children: main wings with `setRegulateToLift`, ailerons (`setInputToPitch c_PIRoll`), elevators (`c_PIPitch`), a rudder and a fuselage side wing (both rolled −90°, so their normal is sideways). Example values (Mustang): main wings `setFlapLift 3`, `setRegulateToLift 4.91`, `setPositionOffset` = minus their position; ailerons `setWingLift 2.5`, `setFlapLift 2`, ±30° at 120 °/s.

| Part | Reading |
|---|---|
| `Wing` | force along the wing normal at position + `setPositionOffset` (vehicle axes; for main wings this is the model origin). Per wing, as acceleration × mass: −0.01 · `setWingLift` · v_n · \|v\| (angle-of-attack lift and damping, capped so it cannot overshoot in one step) − 0.001 · `setFlapLift` · deflection · v_f² (control), both × g / 9.82 (the Mac client's `PhysicsWing::updatePhysics` scales lift by the world gravity over 9.82). Constants are placeholders |
| Normal | wing local y with its forward part removed: sweep + dihedral tilt it ~0.5° back, which as built-in incidence made a hands-off Mustang loop slowly |
| Deflection | input × sign of `setAcceleration` (pitch component), moving at `setMaxSpeed` / range. A positive pitch rotation raises the trailing edge (Direct3D convention), so it pushes down. Result: `c_PIRoll` +1 rolls right, `c_PIYaw` +1 turns right (as cars), `c_PIPitch` +1 lowers the nose (stick forward) |
| `setRegulateToLift` | every retail regulated wing (27) says 4.91 (= 9.82 / 2; the world gravity is 14.73, see below). Read per wing, the Il-2 (one such wing) would get 0.5 g and the SBD (three) 1.5 g, so the regulated wings are taken to hold 1 g together, scaled by (v_f / 30 m/s)² below 30 m/s: aircraft fly level hands-off and climb by pointing the nose |
| `Engine` `c_ETPlane` | thrust along the body axis at the centre of mass: Σ `setTorque` / 4 m/s². Fighters have 15 × 5 (torque × differential), twins 2 × ~7.5 × ~2.1, the B-17 4 × 2.6 × 1.9: summed torque matches the fighters' (B-17 lower), the product does not. Wheels are not driven |
| Centre of mass | at the model origin, where the main wings' lift acts |
| `LandingGear` | its springs are wheels as on cars; no retraction |

Check against retail data: parked fighters are placed with pitch −11° to −14° (nose up); the Mustang rests at 14.4° on its springs alone.

Take-off sweep on flat ground (full throttle, pull up from 32 m/s): all single-engine aircraft, the Mosquito, Bf 110, B-17, Ho 229 and AW52 take off and climb. The C-47 has no regulated wing and does not lift off; the XPack2 jet and rocket aircraft (Goblin `setTorque` 100, Natter 500) are far too fast under this reading; the Wasserfall and the jetpack are not aircraft in this sense.

## Boats (implemented, unverified)

A boat has `FloatingBundle` children (4 on the LCVP, 6 on the Elco, 8 on destroyers and carriers), water rudders (vertical `Wing`s on `c_PIYaw`, one at each end with opposite `setAcceleration`), and a `c_ETShip` engine. Amphibians (LVT-4, Schwimmwagen, Elco beaching wheels) also carry wheels and a car or tank engine.

| Part | Reading |
|---|---|
| `FloatingBundle` | a buoyant column from its position down `setHullHeight`; lifts `setFloatMaxLift` × g / 9.82 × mass × the fraction of the column under `waterLevel` (Mac client `PhysicsFloatingBundle::updatePhysics`: the LCVP still rests 1.44 m deep, as retail spawns it), straight up, and damps vertical motion. `setFloatMinLift`, `setSinkingSpeedMod`, `setDragModifier` unused |
| Water drag | sideways slip of the hull damped at the centre of mass (a keel, 2 /s × wet fraction); damping at each float would also brake rotation and pin long hulls (a Fletcher turned 0.08 °/s). Forward drag is the template's `drag` |
| `Engine` `c_ETShip` | propeller: Σ `setTorque` / 4 m/s² while any float is wet; half power astern. Torque × differential would make the Elco PT boat as slow as an LCVP; torque alone ranks them Elco 38, Type 38 27, LCVP 20 m/s, destroyers and carriers ~5 m/s |
| Rudders | the aircraft wing model unchanged (flap lift × speed²) |

Check against retail data: with the float reading every boat rests where the levels place it (origin − `waterLevel`):

| Boat | Simulated rest | Retail spawn heights |
|---|---|---|
| LCVP | −1.44 | −1.44 |
| Hatsuzuki | −5.62 | −5.64, −5.60, −5.45 |
| Prince of Wales | −7.42 | −7.35, −7.26 |
| Fletcher | 0.26 | 0.33 … 0.47 |
| Shokaku | 0.33 | 0.33 |
| Sub 7C | −0.94 | −0.83, −1.08 |
| Elco / Type 38 | −1.82 | −1.45 … −2.78 |

Yamato (−2.54) and Gato (−2.62) share spawners with other ships, so their retail heights are ambiguous.

Sweep in 30 m of water: every `VCSea` vehicle with floats and both amphibians float upright without drift, reach their top speed and turn on the rudder: boats 12–20 °/s, submarines 2–3 °/s, destroyers 0.7–1.4 °/s, carriers and battleships 0.2–0.3 °/s.

## Moving parts (drawing)

`build_object` takes a joint function: an extra local transform per template node, keyed by lower-case template name and visit index of that name in pre-order (the physics walker counts the same way; all 2,783 joints of the three mods are found). Applied after `setPosition` / `setRotation`, so children follow.

| Part | Motion |
|---|---|
| `RotationalBundle` | per axis (yaw / pitch / roll = `setInputToYaw/Pitch/Roll`): absolute inputs (`c_PIYaw`, `c_PIPitch`, `c_PIRoll`, `c_PIThrottle`) drive towards `setMinRotation` / `setMaxRotation` at `setMaxSpeed` °/s, back to 0 with `setAutomaticReset`; `c_PIMouseLookX/Y` turn at `setMaxSpeed` and stop at the limits if any (turret yaw has none). Direction: sign of `setAcceleration`. Steering hubs, steering wheels, turrets, guns, the LCVP ramp |
| `Spring` | rolls with the ground speed (dummy rollers with the hull's) and sits where its spring is compressed |
| `Wing` | pitched by its deflection × range |
| Meshes directly under a `c_ETPlane` engine | propeller spin, 300 + 1,500 × throttle °/s (guessed) |

Not moved: `Engine` rotation (a car's wheels hang under it), `AnimatedBundle` (tracks, hand IK), `LandingGear` retraction, ships' `FloatingBundle` pitch input.

## Soldiers on foot (implemented, unverified)

`--play 1|2` plays a team (soldier and kit from the level, see [weapons.md](weapons.md#teams-kits-and-soldiers)). `BFSoldier` templates (e.g. `USSoldier`: `mass 100`, `speedmod 0.5`, `setAnimationState 0 Lb_Stand`) carry no walking speeds. The engine uses a 1.8 × 0.3 m capsule (Jolt `CharacterVirtual`): runs at 6.13 m/s (players and bots; measured, [above](#measured-on-the-original)), walks at 2.5 m/s, jumps at 4.5 m/s, climbs 0.4 m steps and 50° slopes, and swims with the feet 1.4 m under the surface; all but the run guessed. The lower-body state follows the movement (`Lb_Stand`, `Lb_RunForward/Backward`, `Lb_StrafeLeft/Right`).

Postures (left ctrl held crouches, Z toggles prone):
- The capsule shrinks to 1.2 m crouching and 0.7 m prone. It stays upright when prone, not lying along the body.
- Speed drops to half crouching and a quarter prone. Jumping only works standing; all of these are guessed.
- Standing up fails under anything lower than a standing soldier.
- Animations: `Lb_Crouch*` / `Ub_Crouch` and `Lb_Lie*` / `Ub_Lie` (from `animationStatesCrouching.con` and `animationStatesLie.con`). The transitions (`Lb_StandToCrouch`, …) are not played.
- Hits on a crouching or prone player are mapped to head, chest or limbs as if standing.

Ladders:
- Ladders are `SimpleObject`s with `addToCollisionGroup c_CGLadders` (17 templates in bf1942; placed: Aberdeen 8, Bocage 7, Wake 5, Kharkov 4, Omaha Beach 1, Battle of Britain 14, Berlin none). Each placed one becomes a climbable box: the world bounds of its collision mesh.
- Within 0.6 m of the box, feet from 0.5 m below its foot to its top: walking towards it climbs at 2.5 m/s, held at the ladder until the last metre so it steps off on top; walking away while off the ground climbs down; no input holds on. Speeds and reach are guesses (the original's ladder rules are unread); tested on a synthetic ladder. Bots climb when they walk into one (one extra stuck sidestep on Aberdeen in the 78-level sweep, all else unchanged).

Parachute and falls:
- `setParachuteDrag 24` is used as a quadratic drag over `mass 100`, so the soldier sinks at about 7.6 m/s (√(g/k) = 7.8 with g 14.73, less the explicit step). `setParachuteSpeed 30` is not read.
- Space while falling opens it, and it closes on landing. The `Parachute` model is drawn above the soldier while it is open, with its origin (the harness) 1.3 m up at the shoulders, fitted by eye on a screenshot.
- Landing faster than 10 m/s costs hit points, all of them at 20 m/s; both values are guessed.
- Bots take no fall damage.

Getting in: the nearest vehicle within 5 m + half its length (not yet the `EntryPoint` radius). Getting out: at the vehicle's `setSoldierExitLocation` (Willys: −1.5/0/−0.8, left rear).

Crews (seats):
- **Seats:** the vehicle's own `PlayerControlObject` is seat 1, the driver. Each `PlayerControlObject` nested in it is another seat: the Sherman's Browning gunner, the Hanomag's MG42 and four passengers, the LCVP's gunner and four passengers, the B-17's two gunners.
- **What a seat has:** its first `FireArms` is that seat's weapon. Its `RotationalBundle`s answer only to that seat's mouse look. Its `SeatObject` places the seat, and its `setSoldierExitLocation` says where you get out.
- **Getting in:** you take the driver's seat if it is free, otherwise the first free one. Number keys 1–8 move you to a free seat (the original binds `c_PIMenuSelect1-9` in vehicles; F1–F8 are `c_PIRadio1-8`).
- **Driving:** only seat 1 drives.
- **Alternate trigger:** a seat's first `FireArms` with `setInputFire c_PIAltFire` is its second weapon: bomb racks (`velocity 0`), tanks' coaxial machine guns. The right mouse button or keypad 0 fires it, as `c_PIAltFire` in the original's `settings/default/controls/air.con`. Bombs fall from the rack part, or from 1.5 m under the hull if the rack has no geometry.
- **Carried velocity:** every shot fired from a vehicle adds the vehicle's velocity (unverified; bombs need it, since their velocity is 0).
- **Seated soldiers:** a seat with `seatFlags c_SeatShowFullBodySoldier` shows a sitting soldier. `…HalfBody…` or `…StandingSoldier` show one standing. A seat without a show flag, such as a tank driver inside, shows nobody.
- **Seat animations:** the seat's own `seatAnimationLowerBody` / `UpperBody` (`Lb_PassengerInWilly`), else `Lb_SitInVehicle` or `Lb_StandInVehicle` with `Ub_SitInVehicle` (`animationStatesVehicle.con`, whose `c_AsmHideWeapon` hides the hand weapon).
- **Placement:** the `SeatObject` marks the pelvis. The model goes 0.83 m below it sitting and 1.0 m standing (measured on the poses). Checked on a Willys: driver and passenger seated, facing forward. Half-body seats are drawn whole.

## Collision damage (implemented, partly verified)

Read from the Mac client decompilation (`GameServer::handleCollisionLandOrWater`, `Armor` and `MaterialManager` constructors); facts derived, no code taken. A vehicle hitting the ground, a static object or the water loses

`damage(ground material, vehicle material) × speed² × |cos|^k × speedMod`

- `damage` is the projectile table (`materialDamage` × `damageMod`, [weapons.md](weapons.md)), the ground the attacker. `speed` is the impact speed and `cos` the cosine between the velocity and the contact normal.
- `k` = 2 for water (material 1), 3 otherwise, where under 1 hit point does nothing.
- `speedMod` is `ObjectTemplate.speedMod` (the `Armor` default 0.05, from the constructor; e.g. M10 0.75, Elco 0.7, Gato 0.05).
- Soldiers take it only above 8 m/s, with their own terms (kit damping, height); not implemented. Object against object (`handleCollisionObjectVsObject`) adds the masses; not implemented.
- `MaterialManager.speedDamageMod` defaults to 0.1 and never appears in the formula above.

Ours (shortcuts): Jolt reports the hull's contacts as they begin; wheels are rays and never count, and none count while a wheel touches the ground (our hulls scrape the terrain where the original's ride clear). Static meshes carry their face materials; the terrain uses its material map. The `Armor` flag that allows water impacts is unidentified, so only aircraft take water impacts, including terrain painted with material 1 (the table's water against light armour, about 800, would wreck a Willys in the shallows). A crashing Bf109 at 73 m/s and cos 0.68 takes ~1,000; a Sherman dropping 3 m takes ~18.

## Parked vehicles

With `--play` or `--drive` every `ObjectSpawner` placement that can move (wheels, wings or floats) becomes a physics vehicle at its retail position, team as in the viewer. So does every stationary gun: a `PlayerControlObject` tree with no wheels, wings or floats but an armed seat (MG nests, `AA_Allies`, `Flak38`, `Pak40`, `DefGun`, the static `FletcherStatic` destroyer; 1018 of the 2587 spawner placements on the 78 levels). Its body is static, so it stays where the level puts it, while its turret joints turn with the seat's look input; the player mans it like any seat (first-person sight, HUD panels). Bots do not board stationary guns (shortcut: in a sweep they boarded 450, scored one kill and ran for flags less); the original AI's use of them is unread. `build_object` does not follow spawners inside a vehicle (a destroyer's landing craft are vehicles of their own).

| Fix | Why |
|---|---|
| Lift until no hull point or wheel bottom is under the terrain | some retail spawns (M3A1, T95, Sexton, Willys) sit slightly under our terrain and fell through it |
| One convex hull per collision part, parts over 20 m as 8 m columns (triangles sampled every metre, 1 m overlap) | a carrier's deck, island and mast are one mesh; its single hull covered the deck and threw parked aircraft off |
| Aircraft brake gently above 0.5 m/s | the hard idle brake nosed tail-draggers over |

Settling sweep, all 78 levels, 1,546 parked vehicles, 5 s: none tipped; 103 only settled vertically (boats to their waterline, aircraft riding their carrier); 16 moved more than 2 m sideways (Aichi Vals ~5 m, Natters on their ramps, Elcos at a pier); 20 fell more than 10 m: LCVPs placed on transports' davits drop into the sea, and two Salerno Willys (unexplained).

## Open questions


## Open questions

- How `setTorque` sets the pull (load feedback, throttle curve) and the gear shifts in time; the advanced drag; the 55000 engine speed.
- `c_PGFRollGrip` vs `c_PGFEngineGrip`, combined with `materialFriction`.
- Wings: `setPitchOffset`, `setWingToRegulatorRatio`, `rememberExcessInput`, `setNoPropellerEffectAtSpeed`, `inertiaModifier`; jets and rockets; landing gear retraction.
- Boats: big ships turn very slowly (0.2–1.4 °/s; the original is unmeasured; inertia from the full hull?); submarine diving (`FloatingBundle` with `setInputToPitch`); the unused float settings.
- Track and wheel animation, turret and gun rotation (`RotationalBundle` on mouse input).
