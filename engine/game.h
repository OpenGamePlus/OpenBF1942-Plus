// The game layer: vehicles, soldiers, bots, weapons, damage, conquest, AI, the scripted --shot demos and the
// camera that follows the player. No SDL or GL: renderers read the scene and the soldier views.
// Rules and their status: docs/formats/vehicles.md, docs/formats/weapons.md.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include "conscript.h"
#include "conquest.h"
#include "cover.h"
#include "effects.h"
#include "damage.h"
#include "hud.h"
#include "mat.h"
#include "nav.h"
#include "physics.h"
#include "sai.h"
#include "scene.h"
#include "shake.h"
#include "terrain.h"
#include "vfs.h"

namespace obf {

// A map list (--maplist): game.addLevel <level> <mode> <mod> lines as the original's Settings/maplist.con; mode
// GPM_CQ / GPM_CTF / GPM_TDM / GPM_COOP / GPM_OBJECTIVEMODE (or the plain names). Each entry is {level, mode, mod}.
std::vector<std::array<std::string, 3>> read_maplist(const std::string& path);

// A level as every executable loads it before making a Game of it. The Game keeps references into it.
struct Level {
    Vfs vfs;
    TerrainInfo info;
    Heightmap ground;
    Con con{vfs};
    std::vector<DrawItem> scene;
    std::vector<SpawnPoint> spawns;
    std::map<std::string, int> skipped;  // what could not be drawn, by reason (build_scene)

    // objects false: the terrain alone, `con` left empty
    Level(const std::string& dir, const std::string& mod, const std::string& name, const std::string& mode, bool objects = true);
    Level(const Level&) = delete;
    Level& operator=(const Level&) = delete;
    void place();  // makes scene and spawns from con's instances again, after a change to them
};

struct GameOptions {
    std::string drive;       // --drive: a vehicle in front of the camera, driven unless playing
    std::string play;        // --play: team "1" / "2" or a soldier template
    int kit = 1;             // 0 scout, 1 assault, 2 anti-tank, 3 medic, 4 engineer
    bool fire_ahead = false; // vehicle demo: gun straight ahead, no steering
    bool shot = false;       // --shot: scripted demos, game time is simulated
    int score_limit = 0;     // --score-limit: game.serverScoreLimit (TDM), 0 none as the retail default
    float time_limit = 0;    // --time-limit, in minutes: game.serverGameTime (unit unverified), 0 none as the retail default
    // --friendly-fire, percent: game.serverSoldierFriendlyFire, ...VehicleFriendlyFire and both ...OnSplash at once
    // (retail ServerSettings.con: 100 each); the server scales damage to the shooter's own team by it, clamped to 0-200 %
    float friendly_fire = 1;
    float spawn_time = 20;   // --spawn-time, game.serverSpawnTime (retail 20), see respawn_wave
    float ticket_ratio = 1;  // --ticket-ratio, percent: game.serverTicketRatio (retail 100), of the level's tickets
    int max_players = 32;    // --max-players: game.serverMaxPlayers (retail 32); bots fill the places the player leaves
    // A skirmish's settings (skirmish()); the defaults are a server's (serverCoopAiSkill 75, team ratios 1)
    float ai_skill = 0.75f;           // 0-1: how well bots aim
    float team_ratio[2] = {1, 1};     // axis : allied players
    float look_every = 0.3f;          // seconds between a bot's looks for a target
    float bot_share = 1;              // times the single player script's player limit
    int death_cost = 1;               // tickets the player's death costs (a bot's: 1)
    std::string player_name = "Player";  // the profile's game.setPlayerName
    bool nav_check = false;  // --nav-check: also generate the infantry grid where the level has a map, print how far they agree
    // Networked play: a server's game has no local player, people take places among the bots (add_human); bots false: the
    // places nobody took stay empty.
    bool server = false, bots = true;
    // The game of a client's window: it shows what a server shows (show()) and decides nothing but how its own soldier walks.
    bool client = false;
    bool spawn_screen = false;  // the player chooses where to appear and with which kit, from the start (Game::spawn); false: at once, anywhere
    // The skirmish screen's sliders (1 easy .. 4 impossible) and percentage of bots, for the player's team 1 / 2, as the
    // Mac client's SingleplayerMenu::convertSinglePlayerSettings. cpu_percent: in the original the share of time the AI may
    // use. shortcut: ours needs no limit, so it sets how often bots look for targets: 0.3 s (guessed) at the retail 20 %.
    void skirmish(int team, int skill, int ratio, int lives, int bots_percent, int cpu_percent = 20);
};

// What a bot's shots stray more than a person's, in cm per metre (WeaponFireArm::setBotSkill): `since` seconds after it
// took that target; own: the weapon's (weaponTemplate.deviation); from: more against soldiers, by the seat it fires from.
constexpr float aim_error(float skill, float since, float own = 5, float from = 0) {
    const float wait = (1 - skill) * 10 - since;  // deviationCorrectionTime: 10 s in all retail data
    return from * (1 - 0.75f * skill) + ((1 - skill) * 0.25f + (wait > 0 ? wait * 0.1f : 0.0f)) * own;
}

// Where bots look for a soldier and turn to him, over his feet, standing or lying: the original's first look is at the
// object's own place (BotMain::sense). Their shots go round another height (think(), at the shot).
constexpr float kAimHeight = 1;

// The fire a bot is under, as the original AI reckons it (BotMain::updateMemory): each shot of the other side from within
// 50 m, and each that strikes within 10 m, is worth the weapon's weaponTemplate.setStrength Infantry, ten times that if it
// hits, less as 1 / (1 + its age), and is forgotten after 5 s, or 60 s / the shots remembered if that is sooner.
struct UnderFire {
    std::vector<std::pair<float, float>> shots;  // when, worth
    void shot(float t, float worth) { shots.push_back({t, worth}); }
    float at(float t) {
        const float kept = std::min(5.0f, 60.0f / static_cast<float>(std::max<size_t>(1, shots.size())));
        shots.erase(std::remove_if(shots.begin(), shots.end(), [&](const auto& s) { return t - s.first > kept; }), shots.end());
        float sum = 0;
        for (const auto& [when, worth] : shots) sum += worth / (1 + t - when);
        return sum;
    }
};

// How far bots see on a level, in metres: aiSettings.viewDistance, else half the players' view distance (Setup::setViewDistance).
float bot_sight(const Con& con);

// Whether a soldier's eyes take in something `off` degrees beside where they look, `far` of his sight away: a field
// 100 degrees wide to half of it, 60 to three quarters, 30 beyond (BotMain::sense).
constexpr bool in_view(float off, float far) { return (off < 0 ? -off : off) <= (far < 0.5f ? 50 : far < 0.75f ? 30 : 15); }

// When one who died then comes back. The dedicated server (gameStatusPlaying) lets a wave go in `every` seconds
// (game.serverSpawnTime) after the last, which lasts 5 s itself; who has been dead for less than 5 s waits for the next.
inline float respawn_wave(float died, float every) { return every > 0 ? std::ceil((died + 5) / (every + 5)) * (every + 5) : died + 3; }

// The original's limit on radio messages: seven, then none until 4 s without trying
struct RadioLimit {
    int sent = 0;
    float last = -10;
    bool pass(float t) {
        if (t - last >= 4) sent = 0;
        last = t;
        return sent < 7 && ++sent;
    }
};

// One frame of player input (keys and mouse, already mapped).
struct GameInput {
    float throttle = 0, yaw = 0, pitch = 0, roll = 0;  // vehicles, [-1, 1]
    float look_x = 0, look_y = 0;                      // turrets, mouse motion scaled
    float forward = 0, right = 0;                      // on foot
    bool jump = false, slow = false, fire = false, use = false, reload = false;
    bool alt_fire = false;  // in a vehicle: the alternate trigger (bombs), right mouse button as the original's air.con
    int select = -1;  // number key: kit weapon slot (0-based), -1 none
    bool crouch = false;    // held
    bool prone = false;     // pressed this frame: lie down / get up
    bool view = false;      // pressed this frame: a vehicle from inside / outside
    int radio = -1;         // F1..F8 pressed this frame (0-based): radio menu, then message
    int seat = -1;          // number key in a vehicle: move to that seat (0-based)
    int wheel = 0;          // turned this frame: +1 the next weapon, -1 the previous
    int number = -1;        // of the client's action, which its shots' spread goes by; -1 none
};

struct Tally { int score = 0, kills = 0, deaths = 0; };  // a player's; kills: of the enemy
// A line of the scoreboard
struct ScoreRow {
    std::string name;
    int team = 0, kit = 0, ping = 0;
    Tally tally;
    bool person = false, dead = false, me = false;
};

// Networked play: what a server's game shows of a soldier and of a vehicle (engine/netgame.* carries them).
struct SoldierState {
    int life = 0;              // rises at each spawn; 0: has not spawned yet
    bool human = false, dead = true;
    int team = 0, kit = 1;
    std::string tmpl, name;
    float pos[3] = {}, vel[3] = {}, yaw = 0, pitch = 0;  // degrees; pitch up positive
    float hp = 0;
    int veh = -1, seat = -1;   // index in the vehicle list
    std::string lower, upper;  // animation states
    std::string weapon;        // in hand
    int rounds = -1, mags = -1;  // of that weapon, the loaded magazine among them; -1: no limit
    bool parachute = false;
    int recoil = 0;              // steps of its weapon's kick left
    Tally tally;
    int ping = 0;                // ms; from the server only
    float spawn_in = 0;          // dead: seconds to the next spawn wave
    int spawn_group = 0;         // dead: where it asked to come back
    int killer = -1;             // dead: who killed it (index), with what (template); -1: nobody
    std::string killed_with;
    float forward = 0, right = 0;  // the way it steps, -1 to 1
    bool on_ground = false, zoomed = false, alt_held = false;
    bool fire = false, alt_fire = false;  // the triggers
};
// Where a hit came from, seen by who faces along `at`, in eighths of a turn: 0 ahead, 2 right, 4 behind, 6 left
int hit_side(const Mat4& at, const float from[3]);

struct SpawnGroup { int team = 0; bool active = false; float x = 0, z = 0; };  // of the map's width
struct VehicleState {
    std::string name;
    int life = 1;              // rises each time it comes back
    bool wrecked = false;
    float hp = 0;
    Mat4 at = Mat4::identity();
    float vel[3] = {}, spin[3] = {};
    using Part = std::pair<int, std::string>;             // seat, template (lower case)
    std::map<Part, std::array<int, 2>> ammo;              // by weapon: rounds, magazines; -1: no limit
    std::map<Part, std::array<float, 3>> angles;          // of its moving parts: yaw, pitch, roll, degrees
    std::vector<std::string> seats;                       // templates, lower case; [0] the driver's
    std::map<Part, std::array<float, 3>> rates;           // of the moving parts: speeds, as Physics::part_rates
    EngineState engine;
    float steer = 0;                                      // Physics::engine
    std::array<float, 2> footing{};                       // Physics::footing
    std::map<std::pair<std::string, int>, std::array<float, 4>> springs;  // Physics::springs
};

// The lower / upper body animation states a soldier's skinned parts should play; empty: as loaded.
// hold != -1: play once from that time and stay on the last frame.
struct SoldierView {
    size_t first = 0, parts = 0;  // its items in the scene
    std::string lower, upper;
    float hold = -1;
    bool half = false;                      // a half-body seat: no legs
    size_t held_first = 0, held_parts = 0;  // the weapon in its right hand (items with a bone); the renderer places them
    bool first_person = false;               // play the states' first-person animations
    float fov = 0;                           // first person: field of view of the arms (set1pFov), radians
    float upper_hold = -1;                   // >= 0: the upper state plays once from this time (reloads)
    float span = 0;                          // > 0: those play-once states (upper and weapon) last this long (s)
    std::string weapon;                      // state animating the held weapon's skeleton (WeaponReloadThompson)
    float weapon_hold = -1;                  // as upper_hold, for the weapon state
    float lower_hold = -1;                   // >= 0: the lower state plays once from this time (jumps)
    std::string muzzle;                      // first person: the held weapon's muzzle effect (e_MuzzGun)
    float muzzle_pos[3] = {};                //   its place on the weapon (the weapon template's setPosition)
    float shot = -1;                         //   the last shot's game time: a new one shows the effect
};

// Rounds in the weapon and spare magazines. numOfMag read as all magazines, the loaded one included (unverified).
struct Ammo {
    int rounds = 0, spare = 0;
    float reload_until = -1;  // reloading while game time < this
    bool unlimited = true;
    bool left() const { return unlimited || rounds > 0 || spare > 0; }
    static Ammo full(const WeaponDef& w);
    bool take(float t);    // one round; an empty magazine starts the reload
    bool take(float t, const WeaponDef& w);  // and its heat: full, the weapon rests for its timeDelayOnOverheat first
    float heat = 0, rest_until = -1, cool_from = 0;  // 1: too hot to fire; cools once the shot's interval is over
    void reload(float t, const WeaponDef& w);  // starts one if a spare magazine is left and none is running
    void tick(float t, const WeaponDef& w, float step = 0);  // a finished reload fills the magazine; a healing pack recovers
    bool reloading(float t) const { return t < reload_until; }
    float refill = 0;  // rounds received from a supply depot towards the next spare magazine
    bool supply(float rounds, const WeaponDef& w);  // adds rounds, as spare magazines up to numOfMag; true: one more
};

// A weapon with a fireDelay on its way out of the hand (FireArms::handleMessage, handleUpdate, Fire): the trigger throws
// a grenade as hard as it goes, the alternate one the harder the longer it was held; it leaves the hand after the delay.
struct Windup {
    float power = 0;       // of the velocity, 0 to 1
    float leaves_at = -1;  // let go, still in the hand until then
    float gone_at = -10;
    // A step; true: it leaves now, with `power`. began: the arm swings from now. next: when the weapon can fire again
    bool step(const WeaponDef& w, const Ammo& a, bool pull, bool hold, float t, float dt, float next, bool& began);
    bool empty_hand(const WeaponDef& w, float t) const { return t - gone_at < w.hide; }
};

// A soldier's weapon deviation, as the dedicated server's HandFireArms::updateDeviation (once per 30 Hz input tick):
// accumulators for shots, movement, turning and the air, each growing to its max and decaying; the pose's setDevMod m
// scales movement, turn and air additions by m^2 and decays by 1/m. Total = shots + setMinDev + the three.
// Spec: docs/formats/weapons.md
struct Deviation {
    float fire = 0, speed = 0, turn = 0, misc = 0, total = 0;  // total: as of the last update
    void shot(const WeaponDef& w) { fire = std::min(fire + w.fire_dev[1], w.fire_dev[0]); }
    // ticks: elapsed 30 Hz ticks; forward / side: moving on that input; returns the total, in cm per metre (tan x 100)
    // shortcut: turning adds nothing (mouse-look input scale unread; 2 of 14 retail weapons set setTurnDev).
    float update(const WeaponDef& w, int pose, bool forward, bool side, bool airborne, float ticks);
};

// A grenade, mine or explosive pack thrown (WeaponDef::networked). Over: gone; else it lies or flies at `at`.
struct Thrown {
    std::string tmpl;          // the projectile's, lower case
    int team = 0;
    Mat4 at;
    bool over = false, exploded = false;
};

// What a client was last shown (net::GameClient): soldiers by player number, vehicles by object id.
struct Shown {
    int me = -1;
    std::map<int, SoldierState> soldiers;
    std::map<uint16_t, VehicleState> vehicles;
    std::map<uint16_t, Thrown> thrown;
    std::vector<int> flags;    // the owners
    float tickets[3] = {};
    int score[3] = {}, rounds_won[3] = {};
    bool over = false;         // the round
};

// Seat i of `from` in `to`, another list of the same vehicle's seat templates (the game's order and the network's differ):
// the one of that name, the n-th for the n-th. The driver's is 0 in both. -1: not there.
int same_seat(const std::vector<std::string>& from, int i, const std::vector<std::string>& to);

// A shot's velocity off its line, dev in cm per metre: at random, or as the original's client draws the shot of that
// action (number >= 0)
void deviate(float vel[3], float dev, std::mt19937& rng, int number = -1, const Mat4* axes = nullptr);  // axes: the barrel's; none: level
void shot_spread(int number, float& across, float& up);  // [-1, 1] each

// Degrees the view of a soldier turns for 1 on a look axis, in an action. Sideways half as much standing still, whatever the
// posture: BFSoldier::handlePlayerInput turns spine and body, and walking the spine's turn goes to the body on top.
constexpr float kTurnAxis = 5.99f, kUpAxis = 85.0f / 38;
inline float turn_axis(float forward, float right) { return std::fabs(forward) < 0.02f && std::fabs(right) < 0.02f ? kTurnAxis / 2 : kTurnAxis; }

// Where a dead player looks from, `t` seconds on, as the original's FreeCamera::updateDeathCamera (serverDeathCameraType 1): up
// 30 m in 3 s, looking down at the body and turning, then in 2 s round to the killer, if there is one. The mouse moves nothing.
struct Camera;
void death_camera(Camera& cam, const float body[3], float t, const float* killer);

// A hand weapon's kick on the view, as the original's BFSoldier::calcRecoil and pitchRecoil: one step at each of the player's
// actions (30 a second), from the one that fired. Its two draws go by that action's number, so a client and its server agree.
struct Recoil {
    int left = 0;  // steps to go; travels in the soldier's state bits
    float up = 0, side = 0;
    void shot(const WeaponDef& w, int number);
    void kick(const WeaponDef& w, int posture, float axis, float& turn, float& lift);  // the next step, degrees: right and up; axis: turn_axis()
};
float shot_lift(const WeaponDef& w, bool aboard);        // m/s upwards a shot gets on top of its velocity

struct Camera {
    float x = -1, y = 0, z = 0, yaw = 0.6f, pitch = -0.5f;  // x < 0: not set (default corner)
    float roll = 0;    // leaning right: a seat's own view with its vehicle, and the shaking one (Game::seen)
    float fov = 1.0f;  // vertical field of view (radians); the hand weapon's zoomFov when zoomed
};

class Game {
public:
    // scene: the level's draw items (spawner-placed movable vehicles are removed); vehicles and soldiers are appended.
    Game(const Vfs& vfs, Con& con, const Heightmap& hm, const TerrainInfo& info, std::vector<DrawItem>& scene,
         const std::vector<SpawnPoint>& spawns, const GameOptions& opt, Camera cam, bool objects);

    void step(float t, float dt, const GameInput& in);  // live play: t is the wall clock in seconds
    void demo(float sim_seconds);                        // --shot: the scripted run for --play or --drive
    void pose();                                         // scene matrices, soldier views, camera
    std::vector<Sprite> effect_sprites() const { return effects.sprites(); }
    void set_effects(float amount) { effects.amount = amount; }  // of the particles a second
    std::vector<MeshParticle> effect_meshes() const;       // and what was thrown
    void tracers(std::vector<float>& out);  // live tracer rounds: position, velocity (6 floats each)
    bool controls_camera() const { return cur >= 0 || player >= 0; }
    // The ControlMap that applies: on foot, in a land or sea vehicle, in an aircraft
    const char* control_map() const;
    int next_seat() const;  // the next free one of the player's vehicle; -1 none
    // The wheel and the trigger on the weapon bar, before the step: a confirmed choice becomes in.select. True: the
    // trigger confirmed, which is no shot.
    bool choose_weapon(GameInput& in);
    HudInfo hud_info() const;                            // what the on-screen HUD shows now
    void print_weapon() const;

    // A server's game (engine/game_net.cpp). Soldiers by index: the places of the game.
    void serve(float t, float dt);                       // one step
    int add_human(const std::string& name, int team, int place = -1);  // takes a bot's place (team 0: the side with fewer people) or the given one; -1: full
    void remove_human(int who);                          // a bot takes the place over
    void change_side(int who, int team);                 // a person's (0: the side with fewer people): it kills them, and a bot takes their place there
    void take_side(int who, int team);                   // that place's side from now on
    void recoil(int number, float axis, float& turn, float& up);  // of the player's weapon at that action, axis its turn_axis(): moves the view, and tells by how much (degrees)
    void recoil(int who) { recoil(bots.at(static_cast<size_t>(who))); }  // a person's action is over: their weapon's, once
    void human_input(int who, const GameInput& in, float turn, float up);  // for the next step; turn, up: degrees, on foot
    void human_spawn(int who, int group, int kit);       // the spawn screen's answer: comes with the next wave, there if its side has it, else anywhere; 0 takes it back
    std::vector<SoldierState> soldier_states() const;
    std::vector<VehicleState> vehicle_states() const;
    static size_t slot_of(const std::vector<std::pair<WeaponDef, Ammo>>& kit, int key);  // the weapon on number key `key` + 1; the size if none
    // The slot to hold next: an explosive pack and its detonator change places with the alternate trigger, on the pack's
    // own key, and when the last pack is gone (the original's BFSoldier::handleMessage).
    static size_t charge_slot(const std::vector<std::pair<WeaponDef, Ammo>>& kit, size_t slot, const Ammo& ammo, bool alt, int key);
    struct Struck { int who, side; float share; };  // a person hit (index), from where (hit_side), the part of all hit points
    std::vector<int> take_marks() { return std::exchange(marks_, {}); }  // people whose shots hit someone since the last call
    std::vector<Struck> take_struck() { return std::exchange(struck_, {}); }  // since the last call
    // What artillery crews see through: placed with binoculars, one for each person, for 2 minutes
    struct ScoutCamera { int number = 0, team = 0; float until = 0; std::string tmpl; Mat4 at; float target[3] = {}; };
    const std::map<int, ScoutCamera>& scout_cameras() const { return scout_cameras_; }  // by person (index)
    struct Throw : Thrown { std::string mesh; bool own = false, flat = false; float until = 0, turned = 0; };  // own: the player's; flat: lies as laid
    const std::map<int, Throw>& thrown() const { return thrown_; }  // by shot id; those over for 2 s more, for the network
    const Conquest& rules() const { return game; }
    struct RadioLine {
        std::string text, extra, shown;  // lexicon RADIO_HEADING_<text> / RADIO_<text>; extra: a control point's name
                                         // (sent); shown: in the menu instead of extra ("CLOSEST")
        int radio = -1, voice = -1;      // MenuRadioSound patch: to the whole team; SoldierVoice patch: to those near
        int number = 0;                  // the original's, as it travels
    };
    RadioLine radio_line(int number, int tm) const;      // said by one of side tm; empty text: no such message

    // A client's game (GameOptions::client): step() moves it on between two calls of show().
    void show(const Shown& s);
    int riding() const { return cur; }                   // the player's vehicle, an index as in vehicle_states(); -1 on foot
    bool dead() const { return player_dead; }
    // The spawn screen (GameOptions::spawn_screen): what the player chose. Kept from one life to the next, as the original's.
    struct Spawn {
        bool open = false;           // on the screen: when dead, or asked for
        bool chosen = false, lost = false;  // a group is chosen; the one that was is no longer the side's
        int group = 0, kit = 1;
    } spawn;
    bool big_map = false;            // the map key
    // The answer: a group, -1 anywhere (no screen), 0 wait. The first time the screen has to be closed (DONE), as there is
    // no wave to give time for the kit; later the wave takes what is chosen by then.
    int spawn_request() const { return !opt.spawn_screen ? -1 : spawn.chosen && (!spawn.open || player_life_) ? spawn.group : 0; }
    std::string kit_word(int kit, const std::string& prop) const;  // of the player's side's kit: setKitIcon, setKitName, setKitActiveName
    std::vector<ScoreRow> scores() const;                          // everyone, the best first
    std::array<int, 5> kit_counts() const;                         // living team mates by kit
    bool online() const { return opt.client; }
    int side_wish = 0;                                             // the side the player asks the server for: Follower sends it
    void give_up();                                                // the screen's suicide button
    std::array<float, 3> player_position() const;
    int take_radio() { return std::exchange(radio_sent_, 0); }  // the message the player sent since the last call; 0 none
    void hear_radio(int who, int number);                // from that player of the server's
    // A death on the server (ScoreMsg): 3 a kill, 6 a team mate's, whose victim is not named, 4 nobody's.
    void hear_death(int kind, const std::string& killer, int side, const std::string& weapon, const std::string& victim);
    void mark_hit() { marked_ = now; }                   // a shot of the player's hit someone
    void push_player(const float by[3]);                 // the server has the player elsewhere: a correction
    std::string kit_template(int tm, int kit) const { auto k = kits.find({tm, kit}); return k == kits.end() ? "" : k->second; }
    std::map<int, SpawnGroup> spawn_groups() const;

    // The vehicle under control: its template, position and engine load 0..1; "" on foot.
    struct LoopSound {
        // vehicle id * 256 + part; 2^40 + shot id (projectiles in flight); 2^41 + ambient object; 2^42 + 2 * character
        // + patch (falling soldiers)
        long long key;
        std::string tmpl;  // the part's template (it has its own sound script)
        float pos[3];
        float control;     // Engine: its revolutions (EngineState::state), 0..1.2; RotationalBundle: turning speed, degrees / s
        float speed, accel;  // the vehicle's, m/s and m/s2
        int patch = -1;      // one patch of the script (LandingGear: 0 going down, 1 going up); -1 all of it
        std::string script{};  // set: a soldier sound script ("soldierfallinghigh.ssc"), tmpl the soldier
        float vel[3] = {};     // m/s: what makes it, for the Doppler effect
        float dive = 0;        // Engine: how far its nose points down, 0 level .. 1 straight down
    };
    // Engine, track, turret and wing loops of every intact vehicle with someone in the driver's seat (the player or a
    // bot), and the in-flight loop of every live projectile whose template has a script; dt: time since the last call
    // (turning and acceleration rates).
    std::vector<LoopSound> loop_sounds(float dt);
    void ear_velocity(float out[3]) const;  // the player's vehicle's, or his own, m/s (as the Mac client's ListenerBF)
    struct SoundPart {
        std::string tmpl, type;  // lower case
        int occurrence;          // Physics::joint's: the how-many-th part of that name in the vehicle
    };
    std::map<std::string, std::vector<SoundPart>> sound_parts_;  // by vehicle template
    std::vector<std::pair<std::string, std::array<float, 3>>> ambient_;  // map objects' looping parts and positions
    bool ambient_found_ = false;
    std::map<long long, Mat4> part_turn_;                        // last joint matrix of each turret part
    std::map<int, float> part_speed_;                            // last speed of each vehicle
    struct Stride {
        float pos[3];
        float next = 0;    // time of its next footstep
        int posture = -1;  // last seen; -1 not seen yet
        unsigned jumps = 0, landings = 0;  // physics counts last seen
        bool chute = false;  // parachute open
        bool swim = false;   // swimming
        bool moving = false; // above 0.5 m/s, and not still for 0.15 s since
        float still = 0;     // seconds below 0.5 m/s
        float landed = -10;  // time of its last landing sound
        float jumped = -10;  // time of its last jump
        bool falling = false;  // free fall above 10 m/s, until ground, parachute or water: SoldierFallingHigh
        bool active = false;   // stepped this frame (alive, on foot)
        std::string tmpl;      // its soldier template
        float voiced = -10;  // time of its last hit voice
        float thrown = -10;  // time an explosion last pushed it
        int flight = 0;      // flying from one: 1 the way it faces, -1 backwards
        float down_at = -10; // came down from it alive: lies a second, then gets up for two
        bool on_face = false;
        float hit_at = -10;  // the upper body's reaction to a hit, a second long
        std::string hit;     // hitcheststand, ...
        std::string death = "diecheststand";  // the states it lies in, without Lb_ / Ub_
        float dead_at = -1;                   // they play from; below 0: over already
    };
    std::map<int, Stride> strides_;  // by character: footsteps
    void footsteps(float t, float dt);
    bool down(int ch) const;  // thrown by an explosion and not yet up again: neither walks nor shoots
    void flinch(int ch, const float pos[3], float yaw, int pose, const float* from);
    void flinching(int ch, float shot, SoldierView& v) const;
    void voice(int ch, const float pos[3], const std::string& tmpl, int source, bool killed);
    bool motion_states(int ch, float forward, SoldierView& v) const;  // swim, ladder, fall, parachute, jump states

    struct SoundEvent {
        std::string tmpl;  // FireArms template; with effect, an EffectBundle (a shot's end effect: explosions)
        float pos[3];
        int source = -1;   // the shooter: -1 the player, a bot's index, 100000 + 16 * vehicle body + seat
        bool reload = false;
        bool effect = false;
        std::string script;  // a soldier sound: the movement script ("soldierrun.ssc"), tmpl the soldier
        int patch = 0;       // its ground patch (0 sand, 1 metal, 2 wood, 3 concrete, 4 grass, 5 gravel)
        SoundEvent(std::string t, std::array<float, 3> p, int src = -1, bool rel = false, bool fx = false, std::string sc = "", int pa = 0)
            : tmpl(std::move(t)), pos{p[0], p[1], p[2]}, source(src), reload(rel), effect(fx), script(std::move(sc)), patch(pa) {}
    };
    std::vector<SoundEvent> sounds;  // since the frontend last cleared it
    // phys.fire for a weapon's projectile; remembers its end effect for the sound where it ends.
    int fire(const WeaponDef& w, const float pos[3], const float vel[3], int ignore_vehicle, int ignore_character, int tag, int from_seat = -1);
    std::map<int, std::string> end_effects;  // live shot id -> its projectile's endEffectTemplate
    std::map<int, std::string> flying_;      // live shot id -> its projectile template, if that has a sound script
    std::map<std::string, bool> has_script_;  // template -> it loads a sound script itself
    std::vector<uint8_t> material_map;       // terrain MaterialManager id per cell, row = z (info.material_size per side)
    int ground_material(float x, float z) const;
    float combat_area_[4] = {};  // game.setActiveCombatArea x z width height; width 0: the whole terrain
    bool outside_ = false;       // the player was outside the world at the last check
    int outside_s_ = 0;          // for how many seconds, by the damage it does
    float outside_at_ = 0;       // when that was last looked at
    bool outside(float x, float z) const { return outside_world(x, z, info.world_size, combat_area_, material_map, info.material_size); }

    Physics phys;
    Camera cam;
    Camera seen() const;  // cam as it is drawn: shaken. Shots and the pointer keep to cam, as the original's
    std::map<std::string, std::string> words;  // lexicon (lexiconAll.dat), set by the window; empty: keys shown
    std::vector<SoldierView> soldiers;
    std::map<std::string, int> skipped;

private:
    struct Gun : SeatDef::Gun { Mat4 at; bool placed = false; size_t turn = 0; };  // at: posed; turn: the next barrel in_turn
    struct Seat {
        WeaponDef weapon;       // the first of its guns on the fire trigger; the others there share its rounds and rate
        std::vector<Gun> guns;
        Mat4 muzzle;  // its posed part, if it is drawn: what the view follows
        bool has_muzzle = false;
        WeaponDef alt;          // the first on the alternate trigger (bombs), its rounds and rate
        Ammo alt_ammo;
        float next_alt = 0;
        float burst_until = -1;  // a bot's
        float next_fire = 0, exit[3] = {-2, 0, 0}, pos[3] = {};  // pos: the SeatObject, vehicle space
        Mat4 at;                     // the SeatObject's transform, vehicle space
        int show = 0;                // as SeatDef::show
        std::string lower, upper;    // the seated soldier's animation states
        int who = -2;  // -2 empty, -1 the player, else a bot
        std::string pco;  // its PlayerControlObject template (HUD icons)
        Ammo ammo;        // its weapon's rounds (magSize, numOfMag); empty ones refill at depots that workOnVehicles
        Deviation dev, alt_dev;  // FireArms: shots and setMinDev only (no pose, movement or turn parts)
    };
    struct Killer {
        std::string name, weapon;  // the shooter's name, its weapon's (or vehicle's) template name
        int team = 0;
        int who = -1;  // a bot's index; -1 the player, or nobody when there is no name
        float from[3] = {}, min_damage = 1, lose_from = 0, lose_to = 0, y_mod = 1, force = 150;  // the shot: where it left, WeaponDef's
    };
    struct Veh {
        int id = -1;
        std::string name;
        size_t first = 0, parts = 0;
        bool plane = false, ship = false;
        bool fixed = false;  // a stationary gun (VehicleDef::fixed)
        int team = 0;  // of its crew; 0 empty
        float len = 0, muzzles_at = -1;
        float hp = 100;
        int life = 1;  // rises each time it comes back
        ArmorLoss loss;
        float loss_at = 0;                        // when it last lost hit points by itself
        Killer hit_by;                            // who hit it last, and until when what it loses is theirs
        int hit_tag = 0;
        float hit_until = -1;
        int material = 0;
        bool wrecked = false;
        size_t wreck_first = 0, wreck_parts = 0;  // the wreck detail level, drawn once destroyed
        bool wreck_shown = true;                  // its items stand somewhere: until pose() first hides them, too
        std::vector<Seat> seats;                  // [0] the driver
        Mat4 start;  // where it was placed
        float revs = 0;         // its engine's state on the server (client games), and as heard
        float revs_heard = 0;
        bool gear_down = true;  // aircraft landing gear
        float gear_moving = 0;  // seconds of gear travel left
        struct ArmorFx {  // addArmorEffect <hp> <effect> <pos>: running while hp is below <hp>; 0: on destruction
            float below = 0;
            std::string effect;
            float pos[3] = {};
            int id = -1;
        };
        std::vector<ArmorFx> armor_fx;
        struct PartFx {  // an EffectBundle on a part (wheel dust, exhaust, bow wave): vehicle space at rest
            std::string effect;
            Mat4 local = Mat4::identity();
            int id = -1;
        };
        std::vector<PartFx> part_fx;
        float wrecked_at = 0;
        float respawn_min = -1, respawn_max = -1;  // its spawner's delays (s); -1: never comes back
        Abandoned lost;
        bool used = false;  // had a crew since it was placed
        float left_at = -1e9f;     // the last of its crew got out
        float no_pilot_until = 0;  // a bot's take-off failed, or it got hopelessly stuck, here: no bot drives it until then
    };
    // LandingGear settings of an aircraft (its first LandingGear part), defaults as the Mac client's template;
    // travel = setMaxRotation / setMaxSpeed (shortcut: the original stops the sound when the rotation stops).
    struct Gear {
        bool has = false;
        float down_height = 30, up_height = 20, down_input = 0.65f, up_input = 0.85f, travel = 1;
    };
    std::map<std::string, Gear> gears_;  // by vehicle template
    void landing_gear(float dt);

    struct Depot {  // SupplyDepot: ammo boxes, medic lockers, airfield and vehicle depots, half-tracks' and ships' own
        float pos[3] = {}, radius = 2, health = 0.5f;  // health: a soldier's hit points per second (setHealth's second value)
        int veh = -1;                                // on this vehicle, pos in its space
        bool soldiers = true, vehicles = false;      // workOnSoldiers, workOnVehicles
        int team = 0;                                // 0: both
        std::map<int, float> ammo;                   // ammoType -> rounds per second (addAmmoType third value)
        std::map<std::string, float> repairs;        // vehicle template -> hit points every half second (addVehicleType third value)
    };
    std::vector<Depot> depots;
    void find_depots(const std::string& n, const Mat4& at, int veh, int depth);
    bool in_depot(const Depot& d, const float p[3]) const;
    float repair_wait_ = 0;  // since the depots' last repairs
    void supply(float step);
    void respawn_vehicles();
    int respawned_vehicles = 0;
    int nearest_depot(const float pos[3], int team, const WeaponDef& w) const;
    struct SpawnPt {
        float pos[3] = {}, yaw = 0;
        int group = -1;
        bool para = false;  // setSpawnAsParaTroper: spawns in the air, parachute open
        int veh = -1, team = 0;  // on a ship (moves with vehicle `veh`, local offset `local`), owned by `team`
        float local[3] = {};
    };
    void move_spawns();  // spawn points on vehicles follow them
    struct NestedSpawn {
        Mat4 at;
        int group;
        bool para;
    };
    void nested_spawns(const std::string& n, Mat4 at, int depth, std::vector<NestedSpawn>& out) const;
    struct Bot {
        int ch = -1, team = 0;
        std::string tmpl;
        std::string name;  // first + second name from the level's singleplayer/bots.con name lists
        size_t first = 0, parts = 0;
        size_t held_first = 0, held_parts = 0;  // its primary weapon's draw items
        float hp = 30, yaw = 0, pos[3] = {};
        bool dead = false, moving = false;
        int outside_s = 0;  // seconds out of the world
        int order_area = -1;  // the strategic AI area it was last sent to, and the point picked there
        float order_at[2] = {};
        float died_at = 0;
        int killer = -1;          // who killed it (index), with what (template); -1: nobody
        std::string killed_with;
        WeaponDef weapon;
        Ammo ammo;
        Deviation dev;  // shortcut: one for all its weapons (the original keeps one per weapon)
        int kit = 1, posture = 0;  // posture as Physics::set_posture
        int pose = 0;              // the posture it wants, and when it thinks of that again
        float pose_at = 0;
        bool hold = false;         // stays put while it lies
        float speed = 1;           // its own share of a soldier's speed, for this life
        UnderFire under;
        WeaponDef grenade;         // the kit's hand grenade, if any
        Ammo grenades;
        bool throws = false;         // a grenade in this fight, if near enough
        float next_grenade = 0;
        WeaponDef sidearm;  // the kit's pistol: fired once the primary has no round and no magazine left, or
        bool draws = false;  // rather than a rocket at a soldier. shortcut: half the time (both are worth 2 to the original AI)
        Ammo side_ammo;
        size_t side_first = 0, side_parts = 0, wrench_first = 0, wrench_parts = 0;
        WeaponDef mine, pack;  // engineers: landmines laid near flags its team holds, packs left by enemy vehicles
        Ammo mines, packs;
        float next_mine = 0;
        WeaponDef wrench;  // or medic pack: engineers mend vehicles with it, medics heal soldiers
        Ammo wrench_charge;
        int patient = -1;  // the vehicle it goes to mend; a medic: the soldier (index in bots, their number: the player)
        float next_patient = 0, next_mend = 0;
        float aimed_at = 0, manned_at = 0;  // when it took its target, a stationary gun
        float manned_from[3] = {};          // where it stood then
        Recoil recoil;                      // a person's
        int recoiled = 0;                   // the action it was last moved on at
        Windup windup;
        int burst = 0;                      // shots left of it
        float on_until = 0;                 // moving on under fire
        float cover_until = -1, cover_at[2] = {}, danger[3] = {}, cover_look = 0;  // behind something, from what stood there, and when it looks whether it is
        int covers = 0, danger_ch = -1;     // how often it has, and whose body not to look at
        int hit_by = -2;                    // who hit it last (as target), known to it until then
        float hit_until = 0, glance_at = 0;  // standing idle: when it turns to look elsewhere
        float next_fire = 0, seen_at = -1, next_look = 0, last_shot = -10, raised = -10, mended_at = -10;
        bool was_reloading = false;
        int target = -2;  // -2 nobody, -1 the player, else a bot
        float check_at = 0, check_pos[2] = {}, detour_until = 0, detour_side = 1;  // getting unstuck
        int veh = -1, vseat = -1;  // the vehicle and seat it sits in
        float board_at = 0;        // next look for a vehicle to board
        int want_veh = -1;         // an empty vehicle it walks to, to drive it
        float want_until = 0;      // gives up walking to it then
        bool airborne = false;     // flying: past the take-off (first time 30 m up)
        float takeoff_heading = 0; // flying: the heading it got in with, held on the take-off run (radians)
        float takeoff_until = 0;   // flying: given up if not up by then
        float reverse_until = 0;   // driving: backing out of a jam
        int jams = 0;              // stuck checks in a row while driving; gives up the vehicle at 4
        float jam_pos[2] = {};  // where the first of them was
        std::vector<float> path;  // waypoints (x, z) to the flag it runs for
        size_t waypoint = 0;
        int path_goal = -1;       // flag index the path leads to, or the one asked for will
        int way = 0, way_goal = -1;  // the one asked for last (ways_), 0 once it came
        std::vector<float> felt;  // corners (x, z) of a way out it felt for, to follow to the letter
        size_t felt_at = 0, felt_was = 0;
        float walked_at = -1;     // last step it walked
        float feel_at = 0;        // not again before
        float felt_from[2] = {}, feel_far = 4;  // where it last felt for one, and how far on it had to lead
        bool way_out = false;     // it was asked for because the bot is stuck
        float replan_at = 0;
        int life = 0;
        Tally tally;
        int ping = 0;
        bool person = false;       // a client's game: not one of the server's bots (human is set for all)
        // Someone plays it: driven by the input that came over the network. Its weapons; the one in hand is `weapon`.
        int spawn_group = 0;       // chosen on the spawn screen
        bool human = false, wants_spawn = false, fire_held = false, lying = false;
        GameInput in;
        float pitch = 0, move_f = 0, move_r = 0;
        float pace[2] = {};  // a human's, see Game::walk
        std::vector<std::pair<WeaponDef, Ammo>> loadout;
        size_t slot = 0;
        bool zoomed = false, alt_held = false;  // as the player's own zoom
        float unzoomed_until = 0;
    };
    // A client's game: which place shows which player, which vehicle which object, and the held models by weapon (its own
    // soldier's apart: drawn over everything in first person)
    std::map<int, size_t> shown_places_;
    std::map<uint16_t, size_t> shown_vehicles_;
    std::map<uint16_t, VehicleState> shown_before_;
    std::map<std::string, std::pair<size_t, size_t>> armory_, own_armory_;
    int player_life_ = 0;
    struct Lasting {  // true once `differs` has held for half a second: ours was no matter of delay
        float since = -1;
        bool operator()(bool differs, float now) {
            if (!differs) since = -1;
            else if (since < 0) since = now;
            return since >= 0 && now - since > 0.5f;
        }
    } ammo_off_, pose_off_;
    void show_player(const SoldierState& s, int veh, int seat);
    void joined(const std::string& who, int team);  // the message of a change of sides
    void show_side(int team);  // the player's own, as the server has it
    void show_soldier(Bot& b, size_t bi, const SoldierState& s, int veh, int seat);
    void show_vehicle(Veh& v, const VehicleState& s, const VehicleState* before, bool fresh);
    void wreck(Veh& v);                                     // it is destroyed: from now a wreck, with the explosion
    void shoot(Bot& b, size_t bi, float power = 1);         // one round of the weapon in hand, where it looks
    void equip(Bot& b);                                     // its kit's weapons, full
    std::vector<Struck> struck_;
    std::vector<int> marks_;
    std::map<int, ScoutCamera> scout_cameras_;
    std::map<int, Throw> thrown_;
    std::map<uint16_t, int> shown_thrown_;                  // client: the server's object -> our shot
    std::map<std::string, WeaponDef> throwers_;             // the weapon of a projectile template
    void follow_thrown();
    struct Shell { std::string mesh; Mat4 at; int trail = -1; };
    std::map<int, Shell> shells_;                           // by shot id: tank shells, rockets, bombs, torpedoes in flight
    void follow_shells();
    void show_thrown(const std::map<uint16_t, Thrown>& all);
    int scout_camera_ = 0;                                  // the number of the last one
    void place_scout_camera(const Bot& b, size_t bi);
    void arm(Bot& b, size_t slot);                          // a person's weapon in hand
    void drive_human(Bot& b, size_t bi, float t, float step);
    void recoil(Bot& b);
    void enter(Bot& b, size_t bi);
    bool fire_seat(Veh& v, size_t s, int tm, float t, int number = -1);      // the seat's weapon, if ready
    void soldier_view(const Bot& b, SoldierView& v) const;  // its animation states and the weapon they hold
    int vehicle_at(const float p[3]) const;                 // the one to get into from there; -1

    const VehicleDef* def_for(const std::string& name);
    float ground(float x, float z) const;
    // Asks for the infantry route from pos to (gx, gz); from a blocked cell it first leaves by the nearest free cell in sight.
    int ask_route(int ch, const float pos[3], float gx, float gz);
    void add_vehicle(const std::string& name, Mat4 world, int team = 0);
    const ConObject* object_template(const std::string& n) const;
    float hitpoints(const std::string& n) const;
    float template_number(const std::string& n, const char* key, float none) const;
    float full_hp(const Veh& v) const;
    std::string primary(int tm, int kt) const;
    std::vector<std::string> kit_weapons(int tm, int kt) const;  // kit order, those with a projectile and medic packs
    int spawn_team(const SpawnPt& sp, int who) const;  // who: 1 the player, 2 a bot
    void appear(int character, const SpawnPt& sp);
    std::map<int, int> group_team_, group_only_;  // group_only_: 1 onlyForHuman, 2 onlyForAI
    std::vector<std::pair<size_t, size_t>> ctf_items_;  // per CTF flag: first scene item, count
    std::map<std::string, int> tracer_rounds_;  // rounds fired, per weapon with a tracer template
    std::set<int> tracers_;                     // projectile ids drawn as tracers
    std::map<int, float> run_over_at_;          // character id -> last time a vehicle hit it (exits: 1 s ahead)
    struct FlagItem { size_t item, flag; Mat4 world; };
    std::vector<FlagItem> flag_items_;  // conquest flags' team variants (DrawItem::team): shown while that team owns it
    static constexpr int kCtfPlayer = 1 << 20;          // the player's soldier id in CTF  // spawnPointManager.group / groupTeam: spawn groups no flag owns
    void get_in_out();
    void exit_place(const Veh& v, const Seat& s, const float from[3], float out[3]) const;
    float manned_from_[3] = {};  // where the player got in
    Recoil recoil_;
    bool kicked_ = false;        // fired since the last recoil()
    int actions_ = 0;            // alone: what the recoil counts instead of a server's actions
    float action_dt_ = 0;
    void walk(float forward, float right, bool jump, bool slow, float dt = 1 / 60.0f);
    void walk(int ch, float (&pace)[2], float yaw, int pose, float forward, float right, bool jump, bool slow, float dt);
    void fire(float t, float power = 1);  // power: of the hand weapon's velocity
    float game_time() const { return now; }
    float next_wave(float died) const { return respawn_wave(died, opt.spawn_time); }
    Tally own_tally_;
    int own_ping_ = 0;
    void player_dies(int tag = 0, const Killer* k = nullptr, const float* from = nullptr, bool head = false);  // tag: the side of who did it, 0 nobody
    void score_death(Tally& victim, int victim_team, const Killer* k);
    Tally* tally_of(int who) { return who < 0 ? &own_tally_ : &bots[static_cast<size_t>(who)].tally; }
    void apply_hits();
    void think(float t, float step);
    void demo_play(float sim_seconds);
    void demo_vehicle();

    const Vfs& vfs;
    Con& con;
    Effects effects{con};  // smoke, fire, explosions, muzzle flashes (visual only)
    void effect(const std::string& name, const float pos[3], const float dir[3] = nullptr, bool sound = true);
    void armor_effects();
    const Heightmap& hm;
    const TerrainInfo& info;
    std::vector<DrawItem>& scene;
    GameOptions opt;

    std::vector<Veh> vehicles;
    int cur = -1;  // the vehicle under control
    std::map<std::string, std::unique_ptr<VehicleDef>> defs;  // by template; null if it cannot move

    int player = -1, team = 2;
    int seat = 0;  // the player's seat in vehicle `cur`
    void take_seat(int s);
    size_t sol_first = 0, sol_parts = 0;
    struct Body { std::string tmpl; size_t first = 0, parts = 0, fp_first = 0, fp_parts = 0; };
    std::map<int, Body> bodies_;  // a client's player: the models of either side
    std::map<int, std::string> team_skins;
    // setMinimapIcon / setMinimapIconSize of a template: "Minimap/x.tga" as menu/texture/minimap/x; empty: none
    std::string minimap_icon(const std::string& tmpl, float* size) const;
    std::map<std::pair<int, int>, std::string> kits;
    std::string soldier_tmpl, weapon_name = "M1Garand", lower_state = "lb_stand";
    float move_f = 0, move_r = 0;
    float pace_[2] = {};

    Conquest game;
    Sai sai;          // the level's strategic AI (ai/ scripts), when it has areas
    bool sai_on = false;
    float sight_ = 120;  // bot_sight
    std::vector<Cover> covers_;  // what bots take cover behind
    // Objective mode: the objects DestroyTargetObjectives name (a spawner instance's setName), with hit points and a
    // world box; destroyed, their wreck level of detail shows.
    struct Target {
        std::string name;
        float hp = 1, max_hp = 1;
        int material = 0;
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        std::vector<size_t> intact;            // scene items of the object as placed
        std::vector<std::pair<size_t, Mat4>> wreck;  // its wreck items, kept out of sight until destroyed
        bool down = false;
        float centre(int k) const { return (lo[k] + hi[k]) / 2; }
    };
    std::vector<Target> targets_;
    int attacker_ = 0;  // objective mode: the team whose root objective is a composite (destroy them all)
    float target_distance(const Target& tg, const float p[3]) const;  // to its box, 0 inside
    void hurt_target(Target& tg, float dmg);
    std::vector<SpawnPt> spawn_points;
    std::vector<Bot> bots;
    NavGrid nav;  // infantry map of the level, 2 m cells; empty: bots run straight
    NavGrid nav_fine;  // the same map at its own 1 m cells: routes nav cannot find (its 2 m cells seal 1 m doors)
    NavGrid tank_nav;  // tank map, 2 m cells; empty: bot drivers go straight
    NavGrid boat_nav;  // landing craft (else boat) map, 4 m cells; empty: boats go straight
    bool troop_boat(const Veh& v) const { return v.ship && !v.plane && v.len < 8; }  // LCVP, Higgins, Daihatsu
    void disembark(Veh& v, float t);
    void ashore(Veh& v, float t);
    // Out of rounds and magazines for its primary (not reloading), with a pistol: it fires the pistol.
    static bool on_sidearm(const Bot& b, float t) {
        if (b.sidearm.name.empty()) return false;
        return (b.draws && b.side_ammo.rounds + b.side_ammo.spare > 0) || (!b.ammo.unlimited && b.ammo.rounds == 0 && b.ammo.spare == 0 && !b.ammo.reloading(t));
    }
    // What a bot shows in its hands: the pack or wrench for a second after each use unless it fires, else a firearm
    struct InHand { const WeaponDef& def; const Ammo& ammo; float shot; size_t first, parts; };
    static InHand in_hand(const Bot& b, float t) {
        if (t - b.mended_at < 1 && b.last_shot < b.mended_at) return {b.wrench, b.wrench_charge, b.mended_at, b.wrench_first, b.wrench_parts};
        if (on_sidearm(b, t)) return {b.sidearm, b.side_ammo, b.last_shot, b.side_first, b.side_parts};
        return {b.weapon, b.ammo, b.last_shot, b.held_first, b.held_parts};
    }
    static constexpr float kTipped = 0.7071f;  // a vehicle whose up axis rises less lies on its side (BBChange::isUpsideDown)
    int patient(const Bot& b) const;
    void lay_charges(Bot& b, size_t bi, float t);
    void board(Bot& b, float t);
    bool walkable(const Bot& b, float x, float z) const;  // straight on, no wall between
    bool man_gun(Bot& b, float t, const float target[3], int target_veh, bool watch = false);  // a stationary gun at hand better than its weapon; watch: nobody there yet
    void crew(Bot& b, float t, float step, const float* target, int target_veh);
    void leave(Bot& b);
    void fire_alt(float t);                         // the player's alternate trigger
    bool drop(Veh& v, Seat& st, float t, int tm, int number = -1);   // the seat's alternate weapon (a bomb), if ready
    void fly(Bot& b, float t, const float* target);
    int want_plane(size_t vi) const;  // the bot walking to that aircraft, or -1
    bool runway_clear(size_t vi) const;  // nothing parked straight ahead of that aircraft
    std::map<std::tuple<std::string, bool (*)(const std::string&), bool>, ObjectPlan> plans_;
    float size_of(const std::string& name);
    const ObjectPlan& tree_at(const std::string& name, const Mat4& world, bool (*hide)(const std::string&) = nullptr, bool wreck = false, const JointFn& joint = nullptr);
    void refresh_muzzles(Veh& v);
    void place_guns(Veh& v, const std::vector<Node>& nodes, const std::vector<DrawItem>& parts);
    void volley(Veh& v, size_t s, bool alt, int tm, int number, float astray = 0);  // one shot of all guns on a trigger; astray: more deviation
    void seat_point(const Veh& v, size_t s, float out[3]) const;
    const Seat* shown_seat(int veh, int s) const;  // the seat if its soldier is drawn (seatFlags), else null
    static Mat4 seat_place(const Seat& st);         // the same, vehicle space
    void seat_crews();                              // tells the physics who can be shot aboard
    Mat4 seated(int veh, const Seat& st) const;     // where a seated soldier's model goes
    std::array<int, 3> deaths{0, 0, 0};
    int detours = 0;  // sidesteps taken by stuck bots
    int grenades_thrown = 0, boardings = 0, wrecks = 0, mines_laid = 0, packs_laid = 0, guns_manned = 0, bombs = 0;
    DamageTable damage;
    WeaponDef hand;  // the weapon in hand, and its ammunition
    Ammo hand_ammo;
    Deviation hand_dev;
    Windup windup_;
    // The player's view shakes with the lower and upper body's states and with what happens (hit, killed, explosions,
    // the seat's gun): BFSoldier::updateCameraShake. In a vehicle only the last.
    void shake(const std::string& lower, const std::string& upper);  // once a frame
    const std::map<std::string, ShakeState> shakes_{shake_states(con.settings["animationstatemachine"])};
    Shaker legs_shake_, arms_shake_, jolt_;
    ViewShake view_shake_;
    float shaken_at_ = 0, shaken_hp_ = 0;
    bool blasted_ = false;  // an explosion since the last frame
    std::vector<std::pair<WeaponDef, Ammo>> loadout;  // the kit's weapons that fire; the held one's ammo lives in hand_ammo
    size_t slot = 0;
    std::vector<std::pair<size_t, size_t>> loadout_items;  // per slot: first draw item, count (held weapon models)
    size_t add_weapon_items(const std::string& weapon);    // appends a hand weapon's parts far below; returns the count
    void select(size_t i);
    WeaponBar weapon_bar_;
    bool map_drawn_ = false;    // the level has a picture for the minimap
    bool wheel_sound_ = false;  // the wheel turned: heard in the next step
    std::vector<std::string> weapon_icons() const;  // the kit's addWeaponIcon pictures, by item
    void menu_sound(int patch);                     // of menu/menusound.ssc, at the ear
    void refill_loadout();
    void equip_player(int kit);  // from own_armory_
    bool was_dead_ = false;      // when the spawn screen last looked
    bool fire_held = false;  // trigger held last step (fireOnce weapons)
    bool zoomed = false, alt_held_ = false;  // on foot: zoom toggled by the alternate trigger
    float unzoomed_until_ = 0;              // a bolt-action shot drops the zoom until then (unZoomBetweenFireTime)
    bool zoom_view() const { return zoomed && cur < 0 && !player_dead && hand.zoom_fov > 0 && now >= unzoomed_until_; }
    float last_shot = -10;   // the player's, game time
    bool was_reloading = false;
    // Upper-body and weapon states for a soldier holding `w`: firing (shot within the last moment), reloading.
    void arm_states(SoldierView& v, const std::string& w, const WeaponDef& def, const Ammo& ammo, float shot, int pose, float raised) const;
    int posture = 0;         // the player's: 0 stand, 1 crouch, 2 prone
    size_t chute_first = 0, chute_parts = 0;  // the parachute's draw items (far below while closed)
    size_t fp_first = 0, fp_parts = 0;        // first-person arms and body (far below in third person)
    bool first_person = false;
    bool gunner_view = true;    // in a vehicle: first person (the seat's Camera, else the weapon); V: the chase view
    Mat4 eye_;                  // the player's seat Camera node, posed (world)
    bool has_eye_ = false;
    float chase_[3] = {}, chased_at_ = 0;  // the view from outside: how far off the eye, and since when
    std::map<std::string, float> sizes_;   // size_of
    bool cockpits_hidden_ = false;  // static cockpit insides hidden once
    float hands[3] = {-0.12f, -1.56f, 0.1f};  // center1pHands: the 1p rig's origin from the camera
    float hands_fov = 0.47f;                  // set1pFov: the arms' own vertical field of view, radians
    float chute_k = 0;                         // setParachuteDrag / mass of the player's soldier
    float fall_damage(int character, const std::string& tmpl);  // hit points lost on the last landing
    void open_chute(int character);            // the key's press: only out of a free fall
    bool lying = false;      // prone toggled on
    // setPoseCameraPos (CommonSoldierData.inc: 0.65, 0.12, -0.7) over the original's soldier position, 1 m above the feet
    static float eye_height(int p) { return p == 2 ? 0.3f : p == 1 ? 1.12f : 1.65f; }
    float eye_height() const { return eye_height(posture); }
    static float body_height(int p) { return p == 2 ? 0.7f : p == 1 ? 1.2f : 1.8f; }  // as the physics capsules
    struct Placed {  // mines (go off near a vehicle) and explosive packs (go off by the detonator)
        int shot = -1;
        float near = 0;
        int owner = -1;           // -1 the player, else the bot that placed it
        float radius = 0, at = 0;  // a bot's pack: its blast radius, when it was left
        std::string projectile;
    };
    std::vector<Placed> placed;
    void placed_charges();
    void set_off(int owner);  // the packs of a person (bot index) or of the player (-1)
    float hand_next = 0, raised_ = -10, player_hp = 30, respawn_at = -1, now = 0;
    bool player_dead = false;
    float death_seen_ = -1, body_yaw_ = 0, body_at_[3] = {}, killer_at_[3] = {};  // the death camera's: since when, the body, who did it
    int killer_ = -1;            // a bot's index
    float player_died_at = 0, player_died[3] = {};  // when and where, for the camera and the body
    std::vector<std::pair<float, HudInfo::FeedLine>> feed;  // (game time, line): kills, captures, destroyed vehicles
    std::map<int, Killer> killers_;  // shot id -> who fired it
    std::map<int, std::pair<std::vector<std::string>, std::vector<std::string>>> names_;  // team -> first, second names
    std::string bot_name(int tm);
    std::string display(const std::string& tmpl) const;  // a template's name as written (Sherman, Panzerschreck)
    void kill_line(const Killer* k, const std::string& victim, int side);  // the feed's line for a death; side: the victim's
    void flag_line(const ConquestFlag& f, int was);  // a control point changed hands: the feed's line and the announcement
    bool flags_shown_ = false;  // on a server: its flags have been seen, so a change is news
    void announce(int patch);  // a GamePlay.ssc announcement to the player, in its language
    // A medic pack or wrench in use by the soldier at p (source: as in SoundEvent)
    void heal(float t, const float p[3], int tm, const std::string& tmpl, float& hp, const WeaponDef& pack, Ammo& ammo, float& next, float& shot, int source);
    void hurt(Bot& b, float d, int tag, const Killer* k = nullptr, const float* from = nullptr, bool head = false);
    void falls(int ch, const float pos[3], float yaw, int pose, const float* from, bool head);  // dies: picks how, lets the body fall
    void bodies();                                    // where those fall, and who an explosion throws through the air
    void show_fall(int ch, const SoldierState& s);    // the same, as the server tells it
    void death_view(int ch, float at, SoldierView& v) const;  // from: where it came from
    void parachute_of(const std::string& tmpl);  // chute_k and hands from a soldier template
    bool mend(const float p[3], int tm, const std::string& tmpl, int source);
    float healed_sound_ = -10;
    int recover_ = 0;                             // what the player's pack last healed: HudInfo::recover
    float recover_until_ = -1, recovered_ = 0;    // shown until then; its share of hit points
    void radio(int key);
    // A message sounds and shows: name, side and soldier template of who says it, and where
    void say(const RadioLine& m, const std::string& name, int tm, const std::string& tmpl, const float at[3], int source);
    RadioLimit radio_limit_;
    int radio_sent_ = 0;
    float marked_ = -10;
    std::vector<RadioLine> radio_items() const;  // the open category, by F-key (7); empty text: nothing there
    std::string word(const std::string& key) const;  // lexicon text, else the key
    int radio_menu_ = -1;  // open radio category, -1 closed
    bool radio_bar_ = true;  // the radio category row shown (F8)
    float radio_until_ = 0, tickets_start_ = 0;
    void note(std::string m, std::string flag = "", int tm = 0) {
        while (!feed.empty() && now - feed.front().first > 6) feed.erase(feed.begin());
        feed.emplace_back(now, HudInfo::FeedLine{std::move(m), std::move(flag), tm});
    }
    std::mt19937 rng{1942};  // AI aim error; fixed seed: --shot runs repeat
    void feel(Bot& b, const float goal[3], float within = 0);  // within: of the goal itself, on whatever floor
    Feeler feeler_;
    int feels_ = -1;    // for which bot, and its life then
    int feels_life_ = 0;
    float feels_until_ = 0;
    PathFinder ways_;  // the bots' ways being looked for; after the maps it reads, so that it ends before them
};

}  // namespace obf
