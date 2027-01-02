#include "scene.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace obf {

void parse_vec3(const std::string& s, float out[3]) {
    std::istringstream in(s);
    std::string part;
    for (int i = 0; i < 3; ++i) out[i] = std::getline(in, part, '/') ? static_cast<float>(std::atof(part.c_str())) : 0.0f;
}

namespace {

// Context inherited down a template tree (outside Builder: its default member initialisers are needed for a
// default argument inside Builder).
struct Anim {
    std::string skeleton;
    std::vector<std::string> states;
    std::string root_pos;  // "x-y-z" of the placed instance, truncated: object lightmap names
    bool spawned = false;  // below an ObjectSpawner
    int spawn = -1;
    std::string bone;      // useSkeletonPartAsMain, or the bindToSkeletonPart under which the node was added
    std::vector<std::pair<int, std::string>> team_geometry;  // an ancestor ControlPoint's setTeamGeometry <team> <geometry>
    int cockpit = 0;  // DrawItem::cockpit, below a cockpit LodObject
};

struct Builder {
    const Con& con;
    const Vfs& vfs;
    std::map<std::string, int>& skipped;
    const std::function<bool(const std::string&)>& hide;
    std::vector<DrawItem> out;
    long calls = 0;  // total template visits; fan-out (many addTemplate of the same child) is exponential
    const JointFn* joint = nullptr;
    std::vector<SpawnPoint>* spawns = nullptr;
    bool follow_spawners = true;
    bool wreck = false;
    std::map<std::string, int> seen;  // template visits by name: the occurrence index passed to joint
    std::string label;                // the level instance's setName, for the spawner it places directly
    std::vector<Node>* nodes = nullptr;
    std::vector<size_t>* item_nodes = nullptr;  // with nodes
    int parent = -1;                            // with nodes: the one being visited

    const ConObject* find(const std::string& sub, const std::string& name) const {
        auto s = con.templates.find(sub);
        if (s == con.templates.end()) return nullptr;
        auto t = s->second.find(lower(name));
        return t == s->second.end() ? nullptr : &t->second;
    }

    bool casts(const std::string& name) const {
        const ConObject* t = find("objecttemplate", name);
        return t && std::any_of(t->props.begin(), t->props.end(), [](auto& p) { return p.first == "hasdynamicshadow" && !p.second.empty() && p.second[0] != "0"; });
    }

    void geometry(const std::string& name, const Mat4& world, const Anim& anim, const std::string& owner, int team = 0) {
        const ConObject* g = find("geometrytemplate", name);
        if (!g) return void(++skipped["missing geometry template"]);
        std::string type = lower(g->type);
        // AnimatedMesh: a .sm in the standardMesh folder plus a skin (setSkin).
        std::string folder = type == "animatedmesh" ? "standardmesh" : type;
        std::string ext = type == "treemesh" ? ".tm" : type == "standardmesh" || type == "animatedmesh" ? ".sm" : "";
        if (ext.empty()) return void(++skipped[type]);
        std::string file, skin;
        for (auto& [k, a] : g->props) {
            if (k == "file" && !a.empty()) file = Vfs::key(a[0]);
            if (k == "setskin" && !a.empty()) skin = Vfs::key(a[0]);
        }
        // Level-local meshes first (e.g. Coral Sea carriers), then the shared folder.
        for (const std::string& p : {con.level_dir + "/" + folder + "/" + file + ext, folder + "/" + file + ext})
            if (vfs.has(p)) {
                if (type == "animatedmesh" && (!vfs.has(skin) || !vfs.has(anim.skeleton))) skin.clear();
                std::string lm = con.level_dir + "/objectlightmaps/" + file + "_" + anim.root_pos + ".tga";
                if (type != "standardmesh" || anim.root_pos.empty() || !vfs.has(lm)) lm.clear();
                // a ship's hull brings its own, if the mesh says it has the uv for it (the byte version 10 adds)
                const std::string own = "texture/objectlightmaps/" + file + ".tga";
                if (type == "standardmesh" && vfs.has(own)) {
                    const std::vector<uint8_t> sm = vfs.read(p);
                    if (sm.size() > 32 && sm[0] == 10 && sm[32]) lm = own;
                }
                out.push_back({p, world, type == "animatedmesh" ? skin : "", anim.skeleton, anim.states, lm, owner, anim.spawned, anim.spawn, anim.bone, team, {}, {}, anim.cockpit});
                if (item_nodes) item_nodes->push_back(static_cast<size_t>(parent));
                for (auto& [k, a] : g->props)
                    if (k == "texturefademaxdist" && !a.empty()) out.back().fade = std::max(static_cast<float>(std::atof(a[0].c_str())), 1.0f);
                    else if (k == "setloddistance" && a.size() > 1)
                        if (const int n = std::atoi(a[0].c_str()); n >= 1 && n <= 8) {
                            std::vector<float>& l = out.back().lods;
                            if (l.size() < static_cast<size_t>(n)) l.resize(static_cast<size_t>(n), 1e9f);
                            l[static_cast<size_t>(n) - 1] = static_cast<float>(std::atof(a[1].c_str()));
                        }
                return;
            }
        ++skipped["missing mesh file"];
    }

    void child(const std::string& name, const Mat4& world, const Mat4& move, const Mat4& turn, int depth, const Anim& anim) {
        object(name, world * move * turn, depth, 0, anim, move, turn);
    }

    void object(const std::string& name, const Mat4& placed, int depth, int team = 0, Anim anim = {}, const Mat4& move = Mat4::identity(), const Mat4& turn = Mat4::identity()) {
        if (depth > 16) return void(++skipped["template nesting too deep"]);
        if (++calls > 2000000) return void(++skipped["template budget exceeded"]);
        const ConObject* t = find("objecttemplate", name);
        if (!t) return void(++skipped["missing object template"]);
        int occurrence = seen[lower(name)]++;
        const Mat4 world = joint && *joint ? placed * (*joint)(lower(name), occurrence) : placed;
        const struct Up {
            int& parent;
            int was;
            ~Up() { parent = was; }
        } up{parent, parent};
        if (nodes) nodes->push_back({lower(name), lower(t->type), depth, world, parent, occurrence, move, turn}), parent = static_cast<int>(nodes->size()) - 1;
        if (lower(t->type) == "objectspawner") {
            // setObjectTemplate <team> <template>: show the instance's team, else the first one listed.
            // shortcut: in game the owner of the nearby control point decides; the viewer has no game state.
            std::string pick;
            for (auto& [k, a] : t->props)
                if (k == "setobjecttemplate" && a.size() >= 2 && (pick.empty() || std::atoi(a[0].c_str()) == team)) pick = a[1];
            if (!follow_spawners) return;
            if (pick.empty()) return void(++skipped["empty spawner"]);
            Anim spawned;
            spawned.spawned = true;
            bool team_on_vehicle = false;
            float lo = -1, hi = -1, one = -1;
            Abandoned lost;
            for (auto& [k, a] : t->props) {
                if (a.empty()) continue;
                float v = static_cast<float>(std::atof(a[0].c_str()));
                if (k == "teamonvehicle") team_on_vehicle = std::atoi(a[0].c_str()) != 0;
                else if (k == "minspawndelay") lo = v;
                else if (k == "maxspawndelay") hi = v;
                else if (k == "timetolive" && std::isfinite(v)) lost.time_to_live = lost.left = std::max(0.0f, v);
                else if (k == "distance" && std::isfinite(v)) lost.distance = std::max(0.0f, v);
                else if (k == "damagewhenlost" && std::isfinite(v)) lost.damage = std::max(0.0f, v);
                else if (k == "spawndelay" || k == "setspawndelay") one = v;
            }
            if (lo < 0) lo = one;
            if (hi < 0) hi = std::max(lo, one);
            if (spawns) {
                spawned.spawn = static_cast<int>(spawns->size());
                spawns->push_back({pick, world, team_on_vehicle ? team : 0, depth == 0 ? label : "", lo, hi, lost});
            }
            const size_t first = out.size();
            object(pick, world, depth + 1, 0, spawned);
            for (size_t i = first; i < out.size(); ++i) out[i].root = static_cast<int>(first), out[i].casts = casts(pick);
            return;
        }
        for (auto& [k, a] : t->props) {
            if (k == "createskeleton" && !a.empty()) anim.skeleton = Vfs::key(a[0]);
            if (k == "useskeletonpartasmain" && !a.empty()) anim.bone = lower(a[0]);
            if (k == "setanimationstate" && !a.empty()) {  // "[index] <state>"
                size_t index = a.size() > 1 ? static_cast<size_t>(std::max(0, std::atoi(a[0].c_str()))) : 0;
                if (index < 8) {
                    if (anim.states.size() <= index) anim.states.resize(index + 1);
                    anim.states[index] = lower(a.back());
                }
            }
        }
        struct Child {
            std::string name;
            float pos[3] = {}, rot[3] = {};
            std::string bone;
        };
        bool invisible = false;
        for (auto& [k, a] : t->props)
            if (k == "createinvisible" && !a.empty() && std::atoi(a[0].c_str()) != 0) invisible = true;
        float uv_speed[3] = {};  // "u/v"; its own geometry's only: a track's wheels hang below it
        for (auto& [k, a] : t->props)
            if (k == "setanimatedtexturespeed" && !a.empty()) parse_vec3(a[0], uv_speed);
        std::vector<Child> children;
        for (auto& [k, a] : t->props) {
            if (a.empty()) continue;
            // createInvisible 1: physical only (e.g. the Elco's beaching wheels).
            if (k == "geometry" && !invisible) {
                // Below a ControlPoint, its flag (an AnimatedMesh) comes in one variant per setTeamGeometry; the game
                // shows the owner's. The template's own geometry (flagso_m1, Soviet) is never shown there.
                const ConObject* g = anim.team_geometry.empty() ? nullptr : find("geometrytemplate", a[0]);
                if (g && lower(g->type) == "animatedmesh")
                    for (auto& [tm, gn] : anim.team_geometry) geometry(gn, world, anim, lower(name), tm);
                else {
                    const size_t before = out.size();
                    geometry(a[0], world, anim, lower(name));
                    if (out.size() > before) std::copy(uv_speed, uv_speed + 2, out.back().uv_speed);
                }
            }
            else if (k == "addtemplate") children.push_back({a[0], {}, {}, {}});
            // setPosition/setRotation after addTemplate place that child relative to the parent.
            else if (k == "setposition" && !children.empty()) parse_vec3(a[0], children.back().pos);
            else if (k == "setrotation" && !children.empty()) parse_vec3(a[0], children.back().rot);
            else if (k == "bindtoskeletonpart" && !children.empty()) children.back().bone = lower(a[0]);
        }
        // LodObject children are alternative detail levels (complex, simple, wreck); draw the first only.
        // shortcut: no distance-based switching yet (the lodSelector templates define it).
        // Cockpits (49 in bf1942: two children, the second's geometry 1P_...): both kept, tagged; the game shows the
        // inside one in first person (their distance selectors, 1-20 m, read as the eye being inside).
        const auto shape = [&](const Child& c) {
            if (const ConObject* o = find("objecttemplate", c.name))
                for (auto& [k, a] : o->props)
                    if (k == "geometry" && !a.empty()) return lower(a[0]);
            return std::string();
        };
        const bool lod = lower(t->type) == "lodobject", cockpit = lod && children.size() == 2 && shape(children[1]).rfind("1p", 0) == 0;
        // Or the inside stands alone: no LodObject (the Defgun's), or nothing in its place outside (the Yamato's medium guns).
        const bool alone = !lod || (children.size() == 2 && shape(children[1]).empty());
        if (cockpit) {
            for (size_t i = 0; i < 2; ++i) {
                if (hide && hide(lower(children[i].name))) continue;
                Anim ca = anim;
                ca.cockpit = static_cast<int>(i) + 1;
                const Child& c = children[i];
                child(c.name, world, translate(c.pos[0], c.pos[1], c.pos[2]), rotation_ypr(c.rot[0], c.rot[1], c.rot[2]), depth + 1, ca);
            }
            return;
        }
        if (lower(t->type) == "lodobject" && children.size() > 1) {
            // A destroyed vehicle shows its last detail level when that is a wreck (complex, simple, wreck).
            bool to_wreck = wreck && children.size() >= 3 && lower(children.back().name).find("wreck") != std::string::npos;
            children.erase(to_wreck ? children.begin() : children.begin() + 1, to_wreck ? children.end() - 1 : children.end());
        }
        for (auto& [k, a] : t->props)
            if (k == "setteamgeometry" && a.size() >= 2) anim.team_geometry.push_back({std::atoi(a[0].c_str()), a[1]});
        for (auto& c : children) {
            if (hide && hide(lower(c.name))) continue;
            Anim ca = anim;
            if (!c.bone.empty()) ca.bone = c.bone;
            if (const ConObject* o = find("objecttemplate", c.name); alone && !ca.cockpit && o && lower(o->type) == "simpleobject" && shape(c).rfind("1p", 0) == 0) ca.cockpit = 2;
            child(c.name, world, translate(c.pos[0], c.pos[1], c.pos[2]), rotation_ypr(c.rot[0], c.rot[1], c.rot[2]), depth + 1, ca);
        }
    }
};

}  // namespace

std::vector<DrawItem> build_scene(const Con& con, const Vfs& vfs, std::map<std::string, int>& skipped,
                                  const std::function<bool(const std::string&)>& hide, std::vector<SpawnPoint>* spawns) {
    Builder b{con, vfs, skipped, hide, {}, 0, nullptr, nullptr, true, false, {}, {}};
    b.spawns = spawns;
    for (auto& inst : con.instances) {
        if (inst.deleted) continue;
        float pos[3] = {}, rot[3] = {}, scl[3] = {1, 1, 1};
        int team = 0;
        b.label.clear();
        for (auto& [k, a] : inst.props) {
            if (a.empty()) continue;
            if (k == "setname") b.label = lower(a[0]);
            if (k == "setteam") team = std::atoi(a[0].c_str());
            else if (k == "absoluteposition") parse_vec3(a[0], pos);
            else if (k == "rotation") parse_vec3(a[0], rot);
            else if (k == "geometry.scale") parse_vec3(a[0], scl);
        }
        // Verified on Wake: all 67 lightmap names use the instance position truncated to integers.
        Anim anim;
        anim.root_pos = std::to_string(static_cast<long>(pos[0])) + "-" + std::to_string(static_cast<long>(pos[1])) + "-" +
                        std::to_string(static_cast<long>(pos[2]));
        b.object(inst.name, translate(pos[0], pos[1], pos[2]) * rotation_ypr(rot[0], rot[1], rot[2]) * scale(scl[0], scl[1], scl[2]), 0, team, anim);
    }
    return std::move(b.out);
}

std::vector<DrawItem> build_object(const Con& con, const Vfs& vfs, const std::string& name, const Mat4& world,
                                   std::map<std::string, int>& skipped, const JointFn& joint,
                                   const std::function<bool(const std::string&)>& hide, bool wreck, std::vector<Node>* nodes) {
    Builder b{con, vfs, skipped, hide, {}, 0, nullptr, nullptr, true, false, {}, {}};
    b.nodes = nodes;
    b.joint = &joint;
    b.wreck = wreck;
    b.follow_spawners = false;
    b.object(name, world, 0);
    for (DrawItem& item : b.out) item.casts = b.casts(name);
    return std::move(b.out);
}

float reach(const std::vector<Node>& nodes, std::vector<float> own) {
    for (size_t i = nodes.size(); i-- > 0;)  // those below come after
        if (const Node& n = nodes[i]; n.parent >= 0) {
            float& above = own[static_cast<size_t>(n.parent)];
            above = std::max(above, own[i] + std::hypot(n.move.m[12], n.move.m[13], n.move.m[14]));
        }
    return own.empty() ? 0 : own[0];
}

ObjectPlan plan_object(const Con& con, const Vfs& vfs, const std::string& name, std::map<std::string, int>& skipped,
                       const std::function<bool(const std::string&)>& hide, bool wreck) {
    ObjectPlan plan;
    const JointFn none;
    Builder b{con, vfs, skipped, hide, {}, 0, nullptr, nullptr, true, false, {}, {}};
    b.nodes = &plan.nodes, b.item_nodes = &plan.item_nodes;
    b.joint = &none;
    b.wreck = wreck;
    b.follow_spawners = false;
    b.object(name, Mat4::identity(), 0);
    for (DrawItem& item : b.out) item.casts = b.casts(name);
    plan.items = std::move(b.out);
    return plan;
}

void ObjectPlan::place(const Mat4& world, const JointFn& joint) {
    for (Node& n : nodes) {
        n.world = n.parent < 0 ? world : nodes[static_cast<size_t>(n.parent)].world * n.move * n.turn;
        if (joint) n.world = n.world * joint(n.name, n.nth);
    }
    for (size_t i = 0; i < items.size(); ++i) items[i].world = nodes[item_nodes[i]].world;
}

}  // namespace obf
