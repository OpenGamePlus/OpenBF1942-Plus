# Skeletons, skins and animations (`.ske`, `.skn`, `.baf`)

Status: **structure verified, pose semantics partly verified.** `tools/anim.py` parses all 86 `.ske`, 120 `.skn` and 1,593 `.baf` files of bf1942, XPack1 and XPack2 exactly to their end; `engine/anim.*` reads them in the game.

Little-endian. Names are `u16 length` + bytes including a trailing NUL.

## Skeleton (`.ske`)

| Field | Notes |
|---|---|
| `u32 version` | 1 |
| `u32 nbones` | |
| per bone | name, `i16 parent` (-1 = root; parents always come first), `f32[12]` row-major `[R \| t]` relative to the parent |

The stored pose is *not* the skin's bind pose (the flag skeleton holds a waving frame); skinning does not need a bind pose, see below.

## Skin (`.skn`)

| Field | Notes |
|---|---|
| `u32 version` | 1 |
| `u32 nrecords` | one per unique vertex position |
| per record | `f32 pos[3]` (mesh space), `u8 n`, `n × { u16 bone, f32 weight, f32 offset[3] }` |
| `u16 nbones`, names | bone table: `bone` indexes this list; names match skeleton bones |

- The `.sm` named by the `AnimatedMesh` geometry template (`file`) supplies vertices, UVs and materials; `setSkin` names the `.skn`.
- A mesh vertex belongs to the record with the same position. Exact float match for 60 of 89 animated meshes, within 1 mm for 4 more; the other 25 are tank tracks whose skin covers only part of the mesh (the rest stays rigid).
- Skinned position = `Σ weight × BoneWorld × offset` — the offset is already in bone space, so no inverse bind matrices.
- Influences kept (the Mac client's `dice::anim::Skin`, applied by `engine/anim.cpp` at load): weights under 0.01 are dropped, the rest go heaviest first, at most 4; with none left, the read ones share equal weights; more than 2 are cut to the first two, the first weighing 1 − the second. Retail skins: 30,964 vertices with one influence, 5,380 with two, 99 with three to five, 366 weights under 0.01, 17 vertices whose weights sum to 0.

## Animation (`.baf`)

| Field | Notes |
|---|---|
| `u32 version` | 3 |
| `u16 nbones`, names | bones this animation drives |
| `u32 nframes`, `u8 prec` | `prec` 11–15 |
| per bone | `u16 total_words`, then 7 channels: `qx qy qz qw px py pz` |
| per channel | `u16 words`, then blocks until `words` are used |
| block | `u8 head`, `u8 size`; `n = head & 0x7f`; `head & 0x80`: one `i16` repeated `n` times, else `n` literal `i16`. `size` is the block's length in 16-bit words, header included (2 repeated, n + 1 literal): all 510,314 blocks of the 1,593 `.baf` of the three mods |

Every channel decodes to exactly `nframes` values; `total_words` = sum of the channel `words`.

Values: quaternion component = `v / 32767` (unit length, verified); position = `v / 2^prec` metres (verified: thigh offset 0.094 m matches the skeleton). A bone's local transform is `T(p) · R(q*)`, with the rotation matrix of the **conjugate** quaternion (−x, −y, −z, w) for column vectors. We checked this in the data, not against the original: with the root rule below, the legs line up with the torso (3° instead of 11°), feet to head is 1.52 m (1.37 m read straight), knees bend forward in all 26 samples of the run cycle, and the left hand lies on the axis of the held weapon (see below). Read straight, soldiers leaned back about 28° and held weapons crossways.

Bones not driven by any active animation keep the skeleton's local matrix. Soldiers combine a lower-body animation (`Bip01`, pelvis, legs, `Spine Root`) with an upper-body one (spine, arms, head).

## Animation states

`animations/animationstates.con` (and the files it runs) define `AnimationStateMachine.createState <name>` followed by `addAnimation <baf> <speed> <flags>`, transitions and idles. Templates select states with `setAnimationState [index] <state>`: flags use `FlagBlow`; soldiers use index 0 (lower body, `Lb_Stand`) and 1 (upper body, `Ub_StandAim`, completed with the weapon name, e.g. `Ub_StandAimThompson`).

A soldier goes from one state to the next gradually, as the original (Mac client `AnimationStateMachineInstance::updateState`, `BoneAnimation::applyOnSkeleton`; not compared with a recording). The skeleton keeps its last pose. In a new state a weight starts at 0 and grows by the state's `setMorphFactor <per second>` (5 where the data give none; over 1000: 1 at once), and every frame turns and moves the bones that the state's animation has from where they are towards it by that weight. Lower and upper body each have their own. Our choice: no blend for a soldier not drawn for 0.25 s, back from the dead, or when the view changes between first and third person. The weapon's own skeleton (bolt, magazine) still switches at once.

Weapons' own skeletons (`Weapon…` states) go at once: fire, reload, clip and out-of-ammo states all have 10000. Only the Allied grenade's five (stand, walk, run, idle, deploy) leave it at 5; the viewer does not blend those.

`set3pAnimationSpeed <state> <speed>` and `set1pAnimationSpeed` (`animations/*animationstweaking.con`) replace the speed of a state's first and second animation. One retail line has `--1.0`: we skip it.

The viewer plays the first animation of each state, looping. A state's speed is cycles of its animation per second, however many frames that has (Mac client `AnimationStateMachineInstance::updateState`, `BoneAnimation::applyOnSkeleton`; the data agree: one state's reloads of 35 and 181 frames share a speed, and the Thompson's firing arms run at 10, its rounds per second). Between frames rotations take the short way: 81 first-person animations store a turn as q and then −q. All parts of a soldier share one phase: with their own, the hands slid along the gun, which they grip to the millimetre in the data. A negative speed plays backwards (`Lb_RunBackward` -1.6, `Lb_ClimbLadder1B` -5.6). The legs run at their own state's speed (before 2026-11-14 at the item's first state's, so `Lb_RunBackward` ran forwards). Transitions, idles and weapon selection are not implemented.

## Soldier root

Biped animations (`Bip01` root) are in 3ds Max space: up is −z, facing +y, the feet near z = −0.1 and the pelvis at z = −1.0. `pose()` keeps the animated root and turns everything a quarter turn about x, mapping (x, y, z) to (x, −z, y). The result is Y-up, facing +z, standing on the object origin, with no further turn when drawn.

## Held weapons (unverified)

Hand weapons have their own skeleton:
- The root is `Bip01 R Hand`. It is the hand's local transform from the soldier rig (translation 0.305 along the forearm) and is not used.
- A main bone (`Base`, `Thompson`, `Bar1918`; `useSkeletonPartAsMain`) is a child of the root, with parts under it (`trigger`, `mag`, `clip`; `bindToSkeletonPart` on the child template). Bone names may be padded with spaces (`"SIKTE     "`, the scope of the K98 and No4 sniper rifles, bound as `SIKTE`): both readers drop them.
- The soldier skeleton has a `Thompson` bone under `Bip01 R Hand` with the same local transform as `thompson.ske`'s main bone.

We draw each part at:

`soldier hand × main bone local × locals below it × R_y(180°)`

Without the 180° turn the barrel points back through the body and the left hand sits on the barrel axis behind the grip. With it, the left hand is on the forestock (M1 Garand: butt 0.29 m behind the grip, left hand 0.27 m ahead, muzzle 0.82 m ahead). The turn is fitted, not explained. It turns each part's mesh, not its bone offset: turning the offsets too put the Colt's slide 4 cm behind the frame (barrel bare, slide over the hand) and the MP40's magazine under the pistol grip. With the turn last, the slide's front meets the muzzle, the hammer sits at the slide's rear and the MP40's magazine hangs from its well.

Upper-body states are per weapon: `copyState2 <new> <from> [<3p> <speed> <1p> <speed>]` copies the state just created, replacing `<from>` in its name and animation paths (e.g. `Ub_StandAimThompson` → `Ub_StandAimBar1918`, with the `bar1918` animations when they exist). There are 1,217 calls. `copyState` takes the same arguments for weapons that borrow another's third-person animations (`K98`, `K98Sniper`, `No4Sniper` from `No4`; `Panzershreck` from `Bazooka`; `WalterP38` from `Colt`); until it was read those weapons had no arm, fire or reload states. Weapon states (`Weapon*`, which pose the weapon's own skeleton) use the weapon's own animation when it exists (`WalterP38Reload.baf`), else the borrowed one (`WlaterP38OutOfAmmo.baf` is misspelt in the archives, so the Walther locks its slide with the Colt's animation).

## Fire and reload

Per weapon, from the Thompson states through `copyState2`:

| State | Plays | When |
|---|---|---|
| `Ub_Fire<w>` / `Ub_LieFire<w>` | looping (`c_AsmLooping`); `fireOnce` weapons once from the shot (their weapon states are `c_AsmPlayOnce`, copied from `WeaponFireDetonator`) | while shots come within 1.5 rounds' interval (at least 0.25 s; ours) |
| `Ub_StandReload<w>` / `Ub_LieReload<w>` | once (`c_AsmPlayOnce`) | from the start of a reload; for bolt-action rifles also after each shot |
| `WeaponFire<w>`, `WeaponReload<w>` | on the weapon's own skeleton (bolt, magazine) | the same moments |

Reloads (the arms and the weapon's own animation) are stretched to the weapon's `reloadTime`. (Our choice: the state's own speed, 0.4, gives 2.5 s.) The upper body runs at its own speed and start time while the legs keep theirs; `pose()` takes one frame per animation. Conditional transitions (`addTransitionOne c_PIFire …`) are not interpreted; `addTransitionWhenDone` (with `setActiveState` and `setOtherState c_AsmWeaponState`) is followed for play-once upper-body states, chaining bolt-action rifles (`Ub_FireNo4`, `Ub_FireK98`, sniper and prone states) into their bolt-cycling reload state and weapon skeleton animation (`Ub_StandReload*` + `WeaponReload*`).

## Movement states

Swimming, ladders, free falls, parachutes and jumps replace the walking states (`AnimationStatesSwim`, `Climb`, `Parachute`, `Jump`):

| Situation | Lower / upper state | Weapon |
|---|---|---|
| swimming forward / backward / still | `Lb_` / `Ub_SwimForward`, `SwimBackward`, `Floating` | hidden (`c_AsmHideWeapon` on the lower state) |
| on a ladder: up / down / holding on | `ClimbLadder1`, `ClimbLadder1B` (speed -5.6, backwards), `ClimbLadderIdle1` | hidden |
| free fall past 8 m/s, over 10 m up | `ParachuteFall` (the explosion fly animation) | hidden |
| parachute open | `Lb_ParachuteIdle`, upper body unchanged | held |
| in the air up to 1.5 s after a jump | `Lb_StandJump` / `Lb_RunJump`, once from the jump | held |
| just taken in hand | upper `Ub_StandRaiseWeapon<w>`, `CrouchRaise…`, `LieRaise…`, once, 1 s; a shot cuts it short | held |

Shortcuts: one climb cycle loops (the start, end and exit states are not played), as do the swim states without `Lb_StartSwim` / `Lb_EndSwim`; in first person the arms take the same upper states.

## Weapon after a reload

`WeaponReload<w>` ends in `StopDummyState`; we then leave the weapon at its skeleton's rest pose. Checked on the Colt and Walther P38: the slide (`mantel`) is forward at rest and at the last reload frame, back in the first 60 of 156 frames and in `<w>OutOfAmmo.baf` (played once from the last shot and held when the magazine and every spare are empty: an empty magazine with spares reloads at once). A maintainer report of the slide always looking back was the part placement above, not the states.

## First person

- **Parts drawn:** the soldier template's `1p*` children (hands) and `*1PBody` (sleeves). The third-person body is hidden.
- **Animations:** each state's second `addAnimation` is its first-person one (`1PStandAimThompson.baf`). `copyState2`'s fifth argument names the weapon used for it.
- **Placement:** the rig hangs from the camera at the eye, offset by the soldier's `center1pHands` (−0.12/−1.56/0.1) plus the held weapon's `soldierCameraPosition` (DP −0.03/−0.02/−0.07, Colt 0.02/−0.05/0.2; none: 0), along the camera's axes (Mac client `BFSoldier::updateAnimations`, `enableItem`). On a weapon change the original moves a quarter of the way there each update, and zoomed it uses `soldierZoomPosition` and multiplies the field of view by `soldierZoomFov`; ours switches at once and does neither. It is posed with the 1p arm animation only, the legs left at rest (our choice: with their 3p animation the gun rose into view).
- **Drawing:** the rig and weapon are drawn after the scene, over a cleared depth buffer, with a 5 cm near plane and `set1pFov` (0.47) as their own vertical field of view, in the scene's projection otherwise (`BStandardMesh::setFieldOfView`).
- **Checked** on a maintainer capture of the original client (Berlin, explosive pack, 1280 wide): the pack's top right corner at about (945, 500) and the right hand at (1000, 600); ours at (950, 480) and (990, 590). An earlier fit by eye (0.75 rad, no x, no weapon offset) put the corner at (1010, 420) and showed the cut end of the left sleeve.

## Camera shake

`animations/AnimationStatesCameraShakes.con` and the walking, crouching and lying states give their states up to three shakes, played one after the other (`AnimationStateMachine.setCameraShake<what> <slot 0–2> …`):

| Call | Values |
|---|---|
| `Pitch`, `Yaw`, `Roll` | degrees, radians a second |
| `LeftRight`, `UpDown`, `InOut` | metres, radians a second |
| `FadeIn`, `FadeOut` | share of the shake gained / lost a second; no `FadeIn`: whole at once; no `FadeOut`: as long as the state lasts |
| `MinFactor` | the share does not go below it |
| `TimeToShake` | seconds it lasts, counted again from each new call of the state |

Each is value × share × sin(time × speed), in the camera's own axes (Mac client `AnimationStateMachineInstance::getCameraShakeTransform`). A soldier has three machines (`BFSoldier::updateCameraShake`): the lower body's state (walking: 8 cm up and down), the upper body's (firing, a sniper's aim) and one for what happens to him; in a vehicle only the last:

- `BigExplosion` for every soldier inside an explosion's radius (`GameClient::handleExplosion`); `SmallExplosion` is never used;
- `HitShake`, `DieShake` when hurt or killed (`BFSoldier::handleDamage`);
- `FireMachineGunShake` on each shot of a gun with `setFireCameraShakeAnimationState` (all name it; ship and aircraft guns, the Browning).

Shots keep to the still camera (`FireArms::Fire` takes the camera's own transformation), so a sniper's cross drifts off his aim by up to a quarter of a degree.

`engine/shake.*` plays them, in the views from the eye. **Unverified:** whether the first-person arms shake with the view (ours do, so they stand still on the screen), the views from outside (ours do not shake), and the factor on the walking states (`setCameraShakeFactor`, no script calls it; 1 here).
