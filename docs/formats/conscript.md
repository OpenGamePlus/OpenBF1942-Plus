# CON script language

Status: **interpreter working** — `tools/conscript.py` and `engine/conscript.*` load all 78 levels of bf1942, XPack1 and XPack2; every placed object resolves to a defined template.

`.con` scripts drive the engine: object templates, map object placement, game rules, renderer settings. One command per line.

## Command form

```
<Subsystem>.<method>[.<sub>] arg1 arg2 ...
ObjectTemplate.create Flag BlueFlag      # creates and selects the "active" template
ObjectTemplate.team 1                    # applies to the active template
Object.absolutePosition 770.44/95/971.44 # vectors: x/y/z
```

- Subsystem names are case-insensitive (`game.setKit` and `Game.setViewDistance` both appear). Methods: assumed case-insensitive, unverified.
- `create`/`active` select the current object of a subsystem; later lines modify it.

Most used subsystems (line counts): `Object` 152k, `ObjectTemplate` 144k, `MaterialManager` 61k, `GeometryTemplate` 20k, `AITemplatePlugin` 7.6k, `AIStrategicArea` 6.7k, `AnimationStateMachine` 6.2k, `Game` 4.9k.

## Keywords

| Keyword | Use |
|---|---|
| `rem` | line comment; also glued forms like `rem*****` |
| `beginrem` / `endrem` | block comment |
| `run <script> [args]` | run another script; `.con` extension optional |
| `include <file> [args]` | same with explicit extension (`.inc`) |
| `var v_x` | declare variable |
| `v_arg1..N` | arguments of the current `run`/`include`; a `run` without arguments keeps the caller's (unverified: `Conquest/ControlPoints.con` is run bare and checks `if v_arg1 == host` again, and control points exist in the retail game) |
| `if v == X` / `else` / `endIf` | conditional |
| `echo` | prints; used as `echo v_arg1 -> v_name` |
| `cmd ... -> v_x` | stores the command result in `v_x`; the target is a name, never substituted |

## Tolerance

Retail data contains junk lines (`***`, `-`, typos like `wrem`, `srem`, a UTF-16 BOM). The interpreter must ignore unknown lines without aborting.

## Path resolution (verified)

`run`/`include` targets are case-insensitive, `\` or `/`, `..` allowed. Tried in order, first hit wins:

1. folder of the running script
2. folder of the current level (`bf1942/levels/<Map>/`), used by `GameTypes/*.con`
3. mod root

Checked on every `run`/`include` in the three mods; the remaining misses are files absent from retail data (optional `*Mod.inc` hooks, typos, Coral Sea control points).

## Object placement

How `Object.create` instances become meshes (`engine/scene.cpp`):

| Step | Rule | Verified |
|---|---|---|
| Instance transform | `T(absolutePosition) · R(rotation) · S(geometry.scale)` | visually (Berlin, Wake) |
| Rotation | `yaw/pitch/roll` in degrees, Direct3D left-handed order: roll (z), pitch (x), yaw (y) | visually: L-shaped corner buildings match baked shadows |
| Geometry | `ObjectTemplate.geometry` → `GeometryTemplate` (`StandardMesh` → `standardMesh/<file>.sm`, `TreeMesh` → `treeMesh/<file>.tm`); level folder first | yes, 0 errors on all levels |
| Children | `addTemplate X`; the following `setPosition`/`setRotation` place that child relative to the parent | visually: tanks and the B-17 assemble correctly |
| LOD | `LodObject` children are detail levels (complex, simple, wreck) | the first child is drawn, a wrecked vehicle's `wreck` child; a cockpit `LodObject` (second child `1P_…`) is drawn inside in first person; `lodSelector` distances not used |
| Spawners | `ObjectSpawner` template: `setObjectTemplate <team> <template>`; the instance's `setTeam` picks one | the viewer shows the instance's team, else the first listed; in game the control point owner decides |
| Animated meshes | `AnimatedMesh` geometry = `standardMesh/<file>.sm` + `setSkin`; skeleton (`createSkeleton`) and states (`setAnimationState`) come from the owning template or a parent | flags wave on control points; soldiers via `--soldier` |
| Team flags | `ControlPoint` `setTeamGeometry <team> <geometry>`: an `AnimatedMesh` below the control point (the `AnimatedFlag` child, `flagso_m1`) is replaced by one variant per team; the game shows the owner's and none while neutral | owners' flags visually (Bocage: German and US bases); neutral and capture look unverified |
| Skeleton parts | `useSkeletonPartAsMain <bone>` on a template, `bindToSkeletonPart <bone>` after an `addTemplate`: the part follows that bone (hand weapons) | visually, see [anim.md](anim.md#held-weapons-unverified) |

Effects (`EffectBundle` children) are drawn by the game, not as placed meshes ([effects.md](effects.md)).

Parity: `engine/conscript.cpp` and `tools/conscript.py` produce the same instance count on all 78 levels.

## Mods

`Mods/<mod>/init.con` (loose file) lists `game.addModPath` entries; the first has the highest priority (XPack1: `Mods/XPack1/`, then `Mods/BF1942/`).

## What the engine loads by itself

No script runs these; `tools/conscript.py` reproduces them:

| Step | Scripts | Verified |
|---|---|---|
| Game | `bf1942/game/Init.con` | yes |
| Level start | `<Map>/Init.con`, `Animations/AnimationStates.con` | yes |
| Object templates | every `.con` under `objects/`, whatever its name, sorted by its whole path in lower case; the original leaves out `/ai/` folders on levels without AI (we load them; they create no object templates) | yes, by the numbers below |
| Level | game mode (`GameTypes/<mode>.con`, else `<mode>.con`) with arg `host`, `<Map>/StaticObjects.con`, `bf1942/game/MaterialManagerSettings.con` | yes (the dedicated server's `Game::load`) |

**Template numbers.** The network names an object template by a number: creation order, from 1 (the engine itself creates number 0, `ObjectManagerCamera`, before any script). A `create` whose name exists already takes no number: the first template stays, nothing is selected, and the lines after it are lost. That holds for `ObjectTemplate` and `GeometryTemplate` (Mac client `createTemplate` of both managers). **Verified** on the 2026-11-13 Berlin recording: its 16 different `CreateObject` templates are the expected kits, camera, soldier, stationary guns, vehicles and, at 3587–3590, the four control points the game mode script creates last. **Unverified**: the numbers after a map change (the manager's `deleteAll` does not reset its counter).

## Strategic AI commands

`aiStrategicArea.*`, `aiStrategy.*` and `ai.*` name and select their own objects (`aiStrategicArea.create <name> ...`, `setActive <name>`), so the interpreters keep them in order as settings instead of templates; [ai.md](ai.md) reads them.

## Controls (implemented in the game window)

`Mods/<mod>/Settings/Controls.con` (loose) runs the active profile's `Profiles/<profile>/Controls/Common.con`, `Infantry.con`, `Land.con` and `Air.con`; each script fills named control maps:

| Command | Arguments |
|---|---|
| `ControlMap.create <map>` | selects the map the following lines fill: `defaultGameControlMap` (menus, console), `defaultPlayerInputControlMap` (on foot), `LandSeaPlayerInputControlMap`, `AirPlayerInputControlMap` |
| `ControlMap.addKeysToAxisMapping <c_PI input> IDFKeyboard <key +1> <key −1> [slot]` | two keys as an axis |
| `ControlMap.addKeyToTriggerMapping <input> IDFKeyboard <key> <mode> [slot]` | a key as a trigger; mode `c_CMPushAndHold` (held) or `c_CMNonRepetive` (once per press) |
| `ControlMap.addButtonToTriggerMapping <input> IDFMouse IDButton_<n> <mode> [slot]` | a mouse button (0 left, 1 right) |
| `ControlMap.addAxisToAxisMapping <input> <device> IDAxis_<n> <invert>`, `addAxisToTriggerMapping <input> <input> <device> <axis>` | mouse axes and the wheel (`IDAxis_2`: up is the first input, down the second; the engine reads this form for the mouse only) |

Keys are DirectInput names (`IDKey_W`, `IDKey_LeftCtrl`, `IDKey_ArrowUp`, `IDKey_Numpad0`, `IDKey_Grave`, `IDKey_Capital`); the trailing slot number fills the second binding of an input (both act). `game.setInfMouseSensitivity` / `setInfMouseInvert` and their `LandSea` and `Air` siblings sit in the same files. A profile that lacks a file falls back here to `Profiles/Default`; XPack1 and XPack2 have no `Controls.con` and use bf1942's. Unverified: whether `ControlMap.create` of an existing map clears it (Common.con and Infantry.con both create `defaultPlayerInputControlMap`; here the second adds to the first).

The game window (`engine/controls.*`) reads the key axes and triggers of the three player maps, picked by where the player is, for movement, fire, alternate fire, use, reload, crouch, lie, walk, jump (`c_PIAction`), menu select 1–9 and radio 1–8. Without the files the retail defaults apply. Not read: the trigger mode (use, lie and radio act once per press, the rest while held), `set...KeyboardSensitivity`, the wheel, `c_PIMouseLook` (free look in aircraft), camera and chat inputs, and joysticks.

Mouse (Mac client): `Controls::setMouse` scales both axes by 5 × sensitivity + 0.1 and inverts y only, per map (on foot, land / sea by the seat's `setVehicleCategory`, air; aircraft gunners' seats are VCLand); `MouseDevice::update` makes an axis counts × 0.001 × scale / seconds of the input tick; `axisToAxis` mappings have their own invert flag, and of an input's two bindings the larger magnitude wins (`ControlMap::update`). So the retail air map pitches and rolls by mouse (sensitivity 0.75, inverted: forward is nose down). The engine samples vehicle inputs at 30 Hz and limits them to ±1, but for an aircraft's pitch and the parts that follow the mouse, ±16 as the original sends them ([vehicles.md](vehicles.md#moving-parts-drawing)). On foot the view turns 0.004 rad per count at the default sensitivity (ours: the original's degrees per count were not settled), scaled by the same factor.

