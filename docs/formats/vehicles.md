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
| `LodObject` | 176 | detail levels as children, chosen by a `lodSelector`; the viewer draws the first child |

Cockpits: 49 `LodObject`s have two children whose second one's geometry is `1P_…` (tanks' gunner sights, aircraft cockpits: `lodShermanCockpit` = `ShermanCockpitExternal` `Sherman_Canon2_M1` + `ShermanCockpitInternal` `1P_Sherman_Gunner_M1`). Their selectors are `DistCompareSelector` / `DistanceSelector` with 1–20 m: the inside view turns the inside on only for the first such `LodObject` of the player's own seat, not entering other seats' (Mac client `Camera::setViewMode`, `findFirstChildOfCID`). Two insides stand otherwise, both `1p_shipgun_m1`: the Defgun's is a plain `SimpleObject` under `DefgunGunBase`, and `lodShipCockpit2` (the Yamato's medium guns) has it first and an empty object second. A `1P_…` first child beside a `…Low…` or external one is only its finer version (steering wheels, throttles). Each seat's eye is the first `Camera` template below its `PlayerControlObject` (not inside another seat's): the Sherman's `ShermanCamera` sits in `ShermanGunBase` at −0.304 / 0 / 0.06, so it turns with the turret and pitches with the gun.

Our vehicle camera: first person by default, as the original (maintainer captures: the Sherman's sight frame with the barrel through it). The eye is the seat's `Camera` node, moved by its `setPivotPosition` in the camera's own axes (Mac client `RotationalBundle::handleUpdate`: the part turns about its position, the pivot is added before the turn; not 0 on 8 cameras of `bf1942`, such as `M3A1Camera2` 0/0.3/-1 and `WillyCamera` 0/0.25/0.3; other parts only say 0/0/0); the view takes the node's whole turn, its lean to the side too (Linux server `Camera::getTransformation`, view mode 3), so on a slope the horizon tilts and the sight stays upright; the seat's own cockpit inside is drawn last over the scene (like the 1p arms), and of the vehicle itself only the seat's weapons (the barrel) and what they are mounted on — we have no back-face culling, so the outside would wall the eye in. A seat with no cockpit of its own (a tank's roof gunner, a jeep's passenger, a rear gunner) sees the whole vehicle from outside. Seats with no `Camera` look from just behind their weapon. The camera key (`c_PIToggleCameraMode`, C in the retail profiles) or V switches to the view from outside (Mac client `Camera::getTransformation`, view mode 12; not compared with a capture): the camera stands off the seat's eye by the hull's own axes, 1.2 × R behind and 0.36 × R up, less 0.6 × the speed (m/s) in the direction of travel, going there by 1 − e^(−2 t), at least 1 m over the ground, and looks at the eye. So it follows the hull (a stationary gun's base), wherever the guns point, and shows no crosshair (`BfMenu::updateHud`). R is the bounding radius: the farthest corner of a part's mesh box from its origin, or a child's radius plus its distance (`getBoundingRadius`, `LocalBoundingBox::calcRadius`; Defgun 26.1 m, Tiger 6.1, Flak 38 4.2, MG42 1.4).

A `Camera` template lists its views: `CVMInside`, `CVMChase`, `CVMFrontChase` and `CVMFlyBy` are on unless set to 0, `CVMTrace` and `CVMExternTrace` off unless set to 1. The soldier's has `CVMInside` alone; no gun or vehicle of `bf1942` turns the chase view off. Ours has the inside and chase views; the front chase, the fly-by and the artillery's view of its shells (`CVMExternTrace 1`: Defgun, Priest, Wespe, Sexton, Katyusha, the big ships) are not done.

All physical parts carry `hasMobilePhysics`, `hasCollisionPhysics`, `hasResponsePhysics` flags. Collision shapes come from the meshes' collision blocks ([sm.md](sm.md#collision-block)); surface behaviour from `MaterialManager` ids ([terrain.md](terrain.md#material-map-materialmapraw)).

## Engine model (implemented, partly verified)

`engine/physics.cpp` reads a vehicle tree into wheels + hull ([ADR 0004](../architecture/adr/0004-jolt-physics.md)). Every interpretation below is a working assumption, except land top speed, acceleration and tank turning: those are checked against the original ([Measured](#measured-on-the-original), Omaha climb).

| Part | Reading |
|---|---|
| Root `PlayerControlObject` | `mass` in kg; `drag`: the box drag of [aircraft](#aircraft-implemented-partly-verified) and [boats](#boats-implemented-partly-verified). Cars and tanks: none; the gearbox below sets their top speed. The original's simple drag (`PhysicsNode::updatePositionalDragSimple`) is linear and divided by the mass, so it hardly slows a vehicle; the box-shaped advanced drag is unread |
| Hull | stationary guns and other fixed objects: the triangles of their armour as they are, since they never move and may be hollow (a radar tower's bunker; before, its hull was solid); the rest: convex hull of the vertices of each mesh's first collision block (the last one, used for shots, reaches under the wheels on the M3A1, Hanomag and Sexton; parts over 20 m use all blocks), except running gear (bounding boxes only if no part has a collision block). Running gear = an `AnimatedBundle` / `RotationalBundle` / `Engine` with `Spring` children, and everything below it: tank track meshes reach the wheel bottoms and would scrape. Centre of mass lowered to wheel-centre height (arcade stability) |
| `Spring` | a ray-cast wheel at the spring's position; radius = how far its collision mesh reaches down, else half the mesh height. The wheel hangs free at the model position. As in the Mac client, each spring accelerates the whole vehicle by 1.5 × `setStrength` × compression − `setDamping` × speed, pushing along the ground normal, so n springs rest compressed by 14.73 / (1.5 × strength × n): 0.136 m on a T34 (4 × 18), 0.135 m in the recording. Resting tanks are within 0.005 m of the recorded height on flat ground (0.13 m too high before). Springs with strength 0 (tank "dummy" rollers, grip `c_PGFEngineDummyGrip`) carry nothing |
| Under `Engine`, with `Grip c_PGFEngineGrip` | driven wheel; the gearbox below gives one pull per vehicle (m/s² along the hull), of which the hull gets the average over the wheels that carry it: a Willys, driven by two of its four, gets half. `c_PGFRollGrip` wheels only roll along. **Top speed (cars and tanks) = 3.5 × `setDifferential` / 0.94 m/s**, see [Measured](#measured-on-the-original) |
| `RotationalBundle` with `setInputToYaw c_PIYaw` | steering: ± `setMaxRotation` yaw at `setMaxSpeed` °/s |
| `Engine` `c_ETTank` with `setInputToYaw c_PIYaw` | tracked: turns the hull at yaw `setMaxSpeed` × 16 °/s (64 for tanks, 16 for Priest and Sexton; the factor is ours), at speed at most 8.5 m/s² sideways (yaw rate ≤ 8.5 / speed), and slows down, both from the Berlin recording, as is how fast the turn sets in and stops ([Measured](#measured-on-the-original)); side grip ignores the commanded turn |
| Grip | friction coefficient 1 for every wheel, sideways slip cancelled within the friction circle, applied at 80 % of the centre-of-mass height so cornering rarely rolls a vehicle; idle wheels brake and hold |

### Gearbox (cars, tanks; partly verified)

From the Mac client (facts only: `PhysicsEngine::getCurrentRatio` / `getCurrentTorque` / `feedbackLoop`, `Engine::handleUpdate`, `ResponsePhysics::addFriction`, the `EngineTemplate` constructor):

- A wheel with engine grip pulls its contact point towards (engine state) × ratio along the engine's forward axis, ratio = `setDifferential` × 3.5 / G, G a table indexed by gear / `setNumberOfGears` × 100: 1.0, 3.5, 2.2, 1.5, 1.1, 0.94 at 0, 20, 40, 60, 80, 100 (linear between; no retail script changes it). The gear starts at 1; `setNumberOfGears` is clamped to 1–5.
- The engine state s follows s += 0.05 × (input − load − s / 2) per engine update, clamped to −1 … 1.2. It shifts up when s > `setGearUp` (default 0.7) and down when s < `setGearDown` (default 0.3) above first gear. A shift timer (`setGearChangeTime`, 0.05 s in retail) blocks shifting and halves the pull after each shift. An input against the state's sign holds the wheels still: the brake.
- Load: each driven wheel's velocity correction for the tick, along the forward axis, × ratio / (`setTorque` × curve(|s|)); the curve is 0.7, 0.8, 0.9, 1.0, 0.85, 0.7 at |s| = 0, 0.1, 0.3, 0.6, 0.85, 1. Tanks keep the largest sample of a tick while going forward (never below 0), cars an average. The correction is capped by friction: 1.5 (2.25 while gripping) × 9.82 × the materials' friction per second, × the normal's height. The hull gets the average of its wheels' corrections (`PhysicsNode::addFrictionAtAbsolutePosition`), not their sum.
- Input: the Engine is a `RotationalBundle` whose roll speed, over its `setMaxRotation`, is the throttle the engine sees. It changes by `setAcceleration` a second: 10 over 1, or 55000 over 5000, so the throttle takes 0.1 s to reach full, the 3 ticks of the recording.
- Tanks steer by side: the wheels on each side chase s × (1 ± 1.5 × steer), clamped to ±1.

In the recording the throttle goes from 0 to 1 in 3 ticks and the steer in 7–8 (`setAcceleration` per second), and the engine state then rises over some 15 ticks.

Ours (`engine_pull`, `engine_ratio` in `engine/physics.cpp`): this law, stepped 30 times a second as the original's; the pull is held in between. The step matters: at 60 a second a T34 would reach 15.6 m/s instead of 12.9. No shift timer (0.05 s) and no static grip. Two constants are ours, fitted to the T34's and T34-85's starts, top speed and full-steer turn below: a tank's hull gets 0.85 of the tracks' correction, and a resistance of 2 m/s² holds it back (its idle rollers touch the ground too; not separated). Cars take the law with neither, **unverified**: a Willys tops out at 30.7 m/s, state 1.2 in top gear, and let go it rolls on for more than 20 s, since a wheel that pushes the engine keeps its state up. Amphibians use the gearbox on land with their template drag; boats and aircraft do not use it.

### Measured on the original

Method: the 2026-11-13 Berlin recording (three conquest rounds, the player on the Soviet side) read with `bfnet.py track`: the player's control object, its horizontal speed over 0.5 s of server ticks. Ids map to templates by `CreateObject`: 531 is template 2982 placed by the heavy-tank spawner at the Soviet T34's position (T34), 532 template 2949 (T34-85), 519 template 2827 at a light-tank spawner that places a T34-85 or a Panzer IV (same engine values, 4 × 4, 5 gears). Streets are short, so top speeds come from the best few seconds on flat ground (height constant to 0.1 m); 0.5 s averages lag about 0.25 s. Ours: full throttle from a standstill on flat ground, same averaging (scratch probe on `vehicle_def`, `add_vehicle`, `drive`).

| Object | Original | Ours |
|---|---|---|
| Soldier running | 6.13 m/s: a flat plateau over thousands of samples (3 lives; 99th percentile 6.14–6.20); ahead and sideways together no faster | 6.13 |
| Soldier sideways, back, both | 4.09–4.14 m/s (102 samples) | 4.09 |
| Soldier walking, crouched | 2.05–2.10 m/s, crouched in every direction | 2.04, 2.05 |
| Soldier jump | rises 0.93 m (8 of 9 jumps 0.89–0.95; the other ran up something); falls at 14.7–14.8 m/s² | 0.93 |
| T34 (3.5 × 3.5) top | 12.9 m/s (12.6–12.9 for 3 s, still rising 0.2 m/s a second) | 13.1 |
| T34-85 / Panzer IV (4 × 4) top | ≥ 13.9 m/s: three runs peaked at 13.6–13.9, each still accelerating when braked | 14.7 |
| T34, 0 → 5 / 0 → 10 m/s | 1.7 / 3.2 s (one clean start; 1.8 / 3.3 s timed from the first tick of motion) | 1.50 / 3.02 s |
| T34-85, 0 → 5 / 0 → 10 m/s | 1.3 / 2.5 s (one clean start; others 1.2–2.0 / 4.9–6.1 s in traffic) | 1.35 / 2.65 s |
| Sherman (4 × 4) up 12 / 15 / 20° in 20 s from a standstill | not measured; the Omaha draw (~80 m at ~16°) to the bunker took 17.2 s (ours ~18 s, timed by the maintainer before the gearbox) | 230 / 140 / 101 m; 112 m of 16° in 17.2 s |
| T34 turning, full steer | yaw rate at most 60, 74, 45, 38, 21 °/s at 2–4, 4–6, 6–8, 8–10, 10–12 m/s; 99th percentile of sideways acceleration 5.0–5.2 m/s² at 4–10 m/s | see the second pass below |

Where the speed comes from: [Gearbox](#gearbox-cars-tanks-partly-verified). Full throttle settles at state ≈ 1 in top gear, so top speed is about the top-gear ratio (13.0 m/s for the T34) and ∝ the differential only; verified on two tanks; cars and half-tracks follow the same code but are unmeasured (Willys 30.7 m/s, Hanomag 18.5). Soldier speeds are the defaults of `BFSoldierTemplate::setForwardSpeed` / `setStrafeSpeed` / `setWalkSpeedFactor` (per pose); no script sets them and their values are static data the decompilation does not show, so only running is measured.

The recorded starts climb in steps: the T34 (0.2 s averages) holds about 1.8 m/s, then jumps to 7.1–7.7 m/s, 10.0 and 12.2, about 1 s apart, each plateau at 0.9 × that gear's ratio (8.17, 11.14, 13.03 m/s), the jumps at about 8 m/s². Ours (2026-12-30) climbs in the same steps, now that the state is integrated. One figure does not fit: the Omaha climb. A tank with these constants covers about 112 m of a 16° slope in 17.2 s, not ~80. That slope and length are estimates and the time is by stopwatch, so the recorded starts decide; a recorded climb would settle it.

Turning: the yaw rate of the T34's velocity over 0.5 s, from its positions at 30 ticks a second, wherever it moved faster than 2 m/s (the steer input is not in the recording, so these are the best turns seen, not a full-steer test). Cars at full steer at top speed (our probe, unmeasured in the original): the Kübelwagen and Kettenkrad stay upright; the Willys tips onto two wheels and recovers; the BlackMedal rolls over. Not changed (no data).

Turning, second pass (2026-12-25), with the steer input read from the control states: from no turn to full steer, 14 turns give 0.14 rad/s after 3 ticks, 0.25 after 6, 0.33 after 9, 0.47 after 15, 0.61 after 21, 0.9 after 45 to 50. Under 1 m/s the yaw rate gains 0.66 − 0.99 × itself a second, so it ends near 0.65 rad/s. Let go, it falls by about 2 rad/s² and dies out in some 10 ticks. Ours reached its full 64 °/s in 6 ticks; now the commanded rate nears it by 1.3/s (0.6 of it when hardly moving), falls by 2 rad/s² when let go (8/s for the last bit), and the hull follows that rate firmly.

A full-steer turn also slows a tank down: recorded from 11.4 m/s, 9.9 after 26 ticks, then 8.6, 7.3, 6.6, 6.0 and 5.2 after 30, 33, 36, 41 and 48, and it ends turning almost on the spot. The Mac client's tracks explain it (`getCurrentDifferentialRPM`, `Engine::handleUpdate`): each track chases state × (1 ± 1.5 × steer), held within ±1, × the gear's ratio, so at full steer the inner one runs backwards; each pulls within the grip cap of 14.73 m/s²; the harder pull is the load, up to 1, and the state changes by 0.05 × (input − load − state / 2) an update, falling to `setGearDown`, one gear after another. Implemented so; from 11.4 m/s ours is at 9.7 after 26 ticks, 7.7 after 36 and 5.6 after 48. The turn itself does not come from the tracks' pulls but from the measured rates above.

Open: crouch, prone, strafe and walk speeds are not identifiable in the recording (a second speed cluster near 4.0 m/s is unexplained; the client's action values were not decoded then: [network.md](network.md#payload)); bots drove the vehicles too little for their own speeds.

All 122 / 142 / 172 `PlayerControlObject`s of bf1942 / XPack1 / XPack2 build and simulate without error, except passenger seats and `Destroyable_Bridge`, which have no geometry of their own. On flat ground every `setVehicleCategory VCLand` vehicle with wheels (7 cars, 13 tracked; Sherman and others declare their category elsewhere and were checked separately) settles upright and drives; the M3A1 half-track and the Sexton still touch the ground with their hull and accelerate at about two thirds of the others.

Under the terrain (our rule): the terrain collision is a one-sided height field, so a vehicle pushed under it (a parked light tank shoving a Kübelwagen at Gazala) fell forever. BF1942 terrain has no holes, so a vehicle whose centre of mass is 1 m under the terrain is lifted until its bounds rest 0.2 m above it, with no downward speed. 36 levels, 5 minutes: bot-driven vehicles under the ground 139 → 0 half-second samples.

## Gravity

The world gravity is **14.73 m/s²** (about 1.5 g): the default of the server's `BasicPhysicsSystem` in the Linux decompilation; no retail script sets it. Soldiers, vehicles, projectiles and (inferred) particles fall at it; wing and float lift scale by g / 9.82, so lift values in the templates hold a 9.82 world. Until 2026-11-28 we used 9.81.

## Aircraft (implemented, partly verified)

An aircraft is a `PlayerControlObject` whose `Engine` is `c_ETPlane`, plus `Wing` children: main wings with `setRegulateToLift`, ailerons (`setInputToPitch c_PIRoll`), elevators (`c_PIPitch`), a rudder and a fuselage side wing (both rolled −90°, so their normal is sideways). Example values (Mustang): main wings `setFlapLift 3`, `setRegulateToLift 4.91`, `setPositionOffset` = minus their position; ailerons `setWingLift 2.5`, `setFlapLift 2`, ±30° at 120 °/s.

The laws are the Mac client's (`PhysicsEngine::updatePhysics`, `PhysicsWing::updatePhysics`, `calculateLift`, `Engine` / `Wing::handleUpdate`, `PhysicsNode`'s advanced drag, `getGeometryInertia`); ours are in `Physics::Impl::fly`. All are accelerations; a = air density = 1 − height / 1000 m.

| Part | Law |
|---|---|
| `Engine` input | follows the throttle at roll `setMaxSpeed` / `setMaxRotation` per second (fighters 500 / 5000: 10 s to full), and back when the key is let go |
| `Engine` state s | s += 0.05 × (input − load − s / 2) each 1/30 s, −1 … 1.2; load = 0.99 × push / (`setTorque` × the torque curve of the [gearbox](#gearbox-cars-tanks-partly-verified)) |
| Push | x = s − a · v_f / `setNoPropellerEffectAtSpeed`; push = (x·\|x\| + 0.1·\|s\|) × `setDifferential` × 3.5 / 0.94, along the engine's axis at its place |
| `Wing` lift | (`setWingLift` + `setFlapLift`) × g / 9.82 × 0.0025 × v² × (0.25 sin α + 0.75 α (45 − \|α\|) / 506.25), α in degrees, the second part 0 from 45°; × a, at most 200; against the normal, at position + `setPositionOffset`, with the flow there |
| Wing angle | the normal is tipped by flap lift × deflection / (wing + flap lift) − `setPitchOffset` degrees. With `setAutomaticReset` the deflection goes to input × `setMaxRotation` at `setAcceleration` degrees a second (its sign is the direction; `setMaxSpeed` is not used, and is 0 on one elevator of the Zero, the Stuka and the Aichi Val); without, the input sets its speed; kept within min and max |
| `rememberExcessInput 1` (the elevators of 12 retail aircraft: all but the Il-2's) | the mouse gives more than full input, up to 16. Each 1/30 s the input is added to what is left, at most ±40; the elevator gets that, at most ±1, and it is taken off. So a quick pull holds the elevator for as long as it was worth, up to 1.3 s. Input the other way drops what was left (`RotationalBundle::calculateAndClipAngle`, the same in the Mac client and the Linux server). Until 2027-01-01 ours lost all beyond full |
| `setRegulateToLift` | the input of such a wing: −g / 9.82 × (its lift as if flying where the nose points + `setWingToRegulatorRatio` × the same undeflected + 4.91), −1 … 1. It trims itself to carry its share |
| Drag | `drag` × \|v\| × v × area / mass per axis, areas π/4 × the sides of the hull mesh's box; turning likewise |
| Inertia | over the mass, a third of the sum of the squares of the box's other two sides, × `inertiaModifier` |
| Direction | a positive pitch rotation raises the trailing edge, so it pushes down: `c_PIRoll` +1 rolls right, `c_PIYaw` +1 turns right, `c_PIPitch` +1 lowers the nose (stick forward) |
| Wheels | hold back 1.5 m/s² (fitted, below), no brakes |
| Centre of mass | at the model origin (ours) |
| `LandingGear` | its springs are wheels as on cars; goes up and down by height and engine state ([sound.md](sound.md)). Every leg and hatch turns from 0 to its limit that is not 0 (`setMinRotation` or `setMaxRotation`; each of the 40-odd parts has one an axis) at `setMaxSpeed` degrees a second, each axis on its own; `setAcceleration`, under half a second for most, is not used, and collision stays with the gear down. No retail one has a networkable info: a client works it out from the engine state it is sent |

**Checked** on an original server with our client's Spitfire at El Alamein: these laws with 1.5 m/s² of wheel drag follow its 15 s take-off run within 0.4 m/s. The same inputs on ours: 26, 34, 40, 44 m/s where the original had 30, 36, 41, 44, two seconds apart. Not checked: other aircraft, turns, stalls. In water an aircraft has a [boat's](#boats-implemented-partly-verified) drag and lift, and its engine stops. How the mouse feels is not compared side by side yet. The keys count as full at once, in the original too: nothing in the Mac client sets its `ControlMap`'s rise and fall times.

Check against retail data: parked fighters are placed with pitch −11° to −14° (nose up); ours rest on average 2.3° from the retail placement, cars 1.8°, tanks 0.9° (340 parked vehicles of the 21 bf1942 levels).

Take-off sweep on flat ground (full throttle, pull up from 28 m/s): all 19 aircraft of the retail mods leave the ground, single-engine ones after 135–270 m and 13–17 s, the Bf 110, Mosquito and C-47 170–250 m, the B-17 445 m. The Natter and the Goblin fly at 80–90 m/s. The Wasserfall and the jetpack are not aircraft in this sense.

## Boats (implemented, partly verified)

A boat has `FloatingBundle` children (4 on the LCVP, 6 on the Elco, 8 on destroyers and carriers), water rudders (vertical `Wing`s on `c_PIYaw`, one at each end with opposite `setAcceleration`), and a `c_ETShip` engine. Amphibians (LVT-4, Schwimmwagen, Elco beaching wheels) also carry wheels and a car or tank engine.

They follow the [aircraft's laws](#aircraft-implemented-partly-verified), with water for air (Mac client, and the drag also in the Windows server's code):

| Part | Under water |
|---|---|
| `FloatingBundle` | a buoyant column from its position down `setHullHeight`; lifts `setFloatMaxLift` × g / 9.82 × the wet fraction f of the column, straight up, and slows vertical motion by (24 f − 1) × 100 × width × length of the hull box × `drag` / mass per second. `setFloatMinLift`, `setSinkingSpeedMod` (sinking) unused |
| Drag | the box drag with the speed counted w times, so the force w² times; w = 1 + 24 × depth / box height, at most 25. Depth: water level − lowest point of the hull's first collision block. Against turning, w times |
| `Engine` `c_ETShip` | the propeller law; astern at most `setMinRotation` / `setMaxRotation` (−0.8). Out of the water its state goes to 1 and it does not push |
| Rudders | the wing law × 10, so they steer astern too, the other way |
| Centre of mass, inertia | model origin, hull box, as aircraft; boats with wheels keep ours |

**Checked** on an original server (Midway, driven by our client with one script), against ours:

| | Original | Ours |
|---|---|---|
| Fletcher ahead / astern | 15.9 / −12.6 m/s | 15.4 / −13.0 |
| Fletcher full rudder ahead / astern | 7.1 / 6.1 °/s | 7.1 / 6.0 |
| LCVP ahead / astern | 16.3 / −13.1 m/s | 16.3 / −14.9 |
| LCVP full rudder astern | 26 °/s | 26 |

Not checked: other boats, running aground. The Daihatsu's front rudder rides out of the water: astern, hands off, it swings round after some 25 s; not compared.

Check against retail data: with the float reading every boat rests where the levels place it (origin − `waterLevel`):

| Boat | Simulated rest | Retail spawn heights |
|---|---|---|
| LCVP | −1.44 | −1.44 |
| Hatsuzuki | −5.62 | −5.64, −5.60, −5.45 |
| Prince of Wales | −7.29 | −7.35, −7.26 |
| Fletcher | 0.13 | 0.33 … 0.47 |
| Shokaku | 0.32 | 0.33 |
| Sub 7C | −0.94 | −0.83, −1.08 |
| Elco / Type 38 | −1.82 | −1.45 … −2.78 |

Yamato (−2.54) and Gato (−2.62) share spawners with other ships, so their retail heights are ambiguous.

Sweep in deep water, all 17 ships of bf1942: upright, without drift; big ships and submarines 15–19 m/s and 4–15 °/s, landing craft 16–18 m/s, Elco 22 and Type 38 24 m/s at about 43 °/s.

## Moving parts (drawing)

`build_object` takes a joint function: an extra local transform per template node, keyed by lower-case template name and visit index of that name in pre-order (the physics walker counts the same way; all 2,783 joints of the three mods are found). Applied after `setPosition` / `setRotation`, so children follow.

| Part | Motion |
|---|---|
| `RotationalBundle` | per axis (yaw / pitch / roll = `setInputToYaw/Pitch/Roll`): absolute inputs (`c_PIYaw`, `c_PIPitch`, `c_PIRoll`, `c_PIThrottle`) drive towards `setMinRotation` / `setMaxRotation` at `setMaxSpeed` °/s, back to 0 with `setAutomaticReset`; `c_PIMouseLookX/Y` ask for input × `setMaxSpeed`, get there at `setAcceleration` °/s², and stop at the limits if any (turret yaw has none). The mouse gives up to ±16, not ±1, so a quick one turns a part much faster than `setMaxSpeed` (`calculateAndClipAngle`; **checked** on the 2026-11-13 recording of an original server: a T-34's tower, 20 °/s and 1000 °/s², reached 263 °/s). Heavy guns gather speed slowly: the coast gun 50 °/s², ships' turrets 70–90. Bots give at most full input and slow down in time (ours). Direction: sign of `setAcceleration`. Steering hubs, steering wheels, turrets, guns, the LCVP ramp Inputs may be numbers: 0 yaw, 1 pitch, 2 roll, 3 throttle, 4 and 5 mouse look x and y (stationary MG42 and Browning, the Panzer IV's machine gun, six XPack2 vehicles) |
| `Spring` | rolls with the ground speed (dummy rollers with the hull's; under a tank, its side's) and is pushed up from its model position by its spring's compression; rollers by the mean of the others |
| `Wing` | pitched by its deflection × range |
| `AnimatedBundle` with `setAnimatedTextureSpeed u/v` (tracks: 27 templates in bf1942) | the texture of its own geometry slides by the speed × the ground its side has covered (hull speed and yaw at the outermost wheel; one mesh for both sides takes the mean) × 60 |
| Meshes directly under a `c_ETPlane` engine | propeller spin, 300 + 1,500 × throttle °/s (guessed) |

Track speed: the Mac client (`AnimatedBundle::updateAnimations`) adds speed × the side's track speed in m/s (engine state × gear ratio, see the gearbox) at every picture, so its tracks run faster at a higher frame rate; our 60 a second is an assumption. At that rate the links slip: staying put on the ground would take about 170–320 a second by the meshes' u per metre. The sign is read from the meshes: on the ground side u grows forwards where the speed is negative (Sherman, Panzer IV, Hanomag) and backwards where it is positive (T34), so the offset is taken away from u. Ours follows the ground, not the engine: a tank held by a wall does not spin its tracks.

Not moved: `Engine` rotation (a car's wheels hang under it), `AnimatedBundle` skeletons (track sag, hand IK), ships' `FloatingBundle` pitch input.

## Soldiers on foot (implemented, unverified)

`--play 1|2` plays a team (soldier and kit from the level, see [weapons.md](weapons.md#teams-kits-and-soldiers)). `BFSoldier` templates (e.g. `USSoldier`: `mass 100`, `speedmod 0.5`, `setAnimationState 0 Lb_Stand`) carry no walking speeds. The engine uses a 1.8 × 0.3 m capsule (Jolt `CharacterVirtual`): runs at 6.13 m/s (players and bots; measured, [above](#measured-on-the-original)), sideways, back, walking, crouched and jumping as measured there; crawls at 1.02 m/s (the same on the original server), climbs 0.4 m steps and 50° slopes and swims with the feet 1.4 m under the surface (guessed). The lower-body state follows the movement (`Lb_Stand`, `Lb_RunForward/Backward`, `Lb_StrafeLeft/Right`).

How a person's soldier gets to those speeds (`Game::walk`, `Physics::steer`; read in the Mac client's `BFSoldier::handlePlayerInput` and **checked** action by action against the soldier of an original server, Berlin and El Alamein):
- Two bytes, ahead and right (±127, the state's 0x1000 field): a held key adds 20 per action of 1/30 s, a released one takes 12 off, the opposite key starts again from 0. Speed = top speed × (byte / 127)², so a run takes 7 actions to build up and 11 to stop.
- On the ground the velocity changes by at most 50 m/s² (measured), which shows when turning back and when landing.
- A jump keeps three quarters of the speed; in the air the keys add 0.75 m/s² for each m/s they ask for, so a jump can hardly be steered.
- Bots go straight to their speed. In water and on ladders the keys keep full control (the original's rules there are unread).

Postures (left ctrl held crouches, Z toggles prone):
- The capsule shrinks to 1.2 m crouching and 0.7 m prone. It stays upright when prone, not lying along the body.
- Speed drops to half crouching and a quarter prone. Jumping only works standing; all of these are guessed.
- Standing up fails under anything lower than a standing soldier.
- Animations: `Lb_Crouch*` / `Ub_Crouch` and `Lb_Lie*` / `Ub_Lie` (from `animationStatesCrouching.con` and `animationStatesLie.con`). The transitions (`Lb_StandToCrouch`, …) are not played.
- Hits on a crouching or prone player are mapped to head, chest or limbs as if standing.

Ladders:
- Ladders are `SimpleObject`s with `addToCollisionGroup c_CGLadders` (17 templates in bf1942; placed: Aberdeen 8, Bocage 7, Wake 5, Kharkov 4, Omaha Beach 1, Battle of Britain 14, Berlin none). Each placed one becomes a climbable box: the world bounds of its collision mesh.
- Within 0.6 m of the box, feet from 0.5 m below its foot to its top: walking towards it climbs at 4.3 m/s (the climbing states' `setSpeed 0.7` of the running speed, `BFSoldier::handleClimbAction`), held at the ladder until the last metre so it steps off on top; walking away while off the ground climbs down; no input holds on. The reach is a guess: the original takes hold on touching the mesh, turns the soldier to the ladder and lets go 0.8 m under its top; tested on a synthetic ladder. Bots climb when they walk into one (one extra stuck sidestep on Aberdeen in the 78-level sweep, all else unchanged).

Parachute and falls:
- A free fall (`ParachuteFall`) begins faster than 8 m/s down and more than 10 m above the terrain; the keys do nothing in it, and only from it does `c_PIMenuSelect9` (key 9) open the parachute (`BFSoldier::handleUpdate`, `handleMessage`). It closes on landing. Ours opens the bots' at once (the AI's moment is unread).
- Open, the keys do nothing either: `setParachuteSpeed 30` is an acceleration (m/s²) the way he faces, against a drag with the square of his speed. The original's drag is `setParachuteDrag 24` × the area of his bounding box / `mass 100`; we take the area as 1 (**unverified**: no recording has a parachute), so he goes 10.6 m/s forwards and sinks 5.2 m/s. Landing with it open never hurts, whatever the speed: `BFSoldier::handleCollision` then passes on a speed of zero. The original pushes in free fall too, the way the camera looks; not done until measured.
- The `Parachute` model is drawn above the soldier while it is open, with its origin (the harness) 1.3 m up at the shoulders, fitted by eye on a screenshot.
- Landing (`GameServer::handleCollisionLandOrWater`, implemented, bots too): v = impact speed − 8 m/s, nothing below. h = metres fallen from the last ground, less 1. Damage = v² × max(1, h)² × angle × the ground's damage on material 40 (0.03 on terrain) × the soldier's `speedMod` (0.5), if over 1. Angle = cos³ to the ground's normal, rising to 1 between h 1 and 2, and between 18 and 38 m/s. So 5 m cost 4 of the 30 hit points, 6 m 10, 7 m 22, 8 m kill. A kit's damping is left out.

Getting in: the nearest vehicle within 5 m + half its length (not yet the `EntryPoint` radius). Getting out: at the vehicle's `setSoldierExitLocation` (Willys: −1.5/0/−0.8, left rear), 0.5 m up. Off a stationary gun, back where you manned it (our rule): 0.5 m over an MG42's exit is in the roof of many bunkers, and put the soldier on top of it (6 of Iwo Jima's 16).

Crews (seats):
- **Seats:** the vehicle's own `PlayerControlObject` is seat 1, the driver. Each `PlayerControlObject` nested in it is another seat: the Sherman's Browning gunner, the Hanomag's MG42 and four passengers, the LCVP's gunner and four passengers, the B-17's two gunners.
- **What a seat has:** its `FireArms` fire together, by trigger; the first sets rounds, rate and spread for the others (alike in retail). Its `RotationalBundle`s answer only to that seat's mouse look. Its `SeatObject` places the seat, and its `setSoldierExitLocation` says where you get out.
- **Getting in:** you take the driver's seat if it is free, otherwise the first free one. Number keys 1–8 move you to a free seat (the original binds `c_PIMenuSelect1-9` in vehicles; F1–F8 are `c_PIRadio1-8`).
- **Driving:** only seat 1 drives.
- **Alternate trigger:** a seat's first `FireArms` with `setInputFire c_PIAltFire` is its second weapon: bomb racks (`velocity 0`), tanks' coaxial machine guns. The right mouse button or keypad 0 fires it, as `c_PIAltFire` in the original's `settings/default/controls/air.con`. Bombs fall from the rack part, or from 1.5 m under the hull if the rack has no geometry.
- **Carried velocity:** every shot fired from a vehicle adds the vehicle's velocity (unverified; bombs need it, since their velocity is 0).
- **Seated soldiers:** a seat with `seatFlags c_SeatShowFullBodySoldier` shows a sitting soldier, `…HalfBody…` one sitting without legs (aircraft, tank hatches: the bones below `Bip01 Pelvis` take the pelvis's place, as the Mac client's `BFSoldier::setUseSeat` and `Skeleton::disableBoneTree`), `…StandingSoldier` one standing. A seat without a show flag, such as a tank driver inside, shows nobody.
- **Seat animations:** the seat's own `seatAnimationLowerBody` / `UpperBody` (`Lb_PassengerInWilly`), else `Lb_SitInVehicle` or `Lb_StandInVehicle` with `Ub_SitInVehicle` (`animationStatesVehicle.con`, whose `c_AsmHideWeapon` hides the hand weapon).
- **Placement:** the `SeatObject` marks the pelvis. The model goes 0.83 m below it sitting and 1.0 m standing (measured on the poses). Checked on a Willys: driver and passenger seated, facing forward. Half-body seats checked on a Spitfire and a Stuka, from above and below. A seat inside moving parts (a roof gunner's, in the turret and in its own gun ring) turns with them, for drawing and for shots at him (`Physics::seat_at`).

**View.** On foot there is no view from outside; C changes it in vehicles only: the soldier's `Camera` has `CVMChase 0`. A dead player's camera moves by itself and the mouse does nothing to it (Mac client `FreeCamera::updateDeathCamera`; not compared with a recording). With `game.serverDeathCameraType 1`, the retail setting, it starts 1 m over where they died and rises to 30 m in 3 s, height 1 + 29 × sin(t / 3 × 90°), looking straight down and turning by half a radian a second; then, if somebody killed them, it turns in 2 s from the body to the killer. Type 0 leaves the killer out (not read). After 10 s the original goes on to other players; ours stays.

## Collision damage (implemented, partly verified)

Read from the Mac client decompilation (`GameServer::handleCollisionLandOrWater`, `Armor` and `MaterialManager` constructors); facts derived, no code taken. A vehicle hitting the ground, a static object or the water loses

`damage(ground material, vehicle material) × speed² × |cos|^k × speedMod`

- `damage` is the projectile table (`materialDamage` × `damageMod`, [weapons.md](weapons.md)), the ground the attacker. `speed` is the impact speed and `cos` the cosine between the velocity and the contact normal.
- `k` = 2 for water (material 1), 3 otherwise, where under 1 hit point does nothing.
- `speedMod` is `ObjectTemplate.speedMod` (the `Armor` default 0.05, from the constructor; e.g. M10 0.75, Elco 0.7, Gato 0.05).
- Soldiers take it only above 8 m/s, with their own terms (kit damping, height); not implemented. Object against object: [weapons.md](weapons.md#collisions).
- `MaterialManager.speedDamageMod` defaults to 0.1 and never appears in the formula above.

Ours (shortcuts): Jolt reports the hull's contacts as they begin; wheels are rays and never count, and none count while a wheel touches the ground (our hulls scrape the terrain where the original's ride clear). Static meshes carry their face materials; the terrain uses its material map. The `Armor` flag that allows water impacts is unidentified, so only aircraft take water impacts, including terrain painted with material 1 (the table's water against light armour, about 800, would wreck a Willys in the shallows). A crashing Bf109 at 73 m/s and cos 0.68 takes ~1,000; a Sherman dropping 3 m takes ~18.

## Losing hit points by itself (implemented, not compared with a recording)

Read from the Mac client decompilation (`Armor::update`, `setLastHitPlayer`); defaults from the `Armor` constructor. Once a second a vehicle that is not destroyed loses

| Setting (default) | When |
|---|---|
| `hpLostWhileCriticalDamage` (1) | its hit points are at or under `criticalDamage` (0): a Sherman (12, 1.5) burns for 8 s, a Willys (6, 2) for 3 s. Repairing it above the mark stops it |
| `hpLostWhileUpSideDown` (1) | it touches something or lies at rest, near the ground, and its up axis rises under 0.3 |
| `hpLostWhileDamageFromWater` (1) | with `damageFromWater`, while its origin is under the water |

The loss belongs to whoever hit it in the last 2 s, and to nobody after that; the crew dies with it. The original also counts the hull's touch on the water as being in it, and has a delay (`waterDamageDelay`) and a deep-water set that no retail vehicle uses; ours goes by the origin alone.

## Parked vehicles

With `--play` or `--drive` every `ObjectSpawner` placement that can move (wheels, wings or floats) becomes a physics vehicle at its retail position, team as in the viewer. So does every stationary gun: a `PlayerControlObject` tree with no wheels, wings or floats but an armed seat (MG nests, `AA_Allies`, `Flak38`, `Pak40`, `DefGun`, the static `FletcherStatic` destroyer; 1018 of the 2587 spawner placements on the 78 levels). Its body is static, so it stays where the level puts it, while its turret joints turn with the seat's look input; the player mans it like any seat (first-person sight, HUD panels). Bots do not board stationary guns (shortcut: in a sweep they boarded 450, scored one kill and ran for flags less); the original AI's use of them is unread. `build_object` does not follow spawners inside a vehicle (a destroyer's landing craft are vehicles of their own).

| Fix | Why |
|---|---|
| Lift until no hull point or wheel bottom is under the terrain, but for stationary guns: the original leaves those as placed (recorded on Berlin) | some retail spawns (M3A1, T95, Sexton, Willys) sit slightly under our terrain and fell through it |
| One convex hull per collision part, parts over 20 m as 8 m columns (triangles sampled every metre, 1 m overlap) | a carrier's deck, island and mast are one mesh; its single hull covered the deck and threw parked aircraft off |

At rest (ours; the original's rule not read): a vehicle that stood for a second, with nobody steering, no engine turning, its wheels on terrain or a static object and its centre of mass above the water, falls asleep: no forces, no wheel rays. Its controls, a push, an explosion, whatever touches it or a new place wake it. On a ship or another vehicle it stays awake: its wheels are rays, and would not tell it that the deck moved.

Settling sweep, all 78 levels, 1,546 parked vehicles, 5 s: none tipped; 103 only settled vertically (boats to their waterline, aircraft riding their carrier); 16 moved more than 2 m sideways (Aichi Vals ~5 m, Natters on their ramps, Elcos at a pier); 20 fell more than 10 m: LCVPs placed on transports' davits drop into the sea, and two Salerno Willys (unexplained).

## Open questions

- The rate of the client's engine update (our two fitted constants stand in for it), the jumps at each gear change (why 5 → 10 m/s is still slow), the per-side track drive; the advanced drag; the 55000 engine speed.
- `c_PGFRollGrip` vs `c_PGFEngineGrip`, combined with `materialFriction`.
- Boats: amphibians' and gunboats' centre of mass and inertia; submarine diving (`FloatingBundle` with `setInputToPitch`); the unused float settings.
