// Physics (ADR 0004): Jolt owns rigid bodies, contacts and collision queries; the Refractor vehicle parts
// (Spring wheels, Engine) are ours and act on Jolt bodies as forces. Spec: docs/formats/vehicles.md
#pragma once
#include <array>
#include <map>
#include <memory>
#include <utility>
#include <set>
#include <string>
#include <vector>
#include "conscript.h"
#include "mat.h"
#include "scene.h"
#include "sm.h"
#include "terrain.h"

namespace obf {

// The original's world gravity (BasicPhysicsSystem's default, -14.73 m/s^2 in the Linux server decompilation; no
// retail script changes it): about 1.5 g. Projectiles, soldiers, vehicles and particles all fall at it.
constexpr float kGravity = 14.73f;

struct WheelDef {
    float pos[3] = {};          // wheel centre hanging free, vehicle space
    float local[3] = {};        // the same in the part it hangs on
    float radius = 0.4f;
    float strength = 25, damping = 5;  // setStrength / setDamping
    float steer_deg = 0, steer_rate = 0;  // RotationalBundle on c_PIYaw above the spring: max angle, deg/s
    bool driven = false;        // under the Engine, with c_PGFEngineGrip
};

// Wing: a flat surface pushing along its normal (local y). Control input deflects it (flap lift).
struct WingDef {
    float pos[3] = {}, normal[3] = {0, 1, 0};  // force point (position + setPositionOffset), vehicle space
    float ahead[3] = {0, 0, 1};                // local z: a positive angle tips the normal towards it
    float offset = 0, ratio = 1;               // setPitchOffset (degrees), setWingToRegulatorRatio
    float lo = 0, hi = 0;                      // setMinRotation / setMaxRotation, degrees
    bool reset = false;                        // setAutomaticReset: the angle follows the input; else the input sets its speed
    bool keeps = false;                        // rememberExcessInput: input beyond full is not lost, it holds the surface longer
    float lift = 0, flap = 0, regulate = 0;    // setWingLift, setFlapLift, setRegulateToLift (always 4.91 in retail)
    int input = 0;                             // setInputToPitch: 0 none, 1 c_PIPitch, 2 c_PIRoll, 3 c_PIYaw
    float sign = 1, rate = 4;                  // direction (sign of setAcceleration), full deflections per second (setAcceleration with reset, else setMaxSpeed)
    float range = 0;                           // degrees at full deflection (drawing)
};

// An aircraft or ship Engine (c_ETPlane, c_ETShip): pushes at its place along its own axis.
struct PropDef {
    float pos[3] = {}, axis[3] = {0, 0, 1};
    float torque = 1, differential = 1, rate = 1;  // rate: its input per second (roll setMaxSpeed / setMaxRotation)
    float low = -1;                                // its least input (roll setMinRotation / setMaxRotation): astern
    float fade = 100;                              // setNoPropellerEffectAtSpeed, m/s
    bool ship = false;                             // pushes only under water; an aircraft's only above
};

// FloatingBundle: a buoyant column from pos down setHullHeight; lifts setFloatMaxLift x mass x submerged fraction.
struct FloatDef {
    float pos[3] = {};
    float height = 1, lift = 0;
};

// A moving part, drawn through build_object's JointFn. Generic joints follow an input per axis (yaw, pitch, roll):
// absolute inputs drive towards min/max, mouse-look inputs move at setMaxSpeed and stop at the limits.
struct JointDef {
    enum Input { None, Pitch, Roll, Yaw, Throttle, LookX, LookY, Gear };  // Gear: a LandingGear part, moved by set_gear
    Input input[3] = {None, None, None};
    float mn[3] = {}, mx[3] = {}, speed[3] = {}, sign[3] = {1, 1, 1};
    float accel[3] = {1e6f, 1e6f, 1e6f};  // |setAcceleration|, degrees/s2: how fast a part on a look input gets to input x speed
    bool reset = false;
    int wheel = -1, wing = -1;  // wheels spin and ride their springs; wings show their deflection
    bool propeller = false;     // spins with the throttle
    int seat = 0;               // the seat whose controls move it (look inputs)
};

// The first FireArms with a projectile in a vehicle tree, and that projectile. Spec: docs/formats/weapons.md
struct WeaponDef {
    std::string name;                   // lower-case FireArms template: its drawn part is the muzzle
    float velocity = 0, interval = 0.1f;  // velocity (m/s); 1 / roundOfFire (rounds per second: Sherman 0.35, MG42 15)
    float ttl = 10, ttl_to = 0;         // projectile timeToLive; CRD_UNIFORM: anything up to ttl_to (flak)
    float heat = 0, cool = 0, heat_delay = 0;  // heatAddWhenFire a shot (full at 1), coolDownPerSec, timeDelayOnOverheat; 0: never hot
    float gravity = 1;                  // projectile gravityModifier: x the world gravity (bullets 0, a bazooka's rocket 0.2)
    float from[3] = {};                 // projectilePosition: where the shot leaves, on the weapon
    bool root_speed = true;             // addRootSpeed: the shot keeps the speed of what carries the weapon
    struct Barrel { float pos[3] = {}, rot[3] = {}; };
    std::vector<Barrel> barrels;        // addFireArmsPosition: numbered barrels, on the weapon (yaw / pitch / roll)
    bool in_turn = false;               // setAsynchronyFire: one barrel a shot, in turn; else all at once, a round each
    int rounds_a_shot() const { return in_turn ? 1 : std::max(1, static_cast<int>(barrels.size())); }
    int material = 0, material2 = -1;   // projectile hit and explosion materials (damage table)
    int item = 0;                       // itemIndex: the number key that takes it in hand
    int mag_size = 0, mags = 0;         // magSize, numOfMag (0: unlimited)
    float reload = 0;                   // reloadTime (s)
    bool fire_once = false;             // fireOnce: one round per trigger pull
    bool clip_only = false;             // allowReloadOnEmptyClipOnly (M1 Garand)
    bool spent = false;                 // changeWeaponWhenNoAmmo, cantSelectWhenNoAmmo: out of the hand once there are none left
    bool detonates = false;             // the Detonator: its trigger sets off the soldier's explosive packs
    bool looks = false;                 // magType 2, binoculars: their trigger places the scout's camera (projectile), no shot
    int ammo_type = 0;                  // ammoType: which supply depots refill it
    float radius = 0;                   // projectile radius: explosion (material2 damage falls off to 0 at it)
    float force = 150;                  // forceOnExplosion: how hard it pushes
    float y_mod = 1;                    // yModOnExplosion: heights count this many times in it (bombs 2)
    float min_damage = 1, lose_from = 0, lose_to = 0;  // minDamage, distToStartLoseDamage, distToMinDamage: hits by distance flown
    std::string end_effect;             // projectile endEffectTemplate (an EffectBundle: explosion sound, later visuals)
    std::string projectile;             // lower-case projectile template (its sound script plays in flight)
    bool bounce = false;                // dieAfterColl 0 with hasCollisionEffect 0 (grenades, mines, explosive packs)
    std::string mesh;                   // that template's drawn mesh (standardmesh/<file>.sm)
    std::string trail;                  // its EffectBundle child (e_PanzShootTrail, e_rocketFume): follows it in flight
    bool networked = false;             // it names a networkable info: the server alone moves it (grenades, mines, packs)
    float near = 0, primer = 0;         // explodeNearEnemyDistance (mines, flak), 0: none; ProximityFusePrimer: not in its first seconds
    bool heals = false;                 // magType 1: a medic pack ("healing type"), fires no projectile
    bool alt = false;                   // setInputFire c_PIAltFire: on the alternate trigger (bombs)
    std::string muzzle;                 // its EffectBundle child (e_MuzzGun): shown at the muzzle on each shot
    int tracer_every = 0;               // setTracerTemplate <projectile> CRD_NONE/<n>/..: every n-th round glows (0 none)
    float muzzle_pos[3] = {};           // that child's setPosition on the weapon
    float cam_pos[3] = {0, 0, 0};       // soldierCameraPosition: first person, added to the soldier's center1pHands
    float zoom_fov = 0;                 // zoomFov: the view's field of view zoomed (radians, as the unzoomed 1.0); 0: no zoom
    std::string scope;                  // setScopeIcon with useScope 1: the overlay seen through it (menu/texture/..., no extension)
    bool shakes = false;                // setFireCameraShakeAnimationState: each shot shakes its gunner's view (they all name FireMachineGunShake)
    float fire_delay = 0;               // fireDelay: seconds from the trigger to the round (grenades, mines, packs)
    float charge = 0;                   // velocityDependentOnHeat: strength gained in 1/30 s of the alternate trigger (heatAddWhenFire)
    float hide = 0;                     // hideDuringFireTime: seconds the hand is empty once it is thrown
    float unzoom = 0;                   // unZoomBetweenFireTime: zoom dropped this long after a shot (bolt action)
    bool recoils = false, recoil_back = false;  // setHasRecoilForce; setGoBackOnRecoil: the view comes down again after the last shot
    float recoil_up[2] = {}, recoil_side[2] = {};  // setRecoilForceUp / LeftRight, CRD_UNIFORM: from, to
    // Deviation (hand weapons; spec weapons.md): setFireDev max / per shot / decay, setMinDev, setDevMod by pose
    // (stand, crouch, lie), setSpeedDev and setTurnDev max / two inputs / decay, setMiscDev max / in the air / decay
    float fire_dev[3] = {}, min_dev = 0, dev_mod[3] = {1, 1, 1}, speed_dev[4] = {}, turn_dev[4] = {}, misc_dev[3] = {};
};

// A crew position: the vehicle's own PlayerControlObject (seat 0, the driver) or one nested in it (gunners, passengers).
struct SeatDef {
    std::string name;            // lower-case PlayerControlObject template
    WeaponDef weapon;            // its first FireArms on the fire trigger; empty name: unarmed
    WeaponDef alt;               // its first FireArms on the alternate trigger (a bomb rack); empty name: none
    struct Gun { WeaponDef def; int nth = 0; bool alt = false; };  // nth: which visit of its template (as JointFn)
    std::vector<Gun> guns;       // all its FireArms: those on one trigger fire together (a destroyer's two turrets)
    float exit[3] = {-2, 0, 0};  // setSoldierExitLocation, vehicle space
    float pos[3] = {};           // its SeatObject, vehicle space (at rest)
    Mat4 at = Mat4::identity();  // the SeatObject's transform, vehicle space (at rest)
    std::vector<std::pair<std::pair<std::string, int>, Mat4>> above;  // the moving parts it hangs from (key into joints), and where they rest
    int show = 0;                // seatFlags: 0 hidden (inside), 1 sitting (full body), 2 half body, 3 standing
    std::string lower, upper;    // seatAnimationLowerBody / UpperBody, lower-case; empty: by `show`
};

struct VehicleDef {
    float mass = 1000, drag = 0;
    float torque = 0, differential = 1;  // Engine setTorque / setDifferential
    int gears = 1;                       // setNumberOfGears, 1-5
    float gear_up = 0.7f, gear_down = 0.3f;  // setGearUp / setGearDown: engine states that shift (Mac client defaults)
    float throttle_rate = 0;             // engine input change per second (the Engine's roll setAcceleration /
                                         // setMaxRotation); 0: follows the throttle at once
    bool tracked = false;       // c_ETTank: the engine turns the hull (setInputToYaw) instead of steering wheels
    float turn_rate = 0;        // deg/s at full steer, tracked only
    bool plane = false;         // c_ETPlane: the engine is thrust, wheels roll freely
    bool ship = false;          // has a c_ETShip engine: propeller thrust only in water
    bool fixed = false;         // no wheels, wings or floats but an armed seat: a stationary gun (MG nest, AA, artillery, a
                                // static ship); its body stays where it was placed, its turret joints still turn
    std::vector<PropDef> props;  // aircraft and ships
    std::vector<FloatDef> floats;
    std::map<std::pair<std::string, int>, JointDef> joints;  // (lower template name, occurrence) as JointFn
    float exit[3] = {-2, 0, 0};  // setSoldierExitLocation, vehicle space
    float hitpoints = 100;
    float push_mod = 1, push_max = 300;  // explosionForceMod, explosionForceMax
    float angle_mod = 0;         // ObjectTemplate.angleMod: 1 (aircraft) hits do the same at any angle
    float speed_mod = 0.05f;     // ObjectTemplate.speedMod: collision damage per (m/s)^2 (the Mac client's Armor default)
    int material = 0;            // the PlayerControlObject's material: armour where no face is hit
    std::vector<float> armor;    // triangles (9 floats), vehicle space: the parts' projectile collision blocks
    std::vector<int> armor_material;  // per triangle
    WeaponDef weapon;            // empty name: unarmed
    std::vector<SeatDef> seats;  // [0] the driver
    std::vector<WingDef> wings;
    std::vector<WheelDef> wheels;
    std::vector<float> hull;    // xyz points, vehicle space
    // End (in floats) of each part's points in hull: one convex hull per part, joined as a compound (a carrier's deck
    // and island, a tank's hull and turret). Empty: one convex hull of all points.
    std::vector<size_t> hull_split;
    float box[3] = {};           // the hull mesh's width, height, length, for drag and inertia
    std::vector<float> keel;     // its first collision block's points: the lowest tells how deep it sits in water
    float inertia_mod[3] = {1, 1, 1};  // inertiaModifier
    float turn_inertia = 0;     // about the vertical, over the mass, as the original takes it: a third of width^2 + length^2
};

// A land vehicle's Engine (cars and tanks; docs/formats/vehicles.md#engine-model-implemented-partly-verified).
struct EngineState {
    float state = 0;  // engine state, -1 .. 1.2: the driven wheels chase state x ratio
    float input = 0;  // throttle as the engine sees it (ramped)
    int gear = 1;
    float load = 0;   // the wheels' pull on the engine: state goes to 2 (input - load)
    float pull = 0;   // m/s^2 on the hull, held until the next update
    float wait = 0;   // s until then: the original updates 30 times a second, and its top speeds depend on it
};
// Speed per unit of engine state in `gear`, m/s: differential x 3.5 / the gear table at gear / gears.
float engine_ratio(const VehicleDef& d, int gear);
// One step of dt at forward speed v (m/s): updates state, input and gear; returns the pull, m/s^2 along the hull
// (negative: the engine holds the vehicle back), before wheel grip.
// steer (tracked vehicles, -1 .. 1) runs one track faster and the other slower or backwards, which slows the hull.
float engine_pull(EngineState& e, const VehicleDef& d, float throttle, float v, float dt, float steer = 0);

// FireArms / HandFireArms template and its projectile; empty name if it has none.
WeaponDef weapon_def(const Con& con, const std::string& name);

// Walks an object template tree (first LodObject child only). Throws if it has no hull geometry.
// What setInputToYaw / Pitch / Roll name: a c_PI* constant, or its number (stationary machine guns: 4)
JointDef::Input player_input(const std::string& s);
VehicleDef vehicle_def(const Con& con, const Vfs& vfs, const std::string& name);

class Physics {
public:
    // water_level: sea surface height (Terrain.con waterLevel); floats need it.
    Physics(const Heightmap& hm, float world_size, float water_level = -1e9f);
    ~Physics();
    // Whether add_scene builds static collision for the item.
    static bool collides(const DrawItem& item);
    // Static collision for placed .sm meshes (last collision block); returns bodies added.
    // ladders: object templates in collision group c_CGLadders (lower case); their placed boxes become climbable.
    size_t add_scene(const std::vector<DrawItem>& items, const Vfs& vfs, const std::set<std::string>& ladders = {});
    void add_ladder(const float lo[3], const float hi[3]);  // a climbable world box
    size_t ladders() const;
    void add_static(const std::string& key, const CollisionMesh& mesh, const Mat4& world);
    int add_vehicle(const VehicleDef& def, const Mat4& world);
    // Inputs in [-1, 1], named after Refractor's c_PI*: yaw +1 = right (cars steer, tanks turn, rudders); roll +1 = right
    // wing down; pitch +1 = nose down (stick forward).
    void drive(int vehicle, float throttle, float yaw, float pitch = 0, float roll = 0);
    void set_gear(int vehicle, bool up);  // an aircraft's landing gear and its hatches (drawing) go there at their own speeds
    void set_propellers(int vehicle, const EngineState& e);  // as a server has them: input and state
    void reset_vehicle(int vehicle, const Mat4& world);  // back at `world`, at rest, controls and parts reset
    void set_velocity(int vehicle, float x, float y, float z);
    // Networked play. spin: rad/s, world. part_angles: yaw, pitch, roll in
    // degrees of the parts that have moved (joint()'s), by name, the first of each; setting one turns all of its name.
    void spin(int vehicle, float out[3]) const;
    void set_motion(int vehicle, const Mat4& world, const float velocity[3], const float spin[3]);
    std::map<std::pair<int, std::string>, std::array<float, 3>> part_angles(int vehicle) const;  // by seat and template
    // The same parts' turning speeds, of 16 x setMaxSpeed: how the original sends them.
    std::map<std::pair<int, std::string>, std::array<float, 3>> part_rates(int vehicle) const;
    EngineState engine(int vehicle, float& steer) const;  // steer: what the engine turns the hull by (tanks), else 0
    // By Spring template and occurrence (as joint()): its place in its part, and how far it is pushed up.
    std::map<std::pair<std::string, int>, std::array<float, 4>> springs(int vehicle) const;
    // The wheels' grip on the hull: how far below its origin they touch the ground, and VehicleDef::turn_inertia.
    std::array<float, 2> footing(int vehicle) const;
    void set_part_angle(int vehicle, int seat, const std::string& name, const std::array<float, 3>& angle);
    void look(int vehicle, float x, float y, int seat = 0);  // c_PIMouseLookX / Y in [-1, 1]: that seat's turrets and guns
    void aim(int vehicle, float right, float down, int seat);  // look() for a bot: that many degrees to go, at most full input, slowing in time
    // Local transform of a moving part for build_object (identity for parts that do not move).
    Mat4 joint(int vehicle, const std::string& name, int occurrence) const;
    Mat4 seat_at(int vehicle, size_t seat) const;  // the SeatObject's transform now, vehicle space: it turns with its turret
    // Metres of ground its track has run over (drawing), on the side of x: below 0 left, above right, 0 both sides' mean.
    float track_run(int vehicle, float x) const;
    void step(float dt);  // fixed 60 Hz substeps
    Mat4 transform(int vehicle) const;
    float speed(int vehicle) const;  // m/s
    bool touching(int vehicle) const;  // its hull touches something, or it lies at rest
    void velocity(int vehicle, float out[3]) const;  // m/s, world

    // Projectiles: ballistic points (gravity), tested against the world each step; never hit `ignore_vehicle`.
    struct Hit {
        int vehicle = -1;     // or -1: terrain, water, static objects
        int character = -1;   // a soldier hit; height: above its feet (head, chest or limbs)
        float height = 0;
        int armor = -1;       // material of the armour face hit (vehicles), else -1
        float cos = 1;        // |cosine| between the shot's path and that face's normal
        float normal[3] = {}; // of what it hit; 0: nothing, its time ran out
        int material = 0, material2 = -1;
        int tag = 0;          // as given to fire (the game uses the shooter's team)
        float pos[3] = {};
        float radius = 0;     // explosion radius as given to fire; also reported when the shot's time runs out
        int shot = -1;        // the id fire returned
    };
    // Returns the shot's id. bounce (dieAfterColl 0): bounces off whatever it meets and comes to rest, until its
    // time runs out or explode(); no hit on contact.
    int fire(const float pos[3], const float vel[3], int material, int material2, float ttl, int ignore_vehicle = -1,
             int ignore_character = -1, int tag = 0, float radius = 0, bool bounce = false, float gravity = 1);
    // Another's shot, moved by what the server tells: on its way to `pos` over `time`, meeting nothing, until explode()
    void lead(int id, const float pos[3], float time);
    bool shot_position(int id, float out[3]) const;  // false once it is gone
    void fuse(int id, float near, float after);      // it bursts that near to a moving vehicle's centre, not in its first `after` seconds
    void explode(int id, bool blast = true);         // ends it at the next step (a hit there if it has a radius); no blast: gone
    // Crews in seats that show them can be shot, where their vehicle's armour does not cover them: who sits where, told
    // before each step. `at`: the soldier's feet, vehicle space.
    struct Seated { int character = -1, vehicle = -1; Mat4 at; bool sitting = false; };
    void set_seated(std::vector<Seated> crew);
    bool shielded(int vehicle, const float a[3], const float b[3]) const;  // its armour lies between the two
    std::vector<Hit> take_hits();                       // since the last call
    // Whether a standing soldier with his feet at `from` can walk dx, dz (half a metre or so), other soldiers aside: up a
    // step or a slope, through a door, down a drop of at most 2 m. to: where his feet end.
    bool foothold(const float from[3], float dx, float dz, float to[3]) const;
    // Nothing between a and b except the given soldiers and vehicle (the looker and its target).
    bool line_of_sight(const float a[3], const float b[3], int ignore_character, int target_character, int target_vehicle,
                       int ignore_vehicle = -1) const;  // ignore_vehicle: the one the looker sits in
    // How far along unit vector d from a something solid is, up to `far`
    float distance(const float a[3], const float d[3], float far, int ignore_character) const;
    // Where a soldier can appear at p: there, or when another stands there the nearest free ground up to 2.8 m off, not
    // behind a wall. aboard: p belongs to a ship, whose hull of ours can be solid where the real one has a deck or a
    // bridge: out of it, up to 3 m up and 5.6 m off, else on the lowest top over that. p itself when there is no place.
    void free_place(const float p[3], bool aboard, float out[3]) const;
    void projectiles(std::vector<float>& out) const;
    // Hull impacts of vehicles since the last call: against the terrain or a static object (wheels are rays and never
    // count), or entering the water (vehicles that are not ships). speed: the vehicle's speed at impact; cos: |cosine|
    // between its velocity and the contact normal. Vehicle against vehicle: one per vehicle, speed and cos of the one
    // relative to the other.
    struct Crash {
        int vehicle = -1;
        int other = -1;  // the vehicle it hit
        float speed = 0, cos = 0;
        float pos[3] = {};
        bool water = false;
        int material = -1;  // the static mesh face's MaterialManager id; -1: the terrain (or unknown)
    };
    std::vector<Crash> take_crashes();    // position and velocity (6 floats) per live projectile
    void projectile_ids(std::vector<int>& out) const;   // fire's id per live projectile, in the same order

    // Soldiers: a 1.8 m capsule (Jolt CharacterVirtual) standing at feet position (x, y, z). It walks on the terrain,
    // static meshes and vehicles, steps up 0.4 m, falls, jumps, and swims at the surface.
    int add_character(float x, float y, float z);
    void walk(int character, float vx, float vz, bool jump);  // wanted horizontal velocity, m/s
    // The same for a person's soldier, once per step: its feet and the air limit how fast it gets there.
    void steer(int character, float vx, float vz, bool jump, float dt);
    void place_character(int character, float x, float y, float z, int aboard = -1);  // aboard: the vehicle it moves with
    // An explosion's push, as a change of speed (m/s): from where it went off, or from the edge of the vehicle's sphere
    void push_vehicle(int vehicle, const float from[3], const float by[3]);
    void push_character(int character, const float by[3]);
    void move_character(int character, const float pos[3], const float velocity[3]);  // and it walks on at that velocity (world, as character_velocity)
    bool rides(int character, int vehicle) const;  // carried along by it: on its deck, or in the air off it
    void set_character_active(int character, bool active);    // inactive: not simulated (in a vehicle)
    void drop_body(int character);  // dead: falls on with the speed it had, nothing in the way of others, until it lies still
    void kill_character(int character);                       // out of the world for good (shots pass)
    void character_position(int character, float out[3]) const;
    void character_velocity(int character, float out[3]) const;  // m/s, world (riding a deck: the deck's included)
    // 0 stand (1.8 m), 1 crouch (1.2 m), 2 prone (0.7 m capsule; shortcut: upright, not lying along the body).
    // False, posture kept, when there is no room (standing up under a low roof).
    bool set_posture(int character, int posture);
    // Parachute: quadratic drag on the fall, k = setParachuteDrag / mass (24 / 100: about 6.4 m/s); closes on landing.
    void open_parachute(int character, float k);
    bool parachute_open(int character) const;
    // Speed at the last touch-down since the last call, 0 if none or under a parachute; its cosine with the ground's normal, and how far below
    // the ground (or ladder, water, spawn point) he left it was.
    float take_landing(int character, float* cos = nullptr, float* drop = nullptr);
    void character_steps(int character, unsigned& jumps, unsigned& landings) const;  // running counts (landings above 3 m/s)
    bool character_swimming(int character) const;  // in water deep enough to swim
    bool character_climbing(int character) const;  // on a ladder, moving up or down
    int character_ladder(int character) const;     // 1 climbing up, -1 down, 2 holding on, 0 off a ladder
    bool character_on_ground(int character) const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace obf
