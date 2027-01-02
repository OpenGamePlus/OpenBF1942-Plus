#include "physics.h"

#include <Jolt/Jolt.h>
#include <Jolt/Geometry/RayCapsule.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollidePointResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <array>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <utility>

namespace obf {

using namespace JPH;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kMaxSlope = 50;  // degrees a soldier can stand on
constexpr ObjectLayer kStatic = 0, kMoving = 1;

struct BpLayers final : BroadPhaseLayerInterface {
    uint GetNumBroadPhaseLayers() const override { return 2; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer l) const override { return BroadPhaseLayer(static_cast<uint8>(l)); }
};
struct ObjVsBp final : ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(ObjectLayer a, BroadPhaseLayer b) const override { return a == kMoving || b.GetValue() == kMoving; }
};
struct ObjPair final : ObjectLayerPairFilter {
    bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override { return a == kMoving || b == kMoving; }
};

void jolt_init() {
    static std::once_flag once;
    std::call_once(once, [] {  // process-wide, never torn down
        RegisterDefaultAllocator();
        Factory::sInstance = new Factory();
        RegisterTypes();
    });
}

void xform(const Mat4& m, float x, float y, float z, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = m.m[i] * x + m.m[4 + i] * y + m.m[8 + i] * z + m.m[12 + i];
}

const ConObject* find(const Con& con, const std::string& name) {
    auto s = con.templates.find("objecttemplate");
    if (s == con.templates.end()) return nullptr;
    auto t = s->second.find(lower(name));
    return t == s->second.end() ? nullptr : &t->second;
}

float num(const std::vector<std::string>& a, size_t i = 0) {
    float v = i < a.size() ? static_cast<float>(std::atof(a[i].c_str())) : 0.0f;
    return std::isfinite(v) ? v : 0.0f;
}

struct Walker {
    const Con& con;
    VehicleDef& def;
    std::vector<std::string> owner;  // spring template of each wheel
    std::set<std::string> gear;      // running gear: a moving bundle holding springs, and everything below it
    int visits = 0;
    std::map<std::string, int> seen;  // visits by name: joint keys, counted as scene.cpp's build_object does

    void wing(const ConObject& t, const Mat4& world) {
        WingDef w;
        float off[3] = {}, mn[3] = {}, mx[3] = {}, speed[3] = {}, acc[3] = {};
        for (auto& [k, a] : t.props) {
            if (a.empty()) continue;
            if (k == "setwinglift") w.lift = num(a);
            else if (k == "setflaplift") w.flap = num(a);
            else if (k == "setregulatetolift") w.regulate = num(a);
            else if (k == "setpositionoffset") parse_vec3(a[0], off);
            else if (k == "setpitchoffset") w.offset = num(a);
            else if (k == "setwingtoregulatorratio") w.ratio = num(a);
            else if (k == "setautomaticreset") w.reset = num(a) != 0;
            else if (k == "rememberexcessinput") w.keeps = num(a) != 0;
            else if (k == "setminrotation") parse_vec3(a[0], mn);
            else if (k == "setmaxrotation") parse_vec3(a[0], mx);
            else if (k == "setmaxspeed") parse_vec3(a[0], speed);
            else if (k == "setacceleration") parse_vec3(a[0], acc);
            else if (k == "setinputtopitch") {
                const JointDef::Input in = player_input(a[0]);
                w.input = in == JointDef::Pitch ? 1 : in == JointDef::Roll ? 2 : in == JointDef::Yaw ? 3 : 0;
            }
        }
        float range = std::max(std::fabs(mn[1]), std::fabs(mx[1]));
        if (const float s = w.reset ? std::fabs(acc[1]) : speed[1]; range > 0 && s > 0) w.rate = s / range;
        if (acc[1] < 0) w.sign = -1;
        w.range = range, w.lo = mn[1], w.hi = mx[1];
        xform(world, 0, 0, 0, w.pos);
        for (int i = 0; i < 3; ++i) w.pos[i] += off[i];  // offset in vehicle axes: main wings use it to act at the centre
        for (int i = 0; i < 3; ++i) w.normal[i] = world.m[4 + i], w.ahead[i] = world.m[8 + i];
        def.wings.push_back(w);
    }

    static constexpr float kOrigin[3] = {};
    std::vector<std::pair<std::pair<std::string, int>, Mat4>> above = {};  // the parts walk() is inside of
    void walk(const std::string& name, const Mat4& world, int depth, WheelDef ctx, bool in_gear = false, bool prop = false, int seat = 0,
              const float* local = kOrigin) {
        const ConObject* t = find(con, name);
        if (!t || depth > 16 || ++visits > 10000) return;
        std::string type = lower(t->type);
        // Crew positions: the root PlayerControlObject is seat 0; each one nested in it starts a seat (gunners, passengers).
        if (type == "playercontrolobject") {
            SeatDef sd;
            sd.name = lower(name);
            if (depth == 0 || def.seats.empty()) seat = 0, def.seats.assign(1, sd);
            else seat = static_cast<int>(def.seats.size()), def.seats.push_back(sd);
        }
        if (type == "playercontrolobject")
            for (auto& [k, a] : t->props)
                if (k == "setsoldierexitlocation" && !a.empty()) parse_vec3(a[0], def.seats[static_cast<size_t>(seat)].exit);
        if (type == "seatobject" && static_cast<size_t>(seat) < def.seats.size()) {
            SeatDef& sd = def.seats[static_cast<size_t>(seat)];
            xform(world, 0, 0, 0, sd.pos);
            sd.at = world, sd.above.clear();
            for (const auto& a : above)
                if (def.joints.count(a.first)) sd.above.push_back(a);
            for (auto& [k, a] : t->props) {
                if (a.empty()) continue;
                std::string v = lower(a[0]);
                if (k == "seatflags" && v == "c_seatshowfullbodysoldier") sd.show = 1;
                else if (k == "seatflags" && (v == "c_seatshowhalfbodysoldier" || v == "c_seathalfbodysoldier")) sd.show = 2;
                else if (k == "seatflags" && v == "c_seatshowstandingsoldier") sd.show = 3;
                else if (k == "seatanimationlowerbody") sd.lower = v;
                else if (k == "seatanimationupperbody") sd.upper = v;
            }
        }
        if (type == "firearms" && static_cast<size_t>(seat) < def.seats.size()) {
            SeatDef& sd = def.seats[static_cast<size_t>(seat)];
            WeaponDef wd = weapon_def(con, name);
            if (!wd.name.empty()) sd.guns.push_back({wd, seen[lower(name)], wd.alt});
            if (wd.alt && sd.alt.name.empty()) sd.alt = wd;
            else if (!wd.alt && sd.weapon.name.empty()) sd.weapon = wd;
        }
        std::pair<std::string, int> key{lower(name), seen[lower(name)]++};
        if (prop) def.joints[key].propeller = true;
        if (type == "spring") def.joints[key].wheel = static_cast<int>(def.wheels.size());
        if (type == "wing") def.joints[key].wing = static_cast<int>(def.wings.size());
        if (type == "rotationalbundle" || type == "landinggear") {
            JointDef j;
            float acc[3] = {};
            for (auto& [k, a] : t->props) {
                if (a.empty()) continue;
                if (k == "setinputtoyaw") j.input[0] = player_input(a[0]);
                else if (k == "setinputtopitch") j.input[1] = player_input(a[0]);
                else if (k == "setinputtoroll") j.input[2] = player_input(a[0]);
                else if (k == "setminrotation") parse_vec3(a[0], j.mn);
                else if (k == "setmaxrotation") parse_vec3(a[0], j.mx);
                else if (k == "setmaxspeed") parse_vec3(a[0], j.speed);
                else if (k == "setacceleration") parse_vec3(a[0], acc);
                else if (k == "setautomaticreset") j.reset = num(a) != 0;
            }
            for (int i = 0; i < 3; ++i) j.sign[i] = acc[i] < 0 ? -1.0f : 1.0f, j.accel[i] = std::fabs(acc[i]);
            if (type == "landinggear")  // up is the one limit that is not 0, whatever the signs of speed and acceleration (the Corsair's)
                for (int i = 0; i < 3; ++i) j.input[i] = JointDef::Gear, j.sign[i] = j.mx[i] != 0 ? 1.0f : -1.0f, j.speed[i] = std::fabs(j.speed[i]);
            j.seat = seat;
            if (j.input[0] || j.input[1] || j.input[2]) def.joints[key] = j;
        }
        bool yaw_input = false, engine_grip = true;
        float roll_most = 0, roll_acc = 0;  // the Engine bundle's roll (throttle input) setMaxRotation / setAcceleration
        // Engine kinds: c_ETCar / c_ETTank drive wheels; c_ETPlane / c_ETShip push the hull (propellers). Amphibians
        // (Elco, LVT, Schwimmwagen) carry both kinds.
        std::string etype;
        for (auto& [k, a] : t->props)
            if (type == "engine" && k == "setenginetype" && !a.empty()) etype = lower(a[0]);
        bool propeller = etype == "c_etplane" || etype == "c_etship";
        if (etype == "c_etplane") def.plane = true;
        if (etype == "c_etship") def.ship = true;
        if (type == "engine" && !propeller) ctx.driven = true;  // aircraft wheels roll freely
        if (propeller) {
            PropDef p;
            p.ship = etype == "c_etship";
            float top = 0, low = 0, speed = 0, v[3];
            for (auto& [k, a] : t->props)
                if (a.empty()) continue;
                else if (k == "settorque") p.torque = num(a);
                else if (k == "setdifferential") p.differential = num(a);
                else if (k == "setnopropellereffectatspeed") p.fade = num(a);
                else if (k == "setminrotation") parse_vec3(a[0], v), low = v[2];
                else if (k == "setmaxrotation") parse_vec3(a[0], v), top = v[2];
                else if (k == "setmaxspeed") parse_vec3(a[0], v), speed = v[2];
            if (top > 0 && speed > 0) p.rate = speed / top, p.low = std::clamp(low / top, -1.0f, 0.0f);
            xform(world, 0, 0, 0, p.pos);
            for (int i = 0; i < 3; ++i) p.axis[i] = world.m[8 + i];
            if (p.torque > 0 && p.fade > 0) def.props.push_back(p);
        }
        if (type == "wing") wing(*t, world);
        if (type == "firearms" && def.weapon.name.empty()) {
            if (WeaponDef wd = weapon_def(con, name); !wd.alt) def.weapon = wd;
        }
        if (type == "floatingbundle") {
            FloatDef f;
            xform(world, 0, 0, 0, f.pos);
            for (auto& [k, a] : t->props)
                if (!a.empty() && k == "sethullheight") f.height = num(a);
                else if (!a.empty() && k == "setfloatmaxlift") f.lift = num(a);
            if (f.height > 0) def.floats.push_back(f);
        }
        float max_yaw = 0, rate = 0;
        for (auto& [k, a] : t->props) {
            if (a.empty()) continue;
            if (depth == 0 && k == "mass") def.mass = num(a);
            if (depth == 0 && k == "drag") def.drag = num(a);
            if (depth == 0 && k == "inertiamodifier") parse_vec3(a[0], def.inertia_mod);
            if (depth == 0 && k == "setsoldierexitlocation") parse_vec3(a[0], def.exit);
            if (depth == 0 && k == "hitpoints") def.hitpoints = num(a);
            if (depth == 0 && k == "explosionforcemod") def.push_mod = std::clamp(num(a), 0.0f, 1000.0f);
            if (depth == 0 && k == "explosionforcemax") def.push_max = std::clamp(num(a), 0.0f, 1000.0f);
            if (depth == 0 && k == "anglemod") def.angle_mod = std::clamp(num(a), 0.0f, 1.0f);
            if (depth == 0 && k == "speedmod") def.speed_mod = num(a);
            if (depth == 0 && k == "material") def.material = std::atoi(a[0].c_str());
            if (type == "engine" && !propeller && k == "settorque") def.torque = num(a);
            if (type == "engine" && !propeller && k == "setdifferential") def.differential = num(a);
            if (type == "engine" && !propeller && k == "setnumberofgears") def.gears = std::clamp(std::atoi(a[0].c_str()), 1, 5);
            if (type == "engine" && !propeller && k == "setgearup") def.gear_up = num(a);
            if (type == "engine" && !propeller && k == "setgeardown") def.gear_down = num(a);
            if (type == "engine" && !propeller && (k == "setmaxrotation" || k == "setacceleration")) {
                float v[3];
                parse_vec3(a[0], v);
                (k == "setmaxrotation" ? roll_most : roll_acc) = std::fabs(v[2]);
            }
            if ((type == "rotationalbundle" || type == "engine") && k == "setinputtoyaw" && player_input(a[0]) == JointDef::Yaw) yaw_input = true;
            if (type == "engine" && k == "setenginetype" && lower(a[0]) == "c_ettank") def.tracked = true;
            if (k == "setmaxrotation" || k == "setmaxspeed") {
                float v[3];
                parse_vec3(a[0], v);
                (k == "setmaxrotation" ? max_yaw : rate) = std::fabs(v[0]);
            }
            if (type == "spring" && k == "setstrength") ctx.strength = num(a);
            if (type == "spring" && k == "setdamping") ctx.damping = num(a);
            if (type == "spring" && k == "grip") engine_grip = lower(a[0]) == "c_pgfenginegrip";  // the others only roll along
        }
        // The engine's input is its bundle's roll over setMaxRotation (Mac client Engine::handleUpdate): 10 / 1 or 55000 /
        // 5000 for bf1942's land engines, a ramp of 0.1 s (3 ticks in the Berlin recording).
        if (type == "engine" && !propeller && roll_most > 0) def.throttle_rate = roll_acc / roll_most;
        // Tank turn rate = engine yaw setMaxSpeed x 16 deg/s (4 -> 64 deg/s, artillery 1 -> 16): driven T34s turned at up to
        // 60-74 deg/s at 2-6 m/s on the Berlin recording; the factor itself is ours.
        if (yaw_input && type == "engine") def.turn_rate = rate * 16;
        else if (yaw_input) ctx.steer_deg = max_yaw, ctx.steer_rate = rate;
        if (type == "spring") {
            WheelDef w = ctx;
            w.driven = w.driven && engine_grip;
            xform(world, 0, 0, 0, w.pos);
            std::copy(local, local + 3, w.local);
            owner.push_back(lower(name));
            def.wheels.push_back(w);
        }
        struct Child {
            std::string name;
            float pos[3] = {}, rot[3] = {};
        };
        std::vector<Child> children;
        for (auto& [k, a] : t->props) {
            if (a.empty()) continue;
            if (k == "addtemplate") children.push_back({a[0]});
            else if (k == "setposition" && !children.empty()) parse_vec3(a[0], children.back().pos);
            else if (k == "setrotation" && !children.empty()) parse_vec3(a[0], children.back().rot);
        }
        if (type == "lodobject" && children.size() > 1) children.resize(1);  // as scene.cpp: first detail level
        for (auto& c : children) {
            const ConObject* ct = find(con, c.name);
            // Only moving bundles (tracks, wheel hubs, engine); aircraft hang gear springs off the main body.
            if (ct && lower(ct->type) == "spring" && (type == "animatedbundle" || type == "rotationalbundle" || type == "engine")) in_gear = true;
        }
        if (in_gear) gear.insert(lower(name));
        above.push_back({key, world});
        for (auto& c : children) {
            const ConObject* ct = find(con, c.name);
            std::string ctype = ct ? lower(ct->type) : "";
            // Propellers: the meshes hanging straight off an aircraft engine (gear legs are LandingGear, not these).
            bool child_prop = etype == "c_etplane" && (ctype == "lodobject" || ctype == "simpleobject");
            walk(c.name, world * translate(c.pos[0], c.pos[1], c.pos[2]) * rotation_ypr(c.rot[0], c.rot[1], c.rot[2]), depth + 1, ctx,
                 in_gear, child_prop, seat, c.pos);
        }
        above.pop_back();
    }
};

// A big concave part (a carrier: deck, island and mast in one mesh) as 8 m columns, each a convex hull of the
// triangles' surface sampled every metre, overlapping its neighbours by 1 m so there are no gaps. Deck columns stay
// flat at deck height; one hull would cover the deck with the island's top.
void columns(const std::vector<CollisionMesh>& meshes, const Mat4& world, VehicleDef& def) {
    const float cell = 8, margin = 1, step = 1;
    std::map<std::pair<int, int>, std::vector<float>> cols;
    auto add = [&](const float* q) {  // into its column and the neighbours within the margin
        int x0 = static_cast<int>(std::floor((q[0] - margin) / cell)), x1 = static_cast<int>(std::floor((q[0] + margin) / cell));
        int z0 = static_cast<int>(std::floor((q[2] - margin) / cell)), z1 = static_cast<int>(std::floor((q[2] + margin) / cell));
        for (int cx = x0; cx <= x1; ++cx)
            for (int cz = z0; cz <= z1; ++cz) cols[{cx, cz}].insert(cols[{cx, cz}].end(), q, q + 3);
    };
    for (const CollisionMesh& c : meshes) {
        size_t nv = c.vertices.size() / 3;
        for (size_t f = 0; f + 2 < c.faces.size(); f += 3) {
            if (c.faces[f] >= nv || c.faces[f + 1] >= nv || c.faces[f + 2] >= nv) continue;
            float t[3][3];
            for (int k = 0; k < 3; ++k) {
                const float* v = &c.vertices[static_cast<size_t>(c.faces[f + static_cast<size_t>(k)]) * 3];
                xform(world, v[0], v[1], v[2], t[k]);
            }
            float e = 0;
            for (int k = 0; k < 3; ++k)
                e = std::max(e, std::hypot(t[k][0] - t[(k + 1) % 3][0], t[k][1] - t[(k + 1) % 3][1], t[k][2] - t[(k + 1) % 3][2]));
            if (!std::isfinite(e)) continue;
            int n = std::clamp(static_cast<int>(std::ceil(e / step)), 1, 200);
            for (int i = 0; i <= n; ++i)
                for (int j = 0; i + j <= n; ++j) {
                    float a = static_cast<float>(i) / static_cast<float>(n), b = static_cast<float>(j) / static_cast<float>(n), q[3];
                    for (int k = 0; k < 3; ++k) q[k] = t[0][k] + a * (t[1][k] - t[0][k]) + b * (t[2][k] - t[0][k]);
                    add(q);
                }
        }
    }
    for (auto& [key, pts] : cols)
        if (pts.size() >= 12) def.hull.insert(def.hull.end(), pts.begin(), pts.end()), def.hull_split.push_back(def.hull.size());
}

}  // namespace

static std::string mesh_file(const Con& con, const std::string& geometry) {
    const auto all = con.templates.find("geometrytemplate");
    if (all == con.templates.end()) return "";
    const auto g = all->second.find(lower(geometry));
    if (g != all->second.end() && lower(g->second.type) == "standardmesh")
        for (const auto& [k, a] : g->second.props)
            if (k == "file" && !a.empty()) return "standardmesh/" + lower(a[0]) + ".sm";
    return "";
}

WeaponDef weapon_def(const Con& con, const std::string& name) {
    WeaponDef wd;
    const ConObject* t = find(con, name);
    if (!t) return wd;
    std::string proj;
    bool muzzle_next = false;  // the last addTemplate was the muzzle effect: its setPosition follows
    bool use_scope = false, charge = false;
    for (auto& [k, a] : t->props) {
        if (a.empty()) continue;
        if (k == "projectiletemplate") proj = a[0];
        else if (k == "heataddwhenfire") wd.heat = std::clamp(num(a), 0.0f, 1.0f);
        else if (k == "cooldownpersec") wd.cool = std::clamp(num(a), 0.0f, 100.0f);
        else if (k == "timedelayonoverheat") wd.heat_delay = std::clamp(num(a), 0.0f, 60.0f);
        else if (k == "velocitydependentonheat") charge = num(a) != 0;  // a grenade: how hard it is thrown
        else if (k == "projectileposition") parse_vec3(a[0], wd.from);
        else if (k == "addrootspeed") wd.root_speed = std::atoi(a[0].c_str()) != 0;
        else if (k == "addfirearmsposition" && wd.barrels.size() < 32) {
            WeaponDef::Barrel b;
            parse_vec3(a[0], b.pos);
            if (a.size() > 1) parse_vec3(a[1], b.rot);
            wd.barrels.push_back(b);
        }
        else if (k == "setasynchronyfire") wd.in_turn = std::atoi(a[0].c_str()) != 0;
        else if (k == "velocity") wd.velocity = num(a);
        else if (k == "soldiercameraposition" && !a.empty()) parse_vec3(a[0], wd.cam_pos);
        else if (k == "zoomfov") wd.zoom_fov = std::clamp(num(a), 0.0f, 1.0f);
        else if (k == "unzoombetweenfiretime") wd.unzoom = std::max(0.0f, num(a));
        else if (k == "setfirecamerashakeanimationstate") wd.shakes = true;
        else if (k == "firedelay") wd.fire_delay = std::clamp(num(a), 0.0f, 10.0f);
        else if (k == "hideduringfiretime") wd.hide = num(a);
        else if (k == "usescope") use_scope = num(a) != 0;
        else if (k == "setscopeicon") wd.scope = menu_texture(a[0]);
        else if (k == "roundoffire" && num(a) > 0) wd.interval = 1.0f / std::min(num(a), 50.0f);  // rounds per second
        else if (k == "itemindex") wd.item = std::atoi(a[0].c_str());
        else if (k == "magsize") wd.mag_size = std::max(0, std::atoi(a[0].c_str()));
        else if (k == "numofmag") wd.mags = std::max(0, std::atoi(a[0].c_str()));
        else if (k == "reloadtime") wd.reload = std::clamp(num(a), 0.0f, 30.0f);
        else if (k == "fireonce") wd.fire_once = std::atoi(a[0].c_str()) != 0;
        else if (k == "allowreloadonemptycliponly") wd.clip_only = num(a) != 0;
        else if (k == "changeweaponwhennoammo") wd.spent = num(a) != 0;
        else if (k == "settracertemplate" && a.size() >= 2 && a[1].find('/') != std::string::npos)
            wd.tracer_every = std::clamp(std::atoi(a[1].c_str() + a[1].find('/') + 1), 0, 100);
        else if (k == "ammotype") wd.ammo_type = std::atoi(a[0].c_str());
        else if (k == "magtype") wd.heals = std::atoi(a[0].c_str()) == 1, wd.looks = std::atoi(a[0].c_str()) == 2;
        else if (k == "setinputfire") wd.alt = lower(a[0]) == "c_pialtfire";
        else if (k == "setfiredev") for (size_t i = 0; i < 3; ++i) wd.fire_dev[i] = num(a, i);
        else if (k == "setmindev") wd.min_dev = num(a);
        else if (k == "sethasrecoilforce") wd.recoils = num(a) != 0;
        else if (k == "setgobackonrecoil") wd.recoil_back = num(a) != 0;
        else if (k == "setrecoilforceup" || k == "setrecoilforceleftright") {
            float* to = k == "setrecoilforceup" ? wd.recoil_up : wd.recoil_side;
            if (std::sscanf(a[0].c_str(), "%*[^/]/%f/%f", to, to + 1) != 2 || !std::isfinite(to[0]) || !std::isfinite(to[1])) to[0] = to[1] = 0;
        }
        else if (k == "setdevmod") for (size_t i = 0; i < 3; ++i) wd.dev_mod[i] = num(a, i) > 0 ? num(a, i) : 1.0f;
        else if (k == "setspeeddev") for (size_t i = 0; i < 4; ++i) wd.speed_dev[i] = num(a, i);
        else if (k == "setturndev") for (size_t i = 0; i < 4; ++i) wd.turn_dev[i] = num(a, i);
        else if (k == "setmiscdev") for (size_t i = 0; i < 3; ++i) wd.misc_dev[i] = num(a, i);
        else if (k == "addtemplate") {  // its EffectBundle child: the muzzle flash (e_MuzzGun)
            muzzle_next = false;
            if (const ConObject* c = find(con, a[0]); wd.muzzle.empty() && c && lower(c->type) == "effectbundle" && lower(a[0]).find("muzz") != std::string::npos)
                wd.muzzle = lower(a[0]), muzzle_next = true;
        } else if (k == "setposition" && muzzle_next) parse_vec3(a[0], wd.muzzle_pos);
    }
    wd.detonates = lower(name) == "detonator";  // by its name, as the original's BFSoldierTemplate::init
    if (charge) wd.charge = std::exchange(wd.heat, 0.0f);
    if (wd.heals || wd.detonates || wd.looks) {  // no projectile
        if (!use_scope) wd.scope.clear();
        if (wd.looks) wd.projectile = lower(proj);
        return wd.name = lower(name), wd;
    }
    const ConObject* p = proj.empty() ? nullptr : find(con, proj);
    if (!p || !(wd.velocity > 0 || (wd.alt && wd.velocity == 0))) return WeaponDef{};  // bombs fall from rest
    wd.name = lower(name);
    wd.projectile = lower(proj);
    bool die_after = true, collision_effect = true, sized = false;
    for (auto& [k, a] : p->props) {
        if (a.empty()) continue;
        if (k == "networkableinfo" || k == "setnetworkableinfo") wd.networked = true;
        else if (k == "geometry") wd.mesh = mesh_file(con, a[0]);
        else if (k == "addtemplate") {
            if (const ConObject* c = find(con, a[0]); c && lower(c->type) == "effectbundle") wd.trail = lower(a[0]);
        }
        else if (k == "material") wd.material = std::atoi(a[0].c_str());
        else if (k == "material2") wd.material2 = std::atoi(a[0].c_str());
        else if (k == "gravitymodifier") wd.gravity = std::clamp(num(a), -10.0f, 10.0f);
        else if (k == "radius") wd.radius = std::clamp(num(a), 0.0f, 100.0f), sized = true;
        else if (k == "forceonexplosion") wd.force = std::clamp(num(a), 0.0f, 10000.0f);
        else if (k == "ymodonexplosion") wd.y_mod = std::clamp(num(a), 0.0f, 100.0f);
        else if (k == "mindamage") wd.min_damage = std::clamp(num(a), 0.0f, 1.0f);
        else if (k == "disttostartlosedamage") wd.lose_from = num(a);
        else if (k == "disttomindamage") wd.lose_to = num(a);
        else if (k == "dieaftercoll") die_after = std::atoi(a[0].c_str()) != 0;
        else if (k == "hascollisioneffect") collision_effect = std::atoi(a[0].c_str()) != 0;
        else if (k == "explodenearenemydistance") wd.near = std::clamp(num(a), 0.0f, 100.0f);
        else if (k == "endeffecttemplate") wd.end_effect = lower(a[0]);
        else if (k == "proximityfuseprimer") wd.primer = num(a);
        else if (k == "timetolive") {  // CRD_NONE/<seconds>/... or CRD_UNIFORM/<from>/<to>/...
            float t[2] = {};
            if (const int n = std::sscanf(a[0].c_str(), "%*[^/]/%f/%f", t, t + 1); n >= 1 && std::isfinite(t[0])) wd.ttl = std::clamp(t[0], 0.1f, 360.0f);
            if (lower(a[0]).rfind("crd_uniform", 0) == 0 && std::isfinite(t[1])) wd.ttl_to = std::clamp(t[1], 0.0f, 360.0f);
        }
    }
    if (!sized && wd.material2 >= 0) wd.radius = 10;  // ProjectileTemplate's default: tank shells
    // Grenades, mines and packs (no collision effect) bounce and rest until their fuse; bombs (dieAfterColl 0 too) burst on contact.
    wd.bounce = !die_after && !collision_effect;
    if (!use_scope) wd.scope.clear();
    return wd;
}

JointDef::Input player_input(const std::string& s) {
    static const std::pair<const char*, JointDef::Input> inputs[] = {
        {"c_piyaw", JointDef::Yaw}, {"c_pipitch", JointDef::Pitch}, {"c_piroll", JointDef::Roll},
        {"c_pithrottle", JointDef::Throttle}, {"c_pimouselookx", JointDef::LookX}, {"c_pimouselooky", JointDef::LookY}};
    const std::string in = lower(s);
    for (size_t i = 0; i < std::size(inputs); ++i)
        if (in == inputs[i].first || in == std::to_string(i)) return inputs[i].second;
    return JointDef::None;
}

VehicleDef vehicle_def(const Con& con, const Vfs& vfs, const std::string& name) {
    VehicleDef def;
    Walker w{con, def, {}, {}, 0, {}};
    w.walk(name, Mat4::identity(), 0, WheelDef{});
    std::map<std::string, int> skipped;
    std::map<std::string, SmMesh> cache;
    std::vector<float> boxes;
    for (const DrawItem& item : build_object(con, vfs, name, Mat4::identity(), skipped)) {
        if (item.mesh.size() < 3 || item.mesh.compare(item.mesh.size() - 3, 3, ".sm") != 0) continue;
        auto it = cache.find(item.mesh);
        if (it == cache.end()) it = cache.emplace(item.mesh, sm_parse(vfs.read(item.mesh))).first;
        const SmMesh& m = it->second;
        // Armour: the last collision block (meshes with two carry the per-face armour materials in the second; unverified),
        // every part including wheels and tracks. shortcut: drawn at rest; turrets turning do not move their armour.
        if (!m.collision.empty()) {
            const CollisionMesh& cm = m.collision.back();
            size_t nv = cm.vertices.size() / 3;
            for (size_t f = 0; f + 2 < cm.faces.size(); f += 3) {
                if (cm.faces[f] >= nv || cm.faces[f + 1] >= nv || cm.faces[f + 2] >= nv) continue;
                float tri[9];
                for (int k = 0; k < 3; ++k) {
                    const float* v = &cm.vertices[static_cast<size_t>(cm.faces[f + static_cast<size_t>(k)]) * 3];
                    xform(item.world, v[0], v[1], v[2], tri + 3 * k);
                }
                def.armor.insert(def.armor.end(), tri, tri + 9);
                def.armor_material.push_back(f / 3 < cm.material.size() ? cm.material[f / 3] : def.material);
            }
        }
        if (std::find(w.owner.begin(), w.owner.end(), item.owner) != w.owner.end()) {  // wheel radius from mesh height
            float r = (m.bbox[4] - m.bbox[1]) / 2;
            if (!m.collision.empty()) {  // what touches the ground: a T34's 0.426 m, its drawn wheel 0.419
                float low = 0;
                for (size_t v = 1; v < m.collision.front().vertices.size(); v += 3) low = std::min(low, m.collision.front().vertices[v]);
                if (low < -0.05f) r = -low;
            }
            if (std::isfinite(r) && r > 0.05f && r < 5)
                for (size_t i = 0; i < def.wheels.size(); ++i)
                    if (w.owner[i] == item.owner) def.wheels[i].radius = r;
            continue;
        }
        // Tracks and rollers are drawn but not part of the hull: the springs carry the vehicle.
        // (Tank track meshes reach the wheel bottoms; in the hull they scrape the ground.)
        if (w.gear.count(item.owner)) continue;
        float p[3];
        size_t before = def.hull.size();
        // The first block is what meets the ground; the last, for shots, may reach under the wheels (M3A1, Hanomag).
        if (!m.collision.empty()) {
            const std::vector<float>& c = m.collision.front().vertices;
            for (size_t v = 0; v + 2 < c.size(); v += 3) {
                xform(item.world, c[v], c[v + 1], c[v + 2], p);
                if (std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])) def.hull.insert(def.hull.end(), p, p + 3);
            }
        }
        if (def.hull.size() > before) {
            float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
            for (size_t i = before; i < def.hull.size(); i += 3)
                for (int k = 0; k < 2; ++k) lo[k] = std::min(lo[k], def.hull[i + 2 * k]), hi[k] = std::max(hi[k], def.hull[i + 2 * k]);
            if (std::max(hi[0] - lo[0], hi[1] - lo[1]) > 20) {  // big part: columns instead of one convex hull
                def.hull.resize(before);
                columns(m.collision, item.world, def);
            } else {
                def.hull_split.push_back(def.hull.size());
            }
        }
        if (def.turn_inertia == 0) {  // the first mesh is the hull
            const float w = m.bbox[3] - m.bbox[0], l = m.bbox[5] - m.bbox[2], inertia = (w * w + l * l) / 3;
            if (std::isfinite(inertia)) def.turn_inertia = inertia;
            for (int i = 0; i < 3; ++i) def.box[i] = m.bbox[3 + i] - m.bbox[i];
            if (!m.collision.empty())
                for (size_t v = 0; v + 2 < m.collision.front().vertices.size(); v += 3) {
                    const float* c = &m.collision.front().vertices[v];
                    xform(item.world, c[0], c[1], c[2], p);
                    def.keel.insert(def.keel.end(), p, p + 3);
                }
        }
        for (int i = 0; i < 8; ++i) {  // fallback if no part has a collision block (cockpits, guns often have none)
            xform(item.world, m.bbox[i & 1 ? 3 : 0], m.bbox[i & 2 ? 4 : 1], m.bbox[i & 4 ? 5 : 2], p);
            boxes.insert(boxes.end(), p, p + 3);
        }
    }
    if (def.hull.empty()) {
        def.hull_split.clear();
        for (size_t i = 0; i + 2 < boxes.size(); i += 3)
            if (std::isfinite(boxes[i]) && std::isfinite(boxes[i + 1]) && std::isfinite(boxes[i + 2])) def.hull.insert(def.hull.end(), &boxes[i], &boxes[i] + 3);
    }
    if (def.hull.size() < 12) throw std::runtime_error("vehicle " + name + ": no hull geometry");
    if (!(def.mass > 0)) def.mass = 1000;
    return def;
}

namespace {
struct AllBut final : BodyFilter {
    std::vector<BodyID> ids;
    bool ShouldCollide(const BodyID& id) const override { return std::find(ids.begin(), ids.end(), id) == ids.end(); }
    bool ShouldCollideLocked(const Body& body) const override { return ShouldCollide(body.GetID()); }
};
}  // namespace

struct Physics::Impl {
    BpLayers bp;
    ObjVsBp ovb;
    ObjPair pair;
    TempAllocatorImpl temp{32 * 1024 * 1024};
    // shortcut: single-threaded jobs keep runs repeatable; move to JobSystemThreadPool when maps get busy.
    JobSystemSingleThreaded jobs{cMaxPhysicsJobs};
    PhysicsSystem sys;
    std::map<std::string, RefConst<Shape>> meshes;
    struct Vehicle {
        VehicleDef def;
        BodyID id;
        float throttle = 0, steer = 0, pitch = 0, roll = 0, prop_angle = 0;
        float gear = 0;  // landing gear: 1 going up or up, -1 down, 0 left as it is
        float turn = 0;  // tracked: the yaw rate its tracks turn it at now, rad/s
        std::vector<std::array<float, 2>> looks;  // per seat: c_PIMouseLookX / Y
        std::vector<float> wheel_steer, deflection, excess;  // excess: input a wing still has to act on, in full deflections x 1/30 s
        std::vector<float> wheel_spin, wheel_offset;  // degrees; metres up the spring from the model position
        std::array<float, 2> track_run{};                     // Physics::track_run, left and right
        std::map<std::pair<std::string, int>, std::array<float, 3>> angle;  // generic joints, degrees
        std::map<std::pair<std::string, int>, std::array<float, 3>> rate;   // their speeds, of 16 x setMaxSpeed
        bool wet = false;  // centre of mass under the water level (water impacts on entering)
        bool on_wheels = false;  // some wheel touched the ground in the last step
        bool touched = false;    // the hull touched something in the last step
        bool firm = false;       // its wheels stand on what never moves
        bool asleep = false;     // at rest: no forces until something wakes its body
        bool settled = false;    // its joints stood still in the last step
        float still = 0;         // seconds it has stood
        bool let_be() const {    // nobody steers it and no engine turns
            return throttle == 0 && steer == 0 && pitch == 0 && roll == 0 &&
                   std::all_of(props.begin(), props.end(), [](const EngineState& e) { return std::fabs(e.state) < 0.02f && std::fabs(e.input) < 0.02f; });
        }
        EngineState engine;
        std::vector<EngineState> props;  // aircraft: per PropDef
        std::vector<float> swing;        // aircraft: per wing without automatic reset, degrees per second
    };
    std::vector<Vehicle> vehicles;
    std::vector<float> ground;  // terrain samples [z][x] as the height field, n x n, cell metres apart
    uint32 ground_n = 0;
    float ground_cell = 1;
    // Terrain height at x, z (bilinear; the height field's triangles differ by centimetres); NaN off the map.
    float ground_at(float x, float z) const {
        float fx = x / ground_cell, fz = z / ground_cell, last = static_cast<float>(ground_n) - 1;
        if (ground_n < 2 || !(fx >= 0 && fz >= 0 && fx < last && fz < last)) return std::nanf("");
        uint32 c = static_cast<uint32>(fx), r = static_cast<uint32>(fz);
        float u = fx - static_cast<float>(c), w = fz - static_cast<float>(r);
        const float* g = ground.data();
        return (g[r * ground_n + c] * (1 - u) + g[r * ground_n + c + 1] * u) * (1 - w) + (g[(r + 1) * ground_n + c] * (1 - u) + g[(r + 1) * ground_n + c + 1] * u) * w;
    }
    struct Soldier {
        Ref<CharacterVirtual> ch;
        Vec3 want = Vec3::sZero();
        Vec3 carry = Vec3::sZero();  // horizontal velocity of what it last stood on: kept in the air
        bool jump = false, active = true, body = false;  // body: dead, falling
        float rest = 0;  // a body: seconds it has lain still
        int posture = 0;
        float chute = 0;    // parachute drag per mass; 0 closed
        float fall = 0;     // downward speed last step in the air
        Vec3 falling = Vec3::sZero();  // and its whole velocity
        float landing = 0, landing_cos = 1, drop = 0;  // as take_landing()
        float left_y = 0;  // height of what it last stood on or held
        unsigned jumps = 0, landings = 0;  // counts, for sounds: jumps taken, touch-downs above 3 m/s
        bool swimming = false;  // head held at the surface
        int ladder = 0;  // on a ladder: 1 climbing up, -1 down, 2 holding on; 0 off
    };
    std::vector<Soldier> soldiers;
    struct Ladder {
        float lo[3], hi[3];  // world box of its collision mesh
    };
    std::vector<Ladder> ladders;
    void soldier(Soldier& s);
    void park(const Soldier& s);
    struct Shot {
        Vec3 p, v;
        int material, material2, ignore, ignore_character;
        float ttl;
        int tag;
        float radius;
        bool bounce;
        int id;
        float gravity;
        bool resting = false;
        bool led = false;    // Physics::lead
        float lead = 0;      // seconds it still moves by itself
        float near = 0, primer = 0;  // Physics::fuse
    };
    int next_shot = 1;
    std::vector<Shot> shots;
    std::vector<Physics::Hit> hits;
    void projectiles();
    int armor(const Vehicle& v, RVec3 from, Vec3 dir, float& cos, float* far = nullptr) const;
    std::vector<Seated> crew;
    const Seated* crewman(const Shot& s, const Vec3& step, int struck, float end, float& at, float& height) const;
    float acc = 0, water = -1e9f;
    std::vector<Physics::Crash> crashes;
    std::map<int, RefConst<PhysicsMaterial>> ref_materials;     // one Jolt material per MaterialManager id
    std::map<const PhysicsMaterial*, int> material_ids;         // and back
    // Hull contacts of a vehicle (body user data: index + 1) with a static body, as they begin. Called inside
    // PhysicsSystem::Update, before the solver: the velocity is the one it hit with. Single-threaded jobs: no lock.
    // shortcut: none while a wheel touches the ground (our hulls scrape the terrain where the original's ride clear).
    struct Contacts final : ContactListener {
        std::vector<Physics::Crash>* out = nullptr;
        std::vector<Vehicle>* vehicles = nullptr;
        const std::map<const PhysicsMaterial*, int>* ids = nullptr;
        void touch(const Body& a, const Body& b) {
            for (const Body* o : {&a, &b})
                if (const uint64 i = o->GetUserData(); i > 0 && i <= vehicles->size()) (*vehicles)[static_cast<size_t>(i - 1)].touched = true;
        }
        void ram(const Body& a, const Body& b, Vec3 n) {
            const auto of = [&](const Body& x) -> const Vehicle* { const size_t i = static_cast<size_t>(x.GetUserData() - 1); return i < vehicles->size() ? &(*vehicles)[i] : nullptr; };
            const Vehicle *va = of(a), *vb = of(b);
            if (!va || !vb) return;
            const Vec3 v = a.GetLinearVelocity() - b.GetLinearVelocity();
            Physics::Crash c;
            c.vehicle = static_cast<int>(a.GetUserData() - 1), c.other = static_cast<int>(b.GetUserData() - 1), c.speed = v.Length();
            if (c.speed < 1) return;
            c.cos = std::fabs(v.Dot(n)) / c.speed;
            // shortcut: one with wheels against one without, a deck, only above 15 m/s straight into it: our hulls scrape
            // and bump on it where the original's ride clear
            if (va->def.wheels.empty() != vb->def.wheels.empty() && c.cos * c.speed < 15) return;
            for (const Physics::Crash& o : *out)  // hulls of several pieces touch more than once
                if (o.other >= 0 && std::minmax(o.vehicle, o.other) == std::minmax(c.vehicle, c.other)) return;
            out->push_back(c);
            std::swap(c.vehicle, c.other), out->push_back(c);
        }
        void OnContactPersisted(const Body& a, const Body& b, const ContactManifold&, ContactSettings&) override { touch(a, b); }
        void OnContactAdded(const Body& a, const Body& b, const ContactManifold& m, ContactSettings&) override {
            touch(a, b);
            bool av = a.GetUserData() > 0 && a.IsDynamic(), bv = b.GetUserData() > 0 && b.IsDynamic();
            if (av && bv) return ram(a, b, m.mWorldSpaceNormal);
            if (av == bv || !(av ? b : a).IsStatic()) return;
            const Body& veh = av ? a : b;
            size_t vi = static_cast<size_t>(veh.GetUserData() - 1);
            if (vi < vehicles->size() && (*vehicles)[vi].on_wheels) return;
            Vec3 v = veh.GetLinearVelocity();
            float sp = v.Length();
            if (sp < 1e-3f) return;
            Physics::Crash c;
            c.vehicle = static_cast<int>(veh.GetUserData() - 1), c.speed = sp, c.cos = std::fabs(v.Dot(m.mWorldSpaceNormal)) / sp;
            RVec3 p = m.mRelativeContactPointsOn1.empty() ? m.mBaseOffset : m.GetWorldSpaceContactPointOn1(0);
            for (int i = 0; i < 3; ++i) c.pos[i] = static_cast<float>(p[static_cast<uint>(i)]);
            const Body& other = av ? b : a;
            auto id = ids->find(other.GetShape()->GetMaterial(av ? m.mSubShapeID2 : m.mSubShapeID1));
            if (id != ids->end()) c.material = id->second;
            out->push_back(c);
        }
    } contacts;

    void forces(Vehicle& v);
    void rest(Vehicle& v);
    void animate(Vehicle& v);
    void fly(Vehicle& v, const RMat44& T, Vec3 lin, Vec3 ang, RVec3 com);
    bool floats(Vehicle& v, const RMat44& T, Vec3 lin, Vec3 ang, RVec3 com);
};

// Jolt's allocator hooks must exist before Impl's members (TempAllocator) are built.
Physics::Physics(const Heightmap& hm, float world_size, float water_level) : p_((jolt_init(), std::make_unique<Impl>())) {
    p_->water = water_level;
    p_->sys.Init(65536, 0, 65536, 16384, p_->bp, p_->ovb, p_->pair);
    p_->sys.SetGravity(Vec3(0, -kGravity, 0));
    p_->contacts.out = &p_->crashes, p_->contacts.vehicles = &p_->vehicles, p_->contacts.ids = &p_->material_ids;
    p_->sys.SetContactListener(&p_->contacts);
    if (hm.n < 4) return;
    // Jolt wants an even sample count: repeat the last row and column if needed.
    uint32 n = static_cast<uint32>(hm.n + (hm.n & 1));
    std::vector<float> s(static_cast<size_t>(n) * n);
    for (uint32 r = 0; r < n; ++r)
        for (uint32 c = 0; c < n; ++c)
            s[r * n + c] = hm.height(std::min<int>(static_cast<int>(r), hm.n - 1), std::min<int>(static_cast<int>(c), hm.n - 1));
    float cell = world_size / static_cast<float>(hm.n);
    HeightFieldShapeSettings hs(s.data(), Vec3::sZero(), Vec3(cell, 1, cell), n);  // sample [z][x], as Heightmap
    auto res = hs.Create();
    p_->ground = s, p_->ground_n = n, p_->ground_cell = cell;
    if (res.HasError()) throw std::runtime_error(std::string("terrain collision: ") + res.GetError().c_str());
    p_->sys.GetBodyInterface().CreateAndAddBody(BodyCreationSettings(res.Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, kStatic),
                                                EActivation::DontActivate);
}

Physics::~Physics() = default;

void Physics::add_static(const std::string& key, const CollisionMesh& mesh, const Mat4& world) {
    auto it = p_->meshes.find(key);
    if (it == p_->meshes.end()) {
        RefConst<Shape> shape;
        VertexList verts;
        IndexedTriangleList tris;
        size_t nv = mesh.vertices.size() / 3;
        for (size_t v = 0; v < nv; ++v) verts.push_back(Float3(mesh.vertices[v * 3], mesh.vertices[v * 3 + 1], mesh.vertices[v * 3 + 2]));
        // Face materials (MaterialManager ids) as Jolt materials, for collision damage; a mesh holds at most 32.
        PhysicsMaterialList mats;
        std::map<int, uint32> slot;
        for (uint16_t m : mesh.material)
            if (!slot.count(m) && slot.size() < 32) {
                auto& rm = p_->ref_materials[m];
                if (!rm) rm = new PhysicsMaterial(), p_->material_ids[rm.GetPtr()] = m;
                slot[m] = static_cast<uint32>(mats.size()), mats.push_back(rm);
            }
        for (size_t f = 0; f + 2 < mesh.faces.size(); f += 3)  // file data: drop faces with out-of-range indices
            if (mesh.faces[f] < nv && mesh.faces[f + 1] < nv && mesh.faces[f + 2] < nv) {
                auto m = f / 3 < mesh.material.size() ? slot.find(mesh.material[f / 3]) : slot.end();
                // the files wind outward faces clockwise (signed volume negative on nearly every collision mesh, sm.md); Jolt's front faces are counter-clockwise and its contacts ignore back faces (a tank sank
                // through Battle_of_Britain's bridge deck)
                tris.push_back(IndexedTriangle(mesh.faces[f], mesh.faces[f + 2], mesh.faces[f + 1], m != slot.end() ? m->second : 0));
            }
        if (!tris.empty()) {
            MeshShapeSettings ms(std::move(verts), std::move(tris), std::move(mats));
            auto res = ms.Create();
            if (!res.HasError()) shape = res.Get();
        }
        it = p_->meshes.emplace(key, shape).first;
    }
    if (!it->second) return;
    // world = T * R * S: column lengths are the scale, a mirrored basis flips x.
    Vec3 col[3];
    float s[3];
    for (int i = 0; i < 3; ++i) {
        col[i] = Vec3(world.m[i * 4], world.m[i * 4 + 1], world.m[i * 4 + 2]);
        s[i] = col[i].Length();
        if (!(s[i] > 1e-6f) || !std::isfinite(s[i])) return;
        col[i] /= s[i];
    }
    if (col[0].Cross(col[1]).Dot(col[2]) < 0) col[0] = -col[0], s[0] = -s[0];
    Quat rot = Mat44(Vec4(col[0], 0), Vec4(col[1], 0), Vec4(col[2], 0), Vec4(0, 0, 0, 1)).GetQuaternion().Normalized();
    RefConst<Shape> shape = it->second;
    if (std::fabs(s[0] - 1) + std::fabs(s[1] - 1) + std::fabs(s[2] - 1) > 1e-4f) shape = new ScaledShape(shape, Vec3(s[0], s[1], s[2]));
    p_->sys.GetBodyInterface().CreateAndAddBody(
        BodyCreationSettings(shape, RVec3(world.m[12], world.m[13], world.m[14]), rot, EMotionType::Static, kStatic), EActivation::DontActivate);
}

bool Physics::collides(const DrawItem& item) {
    // shortcut: trees (.tm), animated meshes and spawner vehicles get no collision (vehicles are not static;
    // as static bodies a vehicle driven from its spawn point starts inside one and is pushed under the terrain).
    return !item.spawned && item.skin.empty() && item.mesh.size() >= 3 && item.mesh.compare(item.mesh.size() - 3, 3, ".sm") == 0;
}

size_t Physics::add_scene(const std::vector<DrawItem>& items, const Vfs& vfs, const std::set<std::string>& ladders) {
    size_t before = p_->sys.GetNumBodies();
    std::map<std::string, CollisionMesh> cache;
    for (const DrawItem& item : items) {
        if (!collides(item)) continue;
        auto it = cache.find(item.mesh);
        if (it == cache.end()) {
            CollisionMesh c;
            try {
                SmMesh m = sm_parse(vfs.read(item.mesh));
                if (!m.collision.empty()) c = std::move(m.collision.back());  // with two blocks the second is the detailed one that stops movement (references.md: RefractorForge, in-game test)
            } catch (const std::exception&) {
            }
            it = cache.emplace(item.mesh, std::move(c)).first;
        }
        if (!it->second.faces.empty()) add_static(item.mesh, it->second, item.world);
        if (!it->second.vertices.empty() && ladders.count(item.owner)) {  // its world box
            Impl::Ladder l{{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
            const float* m = item.world.m;
            const auto& v = it->second.vertices;
            for (size_t i = 0; i + 2 < v.size(); i += 3)
                for (int k = 0; k < 3; ++k) {
                    float w = m[k] * v[i] + m[4 + k] * v[i + 1] + m[8 + k] * v[i + 2] + m[12 + k];
                    l.lo[k] = std::min(l.lo[k], w), l.hi[k] = std::max(l.hi[k], w);
                }
            add_ladder(l.lo, l.hi);
        }
    }
    p_->sys.OptimizeBroadPhase();
    return p_->sys.GetNumBodies() - before;
}

int Physics::add_vehicle(const VehicleDef& def, const Mat4& world) {
    auto hull = [&](size_t from, size_t to) -> RefConst<Shape> {
        Array<Vec3> pts;
        for (size_t i = from; i + 2 < to && i + 2 < def.hull.size(); i += 3) pts.push_back(Vec3(def.hull[i], def.hull[i + 1], def.hull[i + 2]));
        if (pts.size() < 4) return nullptr;
        ConvexHullShapeSettings hs(pts, 0.05f);
        auto res = hs.Create();
        if (res.HasError() || res.Get()->GetInnerRadius() > 0) return res.HasError() ? nullptr : res.Get();
        // A flat part (a propeller's disc, a plate) gets 2 cm: Jolt does not sweep a body with one of no thickness
        const Vec3 n = static_cast<const ConvexHullShape*>(res.Get().GetPtr())->GetPlanes()[0].GetNormal() * 0.01f;
        const Array<Vec3> flat = pts;
        pts.clear();
        for (const Vec3& p : flat) pts.push_back(p + n), pts.push_back(p - n);
        auto thick = ConvexHullShapeSettings(pts, 0.05f).Create();
        return thick.HasError() || thick.Get()->GetInnerRadius() <= 0 ? nullptr : thick.Get();
    };
    // One convex hull per part (flat or tiny parts that fail are dropped); a single hull if that leaves nothing.
    RefConst<Shape> shape;
    if (def.fixed && !def.armor.empty()) {  // what never moves keeps its true form: soldiers spawn between a radar tower's legs
        TriangleList tris;
        for (size_t i = 0; i + 8 < def.armor.size(); i += 9) {  // clockwise, as in add_static
            const float* v = &def.armor[i];
            tris.push_back(Triangle(Float3(v[0], v[1], v[2]), Float3(v[6], v[7], v[8]), Float3(v[3], v[4], v[5])));
        }
        auto res = MeshShapeSettings(tris).Create();
        if (!res.HasError()) shape = res.Get();
    }
    if (!shape && def.hull_split.size() > 1) {
        StaticCompoundShapeSettings cs;
        size_t from = 0;
        for (size_t to : def.hull_split) {
            if (RefConst<Shape> part = hull(from, to)) cs.AddShape(Vec3::sZero(), Quat::sIdentity(), part);
            from = to;
        }
        if (!cs.mSubShapes.empty()) {
            auto res = cs.Create();
            if (!res.HasError()) shape = res.Get();
        }
    }
    if (!shape) shape = hull(0, def.hull.size());
    if (!shape) throw std::runtime_error("vehicle hull: no convex hull");
    // shortcut: centre of mass lowered to wheel-centre height (arcade stability; the hull's volume centre rolls a
    // Willys in ordinary turns). Revisit when the original's rollover behaviour is measured.
    float wy = 0;
    int carrying = 0;
    for (auto& w : def.wheels)
        if (w.strength > 0) wy += w.pos[1], ++carrying;
    // Aircraft and ships: centre of mass at the model origin, where setPositionOffset puts the main wings' lift.
    const bool afloat = def.ship && carrying == 0;  // not amphibians, balanced on their wheels
    Vec3 com_off = def.plane || afloat ? -shape->GetCenterOfMass()
                             : Vec3(0, carrying > 0 ? wy / static_cast<float>(carrying) - shape->GetCenterOfMass().GetY() : 0.0f, 0);
    if (!com_off.IsNearZero() && shape->GetSubType() != EShapeSubType::Mesh) {
        OffsetCenterOfMassShapeSettings off(com_off, shape);
        auto r2 = off.Create();
        if (!r2.HasError()) shape = r2.Get();
    }
    Vec3 c0(world.m[0], world.m[1], world.m[2]), c1(world.m[4], world.m[5], world.m[6]), c2(world.m[8], world.m[9], world.m[10]);
    Quat rot = Mat44(Vec4(c0.Normalized(), 0), Vec4(c1.Normalized(), 0), Vec4(c2.Normalized(), 0), Vec4(0, 0, 0, 1)).GetQuaternion().Normalized();
    BodyCreationSettings bs(shape, RVec3(world.m[12], world.m[13], world.m[14]), rot, def.fixed ? EMotionType::Static : EMotionType::Dynamic, kMoving);
    bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    bs.mMassPropertiesOverride.mMass = def.mass;
    bs.mLinearDamping = 0;  // drag is ours
    bs.mAngularDamping = 0.5f;
    if ((def.plane || afloat) && def.box[0] > 0 && def.box[1] > 0 && def.box[2] > 0) {  // the original's: from the hull mesh's box, over the mass
        const float w = def.box[0] * def.box[0], h = def.box[1] * def.box[1], l = def.box[2] * def.box[2];
        const float* f = def.inertia_mod;
        auto part = [&](float a, float k) { return def.mass * a / 3 * (k > 0 ? k : 1); };
        bs.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
        bs.mMassPropertiesOverride.mInertia = Mat44::sScale(Vec3(part(h + l, f[0]), part(w + l, f[1]), part(w + h, f[2])));
        bs.mAngularDamping = 0;  // fly()'s
    }
    bs.mAllowSleeping = false;
    bs.mUserData = p_->vehicles.size() + 1;  // for the contact listener
    bs.mMotionQuality = EMotionQuality::LinearCast;  // fast, thin hulls (aircraft) must not tunnel through the terrain
    Impl::Vehicle v;
    v.def = def;
    v.id = p_->sys.GetBodyInterface().CreateAndAddBody(bs, EActivation::Activate);
    v.wheel_steer.assign(def.wheels.size(), 0.0f);
    v.deflection.assign(def.wings.size(), 0.0f), v.excess = v.deflection, v.swing.assign(def.wings.size(), 0.0f), v.props.resize(def.props.size());
    v.wheel_spin.assign(def.wheels.size(), 0.0f);
    v.wheel_offset.assign(def.wheels.size(), 0.0f);
    p_->vehicles.push_back(std::move(v));
    return static_cast<int>(p_->vehicles.size() - 1);
}

void Physics::reset_vehicle(int vehicle, const Mat4& world) {
    Impl::Vehicle& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    Vec3 c0(world.m[0], world.m[1], world.m[2]), c1(world.m[4], world.m[5], world.m[6]), c2(world.m[8], world.m[9], world.m[10]);
    Quat rot = Mat44(Vec4(c0.Normalized(), 0), Vec4(c1.Normalized(), 0), Vec4(c2.Normalized(), 0), Vec4(0, 0, 0, 1)).GetQuaternion().Normalized();
    BodyInterface& bi = p_->sys.GetBodyInterface();
    bi.SetPositionAndRotation(v.id, RVec3(world.m[12], world.m[13], world.m[14]), rot, v.def.fixed ? EActivation::DontActivate : EActivation::Activate);
    if (!v.def.fixed) bi.SetLinearAndAngularVelocity(v.id, Vec3::sZero(), Vec3::sZero());
    v.throttle = v.steer = v.pitch = v.roll = v.turn = v.gear = 0, v.engine = {};
    for (auto& l : v.looks) l = {0, 0};
    std::fill(v.wheel_steer.begin(), v.wheel_steer.end(), 0.0f), std::fill(v.deflection.begin(), v.deflection.end(), 0.0f), v.excess = v.deflection;
    std::fill(v.swing.begin(), v.swing.end(), 0.0f), v.props.assign(v.props.size(), {});
    std::fill(v.wheel_offset.begin(), v.wheel_offset.end(), 0.0f), v.angle.clear(), v.rate.clear(), v.wet = false;
    v.settled = v.asleep = false, v.still = 0;
}

void Physics::drive(int vehicle, float throttle, float yaw, float pitch, float roll) {
    auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    v.throttle = std::clamp(throttle, -1.0f, 1.0f), v.steer = std::clamp(yaw, -1.0f, 1.0f);
    v.pitch = std::clamp(pitch, -16.0f, 16.0f), v.roll = std::clamp(roll, -1.0f, 1.0f);
}

void Physics::set_gear(int vehicle, bool up) { p_->vehicles.at(static_cast<size_t>(vehicle)).gear = up ? 1.0f : -1.0f, p_->vehicles.at(static_cast<size_t>(vehicle)).settled = false; }

void Physics::set_propellers(int vehicle, const EngineState& e) {
    for (EngineState& p : p_->vehicles.at(static_cast<size_t>(vehicle)).props) p.input = e.input, p.state = e.state;
}

void Physics::set_velocity(int vehicle, float x, float y, float z) {
    p_->sys.GetBodyInterface().SetLinearVelocity(p_->vehicles.at(static_cast<size_t>(vehicle)).id, Vec3(x, y, z));
}

void Physics::push_vehicle(int vehicle, const float from[3], const float by[3]) {
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    if (v.def.fixed) return;
    BodyInterface& bi = p_->sys.GetBodyInterface();
    const Vec3 at = bi.GetPosition(v.id), d = Vec3(from[0], from[1], from[2]) - at;
    const float size = bi.GetShape(v.id)->GetLocalBounds().GetExtent().Length(), far = d.Length();
    bi.AddImpulse(v.id, Vec3(by[0], by[1], by[2]) * v.def.mass, RVec3(at + (far > size ? d * (size / far) : d)));
}

void Physics::push_character(int character, const float by[3]) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    const float k = s.swimming ? 0.1f : 1.0f;
    s.carry += k * Vec3(by[0], 0, by[2]);
    s.ch->SetLinearVelocity(s.ch->GetLinearVelocity() + k * Vec3(0, by[1], 0));  // off the ground, he keeps it till he lands
}

void Physics::spin(int vehicle, float out[3]) const {
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    Vec3 w = v.def.fixed ? Vec3::sZero() : p_->sys.GetBodyInterface().GetAngularVelocity(v.id);
    out[0] = w.GetX(), out[1] = w.GetY(), out[2] = w.GetZ();
}

void Physics::set_motion(int vehicle, const Mat4& world, const float velocity[3], const float spin[3]) {
    Impl::Vehicle& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    Vec3 c0(world.m[0], world.m[1], world.m[2]), c1(world.m[4], world.m[5], world.m[6]), c2(world.m[8], world.m[9], world.m[10]);
    Quat rot = Mat44(Vec4(c0.Normalized(), 0), Vec4(c1.Normalized(), 0), Vec4(c2.Normalized(), 0), Vec4(0, 0, 0, 1)).GetQuaternion().Normalized();
    BodyInterface& bi = p_->sys.GetBodyInterface();
    // A server tells of the standing ones too, 30 times a second: they sleep on
    if (v.asleep && Vec3(bi.GetPosition(v.id) - RVec3(world.m[12], world.m[13], world.m[14])).LengthSq() < 0.02f * 0.02f && std::fabs(bi.GetRotation(v.id).Dot(rot)) > 0.99999f &&
        std::hypot(velocity[0], velocity[1], velocity[2]) < 0.05f && std::hypot(spin[0], spin[1], spin[2]) < 0.05f) return;
    bi.SetPositionAndRotation(v.id, RVec3(world.m[12], world.m[13], world.m[14]), rot, v.def.fixed ? EActivation::DontActivate : EActivation::Activate);
    if (!v.def.fixed) bi.SetLinearAndAngularVelocity(v.id, Vec3(velocity[0], velocity[1], velocity[2]), Vec3(spin[0], spin[1], spin[2]));
}

std::map<std::pair<int, std::string>, std::array<float, 3>> Physics::part_angles(int vehicle) const {
    std::map<std::pair<int, std::string>, std::array<float, 3>> out;
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    for (const auto& [key, a] : v.angle)
        if (auto j = v.def.joints.find(key); j != v.def.joints.end()) out.insert({{j->second.seat, key.first}, a});
    return out;
}

std::map<std::pair<int, std::string>, std::array<float, 3>> Physics::part_rates(int vehicle) const {
    std::map<std::pair<int, std::string>, std::array<float, 3>> out;
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    for (const auto& [key, a] : v.rate)
        if (auto j = v.def.joints.find(key); j != v.def.joints.end()) out.insert({{j->second.seat, key.first}, a});
    return out;
}

EngineState Physics::engine(int vehicle, float& steer) const {
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    steer = v.def.tracked ? v.steer : 0;
    EngineState e = v.engine;
    if ((v.def.plane || v.def.torque <= 0) && !v.props.empty()) e = v.props[0];
    else if (v.def.plane || v.def.torque <= 0) e.input = e.state = v.throttle;  // propellers: no gearbox
    return e;
}

std::map<std::pair<std::string, int>, std::array<float, 4>> Physics::springs(int vehicle) const {
    std::map<std::pair<std::string, int>, std::array<float, 4>> out;
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    for (const auto& [key, j] : v.def.joints)
        if (j.wheel >= 0) {
            const WheelDef& w = v.def.wheels[static_cast<size_t>(j.wheel)];
            out[key] = {w.local[0], w.local[1], w.local[2], v.wheel_offset[static_cast<size_t>(j.wheel)]};
        }
    return out;
}

std::array<float, 2> Physics::footing(int vehicle) const {
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    float below = 0;
    for (size_t i = 0; i < v.def.wheels.size(); ++i)
        below += (v.def.wheels[i].radius - v.def.wheels[i].pos[1] - v.wheel_offset[i]) / static_cast<float>(v.def.wheels.size());
    return {below, v.def.turn_inertia};
}

void Physics::set_part_angle(int vehicle, int seat, const std::string& name, const std::array<float, 3>& angle) {
    auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    for (auto j = v.def.joints.lower_bound({name, 0}); j != v.def.joints.end() && j->first.first == name; ++j)
        if (j->second.seat == seat) v.angle[j->first] = angle, v.settled = false;
}

// Land engine (vehicles.md, gearbox), the Mac client's law (PhysicsEngine, Engine::handleUpdate, ResponsePhysics::addFriction):
// the driven wheels chase state x differential x 3.5 / G, G the gear table below at gear / gears. Each corrects the hull's speed
// there within the grip's cap, 1.5 x 9.82 / 30 in 1/30 s, and the hull gets the average over the wheels on the ground. The
// correction x ratio / (setTorque x a torque curve of the state) is the load; the state follows input - load - state / 2.
// Ours, fitted to the Berlin recording's tanks: the share of the correction the hull gets and a resistance (their idle rollers
// touch the ground too). Cars, unmeasured, take the law as it is.
namespace {
constexpr float kTick = 1.0f / 30, kCap = 1.5f * 9.82f * kTick, kShare = 0.85f, kResistance = 2;
float table(const float (*t)[2], int n, float x) {
    for (int i = 1; i < n; ++i)
        if (x <= t[i][0]) return t[i - 1][1] + (t[i][1] - t[i - 1][1]) * (x - t[i - 1][0]) / (t[i][0] - t[i - 1][0]);
    return t[n - 1][1];
}
float torque_curve(float state) {
    static const float t[][2] = {{0, 0.7f}, {10, 0.8f}, {30, 0.9f}, {60, 1}, {85, 0.85f}, {100, 0.7f}};
    return table(t, 6, std::min(std::fabs(state), 1.0f) * 100);
}
}  // namespace

float engine_ratio(const VehicleDef& d, int gear) {
    static const float g[][2] = {{0, 1}, {20, 3.5f}, {40, 2.2f}, {60, 1.5f}, {80, 1.1f}, {100, 0.94f}};
    return d.differential * 3.5f / table(g, 6, 100.0f * static_cast<float>(gear) / static_cast<float>(std::max(d.gears, 1)));
}

float engine_pull(EngineState& e, const VehicleDef& d, float throttle, float v, float dt, float steer) {
    if (d.torque <= 0) return 0;
    const float resistance = d.tracked ? std::clamp(v / dt, -kResistance, kResistance) : 0;
    if ((e.wait -= dt) > -dt / 2) return e.pull - resistance;
    e.wait += kTick;
    const float step = d.throttle_rate > 0 ? d.throttle_rate * kTick : 2.0f;
    e.input += std::clamp(throttle - e.input, -step, step);
    e.state = std::clamp(e.state + 0.05f * (e.input - e.load - e.state / 2), -1.0f, 1.2f);
    if (e.state > d.gear_up && e.gear < d.gears) ++e.gear;
    else if (e.state < d.gear_down && e.gear > 1) --e.gear;
    const float ratio = engine_ratio(d, e.gear), way = e.state < 0 ? -1.0f : 1.0f, torque = d.torque * torque_curve(e.state);
    const bool brake = std::fabs(e.input) > 0.1f && e.input * e.state < 0;
    // A tank's tracks each chase state x (1 +- 1.5 x steer), and the harder pull is the load, never less than 0 the way it goes
    const float lean = d.tracked && std::fabs(steer) > 0.05f ? 1.5f * steer : 0;
    float pull = 0, most = 0;
    for (float side : {1 + lean, 1 - lean}) {
        const float chased = lean != 0 ? std::clamp(e.state * side, -1.0f, 1.0f) : e.state;
        const float by = std::clamp((brake ? 0 : chased * ratio) - v, -kCap, kCap);
        pull += by / 2, most = std::max(most, way * by);
    }
    e.load = std::clamp((d.tracked ? way * most : 0.99f * pull) * ratio / torque, -1.0f, 1.0f);
    e.pull = (d.tracked ? kShare : 1) * pull / kTick;
    return e.pull - resistance;
}

// Our Refractor parts (docs/formats/vehicles.md). A spring as the Mac client's PhysicsSpring: a wheel hangs free where
// the model places it; pushed up by x it accelerates the whole vehicle by 1.5 x strength x x - damping x speed there. A T34
// (4 x 18) rests 0.136 m into its springs, as the Berlin recording has it.
constexpr float kSpring = 1.5f;  // the client's 0.101833 x gravity
void Physics::Impl::forces(Vehicle& v) {
    BodyInterface& bi = sys.GetBodyInterface();
    const VehicleDef& d = v.def;
    if (d.fixed) return;  // a stationary gun: only its joints move (animate)
    RMat44 T = bi.GetWorldTransform(v.id);
    Vec3 up = T.GetAxisY(), lin = bi.GetLinearVelocity(v.id), ang = bi.GetAngularVelocity(v.id);
    RVec3 com = bi.GetCenterOfMassPosition(v.id);
    // Springs with strength 0 (tank "dummy" rollers) carry nothing; the weight is shared by the others.
    int carrying = static_cast<int>(std::count_if(d.wheels.begin(), d.wheels.end(), [](const WheelDef& w) { return w.strength > 0; }));
    int driven = static_cast<int>(std::count_if(d.wheels.begin(), d.wheels.end(), [](const WheelDef& w) { return w.strength > 0 && w.driven; }));
    float mw = d.mass / static_cast<float>(std::max(carrying, 1));
    float yaw_rate = ang.Dot(up);
    int contacts = 0;
    float sunk = 0;
    v.firm = true;
    // Wheels driven by the gearbox above (cars, tanks, amphibians on land). shortcut: the template drag (x v^2 / 150, a
    // placeholder) for what has no such engine and for amphibians; the original's on cars and tanks is next to nothing.
    float k_drag = d.drag / 150.0f, pull = 0;
    if (!d.plane) pull = engine_pull(v.engine, d, v.throttle, lin.Dot(T.GetAxisZ()), kStep, v.steer);
    if (!d.plane && !d.ship && d.torque > 0) k_drag = 0;
    const float mu = 1.0f;  // shortcut: c_PGF* grip models and materialFriction not applied yet
    IgnoreSingleBodyFilter self(v.id);
    RayCastSettings rs;
    rs.SetBackFaceMode(EBackFaceMode::CollideWithBackFaces);  // wheel rays only: a few meshes are wound the other way
    // Drawing: wheels roll with the ground at the hull's forward speed; tracks and the wheels in them at their side's.
    float gauge = 0;
    for (const WheelDef& w : d.wheels) gauge = std::max(gauge, std::fabs(w.pos[0]));
    const auto roll_speed = [&](float side) { return lin.Dot(T.GetAxisZ()) - (side < 0 ? -1.0f : side > 0 ? 1.0f : 0.0f) * yaw_rate * gauge; };
    v.track_run[0] += roll_speed(-1) * kStep, v.track_run[1] += roll_speed(1) * kStep;
    for (size_t i = 0; i < d.wheels.size(); ++i) {
        const WheelDef& w = d.wheels[i];
        v.wheel_spin[i] = std::fmod(v.wheel_spin[i] + roll_speed(d.tracked ? w.pos[0] : 0) / w.radius * kStep * 57.29578f, 360.0f);
        if (w.strength <= 0) continue;
        float target = v.steer * w.steer_deg, step = w.steer_rate > 0 ? w.steer_rate * kStep : 1e9f;
        v.wheel_steer[i] += std::clamp(target - v.wheel_steer[i], -step, step);
        const float above = std::clamp(2 * kGravity / (kSpring * w.strength * static_cast<float>(carrying)), 0.5f, 1.0f);
        float len = above + w.radius;  // from above the wheel centre, or a wheel pushed into the ground would miss it
        RRayCast ray{T * Vec3(w.pos[0], w.pos[1] + above, w.pos[2]), -up * len};
        ClosestHitCollisionCollector<CastRayCollector> hit;
        sys.GetNarrowPhaseQuery().CastRay(ray, rs, hit, {}, {}, self);
        v.wheel_offset[i] = 0;  // hanging free
        if (!hit.HadHit()) continue;
        float x = len - hit.mHit.mFraction * len;
        v.wheel_offset[i] = x, sunk += x;
        if (x <= 0) continue;
        RVec3 p = ray.GetPointOnRay(hit.mHit.mFraction);
        Vec3 n = up;
        {
            BodyLockRead lock(sys.GetBodyLockInterface(), hit.mHit.mBodyID);
            if (lock.Succeeded()) n = lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mHit.mSubShapeID2, p), v.firm = v.firm && lock.GetBody().IsStatic();
        }
        ++contacts;
        // Tracked: grip resists sliding, not the commanded turn, so the yaw part of the spin is left out of the slip.
        Vec3 vp = lin + (d.tracked ? ang - up * yaw_rate : ang).Cross(Vec3(p - com));
        float N = std::max(0.0f, d.mass * (kSpring * w.strength * x - w.damping * vp.Dot(up)));
        float ang_rad = v.wheel_steer[i] * 3.14159265f / 180.0f;
        Vec3 f = T.Multiply3x3(Vec3(std::sin(ang_rad), 0, std::cos(ang_rad)));
        f = f - n * f.Dot(n);
        if (f.LengthSq() < 1e-6f) continue;
        f = f.Normalized();
        Vec3 side = n.Cross(f).Normalized();
        float vs = vp.Dot(side), vf = vp.Dot(f);
        float Fs = -0.5f * vs * mw / kStep;  // cancel half the sideways slip per step
        float Ff = 0;
        if (w.driven && driven > 0) Ff = pull * d.mass / static_cast<float>(carrying);  // the average: wheels that only roll give none
        // No throttle: full hold below 0.5 m/s so parked vehicles do not creep.
        if (v.throttle == 0 && (std::fabs(vf) < 0.5f || driven == 0 || d.torque <= 0)) Ff = -0.5f * vf * mw / kStep;
        // Aircraft have no brakes: their wheels hold back 1.5 m/s^2 (a Spitfire's take-off run on an original server).
        if (d.plane) Ff = -std::clamp(0.5f * vf / kStep, -1.5f, 1.5f) * mw;
        float lim = mu * N, tot = std::sqrt(Fs * Fs + Ff * Ff);
        if (tot > lim && tot > 0) Fs *= lim / tot, Ff *= lim / tot;
        // Along the ground normal: along the tilted body axis a pitched vehicle would push itself backwards.
        bi.AddForce(v.id, n * N, p);
        // shortcut: grip acts near centre-of-mass height (arcade roll resistance); tune once the original is measured.
        bi.AddForce(v.id, side * Fs + f * Ff, p + up * (0.8f * Vec3(com - p).Dot(up)));
    }
    v.on_wheels = contacts > 0, v.firm = v.firm && contacts > 0;
    for (size_t i = 0; i < d.wheels.size() && contacts > 0; ++i)  // drawing: the rollers that carry nothing go along
        if (d.wheels[i].strength <= 0) v.wheel_offset[i] = sunk / static_cast<float>(contacts);
    if (d.tracked && contacts > 0) {
        // The Berlin recording's tanks (14 turns with the steer input): the yaw rate nears its full value by 1.3/s, 0.6 of
        // it when hardly moving; let go, it falls by 2 rad/s^2 and its last bit by 8/s. At speed at most 8.5 m/s^2 sideways.
        const float v_f = std::fabs(lin.Dot(T.GetAxisZ())), cap = 8.5f / std::max(v_f, 0.1f);
        const float full = v.steer * d.turn_rate * 3.14159265f / 180.0f * std::clamp(0.4f + 0.2f * v_f, 0.6f, 1.0f);
        const float want = std::clamp(full, -cap, cap);
        const bool slower = want * v.turn >= 0 && std::fabs(want) <= std::fabs(v.turn);
        v.turn += (slower ? std::clamp((want - v.turn) * 8, -2.0f, 2.0f) : 1.3f * (full - v.turn)) * kStep;
        bi.SetAngularVelocity(v.id, ang + up * (0.2f * (v.turn - yaw_rate)));  // firmly: along a wall it still turns
    } else {
        v.turn = yaw_rate;
    }
    bool wet = floats(v, T, lin, ang, com);
    if (d.plane || wet) return fly(v, T, lin, ang, com);
    float sp = lin.Length();
    bi.AddForce(v.id, -lin * (k_drag * d.mass * sp));
}

// Aircraft and ships as the Mac client has them (PhysicsEngine, PhysicsWing, Engine / Wing::handleUpdate, PhysicsNode's advanced drag),
// checked against a Spitfire's take-off run on an original server: docs/formats/vehicles.md#aircraft-implemented-partly-verified.
void Physics::Impl::fly(Vehicle& v, const RMat44& T, Vec3 lin, Vec3 ang, RVec3 com) {
    BodyInterface& bi = sys.GetBodyInterface();
    const VehicleDef& d = v.def;
    const auto dir = [&](const float* a) { return T.Multiply3x3(Vec3(a[0], a[1], a[2])); };
    const float air = 1 - std::clamp(static_cast<float>(com.GetY()) / 1000, 0.0f, 1.0f);  // airDensityZeroAtHeight's default
    for (size_t i = 0; i < d.props.size(); ++i) {
        const PropDef& p = d.props[i];
        EngineState& e = v.props[i];
        e.input += std::clamp(std::max(v.throttle, p.low) - e.input, -p.rate * kStep, p.rate * kStep);
        e.state = std::clamp(e.state + 1.5f * kStep * (e.input - e.load - e.state / 2), -1.0f, 1.2f);
        const RVec3 at = T * Vec3(p.pos[0], p.pos[1], p.pos[2]);
        if ((at.GetY() < water) != p.ship) {  // an aircraft's stops under water; a ship's races in the air
            e.state = p.ship && std::fabs(e.state) > 0.02f ? 1.0f : 0.0f, e.load = 0;
            continue;
        }
        const Vec3 axis = dir(p.axis);
        const float slip = e.state - air * lin.Dot(axis) / p.fade, ratio = p.differential * 3.5f / 0.94f;
        const float push = (slip * std::fabs(slip) + 0.1f * std::fabs(e.state)) * ratio;
        e.load = 0.99f * push / (p.torque * torque_curve(e.state));
        bi.AddForce(v.id, axis * (push * d.mass), at);
    }
    // Lift of a surface with normal n in the flow u (positive: the flow comes from above, it pushes down).
    const auto lift = [](Vec3 u, Vec3 n, float k) {
        const float s = u.Length();
        if (s < 1e-3f) return 0.0f;
        const float sine = std::clamp(u.Dot(n) / s, -1.0f, 1.0f), a = std::asin(sine) * 57.29578f, b = std::fabs(a);
        return k * 0.0025f * s * s * (0.25f * sine + (b < 45 ? 0.75f * a * (45 - b) / 506.25f : 0.0f));
    };
    const float g = kGravity / 9.82f;
    for (size_t i = 0; i < d.wings.size(); ++i) {
        const WingDef& w = d.wings[i];
        if (w.lift + w.flap <= 0) continue;
        const float k = (w.lift + w.flap) * g;
        const Vec3 up = dir(w.normal), ahead = dir(w.ahead);
        const auto normal = [&](float deg) { return up * std::cos(deg * 0.0174533f) + ahead * std::sin(deg * 0.0174533f); };
        const auto tilt = [&] { return w.flap * v.deflection[i] * w.range / (w.lift + w.flap) - w.offset; };
        const RVec3 p = T * Vec3(w.pos[0], w.pos[1], w.pos[2]);
        const Vec3 u = lin + ang.Cross(Vec3(p - com));
        float in = (w.input == 1 ? v.pitch : w.input == 2 ? v.roll : w.input == 3 ? v.steer : 0.0f) * w.sign;
        if (float& left = v.excess[i]; w.keeps && left * in >= 0) {  // a quick pull of the mouse holds the elevator for as long as it was worth
            left = std::clamp(left + in * kStep * 30, -40.0f, 40.0f);
            in = std::clamp(left / (kStep * 30), -1.0f, 1.0f), left -= in * kStep * 30;
        } else {
            left = 0, in = std::clamp(in, -1.0f, 1.0f);
        }
        if (w.regulate > 0) {  // trims itself until it carries its share as if flying where the nose points
            const Vec3 level = T.GetAxisZ() * u.Length();
            in = std::clamp(-g * (lift(level, normal(tilt()), k) + w.ratio * lift(level, normal(-w.offset), k) + w.regulate), -1.0f, 1.0f) * w.sign;
        }
        if (w.range > 0) {
            float deg = v.deflection[i] * w.range;
            const float step = w.rate * w.range * kStep;
            // shortcut: without automatic reset setAcceleration (120 in retail, 2 to 40 times the speed) counts as at once.
            deg += w.reset ? std::clamp(in * w.hi - deg, -step, step) : in * step;
            v.deflection[i] = std::clamp(deg, std::min(w.lo, w.hi), std::max(w.lo, w.hi)) / w.range;
        }
        const Vec3 n = normal(tilt());
        bi.AddForce(v.id, n * (-std::clamp(lift(u, n, k) * (p.GetY() < water ? 10 : air), -200.0f, 200.0f) * d.mass), p);
    }
    // Drag by the box's faces (ellipses): along the nose, up and sideways, and against turning. Under water it counts the speed
    // up to 25 times (the drag 625), by how deep the lowest point is over the box's height.
    float low = water;
    for (size_t i = 0; i + 2 < d.keel.size(); i += 3) low = std::min(low, static_cast<float>((T * Vec3(d.keel[i], d.keel[i + 1], d.keel[i + 2])).GetY()));
    const float thick = d.box[1] > 0 ? 1 + 24 * std::min((water - low) / d.box[1], 1.0f) : 1.0f;
    const float e = 3.14f / 4, front = d.box[0] * d.box[1] * e, top = d.box[0] * d.box[2] * e, side = d.box[1] * d.box[2] * e;
    const auto against = [&](Vec3 m, float x, float y, float z, float k) {
        return (T.GetAxisX() * (m.Dot(T.GetAxisX()) * x) + T.GetAxisY() * (m.Dot(T.GetAxisY()) * y) + T.GetAxisZ() * (m.Dot(T.GetAxisZ()) * z)) *
               (-k * d.drag * m.Length());
    };
    bi.AddForce(v.id, against(lin, side, top, front, thick * thick));
    bi.AddTorque(v.id, against(ang, top + front, front + side, top + side, thick));
}

// Floats, as the Mac client's PhysicsFloatingBundle: each lifts setFloatMaxLift x g / 9.82 x the submerged fraction of its
// column, straight up, and damps vertical motion by the hull box's area. Returns whether any float is wet.
bool Physics::Impl::floats(Vehicle& v, const RMat44& T, Vec3 lin, Vec3 ang, RVec3 com) {
    BodyInterface& bi = sys.GetBodyInterface();
    const VehicleDef& d = v.def;
    bool wet = false;
    for (const FloatDef& f : d.floats) {
        RVec3 p = T * Vec3(f.pos[0], f.pos[1], f.pos[2]);
        float sub = std::clamp((water - (static_cast<float>(p.GetY()) - f.height)) / f.height, 0.0f, 1.0f);
        if (sub <= 0) continue;
        wet = true;
        const float slow = std::clamp((24 * sub - 1) * 100 * d.box[0] * d.box[2] * d.drag / d.mass, 0.0f, 0.5f / kStep / static_cast<float>(d.floats.size()));
        bi.AddForce(v.id, Vec3(0, (f.lift * kGravity / 9.82f * sub - slow * (lin + ang.Cross(Vec3(p - com))).GetY()) * d.mass, 0), p);
    }
    return wet;
}

// A vehicle left standing falls asleep after a second: most of a level's are, and each costs a ray a wheel and a step.
// Not on a ship or another vehicle (the wheels are rays: nothing would tell it that the deck moved), nor in water.
// What wakes it: its controls, whatever touches or pushes its body (Jolt), a new place.
void Physics::Impl::rest(Vehicle& v) {
    BodyInterface& bi = sys.GetBodyInterface();
    const bool stands = v.firm && !v.def.ship && v.let_be() && bi.GetCenterOfMassPosition(v.id).GetY() > water &&
                        bi.GetLinearVelocity(v.id).LengthSq() < 0.05f * 0.05f && bi.GetAngularVelocity(v.id).LengthSq() < 0.05f * 0.05f;
    v.still = stands ? v.still + kStep : 0;
    if (v.still >= 1) v.asleep = true, v.still = 0, bi.DeactivateBody(v.id);
}

// Moving parts (drawing only): generic joints, propellers. Absolute inputs drive towards setMin/MaxRotation at
// setMaxSpeed deg/s (back to 0 with setAutomaticReset); mouse-look inputs, up to 16, ask for input x setMaxSpeed, got to at
// setAcceleration, and stop at the limits when there are any (turret yaw usually has none). Checked on a T34 of the original server.
void Physics::Impl::animate(Vehicle& v) {
    v.prop_angle = std::fmod(v.prop_angle + (300.0f + 1500.0f * std::max(0.0f, v.throttle)) * kStep, 360.0f);  // shortcut: rpm guessed
    if (v.settled && v.let_be() && std::all_of(v.looks.begin(), v.looks.end(), [](const auto& l) { return l[0] == 0 && l[1] == 0; })) return;
    v.settled = true;
    for (auto& [key, j] : v.def.joints) {
        if (!j.input[0] && !j.input[1] && !j.input[2]) continue;
        auto& a = v.angle[key];
        const auto was = a;
        auto& rate = v.rate[key];  // of 16 x setMaxSpeed
        bool turning = false;
        for (int i = 0; i < 3; ++i) {
            float in = 0;
            switch (j.input[i]) {
                case JointDef::None: continue;
                case JointDef::Pitch: in = std::clamp(v.pitch, -1.0f, 1.0f); break;
                case JointDef::Roll: in = v.roll; break;
                case JointDef::Yaw: in = v.steer; break;
                case JointDef::Throttle: in = v.throttle; break;
                case JointDef::Gear: in = v.gear; break;
                case JointDef::LookX: in = static_cast<size_t>(j.seat) < v.looks.size() ? v.looks[static_cast<size_t>(j.seat)][0] : 0.0f; break;
                case JointDef::LookY: in = static_cast<size_t>(j.seat) < v.looks.size() ? v.looks[static_cast<size_t>(j.seat)][1] : 0.0f; break;
            }
            in *= j.sign[i];
            float lo = std::min(j.mn[i], j.mx[i]), hi = std::max(j.mn[i], j.mx[i]), step = j.speed[i] * kStep;
            if (j.input[i] == JointDef::LookX || j.input[i] == JointDef::LookY) {
                if (j.speed[i] == 0) continue;
                const float full = 16 * std::fabs(j.speed[i]), want = in * j.speed[i] / full, more = j.accel[i] * kStep / full;
                rate[i] += std::clamp(want - rate[i], -more, more), turning |= rate[i] != 0;
                a[i] += rate[i] * full * kStep;
                if (lo < hi) a[i] = std::clamp(a[i], lo, hi);
                else a[i] = std::remainder(a[i], 360.0f);
                continue;
            }
            if (in == 0 && !j.reset) continue;
            float target = in > 0 ? in * hi : -in * lo;
            a[i] += std::clamp(target - a[i], -step, step);
        }
        v.settled = v.settled && a == was && !turning;
        for (size_t i = 0; i < 3; ++i)
            if (j.input[i] != JointDef::LookX && j.input[i] != JointDef::LookY) rate[i] = j.speed[i] != 0 ? std::remainder(a[i] - was[i], 360.0f) / (kStep * 16 * std::fabs(j.speed[i])) : 0.0f;
    }
}

void Physics::look(int vehicle, float x, float y, int seat) {
    auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    if (seat < 0 || seat > 64) return;
    if (v.looks.size() <= static_cast<size_t>(seat)) v.looks.resize(static_cast<size_t>(seat) + 1, {0.0f, 0.0f});
    v.looks[static_cast<size_t>(seat)] = {std::clamp(x, -16.0f, 16.0f), std::clamp(y, -16.0f, 16.0f)};
}

void Physics::aim(int vehicle, float right, float down, int seat) {
    // The muzzle a bot goes by is up to 0.1 s old: a higher gain than 1/10 swings a 90 deg/s gun past its target. A heavy gun
    // (Defgun: 50 deg/s2) has to slow down well before it: half its acceleration leaves room.
    float in[2] = {std::clamp(right / 10, -1.0f, 1.0f), std::clamp(down / 10, -1.0f, 1.0f)};
    for (const auto& [key, j] : p_->vehicles.at(static_cast<size_t>(vehicle)).def.joints)
        for (int i = 0; i < 3; ++i) {
            const int axis = j.input[i] == JointDef::LookX ? 0 : j.input[i] == JointDef::LookY ? 1 : -1;
            if (axis < 0 || j.seat != seat || j.speed[i] == 0) continue;
            const float most = std::sqrt(j.accel[i] * std::fabs(axis ? down : right)) / std::fabs(j.speed[i]);
            in[axis] = std::clamp(in[axis], -most, most);
        }
    look(vehicle, in[0], in[1], seat);
}

Mat4 Physics::joint(int vehicle, const std::string& name, int occurrence) const {
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    auto it = v.def.joints.find({name, occurrence});
    if (it == v.def.joints.end()) return Mat4::identity();
    const JointDef& j = it->second;
    Mat4 m = Mat4::identity();
    if (j.wheel >= 0 && static_cast<size_t>(j.wheel) < v.wheel_spin.size())
        m = translate(0, v.wheel_offset[static_cast<size_t>(j.wheel)], 0) * rotation_ypr(0, v.wheel_spin[static_cast<size_t>(j.wheel)], 0);
    if (j.wing >= 0 && static_cast<size_t>(j.wing) < v.deflection.size())
        m = m * rotation_ypr(0, v.deflection[static_cast<size_t>(j.wing)] * v.def.wings[static_cast<size_t>(j.wing)].range, 0);
    if (j.propeller) m = m * rotation_ypr(0, 0, v.prop_angle);
    auto a = v.angle.find(it->first);
    if (a != v.angle.end()) m = m * rotation_ypr(a->second[0], a->second[1], a->second[2]);
    return m;
}

Mat4 Physics::seat_at(int vehicle, size_t seat) const {
    const auto& seats = p_->vehicles.at(static_cast<size_t>(vehicle)).def.seats;
    if (seat >= seats.size()) return Mat4::identity();
    Mat4 m = Mat4::identity();
    for (const auto& [key, rest] : seats[seat].above) {  // each part turns about where it rests
        Mat4 back = Mat4::identity();  // rest undone: a turn and a move
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k) back.m[4 * k + i] = rest.m[4 * i + k], back.m[12 + i] -= rest.m[4 * i + k] * rest.m[12 + k];
        m = m * rest * joint(vehicle, key.first, key.second) * back;
    }
    return m * seats[seat].at;
}

float Physics::track_run(int vehicle, float x) const {
    const auto& r = p_->vehicles.at(static_cast<size_t>(vehicle)).track_run;
    return std::fabs(x) < 0.1f ? (r[0] + r[1]) / 2 : r[x > 0];
}

// Nearest armour triangle along a ray (vehicle space, Moller-Trumbore); its material, or -1. cos: how squarely it is met.
int Physics::Impl::armor(const Vehicle& v, RVec3 from, Vec3 dir, float& cos, float* far) const {
    RMat44 inv = sys.GetBodyInterface().GetWorldTransform(v.id).InversedRotationTranslation();
    Vec3 o = Vec3(inv * from), d = inv.Multiply3x3(dir);
    const std::vector<float>& a = v.def.armor;
    float best = 1e30f;
    int mat = -1;
    for (size_t t = 0; t + 8 < a.size(); t += 9) {
        Vec3 p0(a[t], a[t + 1], a[t + 2]), e1 = Vec3(a[t + 3], a[t + 4], a[t + 5]) - p0, e2 = Vec3(a[t + 6], a[t + 7], a[t + 8]) - p0;
        Vec3 h = d.Cross(e2);
        float det = e1.Dot(h);
        if (std::fabs(det) < 1e-9f) continue;
        Vec3 s = o - p0;
        float u = s.Dot(h) / det;
        if (u < 0 || u > 1) continue;
        Vec3 q = s.Cross(e1);
        float w = d.Dot(q) / det, dist = e2.Dot(q) / det;
        if (w < 0 || u + w > 1 || dist < 0 || dist >= best) continue;
        best = dist, mat = v.def.armor_material[t / 9], cos = std::fabs(d.Dot(e1.Cross(e2).NormalizedOr(d)));
    }
    if (far) *far = best;
    return mat;
}

void Physics::set_seated(std::vector<Seated> crew) { p_->crew = std::move(crew); }

bool Physics::shielded(int vehicle, const float a[3], const float b[3]) const {
    const Vec3 d(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
    float cos = 0, far = 0;
    p_->armor(p_->vehicles.at(static_cast<size_t>(vehicle)), RVec3(a[0], a[1], a[2]), d.NormalizedOr(Vec3::sAxisY()), cos, &far);
    return far < d.Length();
}

// The first of the crews a shot meets on its way (`end` metres of this step before something else stops it), not behind
// its vehicle's armour. A hull is rounder than what is drawn: inside the one it struck, the shot is followed on.
const Physics::Seated* Physics::Impl::crewman(const Shot& s, const Vec3& step, int struck, float end, float& at, float& height) const {
    const Seated* who = nullptr;
    const Vec3 dir = step.NormalizedOr(Vec3::sAxisY());
    at = 1e30f;
    for (const Seated& c : crew) {
        if (c.vehicle == s.ignore || c.vehicle < 0 || static_cast<size_t>(c.vehicle) >= vehicles.size()) continue;
        const float reach = c.vehicle == struck ? end + 8 : end;
        const float* m = c.at.m;
        const Mat44 seat(Vec4(m[0], m[1], m[2], 0), Vec4(m[4], m[5], m[6], 0), Vec4(m[8], m[9], m[10], 0), Vec4(m[12], m[13], m[14], 1));
        const RMat44 to = (sys.GetBodyInterface().GetWorldTransform(vehicles[static_cast<size_t>(c.vehicle)].id) * seat).InversedRotationTranslation();
        // shortcut: a capsule, from the seat up if he sits, for the posed body
        const float low = c.sitting ? 0.6f : 0.0f, middle = (1.8f + low) / 2, half = (1.8f - low) / 2 - 0.25f;
        const Vec3 from = Vec3(to * RVec3(s.p)), along = to.Multiply3x3(dir) * reach;
        const float f = RayCapsule(from - Vec3(0, middle, 0), along, half, 0.25f) * reach;
        if (!(f < std::min(reach, at))) continue;
        float cos = 0, plate = 0;
        armor(vehicles[static_cast<size_t>(c.vehicle)], RVec3(s.p), dir, cos, &plate);
        if (plate < f) continue;
        at = f, height = from.GetY() + along.GetY() * f / reach, who = &c;
    }
    return who;
}

// shortcut: no drag (retail: bombs, torpedoes and Katyusha rockets have some; needed once their flight is compared)
void Physics::Impl::projectiles() {
    Vec3 g = sys.GetGravity();
    for (size_t i = 0; i < shots.size();) {
        Shot& s = shots[i];
        if (s.led && s.ttl > 0) {
            if (s.lead > 0) s.p += s.v * std::min(kStep, s.lead), s.lead -= kStep;
            ++i;
            continue;
        }
        s.ttl -= kStep, s.primer -= kStep;
        // Projectile::handleUpdate: a vehicle that moves at 2.5 m/s or more, of either side. shortcut: also one lighter than the
        // projectile, which the original leaves out (matters to the floating mine alone)
        for (size_t k = 0; k < vehicles.size() && s.near > 0 && s.primer <= 0; ++k)
            if (static_cast<int>(k) != s.ignore && Vec3(sys.GetBodyInterface().GetPosition(vehicles[k].id) - RVec3(s.p)).LengthSq() <= s.near * s.near &&
                sys.GetBodyInterface().GetLinearVelocity(vehicles[k].id).LengthSq() >= 2.5f * 2.5f) s.ttl = 0;
        Vec3 v1 = s.v + g * (s.gravity * kStep), step = (s.v + v1) * (0.5f * kStep);
        bool done = s.ttl <= 0;
        if (!done && s.resting) {
            ++i;
            continue;
        }
        if (!done) {
            BodyID ignore = s.ignore >= 0 && static_cast<size_t>(s.ignore) < vehicles.size() ? vehicles[static_cast<size_t>(s.ignore)].id : BodyID();
            BodyID ignore_c = s.ignore_character >= 0 && static_cast<size_t>(s.ignore_character) < soldiers.size()
                                  ? soldiers[static_cast<size_t>(s.ignore_character)].ch->GetInnerBodyID() : BodyID();
            struct Two final : BodyFilter {
                BodyID a, b;
                bool ShouldCollide(const BodyID& id) const override { return id != a && id != b; }
                bool ShouldCollideLocked(const Body& body) const override { return ShouldCollide(body.GetID()); }
            } filter;
            filter.a = ignore, filter.b = ignore_c;
            RRayCast ray{RVec3(s.p), step};
            RayCastResult hit;
            Physics::Hit h;
            float met = 0;
            h.material = s.material, h.material2 = s.material2, h.tag = s.tag, h.radius = s.radius, h.shot = s.id;
            if (s.bounce && sys.GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, filter)) {
                // shortcut: restitution 0.3, tangential speed kept at 60 %; rests below 1 m/s (on moving vehicles too)
                RVec3 at = ray.GetPointOnRay(hit.mFraction);
                Vec3 n = -step.Normalized();
                {
                    BodyLockRead lock(sys.GetBodyLockInterface(), hit.mBodyID);
                    if (lock.Succeeded()) n = lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, at);
                }
                Vec3 vn = n * v1.Dot(n), vt = v1 - vn;
                s.p = Vec3(at) + n * 0.05f, s.v = vt * 0.6f - vn * 0.3f, s.ignore = -1, s.ignore_character = -1;
                if (s.v.Length() < 1.0f) s.resting = true, s.v = Vec3::sZero();
                ++i;
                continue;
            } else if (s.bounce && s.p.GetY() + step.GetY() < water) {
                s.resting = true, s.v = Vec3::sZero(), s.p.SetY(water);  // shortcut: floats on the surface
                ++i;
                continue;
            }
            const bool stopped = !s.bounce && sys.GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, filter);
            int struck = -1;
            for (size_t k = 0; k < vehicles.size() && stopped; ++k)
                if (vehicles[k].id == hit.mBodyID) struck = static_cast<int>(k);
            if (const Seated* c = s.bounce || crew.empty() ? nullptr : crewman(s, step, struck, step.Length() * (stopped ? hit.mFraction : 1.0f), met, h.height)) {
                const Vec3 dir = step.Normalized(), at = s.p + dir * met;
                h.character = c->character;
                for (uint k = 0; k < 3; ++k) h.pos[k] = at[k], h.normal[k] = -dir[k];
                hits.push_back(h), done = true;
            } else if (stopped) {
                RVec3 at = ray.GetPointOnRay(hit.mFraction);
                for (size_t k = 0; k < soldiers.size(); ++k)
                    if (soldiers[k].ch->GetInnerBodyID() == hit.mBodyID) {
                        h.character = static_cast<int>(k);
                        h.height = static_cast<float>(at.GetY() - soldiers[k].ch->GetPosition().GetY());
                    }
                if (struck >= 0) {
                    h.vehicle = struck;
                    // From just outside the hull through it: the armour face the shell meets.
                    Vec3 dir = step.Normalized();
                    h.armor = armor(vehicles[static_cast<size_t>(struck)], at - dir * 1.0f, dir, h.cos);
                }
                Vec3 n = -step.Normalized();
                {
                    BodyLockRead lock(sys.GetBodyLockInterface(), hit.mBodyID);
                    if (lock.Succeeded()) n = lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, at);
                }
                for (uint k = 0; k < 3; ++k) h.pos[k] = static_cast<float>(at[k]), h.normal[k] = n[k];
                hits.push_back(h), done = true;
            } else if (s.p.GetY() + step.GetY() < water) {
                Vec3 at = s.p + step * ((s.p.GetY() - water) / std::max(1e-6f, -step.GetY()));
                h.pos[0] = at.GetX(), h.pos[1] = water, h.pos[2] = at.GetZ(), h.normal[1] = 1;
                hits.push_back(h), done = true;
            }
        }
        if (done && s.ttl <= 0 && s.radius > 0) {  // fuse ran out (grenades): explodes where it is
            Physics::Hit h;
            h.material = s.material, h.material2 = s.material2, h.tag = s.tag, h.radius = s.radius, h.shot = s.id;
            h.pos[0] = s.p.GetX(), h.pos[1] = s.p.GetY(), h.pos[2] = s.p.GetZ();
            hits.push_back(h);
        }
        if (done) {
            shots[i] = shots.back(), shots.pop_back();
            continue;
        }
        s.p += step, s.v = v1;
        ++i;
    }
}

int Physics::fire(const float pos[3], const float vel[3], int material, int material2, float ttl, int ignore_vehicle,
                  int ignore_character, int tag, float radius, bool bounce, float gravity) {
    for (int k = 0; k < 3; ++k)
        if (!std::isfinite(pos[k]) || !std::isfinite(vel[k])) return -1;
    int id = p_->next_shot++;
    // Lifetimes up to 6 minutes: mines (360 s) and explosive packs (240 s) wait that long.
    p_->shots.push_back({Vec3(pos[0], pos[1], pos[2]), Vec3(vel[0], vel[1], vel[2]), material, material2, ignore_vehicle,
                         ignore_character, std::clamp(ttl, 0.0f, 360.0f), tag, std::max(0.0f, radius), bounce, id, gravity});
    return id;
}

bool Physics::shot_position(int id, float out[3]) const {
    for (auto& s : p_->shots)
        if (s.id == id) {
            out[0] = s.p.GetX(), out[1] = s.p.GetY(), out[2] = s.p.GetZ();
            return true;
        }
    return false;
}

void Physics::lead(int id, const float pos[3], float time) {
    const Vec3 to(pos[0], pos[1], pos[2]);
    for (auto& s : p_->shots) {
        if (s.id != id || s.ttl <= 0 || to.IsNaN() || !(time > 0)) continue;
        s.v = (to - s.p) / time, s.lead = time, s.led = true, s.resting = false;
        if ((to - s.p).Length() > 5) s.p = to, s.v = Vec3::sZero();
    }
}

void Physics::fuse(int id, float near, float after) {
    for (auto& s : p_->shots)
        if (s.id == id) s.near = near, s.primer = after;
}

void Physics::explode(int id, bool blast) {
    for (auto& s : p_->shots)
        if (s.id == id) s.ttl = 0, s.resting = false, s.radius = blast ? s.radius : 0;
}

std::vector<Physics::Hit> Physics::take_hits() { return std::exchange(p_->hits, {}); }

bool Physics::line_of_sight(const float a[3], const float b[3], int ignore_character, int target_character, int target_vehicle,
                            int ignore_vehicle) const {
    auto inner = [&](int c) {
        return c >= 0 && static_cast<size_t>(c) < p_->soldiers.size() ? p_->soldiers[static_cast<size_t>(c)].ch->GetInnerBodyID() : BodyID();
    };
    struct Four final : BodyFilter {
        BodyID a, b, c, d;
        bool ShouldCollide(const BodyID& id) const override { return id != a && id != b && id != c && id != d; }
        bool ShouldCollideLocked(const Body& body) const override { return ShouldCollide(body.GetID()); }
    } filter;
    auto body = [&](int v) { return v >= 0 && static_cast<size_t>(v) < p_->vehicles.size() ? p_->vehicles[static_cast<size_t>(v)].id : BodyID(); };
    filter.a = inner(ignore_character), filter.b = inner(target_character), filter.c = body(target_vehicle), filter.d = body(ignore_vehicle);
    RRayCast ray{RVec3(a[0], a[1], a[2]), Vec3(b[0] - a[0], b[1] - a[1], b[2] - a[2])};
    RayCastResult hit;
    return !p_->sys.GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, filter);
}

bool Physics::foothold(const float from[3], float dx, float dz, float to[3]) const {
    static const Ref<Shape> body = new RotatedTranslatedShape(Vec3(0, 0.875f, 0), Quat::sIdentity(), new CapsuleShape(0.595f, 0.28f));
    const NarrowPhaseQuery& q = p_->sys.GetNarrowPhaseQuery();
    struct NoSoldiers final : BodyFilter {
        bool ShouldCollideLocked(const Body& b) const override { return b.GetObjectLayer() == kStatic || b.GetUserData() != 0; }
    } things;
    auto free = [&](const Vec3& a, const Vec3& way, float& part, Vec3& normal) {  // how much of the way
        ClosestHitCollisionCollector<CastShapeCollector> hit;
        ShapeCastSettings both;
        both.mBackFaceModeTriangles = EBackFaceMode::CollideWithBackFaces;  // as CharacterVirtual
        q.CastShape(RShapeCast::sFromWorldTransform(body, Vec3::sOne(), RMat44::sTranslation(a), way), both, RVec3::sZero(), hit, {}, {}, things);
        part = hit.HadHit() ? hit.mHit.mFraction : 1;
        if (hit.HadHit()) normal = -hit.mHit.mPenetrationAxis.NormalizedOr(Vec3::sAxisY());
        return !hit.HadHit();
    };
    const Vec3 feet(from[0], from[1], from[2]), on(dx, 0, dz);
    float part, last = 0.05f;
    Vec3 normal = Vec3::sAxisY();
    for (float up : {0.05f, 0.35f, 0.65f}) {  // ExtendedUpdate steps up 0.4 m; higher only on a slope he can stand on
        if (up > last && !free(feet + Vec3(0, last, 0), Vec3(0, up - last, 0), part, normal)) return false;
        last = up;
        if (!free(feet + Vec3(0, up, 0), on, part, normal)) continue;
        const float down = up + 2;
        const Vec3 over = feet + on + Vec3(0, up, 0);
        const bool none = free(over, Vec3(0, -down, 0), part, normal);
        float y = over.GetY() - down * part;
        if (y < p_->water - 1.4f) y = p_->water - 1.4f;  // swimming
        else if (none || (y > from[1] + 0.42f && normal.GetY() < std::cos(DegreesToRadians(kMaxSlope)))) return false;
        to[0] = over.GetX(), to[1] = y, to[2] = over.GetZ();
        return true;
    }
    return false;
}

float Physics::distance(const float a[3], const float d[3], float far, int ignore_character) const {
    IgnoreSingleBodyFilter self(ignore_character >= 0 ? p_->soldiers[static_cast<size_t>(ignore_character)].ch->GetInnerBodyID() : BodyID());
    RayCastResult hit;
    const bool any = p_->sys.GetNarrowPhaseQuery().CastRay(RRayCast{RVec3(a[0], a[1], a[2]), Vec3(d[0], d[1], d[2]) * far}, hit, {}, {}, self);
    return any ? hit.mFraction * far : far;
}

void Physics::projectiles(std::vector<float>& out) const {
    out.clear();
    for (auto& s : p_->shots) out.insert(out.end(), {s.p.GetX(), s.p.GetY(), s.p.GetZ(), s.v.GetX(), s.v.GetY(), s.v.GetZ()});
}

void Physics::projectile_ids(std::vector<int>& out) const {
    out.clear();
    for (auto& s : p_->shots) out.push_back(s.id);
}

constexpr float kClimb = 0.7f * 6.13f;  // the climbing states' setSpeed 0.7, of the running speed (BFSoldier::handleClimbAction)

// The jump rises 0.93 m, as on the Berlin recording. A swimmer's feet hang 1.4 m under the surface, as the original's
// (BFSoldier::updateSwimming holds the soldier's position, 1 m above the feet, 0.4 m under).
void Physics::Impl::soldier(Soldier& s) {
    CharacterVirtual& ch = *s.ch;
    Vec3 g = sys.GetGravity(), vel = ch.GetLinearVelocity();
    Vec3 v = Vec3(0, vel.GetY(), 0);
    if (ch.GetGroundState() == CharacterBase::EGroundState::OnGround && vel.GetY() - ch.GetGroundVelocity().GetY() < 0.1f) {
        if (s.fall > 3) ++s.landings;
        if (s.fall > 0) {
            // under a parachute no speed counts (Mac client BFSoldier::handleCollision)
            s.landing = s.chute > 0 ? 0 : s.falling.Length(), s.landing_cos = std::fabs(s.falling.NormalizedOr(Vec3::sAxisY()).Dot(ch.GetGroundNormal()));
            s.drop = s.left_y - static_cast<float>(ch.GetPosition().GetY()), s.fall = 0;
        }
        s.left_y = static_cast<float>(ch.GetPosition().GetY());
        s.chute = 0;
        v = ch.GetGroundVelocity();
        s.carry = Vec3(v.GetX(), 0, v.GetZ());
        if (s.jump) v += Vec3(0, 5.1f, 0), ++s.jumps;
    } else {
        v += s.carry + g * kStep;
        if (s.chute > 0) {  // drag against the whole way, and what he wants pushes instead of moving him
            v += (s.want - v * (s.chute * v.Length())) * kStep;
            s.carry = Vec3(v.GetX(), 0, v.GetZ());
        }
        s.fall = std::max(0.0f, -v.GetY());
    }
    float feet = static_cast<float>(ch.GetPosition().GetY());
    // Ladders: within 0.6 m of a ladder's box (feet from 0.5 m below its foot to its top), walking towards it climbs,
    // walking away while off the ground climbs down, standing still holds on. shortcut: the reach is a guess; the
    // original takes hold when he touches the ladder's mesh.
    s.ladder = 0;
    Vec3 move = s.chute > 0 ? Vec3::sZero() : s.want;
    {
        Vec3 pos = ch.GetPosition();
        float px = static_cast<float>(pos.GetX()), pz = static_cast<float>(pos.GetZ());
        for (const Ladder& l : ladders) {
            if (s.body) break;
            if (feet < l.lo[1] - 0.5f || feet > l.hi[1]) continue;
            float cx = std::clamp(px, l.lo[0], l.hi[0]), cz = std::clamp(pz, l.lo[2], l.hi[2]);
            if ((px - cx) * (px - cx) + (pz - cz) * (pz - cz) > 0.36f) continue;
            float tx = (l.lo[0] + l.hi[0]) / 2 - px, tz = (l.lo[2] + l.hi[2]) / 2 - pz;
            float wx = s.want.GetX(), wz = s.want.GetZ(), toward = wx * tx + wz * tz;
            bool grounded = ch.GetGroundState() == CharacterBase::EGroundState::OnGround;
            float wl = std::sqrt(wx * wx + wz * wz);
            if (wl > 0.5f && toward > 0) {  // up, held at the ladder until its last metre, where it steps off on top
                v = Vec3(0, kClimb, 0), s.ladder = 1;
                if (feet < l.hi[1] - 1) move = Vec3::sZero();
            }
            else if (wl > 0.5f && !grounded) v = Vec3(0, -kClimb, 0), s.ladder = -1, move = Vec3::sZero();
            else if (!grounded) v = Vec3::sZero(), s.ladder = 2;
            else break;
            s.fall = 0, s.jump = false, s.carry = Vec3::sZero();
            break;
        }
    }
    s.swimming = feet < water - (s.swimming ? 1.1f : 1.3f);  // around the 1.4 m hold depth, with a margin against flicker
    if (s.swimming) s.carry = Vec3::sZero();
    if (s.swimming || s.ladder) s.left_y = feet;
    if (feet < water - 1.4f) v.SetY(std::max(v.GetY(), (water - 1.4f - feet) * 2.0f)), s.fall = 0, s.chute = 0;  // swim: head above the surface
    s.jump = false;
    ch.SetLinearVelocity(v + move);
    if (s.fall > 0) s.falling = v + move;
    CharacterVirtual::ExtendedUpdateSettings es;
    ch.ExtendedUpdate(kStep, g, es, sys.GetDefaultBroadPhaseLayerFilter(kMoving), sys.GetDefaultLayerFilter(kMoving), {}, {}, temp);
    if (!s.body) return;
    park(s);
    // shortcut: once it has lain still for a second it stays there, even on a ship that sails on
    s.rest = s.swimming || (ch.IsSupported() && ch.GetLinearVelocity().Length() < 0.2f) ? s.rest + kStep : 0;
    if (s.rest >= 1) ch.SetLinearVelocity(Vec3::sZero());
}

// A soldier's body in the broad phase, which stops shots and vehicles, goes far below the world
void Physics::Impl::park(const Soldier& s) {
    const RVec3 p = s.ch->GetPosition();
    sys.GetBodyInterface().SetPosition(s.ch->GetInnerBodyID(), RVec3(p.GetX(), -10000, p.GetZ()), EActivation::DontActivate);
}

namespace {
Ref<Shape> soldier_shape(int posture) {  // a capsule of radius 0.3 standing on the feet
    float h = posture == 2 ? 0.7f : posture == 1 ? 1.2f : 1.8f;
    return new RotatedTranslatedShape(Vec3(0, h / 2, 0), Quat::sIdentity(), new CapsuleShape(h / 2 - 0.3f, 0.3f));
}
}  // namespace

void Physics::open_parachute(int character, float k) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    if (s.chute <= 0) s.carry += s.want, s.want = Vec3::sZero();  // he keeps his way
    s.chute = std::max(0.0f, k);
}
bool Physics::parachute_open(int character) const { return p_->soldiers.at(static_cast<size_t>(character)).chute > 0; }
void Physics::add_ladder(const float lo[3], const float hi[3]) { p_->ladders.push_back({{lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}}); }
size_t Physics::ladders() const { return p_->ladders.size(); }
int Physics::character_ladder(int character) const { return p_->soldiers.at(static_cast<size_t>(character)).ladder; }
bool Physics::character_climbing(int character) const { int l = character_ladder(character); return l == 1 || l == -1; }
bool Physics::character_swimming(int character) const { return p_->soldiers.at(static_cast<size_t>(character)).swimming; }
void Physics::character_steps(int character, unsigned& jumps, unsigned& landings) const {
    const auto& s = p_->soldiers.at(static_cast<size_t>(character));
    jumps = s.jumps, landings = s.landings;
}
float Physics::take_landing(int character, float* cos, float* drop) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    if (cos) *cos = s.landing_cos;
    if (drop) *drop = s.drop;
    return std::exchange(s.landing, 0.0f);
}

bool Physics::set_posture(int character, int posture) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    posture = std::clamp(posture, 0, 2);
    if (posture == s.posture) return true;
    Ref<Shape> sh = soldier_shape(posture);
    IgnoreSingleBodyFilter self(s.ch->GetInnerBodyID());
    // Getting lower always fits; getting up must not push into anything.
    if (!s.ch->SetShape(sh, posture > s.posture ? 1e6f : 0.01f, p_->sys.GetDefaultBroadPhaseLayerFilter(kMoving),
                        p_->sys.GetDefaultLayerFilter(kMoving), self, {}, p_->temp))
        return false;
    s.ch->SetInnerBodyShape(sh);
    s.posture = posture;
    return true;
}

int Physics::add_character(float x, float y, float z) {
    Ref<CharacterVirtualSettings> cs = new CharacterVirtualSettings();
    cs->mShape = soldier_shape(0);
    cs->mMaxSlopeAngle = DegreesToRadians(kMaxSlope);
    cs->mInnerBodyShape = cs->mShape;  // a body in the broad phase, so projectiles can hit soldiers
    cs->mInnerBodyLayer = kMoving;
    Impl::Soldier s;
    s.ch = new CharacterVirtual(cs, RVec3(x, y, z), Quat::sIdentity(), &p_->sys);
    s.left_y = y;
    p_->soldiers.push_back(s);
    return static_cast<int>(p_->soldiers.size() - 1);
}

void Physics::walk(int character, float vx, float vz, bool jump) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    s.want = Vec3(std::isfinite(vx) ? vx : 0.0f, 0, std::isfinite(vz) ? vz : 0.0f);
    s.jump = s.jump || jump;
}

// Measured on the original server's soldier: at most 50 m/s2 on the ground, a jump keeps three quarters of the speed,
// and in the air the keys only pull, 0.75 m/s2 for each m/s wanted. Under a parachute it is a push, in m/s2.
// shortcut: full control in water and on ladders, whose rules are unread.
void Physics::steer(int character, float vx, float vz, bool jump, float dt) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    const Vec3 to(std::isfinite(vx) ? vx : 0.0f, 0, std::isfinite(vz) ? vz : 0.0f);
    if (s.swimming || s.ladder || s.chute > 0) {
        s.want = to;
    } else if (s.ch->IsSupported()) {
        const Vec3 change = to - s.want;
        s.want += change * std::min(1.0f, 50 * dt / std::max(change.Length(), 1e-4f));
        if (jump && s.ch->GetGroundState() == CharacterBase::EGroundState::OnGround) s.want *= 0.75f;
    } else {
        const float top = std::max(s.want.Length(), to.Length());
        s.want += to * (0.75f * dt);
        if (const float now = s.want.Length(); now > top) s.want *= top / now;
    }
    s.jump = s.jump || jump;
}

void Physics::place_character(int character, float x, float y, float z, int aboard) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    s.want = Vec3::sZero();
    s.ch->SetPosition(RVec3(x, y, z));
    const Vec3 v = aboard < 0 ? Vec3::sZero() : p_->sys.GetBodyInterface().GetPointVelocity(p_->vehicles.at(static_cast<size_t>(aboard)).id, RVec3(x, y, z));
    s.carry = Vec3(v.GetX(), 0, v.GetZ());
    s.ch->SetLinearVelocity(v);
    s.fall = 0, s.left_y = y;  // nor the ground, and its motion, of where he was
    s.ch->RefreshContacts(p_->sys.GetDefaultBroadPhaseLayerFilter(kMoving), p_->sys.GetDefaultLayerFilter(kMoving), {}, {}, p_->temp);
}

void Physics::move_character(int character, const float pos[3], const float velocity[3]) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    s.ch->SetPosition(RVec3(pos[0], pos[1], pos[2]));
    const Vec3 v(velocity[0], velocity[1], velocity[2]), deck = s.ch->IsSupported() ? s.ch->GetGroundVelocity() : s.carry;
    s.ch->SetLinearVelocity(v);
    s.want = Vec3(v.GetX() - deck.GetX(), 0, v.GetZ() - deck.GetZ());  // what it stands on carries it as well
}

void Physics::free_place(const float p[3], bool aboard, float out[3]) const {
    std::copy(p, p + 3, out);
    AllBut world;
    for (const Impl::Soldier& s : p_->soldiers) world.ids.push_back(s.ch->GetInnerBodyID());
    const NarrowPhaseQuery& q = p_->sys.GetNarrowPhaseQuery();
    float at = 1;       // how far along the last ray something was
    bool flat = false;  // and whether he can stand on it
    auto ray = [&](const Vec3& a, const Vec3& d) {
        RayCastResult hit;
        const bool any = q.CastRay(RRayCast{RVec3(a), d}, hit, {}, {}, world);
        at = hit.mFraction, flat = false;
        if (BodyLockRead lock(p_->sys.GetBodyLockInterface(), hit.mBodyID); any && lock.Succeeded())
            flat = lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, RVec3(a + at * d)).GetY() > std::cos(DegreesToRadians(kMaxSlope));
        return any;
    };
    const Ref<Shape> shape = soldier_shape(0);
    auto fits = [&](const Vec3& feet, const ObjectLayerFilter& among = {}) {
        AnyHitCollisionCollector<CollideShapeCollector> hit;
        q.CollideShape(shape, Vec3::sReplicate(1), RMat44::sTranslation(RVec3(feet + shape->GetCenterOfMass())), CollideShapeSettings(), RVec3::sZero(), hit, {}, among, world);
        return !hit.HadHit();
    };
    auto taken = [&](const Vec3& feet) {
        return std::any_of(p_->soldiers.begin(), p_->soldiers.end(), [&](const Impl::Soldier& s) {
            const Vec3 d = Vec3(s.ch->GetPosition()) - feet;
            return s.active && !s.body && std::fabs(d.GetY()) < 1.8f && d.GetX() * d.GetX() + d.GetZ() * d.GetZ() < 0.6f * 0.6f;
        });
    };
    const Vec3 from(p[0], p[1], p[2]), up(0, 1, 0);
    // In the hull, or over a slope or the sea beside it (rooms and galleries ours has not).
    bool inside = aboard && (!fits(from, SpecifiedObjectLayerFilter(kMoving)) || !ray(from + up, -5 * up) || !flat);
    if (!inside && !taken(from)) return;
    bool ground = inside || ray(from + up, -2 * up);  // false in the air: paratroopers
    // The first place found; `lowest`: of all, the lowest. The ground is looked for from `above` p to a metre below it.
    auto find = [&](int first, int last, float above, bool lowest, bool steep) {
        bool found = false;
        for (int ring = first; ring <= last; ++ring)
            for (int i = 0; i < std::max(1, 6 * ring); ++i) {
                const float a = 2 * JPH_PI * static_cast<float>(i) / static_cast<float>(std::max(1, 6 * ring)), r = 0.7f * static_cast<float>(ring);
                const Vec3 side(r * std::sin(a), 0, r * std::cos(a));
                if (!inside && ray(from + up, side)) continue;  // behind a wall
                Vec3 to = from + side;
                if (ground) {
                    if (!ray(to + above * up, -(above + 1) * up) || at == 0 || !(flat || steep)) continue;  // none, or still in the hull up there
                    to += (above - at * (above + 1) + (flat ? 0.2f : 1.0f)) * up;  // clear of the slope
                }
                if ((found && to.GetY() >= out[1]) || taken(to) || !fits(to)) continue;
                out[0] = to.GetX(), out[1] = to.GetY(), out[2] = to.GetZ();
                if (!lowest) return true;
                found = true;
            }
        return found;
    };
    if (!inside && (find(1, 4, 1, false, true) || !aboard)) return;
    inside = ground = true;  // a ship's corner full of people is left the same way
    if (!find(0, 8, 3, false, false) && !find(0, 8, 40, true, false)) find(0, 8, 40, true, true);  // deep in a bridge: up on it
}

void Physics::set_character_active(int character, bool active) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    s.active = active;
    if (s.body) s.body = false, s.rest = 0, s.landing = 0;
    // Its inner body would still stop shots and vehicles: park it with the character far below the world.
    if (!active) s.ch->SetPosition(RVec3(s.ch->GetPosition().GetX(), -10000, s.ch->GetPosition().GetZ()));
}

void Physics::drop_body(int character) {
    auto& s = p_->soldiers.at(static_cast<size_t>(character));
    if (!s.active) return;
    s.body = true, s.want = Vec3::sZero(), s.jump = false;
    p_->park(s);
}

void Physics::kill_character(int character) { set_character_active(character, false); }

void Physics::character_position(int character, float out[3]) const {
    RVec3 p = p_->soldiers.at(static_cast<size_t>(character)).ch->GetPosition();
    out[0] = static_cast<float>(p.GetX()), out[1] = static_cast<float>(p.GetY()), out[2] = static_cast<float>(p.GetZ());
}

void Physics::character_velocity(int character, float out[3]) const {
    Vec3 v = p_->soldiers.at(static_cast<size_t>(character)).ch->GetLinearVelocity();
    out[0] = v.GetX(), out[1] = v.GetY(), out[2] = v.GetZ();
}

bool Physics::rides(int character, int vehicle) const {
    const auto& s = p_->soldiers.at(static_cast<size_t>(character));
    const Vec3 by = p_->sys.GetBodyInterface().GetPointVelocity(p_->vehicles.at(static_cast<size_t>(vehicle)).id, s.ch->GetPosition()) - s.carry;
    return std::hypot(by.GetX(), by.GetZ()) < 3;
}

bool Physics::character_on_ground(int character) const { return p_->soldiers.at(static_cast<size_t>(character)).ch->IsSupported(); }

void Physics::step(float dt) {
    p_->acc = std::min(p_->acc + dt, 8 * kStep);  // a long frame drops time rather than spiralling
    while (p_->acc >= kStep) {
        for (auto& v : p_->vehicles) {
            if (v.asleep && (!v.let_be() || p_->sys.GetBodyInterface().IsActive(v.id))) v.asleep = false, p_->sys.GetBodyInterface().ActivateBody(v.id);
            if (!v.asleep) {
                v.touched = false, p_->forces(v);
                if (!v.def.fixed) p_->rest(v);
            }
            p_->animate(v);
        }
        for (auto& s : p_->soldiers)
            if (s.active && s.rest < 1) p_->soldier(s);
        p_->projectiles();
        p_->sys.Update(kStep, 1, &p_->temp, &p_->jobs);
        BodyInterface& bi = p_->sys.GetBodyInterface();
        for (size_t i = 0; i < p_->vehicles.size(); ++i) {  // splashing down: the speed it entered the water with
            auto& v = p_->vehicles[i];
            if (v.def.fixed || v.asleep) continue;
            RVec3 com = bi.GetCenterOfMassPosition(v.id);
            bool wet = com.GetY() < p_->water;
            if (wet && !v.wet && !v.def.ship) {
                Vec3 lin = bi.GetLinearVelocity(v.id);
                Physics::Crash c;
                c.vehicle = static_cast<int>(i), c.water = true, c.speed = lin.Length();
                c.cos = c.speed > 1e-3f ? std::fabs(lin.GetY()) / c.speed : 0;
                c.pos[0] = static_cast<float>(com.GetX()), c.pos[1] = p_->water, c.pos[2] = static_cast<float>(com.GetZ());
                p_->crashes.push_back(c);
            }
            v.wet = wet;
            // The terrain is a one-sided surface: a vehicle pushed under it (a parked tank shoving a car) fell forever.
            // BF1942 terrain has no holes, so a centre of mass 1 m under it goes back on top (our rule).
            if (float g = p_->ground_at(static_cast<float>(com.GetX()), static_cast<float>(com.GetZ())); com.GetY() < g - 1) {
                float lift = g + 0.2f - static_cast<float>(bi.GetTransformedShape(v.id).GetWorldSpaceBounds().mMin.GetY());
                bi.SetPosition(v.id, bi.GetPosition(v.id) + Vec3(0, lift, 0), EActivation::Activate);
                Vec3 lin = bi.GetLinearVelocity(v.id);
                bi.SetLinearVelocity(v.id, Vec3(lin.GetX(), std::max(0.0f, lin.GetY()), lin.GetZ()));
            }
        }
        p_->acc -= kStep;
    }
}

Mat4 Physics::transform(int vehicle) const {
    RMat44 m = p_->sys.GetBodyInterface().GetWorldTransform(p_->vehicles.at(static_cast<size_t>(vehicle)).id);
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        Vec4 col = m.GetColumn4(static_cast<uint>(c));
        for (int i = 0; i < 4; ++i) r.m[c * 4 + i] = col[static_cast<uint>(i)];
    }
    return r;
}

void Physics::velocity(int vehicle, float out[3]) const {
    Vec3 v = p_->sys.GetBodyInterface().GetLinearVelocity(p_->vehicles.at(static_cast<size_t>(vehicle)).id);
    out[0] = v.GetX(), out[1] = v.GetY(), out[2] = v.GetZ();
}

std::vector<Physics::Crash> Physics::take_crashes() {
    std::vector<Physics::Crash> r;
    r.swap(p_->crashes);
    return r;
}

bool Physics::touching(int vehicle) const {
    const auto& v = p_->vehicles.at(static_cast<size_t>(vehicle));
    return v.touched || v.def.fixed;  // asleep: as when it fell asleep
}

float Physics::speed(int vehicle) const {
    return p_->sys.GetBodyInterface().GetLinearVelocity(p_->vehicles.at(static_cast<size_t>(vehicle)).id).Length();
}

}  // namespace obf
