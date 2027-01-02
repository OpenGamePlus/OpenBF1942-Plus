#include "game.h"
#include "sm.h"

#include <functional>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace obf {

namespace {

// Third-person view only: the engine swaps these parts by camera and state at runtime.
bool hide_1p(const std::string& t) { return t == "parachute" || t.rfind("1p", 0) == 0 || t.find("1pbody") != std::string::npos; }
bool hide_3p(const std::string& t) { return t == "parachute" || !(t.rfind("1p", 0) == 0 || t.find("1pbody") != std::string::npos); }

// Running soldier, m/s: the 2026-11-13 Berlin recording's plateau (vehicles.md); the original's default
// BFSoldierTemplate speeds are static data, not in any script.
constexpr float kParachute = 30;  // setParachuteSpeed, in every retail soldier: m/s2 the way he faces
constexpr float kRunSpeed = 6.13f, kSideSpeed = 4.09f, kCrouchSpeed = 2.05f;

}  // namespace

Level::Level(const std::string& dir, const std::string& mod, const std::string& name, const std::string& mode, bool objects) {
    vfs.mount_mod(dir, mod);
    const std::vector<uint8_t> t = vfs.read("bf1942/levels/" + lower(name) + "/init/terrain.con");
    info = parse_terrain_con(std::string(t.begin(), t.end()));
    ground = load_heightmap(vfs.read(info.heightmap + ".raw"), info.y_scale);
    if (!objects) return;
    con.load_level(name, mode);
    place();
}

void Level::place() {
    spawns.clear(), skipped.clear();
    scene = build_scene(con, vfs, skipped, hide_1p, &spawns);
}

std::vector<std::array<std::string, 3>> read_maplist(const std::string& path) {
    std::vector<std::array<std::string, 3>> list;
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot read map list " + path);
    std::string cmd, line;
    while (std::getline(in, line)) {
        std::istringstream ws(line);
        std::array<std::string, 3> e;
        if (!(ws >> cmd >> e[0] >> e[1]) || lower(cmd) != "game.addlevel") continue;
        if (!(ws >> e[2])) e[2] = "bf1942";
        std::string m = lower(e[1]);
        if (m.rfind("gpm_", 0) == 0) m = m.substr(4);
        e[1] = m == "cq" ? "conquest" : m;
        list.push_back(e);
    }
    return list;
}

float bot_sight(const Con& con) {
    auto last = [&](const char* owner, const char* a, const char* b) {
        float v = 0;
        if (auto s = con.settings.find(owner); s != con.settings.end())
            for (const auto& [method, args] : s->second)
                if ((method == a || method == b) && !args.empty()) v = static_cast<float>(std::atof(args[0].c_str()));
        return v;
    };
    const float own = last("aisettings", "viewdistance", "setviewdistance");
    return own > 0 ? own : last("game", "viewdistance", "setviewdistance") / 2;
}

void GameOptions::skirmish(int team, int skill, int ratio, int lives, int bots_percent, int cpu_percent) {
    static const int own[] = {1, 3, 1, 1}, enemy[] = {1, 4, 2, 3}, cost[] = {1, 5, 10, 20};
    const auto level = [](int v) { return static_cast<size_t>(std::clamp(v, 1, 4) - 1); };
    ai_skill = 0.25f * static_cast<float>(level(skill) + 1);
    team_ratio[team == 1 ? 0 : 1] = static_cast<float>(own[level(ratio)]), team_ratio[team == 1 ? 1 : 0] = static_cast<float>(enemy[level(ratio)]);
    death_cost = cost[level(lives)];
    bot_share = static_cast<float>(std::clamp(bots_percent, 50, 400)) / 100;
    look_every = 6.0f / static_cast<float>(std::clamp(cpu_percent, 5, 100));
}

Game::Game(const Vfs& vfs_, Con& con_, const Heightmap& hm_, const TerrainInfo& info_, std::vector<DrawItem>& scene_,
           const std::vector<SpawnPoint>& spawns, const GameOptions& opt_, Camera cam_, bool objects)
    : phys(hm_, info_.world_size, info_.water_level), cam(cam_), vfs(vfs_), con(con_), hm(hm_), info(info_), scene(scene_), opt(opt_) {
    effects.water_level = info_.water_level;
    std::vector<std::pair<std::string, Mat4>> solid;  // the meshes static collision is built from, for a generated nav grid
    if (objects) {
        std::set<std::string> ladders;  // templates in collision group c_CGLadders
        if (auto ts = con.templates.find("objecttemplate"); ts != con.templates.end())
            for (auto& [name, o] : ts->second)
                for (auto& [k, a] : o.props)
                    if (k == "addtocollisiongroup" && !a.empty() && lower(a[0]) == "c_cgladders") ladders.insert(lower(o.name));
        size_t bodies = phys.add_scene(scene, vfs, ladders);
        std::vector<DrawItem> fixed;  // spawned objects that are not vehicles (silos, factories) collide like the level's
        for (const DrawItem& d : scene)
            if (d.spawned && d.spawn >= 0 && static_cast<size_t>(d.spawn) < spawns.size() && !def_for(spawns[static_cast<size_t>(d.spawn)].name))
                fixed.push_back(d), fixed.back().spawned = false;
        bodies += phys.add_scene(fixed, vfs, ladders);
        for (const auto* items : {&scene, &fixed})
            for (const DrawItem& d : *items)
                if (Physics::collides(d)) solid.push_back({d.mesh, d.world});
        std::printf("physics: %zu static bodies, %zu ladders\n", bodies, phys.ladders());
        if (!opt.client) covers_ = cover_objects(con, vfs, scene);
    }
    int drive_at = -1;  // the --drive vehicle
    bool drive_parked = false;  // --play with --drive: start in the nearest parked one
    const std::string& drive = opt.drive;
    const std::string& play = opt.play;
    float cx = cam.x, cz = cam.z, yaw = cam.yaw;

    // Vehicles: the --drive one in front of the camera and, when driving or playing, every parked vehicle that can move
    // (wheels, wings or floats) from the level's spawners. Their parts are appended to the scene and posed each frame.
    if (objects && (!drive.empty() || !play.empty() || opt.server)) {
        std::vector<char> movable(spawns.size());
        for (size_t i = 0; i < spawns.size(); ++i) movable[i] = def_for(spawns[i].name) != nullptr;
        scene.erase(std::remove_if(scene.begin(), scene.end(), [&](const DrawItem& d) { return d.spawn >= 0 && movable[static_cast<size_t>(d.spawn)]; }),
                    scene.end());
        for (size_t i = 0; i < spawns.size(); ++i)
            if (movable[i]) {
                add_vehicle(spawns[i].name, spawns[i].world, spawns[i].team);
                vehicles.back().respawn_min = spawns[i].min_delay, vehicles.back().respawn_max = spawns[i].max_delay;
                vehicles.back().lost = spawns[i].lost;
            }
        std::printf("vehicles: %zu of %zu spawners\n", vehicles.size(), spawns.size());
    }
    if (objects && !drive.empty()) {
        float sx = cx < 0 ? info.world_size * 0.15f : cx, sz = cx < 0 ? info.world_size * 0.15f : cz;
        sx += std::sin(yaw) * 10, sz += std::cos(yaw) * 10;
        float cell = info.world_size / static_cast<float>(hm.n);
        int r = std::clamp(static_cast<int>(sz / cell), 0, hm.n - 1), c = std::clamp(static_cast<int>(sx / cell), 0, hm.n - 1);
        // --play: a parked one of that kind, the nearest to the player (chosen once the player is placed); a new one at
        // the camera spot could land in a bunker (Battle_of_Britain's Spitfire). Else a new one in front of the camera.
        for (size_t i = 0; !play.empty() && i < vehicles.size(); ++i)
            if (lower(vehicles[i].name) == lower(drive)) drive_parked = true;
        size_t before = vehicles.size();
        if (!drive_parked) {
            add_vehicle(drive, translate(sx, std::max(hm.height(r, c), info.water_level) + 1, sz) * rotation_ypr(yaw * 57.29578f, 0, 0));
            if (vehicles.size() == before) throw std::runtime_error("--drive " + drive + ": not a vehicle that can move");
            drive_at = static_cast<int>(before);
        }
        if (play.empty()) cur = drive_at;
        if (drive_parked) drive_at = 0;  // placeholder, the nearest is picked below
        const VehicleDef& def = *def_for(drive);
        std::printf("drive %s: mass %.0f, %zu wheels, %zu wings, %zu floats, %zu hull points, %zu parts\n", drive.c_str(), def.mass,
                    def.wheels.size(), def.wings.size(), def.floats.size(), def.hull.size() / 3, vehicles[static_cast<size_t>(drive_at)].parts);
    }

    // Playable soldier (--play): a character capsule at the camera spot; its parts are appended like the vehicle's.
    // Teams (level Init.con): soldier template per team (game.setTeamSkin), kit per team and class (game.setKit).
    // --play 1 / 2 picks a team; --play <template> a soldier, team by its skin (else 2).
    sol_first = scene.size();
    for (auto& [m, a] : con.settings["game"]) {
        if (m == "setteamskin" && a.size() >= 2) team_skins[std::atoi(a[0].c_str())] = a[1];
        if (m == "setkit" && a.size() >= 3) kits[{std::atoi(a[0].c_str()), std::atoi(a[1].c_str())}] = a[2];
    }
    soldier_tmpl = play;
    if (play == "1" || play == "2") team = std::atoi(play.c_str()), soldier_tmpl = team_skins.count(team) ? team_skins[team] : "";
    else
        for (auto& [t, sk] : team_skins)
            if (lower(sk) == lower(play)) team = t;
    if (opt.server) team = 0, parachute_of(team_skins[1]);
    if (!play.empty() && soldier_tmpl.empty()) throw std::runtime_error("--play " + play + ": the level sets no soldier for that team");
    if (!primary(team, opt.kit).empty()) weapon_name = primary(team, opt.kit);
    if (objects && !play.empty()) {
        float sx = cx < 0 ? info.world_size * 0.15f : cx, sz = cx < 0 ? info.world_size * 0.15f : cz;
        float cell = info.world_size / static_cast<float>(hm.n);
        int r = std::clamp(static_cast<int>(sz / cell), 0, hm.n - 1), c = std::clamp(static_cast<int>(sx / cell), 0, hm.n - 1);
        player = phys.add_character(sx, std::max(hm.height(r, c), info.water_level - 1.4f) + 0.5f, sz);
        const auto body = [&](const std::string& tmpl) {
            Body b{tmpl, scene.size(), 0, 0, 0};
            for (DrawItem& item : build_object(con, vfs, tmpl, translate(0, -10000, 0), skipped, nullptr, hide_1p)) ++b.parts, scene.push_back(std::move(item));
            b.fp_first = scene.size();
            for (DrawItem& item : build_object(con, vfs, tmpl, translate(0, -10000, 0), skipped, nullptr, hide_3p)) ++b.fp_parts, scene.push_back(std::move(item));
            return b;
        };
        const Body own = body(soldier_tmpl);
        sol_first = own.first, sol_parts = own.parts, fp_first = own.fp_first, fp_parts = own.fp_parts;
        if (opt.client) {  // people change sides there
            bodies_[team] = own;
            if (team_skins.count(3 - team)) bodies_[3 - team] = body(team_skins[3 - team]);
        }
        first_person = !opt.shot && fp_parts > 0;  // live play starts in first person, as the original
        chute_first = scene.size();
        for (DrawItem& item : build_object(con, vfs, "Parachute", translate(0, -10000, 0), skipped)) ++chute_parts, scene.push_back(std::move(item));
        parachute_of(soldier_tmpl);
        std::printf("play %s (team %d, kit %s): %zu parts\n", soldier_tmpl.c_str(), team,
                    kits.count({team, opt.kit}) ? kits[{team, opt.kit}].c_str() : "-", sol_parts);
    }
    // Conquest (engine/conquest.*): flags change hands, tickets run down. Bots of both teams start on the spawn points
    // their team owns: a SpawnPoint's setGroup is a ControlPoint's spawnGroupId, owned by that flag's team (0: nobody).
    game = conquest_from(con, opt.max_players, opt.bot_share);
    opt.max_players = game.players;
    if (game.tickets_count())  // unverified: where in the scaling the original rounds
        for (size_t s : {1u, 2u}) game.start_tickets[s] = game.tickets[s] = std::max(1.0f, std::floor(game.tickets[s] * opt.ticket_ratio));
    game.score_limit = opt.score_limit, game.time_limit = opt.time_limit * 60;
    // Strategic AI: co-op's mode script runs the level's ai.con (as the original's single player); in conquest we
    // run it as well (ours: the original has no bots there), so bots of both modes follow the level's strategies.
    if (game.mode == 2 && !con.settings.count("aistrategicarea") && !con.resolve(con.level_dir + "/ai.con", "").empty())
        con.run(con.level_dir + "/ai.con", {"host"});
    if (const float s = bot_sight(con); s > 0) sight_ = s;
    if (game.mode == 2 || game.mode == 4) sai_on = sai.load(con) && (!sai.side[1].list.empty() || !sai.side[2].list.empty());
    if (sai_on) std::printf("strategic AI: %zu areas, %zu / %zu strategies\n", sai.areas.size(), sai.side[1].list.size(), sai.side[2].list.size());
    if (game.mode != 1) game.ctf.clear();
    for (const Objective& o : game.objectives) {  // objective mode: its targets
        if (o.kind != 0) continue;
        for (size_t i = 0; i < spawns.size(); ++i) {
            if (spawns[i].label != o.target) continue;
            Target tg;
            tg.name = o.target;
            if (const ConObject* tt = object_template(spawns[i].name))
                for (auto& [k, a] : tt->props) {
                    float x = a.empty() ? 0.0f : static_cast<float>(std::atof(a[0].c_str()));
                    if (k == "hitpoints") tg.hp = std::max(1.0f, x);
                    else if (k == "maxhitpoints") tg.max_hp = std::max(1.0f, x);
                    else if (k == "material") tg.material = static_cast<int>(x);
                }
            tg.max_hp = std::max(tg.max_hp, tg.hp);
            for (size_t s = 0; s < scene.size(); ++s) {
                if (scene[s].spawn != static_cast<int>(i)) continue;
                tg.intact.push_back(s);
                try {  // the mesh's box, in world coordinates
                    SmMesh m = sm_parse(vfs.read(scene[s].mesh));
                    for (int c = 0; c < 8; ++c) {
                        float q[3] = {m.bbox[c & 1 ? 3 : 0], m.bbox[c & 2 ? 4 : 1], m.bbox[c & 4 ? 5 : 2]};
                        const float* w = scene[s].world.m;
                        for (int k = 0; k < 3; ++k) {
                            float v = w[k] * q[0] + w[4 + k] * q[1] + w[8 + k] * q[2] + w[12 + k];
                            tg.lo[k] = std::min(tg.lo[k], v), tg.hi[k] = std::max(tg.hi[k], v);
                        }
                    }
                } catch (const std::exception&) {
                }
            }
            if (tg.intact.empty() || tg.lo[0] > tg.hi[0]) continue;
            for (DrawItem& item : build_object(con, vfs, spawns[i].name, spawns[i].world, skipped, nullptr, nullptr, true)) {
                tg.wreck.push_back({scene.size(), item.world});
                item.world = translate(0, -10000, 0);
                scene.push_back(std::move(item));
            }
            targets_.push_back(std::move(tg));
            break;
        }
    }
    for (int t = 1; t <= 2; ++t)
        for (const Objective& o : game.objectives)
            if (o.spawner == game.root[static_cast<size_t>(t)] && o.kind == 1) attacker_ = t;
    if (game.mode == 5) {
        std::printf("objectives: %zu, attacker team %d, targets:", game.objectives.size(), attacker_);
        for (const Target& tg : targets_)
            std::printf(" %s %.0f hp at %.0f %.0f %.0f (%.0f x %.0f x %.0f m)", tg.name.c_str(), tg.hp, tg.centre(0), tg.centre(1), tg.centre(2),
                        tg.hi[0] - tg.lo[0], tg.hi[1] - tg.lo[1], tg.hi[2] - tg.lo[2]);
        std::printf("\n");
    }
    for (size_t i = 0; i < scene.size(); ++i) {  // each team-flag variant belongs to the nearest control point
        if (!scene[i].team) continue;
        const float* w = scene[i].world.m;
        size_t best = game.flags.size();
        float bd = 400;  // within 20 m across
        for (size_t k = 0; k < game.flags.size(); ++k) {
            float dx = w[12] - game.flags[k].pos[0], dz = w[14] - game.flags[k].pos[2];
            if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, best = k;
        }
        flag_items_.push_back({i, best, scene[i].world});
    }
    for (const CtfFlag& f : game.ctf) {  // the flags' models, moved by pose()
        size_t first = scene.size();
        for (DrawItem& item : build_object(con, vfs, f.tmpl, Mat4::identity(), skipped)) scene.push_back(std::move(item));
        ctf_items_.push_back({first, scene.size() - first});
    }
    if (!info.material_map.empty() && info.material_size > 0 && vfs.has(Vfs::key(info.material_map) + ".raw")) {
        material_map = vfs.read(Vfs::key(info.material_map) + ".raw");
        if (material_map.size() != static_cast<size_t>(info.material_size) * static_cast<size_t>(info.material_size)) material_map.clear();
    }
    for (auto& [m, a] : con.settings["game"])
        if (m == "setactivecombatarea" && a.size() >= 4)
            for (int k = 0; k < 4; ++k) combat_area_[k] = static_cast<float>(std::atof(a[static_cast<size_t>(k)].c_str()));
    if (player >= 0 || opt.server) {
        // Infantry navigation: the level's <Map>/Pathfinding/*infantr*level0map.raw (the name varies by level).
        for (const std::string& p : vfs.paths(con.level_dir + "/pathfinding/")) {
            if (p.find("infantr") == std::string::npos || p.size() < 13 || p.compare(p.size() - 13, 13, "level0map.raw") != 0) continue;
            try {
                NavGrid g = nav_parse(vfs.read(p), info.world_size);
                nav = nav_coarse(g, std::max(1, static_cast<int>(2.0f / g.cell + 0.5f)));
                nav_fine = nav_coarse(g, 1);  // factor 1: the same cells, areas numbered
            } catch (const std::exception& e) {
                std::printf("navigation %s: %s\n", p.c_str(), e.what());
            }
            break;
        }
        // No infantry map (13 retail levels): build one from the terrain and the static collision meshes. --nav-check
        // builds it on levels that have one too and prints how far the two agree.
        if ((nav.n == 0 && !opt.client) || opt.nav_check) {
            auto t0 = std::chrono::steady_clock::now();
            std::map<std::string, CollisionMesh> meshes;
            std::vector<std::pair<const CollisionMesh*, const float*>> placed;
            for (const auto& [mesh, world] : solid) {
                auto it = meshes.find(mesh);
                if (it == meshes.end()) {
                    CollisionMesh c;
                    try {
                        SmMesh m = sm_parse(vfs.read(mesh));
                        if (!m.collision.empty()) c = std::move(m.collision.back());  // the block physics uses
                    } catch (const std::exception&) {
                    }
                    it = meshes.emplace(mesh, std::move(c)).first;
                }
                placed.push_back({&it->second, world.m});
            }
            const auto world = [&](NavGrid g) {
                for (size_t i = 0; i < g.blocked.size(); ++i)  // as the retail maps, which block all of it
                    if (outside((static_cast<float>(i % static_cast<size_t>(g.n)) + 0.5f) * g.cell, (static_cast<float>(i / static_cast<size_t>(g.n)) + 0.5f) * g.cell)) g.blocked[i] = 1;
                return g;
            };
            const NavGrid g = world(nav_build(hm, info.world_size, info.water_level, placed));
            const auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); };
            if (nav.n == 0 && g.n > 0) {
                nav = nav_coarse(g, 2);
                // Where it finds no way: over ground as steep as a soldier can climb, with some to spare
                nav_fine = nav_coarse(world(nav_build(hm, info.world_size, info.water_level, placed, 45)), 1);
                std::printf("navigation: generated %d x %d from the terrain and %zu meshes in %.0f ms\n", g.n, g.n, solid.size(), ms());
            } else if (g.n == nav_fine.n) {
                // Inside the world and not over 1.5 m under water, which the retail maps block and ours leaves open.
                size_t agree = 0, real = 0, ours = 0, both = 0, cells = 0, out = 0, out_blocked = 0;
                for (size_t i = 0; i < g.blocked.size(); ++i) {
                    bool a = g.blocked[i], b = nav_fine.blocked[i];
                    float x = (static_cast<float>(i % static_cast<size_t>(g.n)) + 0.5f) * g.cell, z = (static_cast<float>(i / static_cast<size_t>(g.n)) + 0.5f) * g.cell;
                    if (ground(x, z) < info.water_level - 1.5f) continue;
                    if (outside(x, z)) {
                        ++out, out_blocked += b;
                        continue;
                    }
                    ++cells, agree += a == b, real += b, ours += a, both += a && b;
                }
                std::printf("nav check: outside the world %.1f %% of %zu cells blocked\n", 100.0 * static_cast<double>(out_blocked) / static_cast<double>(std::max<size_t>(out, 1)), out);
                std::printf("nav check: %.1f %% of cells agree; blocked: map %.1f %%, generated %.1f %%, both %.1f %%; %.0f ms\n",
                            100.0 * static_cast<double>(agree) / static_cast<double>(cells), 100.0 * static_cast<double>(real) / static_cast<double>(cells),
                            100.0 * static_cast<double>(ours) / static_cast<double>(cells), 100.0 * static_cast<double>(both) / static_cast<double>(cells), ms());
            }
        }
        // Vehicle maps: Tank0level0map.raw; LandingCraft3level0map.raw, else Boat2level0map.raw (4 levels of 78).
        for (const char* kind : {"tank", "boat", "landingcraft"})
            for (const std::string& p : vfs.paths(con.level_dir + "/pathfinding/")) {
                std::string f = p.substr(p.rfind('/') + 1);
                if (f.rfind(kind, 0) != 0 || f.size() < 13 || f.compare(f.size() - 13, 13, "level0map.raw") != 0) continue;
                try {
                    NavGrid g = nav_parse(vfs.read(p), info.world_size);
                    // Tanks at 2 m: at 4 m the narrow ways between the flags of 10 levels closed (Omaha Beach's draw, Berlin, Wake)
                    const bool tank = std::string(kind) == "tank";
                    NavGrid& to = tank ? tank_nav : boat_nav;
                    to = nav_coarse(g, std::max(1, static_cast<int>((tank ? 2.0f : 4.0f) / g.cell + 0.5f)), false);
                    to.reach = static_cast<int>(32 / to.cell);
                } catch (const std::exception& e) {
                    std::printf("navigation %s: %s\n", p.c_str(), e.what());
                }
                break;
            }
        for (auto& inst : con.instances) {  // supply depots under placed objects (Ammobox -> AmmoboxSupplyDepot, one more for vehicles)
            if (inst.deleted) continue;
            float pos[3] = {}, rot[3] = {};
            for (auto& [k, a] : inst.props)
                if (k == "absoluteposition" && !a.empty()) parse_vec3(a[0], pos);
                else if (k == "rotation" && !a.empty()) parse_vec3(a[0], rot);
            find_depots(inst.name, translate(pos[0], pos[1], pos[2]) * rotation_ypr(rot[0], rot[1], rot[2]), -1, 0);
        }
        if (auto sm = con.settings.find("spawnpointmanager"); sm != con.settings.end()) {
            int g = -1;
            for (auto& [m, a] : sm->second)
                if (m == "group" && !a.empty()) g = std::atoi(a[0].c_str());
                else if (m == "groupteam" && !a.empty() && g >= 0) group_team_[g] = std::clamp(std::atoi(a[0].c_str()), 0, 2);
                else if ((m == "onlyforhuman" || m == "onlyforai") && !a.empty() && g >= 0 && std::atoi(a[0].c_str()))
                    group_only_[g] = m == "onlyforhuman" ? 1 : 2;
        }
        for (auto& inst : con.instances) {
            const ConObject* t = inst.deleted ? nullptr : object_template(inst.name);
            if (!t || lower(t->type) != "spawnpoint") continue;
            SpawnPt sp;
            for (auto& [k, a] : t->props)
                if (k == "setgroup" && !a.empty()) sp.group = std::atoi(a[0].c_str());
                else if (k == "setspawnasparatroper" && !a.empty()) sp.para = std::atoi(a[0].c_str()) != 0;
            float rot[3] = {};
            for (auto& [k, a] : inst.props)
                if (k == "absoluteposition" && !a.empty()) parse_vec3(a[0], sp.pos);
                else if (k == "rotation" && !a.empty()) parse_vec3(a[0], rot);
            sp.yaw = rot[0];
            spawn_points.push_back(sp);
        }
        for (const SpawnPoint& o : spawns)  // and inside spawned objects that are not vehicles (Battle of Britain's factory)
            if (!def_for(o.name)) {
                std::vector<NestedSpawn> found;
                nested_spawns(o.name, o.world, 0, found);
                for (auto& [m, group, para] : found) {
                    SpawnPt sp;
                    sp.group = group, sp.para = para, sp.pos[0] = m.m[12], sp.pos[1] = m.m[13], sp.pos[2] = m.m[14];
                    sp.yaw = std::atan2(m.m[8], m.m[10]) * 57.29578f;
                    spawn_points.push_back(sp);
                }
            }
        move_spawns();
        // Bots fill the server up to its player limit, the player included, each on the team that is short (the
        // server's gameStatusFirstPlaying). They start spread over their team's spawn points, one a point; the rest
        // come with the first spawn wave.
        int count[3] = {};
        if (team == 1 || team == 2) ++count[team];
        for (int n = opt.server ? 0 : 1; n < opt.max_players; ++n) ++count[team_to_add(count[1], count[2], opt.team_ratio[0], opt.team_ratio[1], rng() & 1)];
        std::vector<const SpawnPt*> places[3];
        for (const SpawnPt& sp : spawn_points)
            if (int tm = spawn_team(sp, 2)) places[tm].push_back(&sp);
        // Bot names: the name lists the level's singleplayer/bots.con runs (game/common/<nation>names.con:
        // game.addFirstNameOnTeam / addSecondNameOnTeam <team> <name>, 64 each).
        if (vfs.has(con.level_dir + "/singleplayer/bots.con")) {
            std::vector<uint8_t> bc = vfs.read(con.level_dir + "/singleplayer/bots.con");
            std::istringstream lines(std::string(bc.begin(), bc.end()));
            for (std::string l; std::getline(lines, l);) {
                std::istringstream w(l);
                std::string cmd, path;
                if (!(w >> cmd >> path) || lower(cmd) != "run" || lower(path).find("names") == std::string::npos) continue;
                std::string file = Vfs::key(path) + ".con";
                if (!vfs.has(file)) continue;
                std::vector<uint8_t> nb = vfs.read(file);
                std::istringstream nl(std::string(nb.begin(), nb.end()));
                for (std::string n; std::getline(nl, n);) {
                    std::istringstream nw(n);
                    std::string c, name;
                    int t = 0;
                    if (!(nw >> c >> t >> name)) continue;
                    if (lower(c) == "game.addfirstnameonteam") names_[t].first.push_back(name);
                    else if (lower(c) == "game.addsecondnameonteam") names_[t].second.push_back(name);
                }
            }
        }
        for (int tm = 1; tm <= 2; ++tm) {
            if (!team_skins.count(tm)) continue;
            const std::vector<const SpawnPt*>& at = places[tm];
            const size_t want = static_cast<size_t>(count[tm] - (tm == team && !opt.client));  // a client's player may leave its side to another
            for (size_t i = 0; i < want; ++i) {
                const SpawnPt* sp = !opt.bots ? nullptr : want <= at.size() ? at[i * at.size() / want] : i < at.size() ? at[i] : nullptr;
                Bot b;
                b.team = tm, b.tmpl = team_skins[tm], b.hp = hitpoints(b.tmpl), b.first = scene.size();
                b.name = bot_name(tm);
                b.kit = static_cast<int>(bots.size() % 5);  // the five classes in turn
                equip(b);
                if (sp) {
                    b.yaw = sp->yaw, b.life = 1, b.speed = std::uniform_real_distribution<float>(0.7f, 1)(rng);
                    std::copy(sp->pos, sp->pos + 3, b.pos);
                    b.ch = phys.add_character(sp->pos[0], sp->pos[1] + 0.1f, sp->pos[2]);
                    if (sp->para && chute_k > 0) phys.open_parachute(b.ch, chute_k);
                } else {
                    b.pos[1] = -10000, b.dead = true;
                    b.ch = phys.add_character(0, -10000, 0);
                    phys.kill_character(b.ch);
                }
                for (DrawItem& item : build_object(con, vfs, b.tmpl, Mat4::identity(), skipped, nullptr, hide_1p)) ++b.parts, scene.push_back(std::move(item));
                if (!opt.client) {
                    b.held_first = scene.size(), b.held_parts = add_weapon_items(b.weapon.name);
                    b.side_first = scene.size(), b.side_parts = add_weapon_items(b.sidearm.name);
                    b.wrench_first = scene.size(), b.wrench_parts = add_weapon_items(b.wrench.name);
                }
                bots.push_back(std::move(b));
            }
        }
        int n1 = static_cast<int>(std::count_if(bots.begin(), bots.end(), [](const Bot& b) { return b.team == 1; }));
        std::printf("conquest: %zu flags, %zu CTF bases, tickets %.0f / %.0f; bots: %d team 1, %zu team 2; %zu spawn points; navigation %d x %d; %zu supply depots\n",
                    game.flags.size(), game.ctf.size(), game.tickets[1], game.tickets[2], n1, bots.size() - static_cast<size_t>(n1), spawn_points.size(), nav.n, nav.n, depots.size());
        // Without --cam the player starts on a spawn point its team owns, as when respawning (it used to start in the
        // map's corner, which on Berlin is under water, out of the playing area).
        std::vector<const SpawnPt*> own;
        for (const SpawnPt& sp : spawn_points)
            if (spawn_team(sp, 1) == team) own.push_back(&sp);
        if (cx < 0 && player >= 0 && !own.empty()) {
            const SpawnPt* sp = own[std::uniform_int_distribution<size_t>(0, own.size() - 1)(rng)];
            appear(player, *sp);
            cam.yaw = sp->yaw * 3.14159265f / 180.0f, player_life_ = 1;
            std::printf("player starts on a team %d spawn point at %.0f %.0f %.0f\n", team, sp->pos[0], sp->pos[1], sp->pos[2]);
        }
    }
    // Combat: damage tables, the soldier's kit weapon.
    damage = damage_table(con.settings["materialmanager"]);
    map_drawn_ = vfs.has(con.level_dir + "/textures/ingamemap.dds");
    hand = weapon_def(con, weapon_name);
    for (const std::string& w : kit_weapons(team, opt.kit)) loadout.push_back({weapon_def(con, w), Ammo::full(weapon_def(con, w))});
    if (loadout.empty() && !hand.name.empty()) loadout.push_back({hand, Ammo::full(hand)});
    if (!loadout.empty()) hand = loadout[0].first;
    spawn.kit = opt.kit;
    const bool choose = opt.spawn_screen && player >= 0 && !opt.client && player_life_ && drive_at < 0;
    if (opt.client || choose)  // any kit's weapons may be wanted
        for (const auto& [side, name] : kits)
            for (const std::string& w : kit_weapons(side.first, side.second))
                for (auto* models : {&armory_, &own_armory_})
                    if ((models == &armory_ ? opt.client : opt.client || side.first == team) && !models->count(lower(w))) {
                        const size_t first = scene.size();
                        (*models)[lower(w)] = {first, add_weapon_items(w)};
                    }
    if (opt.client || choose) {
        // shortcut: the first time there is no wave to wait for (what the original does then is unread)
        player_dead = true, player_life_ = 0, respawn_at = 0;
        phys.character_position(player, player_died);
        phys.set_character_active(player, false);
    } else if (player >= 0)
        for (auto& [w, a] : loadout) loadout_items.push_back({scene.size(), add_weapon_items(w.name)});
    hand_ammo = Ammo::full(hand);
    player_hp = hitpoints(soldier_tmpl);
    if (cam.x < 0) cam.x = info.world_size * 0.15f, cam.y = 300, cam.z = info.world_size * 0.15f;  // default: corner, looking across
    if (drive_at >= 0 && player >= 0) {  // --drive with --play: the player starts in it
        if (drive_parked) {
            float p[3];
            phys.character_position(player, p);
            float best = 1e30f;
            for (size_t i = 0; i < vehicles.size(); ++i) {
                const Mat4& w = vehicles[i].start;
                float d = (w.m[12] - p[0]) * (w.m[12] - p[0]) + (w.m[14] - p[2]) * (w.m[14] - p[2]);
                if (lower(vehicles[i].name) == lower(drive) && d < best) best = d, drive_at = static_cast<int>(i);
            }
        }
        Mat4 t = phys.transform(vehicles[static_cast<size_t>(drive_at)].id);
        phys.place_character(player, t.m[12], t.m[13] + 3, t.m[14]);
        get_in_out();
    }
}

void Game::print_weapon() const {
    if (player >= 0)
        std::printf("weapon %s: %.0f m/s every %.2f s, material %d; damage table: %zu materials, %zu modifiers\n", hand.name.c_str(),
                    hand.velocity, hand.interval, hand.material, damage.materials.size(), damage.mods.size());
    if (player >= 0 && !loadout.empty()) {
        std::printf("kit:");
        for (size_t i = 0; i < loadout.size(); ++i) {
            const WeaponDef& w = loadout[i].first;
            std::printf(" %d %s (%d x %d%s)", w.item, w.name.c_str(), w.mag_size, w.mags, w.radius > 0 ? ", explodes" : "");
        }
        std::printf("\n");
    }
}

const VehicleDef* Game::def_for(const std::string& name) {
    auto it = defs.find(lower(name));
    if (it == defs.end()) {
        std::unique_ptr<VehicleDef> d;
        try {
            VehicleDef v = vehicle_def(con, vfs, name);
            bool armed = std::any_of(v.seats.begin(), v.seats.end(), [](const SeatDef& s) { return !s.weapon.name.empty(); });
            v.fixed = v.wheels.empty() && v.wings.empty() && v.floats.empty() && armed;
            if (!v.wheels.empty() || !v.wings.empty() || !v.floats.empty() || v.fixed) d = std::make_unique<VehicleDef>(std::move(v));
        } catch (const std::exception&) {
        }
        it = defs.emplace(lower(name), std::move(d)).first;
    }
    return it->second.get();
}

// Spawn points and building interiors can lie in cells the infantry map marks blocked. Planning from the nearest
// free cell would walk the bot into a wall, so it first heads for the nearest free cell it can see (within 15 m).
int Game::ask_route(int ch, const float pos[3], float gx, float gz) {
    int ix = static_cast<int>(pos[0] / nav.cell), iz = static_cast<int>(pos[2] / nav.cell);
    const auto leads = [&](float x, float z) {  // a way from there, on either map
        for (const NavGrid* g : {&nav, &nav_fine})
            if (nav_leads(*g, x, z, gx, gz)) return true;
        return false;
    };
    if (!nav.at(ix, iz)) return ways_.ask({&nav, &nav_fine}, pos[0], pos[2], gx, gz);
    const float eye[3] = {pos[0], pos[1] + 1.2f, pos[2]};
    int reach = static_cast<int>(15.0f / nav.cell);
    for (int r = 1; r <= reach; ++r) {
        std::vector<std::pair<int, std::pair<int, int>>> ring;  // squared distance, cell
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx)
                if (std::max(std::abs(dx), std::abs(dz)) == r && !nav.at(ix + dx, iz + dz)) ring.push_back({dx * dx + dz * dz, {ix + dx, iz + dz}});
        std::sort(ring.begin(), ring.end());
        for (const auto& [d2, c] : ring) {
            float x = (static_cast<float>(c.first) + 0.5f) * nav.cell, z = (static_cast<float>(c.second) + 0.5f) * nav.cell;
            const float to[3] = {x, std::max(ground(x, z), pos[1]) + 1.2f, z};
            if (phys.line_of_sight(eye, to, ch, -1, -1) && leads(x, z)) return ways_.ask({&nav, &nav_fine}, x, z, gx, gz, {x, z});
        }
    }
    if (leads(pos[0], pos[2]) || ground(pos[0], pos[2]) >= info.water_level) return ways_.ask({&nav, &nav_fine}, pos[0], pos[2], gx, gz);
    // Over water (on a ship's deck, which the map does not cover, or swimming): swim for the nearest cell, within
    // 300 m, of the goal's connected area (on the 2 m grid, else the 1 m map), and on from there.
    for (const NavGrid* g : {&nav, &nav_fine}) {
        int goal = nav_area(*g, gx, gz), cx = static_cast<int>(pos[0] / g->cell), cz = static_cast<int>(pos[2] / g->cell);
        for (int r = 1; goal >= 0 && r <= static_cast<int>(300.0f / g->cell); ++r)
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; dx += (std::abs(dz) == r ? 1 : 2 * r)) {
                    int x = cx + dx, z = cz + dz;
                    if (g->at(x, z) || g->area[static_cast<size_t>(z) * static_cast<size_t>(g->n) + static_cast<size_t>(x)] != goal) continue;
                    float wx = (static_cast<float>(x) + 0.5f) * g->cell, wz = (static_cast<float>(z) + 0.5f) * g->cell;
                    return ways_.ask({g}, wx, wz, gx, gz, {wx, wz});
                }
    }
    return ways_.ask({}, 0, 0, 0, 0);  // none
}

// Terrain material under (x, z) from the level's material map (row = z, verified with spawn points); 0 if none.
int Game::ground_material(float x, float z) const {
    int n = info.material_size;
    if (material_map.empty() || n <= 0) return 0;
    float cell = info.world_size / static_cast<float>(n);
    int c = std::clamp(static_cast<int>(x / cell), 0, n - 1), r = std::clamp(static_cast<int>(z / cell), 0, n - 1);
    return material_map[static_cast<size_t>(r) * static_cast<size_t>(n) + static_cast<size_t>(c)];
}

void Game::tracers(std::vector<float>& out) {
    out.clear();
    if (tracers_.empty()) return;
    std::vector<int> ids;
    std::vector<float> pv;
    phys.projectile_ids(ids);
    phys.projectiles(pv);
    std::set<int> live;
    for (size_t i = 0; i < ids.size() && 6 * i + 5 < pv.size(); ++i)
        if (tracers_.count(ids[i])) live.insert(ids[i]), out.insert(out.end(), &pv[6 * i], &pv[6 * i] + 6);
    tracers_ = std::move(live);  // forget rounds that ended
}

std::string Game::bot_name(int tm) {
    auto it = names_.find(tm);
    if (it == names_.end() || it->second.first.empty() || it->second.second.empty()) return "Bot " + std::to_string(bots.size() + 1);
    const auto& [first, second] = it->second;
    return first[rng() % first.size()] + " " + second[rng() % second.size()];
}

std::string Game::display(const std::string& tmpl) const {
    auto ts = con.templates.find("objecttemplate");
    if (ts == con.templates.end()) return tmpl;
    auto t = ts->second.find(lower(tmpl));
    return t == ts->second.end() ? tmpl : t->second.name;
}

// The original's messages (GameServer::handleScore; spaces and brackets from BF1942.exe): "Killer [weapon] Victim" in
// the killer's team colour after its national flag (maintainer captures), the weapon's or vehicle's template name by
// the lexicon; "Killer killed a teammate", then the victim's own line; "Victim is no more".
void Game::kill_line(const Killer* k, const std::string& victim, int side) {
    if (k && k->team == side && !k->name.empty() && k->name != victim) note(k->name + " " + word("TEAM_KILL")), k = nullptr;
    if (!k || k->name.empty() || k->name == victim) return note(victim + " " + word("DEATH"));
    std::string flag = team_skins.count(k->team) ? minimap_icon(team_skins.at(k->team), nullptr) : "";
    std::printf("kill: %s [%s] %s\n", k->name.c_str(), k->weapon.c_str(), victim.c_str());
    note(k->name + " [" + word(k->weapon.empty() ? "DEFAULT_KILL_TEXT" : k->weapon) + "] " + victim, flag, k->team);
}

// GamePlay::controlPointChange: "[Name] Axis captured the control point" in that team's colour, nothing for a flag
// that became nobody's; GamePlay.ssc patches 0 GainControlPoint and 1 LoseControlPoint for the player's side.
void Game::flag_line(const ConquestFlag& f, int was) {
    if (f.team) note("[" + word(f.name) + "] " + word(f.team == 1 ? "AXIS_CAPTURED" : "ALLIES_CAPTURED"), "", f.team);
    if (player < 0) return;
    if (f.team == team) announce(0);
    else if (was == team) announce(1);
}

static Mat4 facing(const float v[3]) {  // z along v
    return rotation_ypr(std::atan2(v[0], v[2]) * 57.29578f, -std::atan2(v[1], std::hypot(v[0], v[2])) * 57.29578f, 0);
}

int Game::fire(const WeaponDef& w, const float pos[3], const float vel_in[3], int ignore_vehicle, int ignore_character, int tag, int from_seat) {
    float vel[3] = {vel_in[0], vel_in[1], vel_in[2]}, carried[3] = {};
    if (ignore_vehicle >= 0 && w.root_speed) phys.velocity(ignore_vehicle, carried);
    for (int i = 0; i < 3; ++i) vel[i] += carried[i];
    vel[1] += shot_lift(w, ignore_vehicle >= 0);
    const float ttl = w.ttl_to > w.ttl ? std::uniform_real_distribution<float>(w.ttl, w.ttl_to)(rng) : w.ttl;
    int id = phys.fire(pos, vel, w.material, w.material2, ttl, ignore_vehicle, ignore_character, tag, w.radius, w.bounce, w.gravity);
    // shortcut: every hand weapon is worth 5 (the data: 4 or 5, pistols 2), a vehicle's 10 (8 to 16)
    for (Bot& b : bots)
        if (!b.dead && !b.human && b.veh < 0 && b.team != tag && std::hypot(pos[0] - b.pos[0], pos[1] - b.pos[1], pos[2] - b.pos[2]) < 50) b.under.shot(now, ignore_vehicle >= 0 ? 10.0f : 5.0f);
    if (w.near > 0 && !w.bounce) phys.fuse(id, w.near, w.primer);  // mines: placed_charges()
    if (w.networked && id >= 0) {
        Throw& th = thrown_[id];
        th.tmpl = w.projectile, th.team = tag, th.mesh = w.mesh, th.own = ignore_character >= 0 && ignore_character == player, th.flat = w.ttl > 60;
        th.at = translate(pos[0], pos[1], pos[2]);
    }
    // What bursts is seen flying. shortcut: bullets have a mesh too (bullet_m1), too small and fast to see; not drawn
    if (!opt.server && !w.networked && !w.mesh.empty() && w.radius > 0 && id >= 0) {
        const Mat4 at = translate(pos[0], pos[1], pos[2]) * facing(vel);
        shells_[id] = {w.mesh, at, w.trail.empty() ? -1 : effects.spawn(w.trail, at, vel)};
    }
    if (w.tracer_every > 0 && ++tracer_rounds_[w.name] % w.tracer_every == 0) tracers_.insert(id);
    {  // who fired it, for the kill message: a soldier by its character, a vehicle's weapon by the seat holding it
        Killer k;
        k.team = tag, k.weapon = display(w.name);
        std::copy(pos, pos + 3, k.from), k.min_damage = w.min_damage, k.lose_from = w.lose_from, k.lose_to = w.lose_to, k.y_mod = w.y_mod, k.force = w.force;
        if (ignore_character >= 0 && ignore_character == player) k.name = opt.player_name;
        for (const Bot& b : bots)
            if (ignore_character >= 0 && b.ch == ignore_character) k.name = b.name, k.who = static_cast<int>(&b - bots.data());
        for (const Veh& v : vehicles)
            if (ignore_vehicle >= 0 && v.id == ignore_vehicle) {
                k.weapon = display(v.name);
                if (const size_t s = static_cast<size_t>(from_seat); s < v.seats.size())
                    if (const Seat& st = v.seats[s]; st.who != -2)
                        k.name = st.who == -1 ? opt.player_name : bots[static_cast<size_t>(st.who)].name, k.who = st.who;
            }
        // shortcut: entries are never removed per shot (splash hits several targets); cleared in bulk, so a shot
        // still flying at that moment kills without a name. Erase on the shot's end if that shows.
        if (killers_.size() > 4096) killers_.clear();
        killers_[id] = k;
    }
    if (!w.end_effect.empty()) {
        if (end_effects.size() > 4096) end_effects.clear();  // shots that ended without a hit leave entries behind
        end_effects[id] = w.end_effect;
    }
    if (!w.projectile.empty()) {
        auto h = has_script_.find(w.projectile);
        if (h == has_script_.end()) {
            auto& ts = con.templates["objecttemplate"];
            auto t = ts.find(w.projectile);
            bool own = t != ts.end() && std::any_of(t->second.props.begin(), t->second.props.end(),
                                                    [](const auto& p) { return p.first == "loadsoundscript"; });
            h = has_script_.emplace(w.projectile, own).first;
        }
        if (flying_.size() > 4096) flying_.clear();  // loop_sounds prunes it; runs without audio never call it
        if (h->second) flying_[id] = w.projectile;
    }
    return id;
}

// Footsteps of every soldier on foot (SoldierSound.inc frequencies: run 0.36 s, walk 0.66, crouch 0.5, crawl 0.6),
// on the ground patch of the terrain material under it; also its jumps, landings (above 3 m/s, threshold guessed) and
// posture changes. shortcut: materials grouped by name (grass, gravel, rock and paved roads as concrete, the rest
// sand); static objects underfoot count as the ground under them.
void Game::footsteps(float t, float dt) {
    for (auto& [ch, s] : strides_) s.active = false;
    static const int ground_patch[16] = {0, 0, 4, 4, 0, 0, 0, 0, 5, 0, 0, 0, 3, 0, 5, 3};  // terrain materials 0-15
    auto step = [&](int ch, const float* pos, int posture, const std::string& tmpl, int source) {
        if (ch < 0 || tmpl.empty()) return;
        Stride& s = strides_[ch];
        auto play = [&](const char* script, int patch) { sounds.push_back({tmpl, {pos[0], pos[1], pos[2]}, source, false, false, script, patch}); };
        int m = ground_material(pos[0], pos[2]), ground = m >= 0 && m < 16 ? ground_patch[m] : 3;
        float dx = pos[0] - s.pos[0], dy = pos[1] - s.pos[1], dz = pos[2] - s.pos[2];
        float v = dt > 0 ? std::sqrt(dx * dx + dz * dz) / dt : 0.0f, vy = dt > 0 ? dy / dt : 0.0f;
        s.active = true, s.tmpl = tmpl;
        bool seen = s.posture >= 0, teleport = dt > 0 && std::sqrt(dx * dx + dy * dy + dz * dz) / dt > 30;
        std::copy(pos, pos + 3, s.pos);
        // Posture changes: SoldierToCrouch / FromCrouch / ToCrawl / StandUp (patch 0; their layers chain by time).
        if (seen && posture != s.posture && !teleport)
            play(posture == 2 ? "soldiertocrawl.ssc" : s.posture == 2 ? "soldierstandup.ssc" : posture == 1 ? "soldiertocrouch.ssc" : "soldierfromcrouch.ssc", 0);
        s.posture = posture;
        unsigned jumps, landings;
        phys.character_steps(ch, jumps, landings);
        if (seen && !teleport && jumps != s.jumps) play("soldierjump.ssc", 0), s.jumped = t;
        if (seen && !teleport && landings != s.landings && t - s.landed >= 1) play("soldierjumpland.ssc", ground), s.landed = t;  // 1 s cooldown (Mac client SoldierSound)
        s.jumps = jumps, s.landings = landings;
        bool chute = phys.parachute_open(ch);
        if (chute && !s.chute) play("soldieropenparachute.ssc", 0);
        s.chute = chute;
        // Stopping: the original's animation states trigger SoldierStop entering Lb_Stand and SoldierSwimStand entering
        // Lb_Floating (animations/AnimationStates*.con setSoundTrigger); here when a soldier that moved stands still.
        // A frame drawn between two 60 Hz physics steps moves nobody: above 60 fps "stopped" fired every few frames
        // (the stop sound as a machine gun), so it takes 0.15 s below 0.5 m/s.
        s.still = v >= 0.5f && v <= 15 ? 0.0f : s.still + dt;
        bool moving = s.still == 0 || (s.moving && s.still < 0.15f && v <= 15), stopped = s.moving && !moving && !teleport;
        s.moving = moving;
        // Swimming: SoldierToSwim's splash going in (coming out is SoldierFromSwim, which the archives lack), a
        // SoldierSwim stroke every setSwimFrequency (1 s) while moving.
        bool swim = phys.character_swimming(ch);
        if (phys.character_on_ground(ch) || chute || swim) s.falling = false;
        else if (vy < -8 && !teleport && pos[1] > this->ground(pos[0], pos[2]) + 10) s.falling = true;  // BFSoldier::handleUpdate
        if (seen && !teleport && swim && !s.swim) play("soldiertoswim.ssc", 0);
        s.swim = swim;
        if (swim) {
            if (moving && t >= s.next) s.next = t + 1, play("soldierswim.ssc", 0);
            if (stopped) play("soldierswimstand.ssc", 0);
            return;
        }
        if (phys.character_climbing(ch)) {  // SoldierClimbLadder every setLadderFrequency (0.46 s)
            if (t >= s.next) s.next = t + 0.46f, play("soldierclimbladder.ssc", 0);
            return;
        }
        if (!phys.character_on_ground(ch)) return;
        if (stopped && posture == 0) play("soldierstop.ssc", ground);  // crouched and prone stops have no trigger
        if (!moving) return;  // standing, or a teleport (respawn)
        if (t < s.next) return;
        const char* script = posture == 2 ? "soldiercrawlmove.ssc" : posture == 1 ? "soldiercrouchmove.ssc" : v > 4 ? "soldierrun.ssc" : "soldierwalk.ssc";
        s.next = t + (posture == 2 ? 0.6f : posture == 1 ? 0.5f : v > 4 ? 0.36f : 0.66f);
        play(script, ground);
    };
    if (player >= 0 && cur < 0 && !player_dead) {
        float p[3];
        phys.character_position(player, p);
        step(player, p, posture, soldier_tmpl, -1);
    }
    for (size_t i = 0; i < bots.size(); ++i) {
        const Bot& b = bots[i];
        if (!b.dead && b.veh < 0) step(b.ch, b.pos, b.posture, b.tmpl, static_cast<int>(i));
    }
}

void Game::landing_gear(float dt) {
    for (Veh& v : vehicles) {
        if (!v.plane || v.wrecked) continue;
        auto g = gears_.find(v.name);
        if (g == gears_.end()) {
            Gear gear;
            auto& ts = con.templates["objecttemplate"];
            std::function<bool(const std::string&, int)> find = [&](const std::string& n, int depth) {
                auto it = ts.find(lower(n));
                if (it == ts.end() || depth > 12) return false;
                if (lower(it->second.type) == "landinggear") {
                    float up[3] = {}, down[3] = {}, speed[3] = {};
                    for (auto& [k, a] : it->second.props) {
                        float x = a.empty() ? 0.0f : static_cast<float>(std::atof(a[0].c_str()));
                        if (k == "setgeardownheight") gear.down_height = x;
                        else if (k == "setgearupheight") gear.up_height = x;
                        else if (k == "setgeardownengineinput") gear.down_input = x;
                        else if (k == "setgearupengineinput") gear.up_input = x;
                        else if (k == "setmaxrotation" && !a.empty()) parse_vec3(a[0], up);
                        else if (k == "setminrotation" && !a.empty()) parse_vec3(a[0], down);
                        else if (k == "setmaxspeed" && !a.empty()) parse_vec3(a[0], speed);
                    }
                    float travel = 0;
                    for (int i = 0; i < 3; ++i)
                        if (speed[i] != 0) travel = std::max(travel, (std::fabs(up[i]) + std::fabs(down[i])) / std::fabs(speed[i]));
                    if (travel > 0) gear.travel = travel;
                    return gear.has = true;
                }
                for (auto& [k, a] : it->second.props)
                    if (k == "addtemplate" && !a.empty() && find(a[0], depth + 1)) return true;
                return false;
            };
            find(v.name, 0);
            g = gears_.emplace(v.name, gear).first;
        }
        const Gear& gear = g->second;
        if (!gear.has) continue;
        v.gear_moving = std::max(0.0f, v.gear_moving - dt);
        if (v.gear_moving > 0) continue;
        Mat4 m = phys.transform(v.id);
        float alt = m.m[13] - std::max(ground(m.m[12], m.m[14]), info.water_level);
        // Mac client LandingGear::handleUpdate: down below the down height at low input, up above the up height at
        // high input (checked last, so it wins); input is the engine's rpm, its state.
        float steer;
        const float rpm = phys.engine(v.id, steer).state;
        bool down = v.gear_down;
        if (alt < gear.down_height && rpm <= gear.down_input) down = true;
        if (alt > gear.up_height && rpm >= gear.up_input) down = false;
        if (down == v.gear_down) continue;
        v.gear_down = down, v.gear_moving = gear.travel;
        phys.set_gear(v.id, !down);
    }
}

// Terrain height under (x, z), bilinear between samples.
float Game::ground(float x, float z) const { return terrain_height(hm, info.world_size, x, z); }

void Game::add_vehicle(const std::string& name, Mat4 world, int team_on) {
    const VehicleDef* def = def_for(name);
    if (!def) return;
    // Some retail spawns sit a little under our terrain (M3A1, T95, Sexton fell through it): lift the vehicle until no
    // hull point or wheel bottom is below the ground under it. Vehicles on bridges and decks are above it already.
    // Stationary guns stay as placed, sunk in, as the Berlin recording has them.
    float lift = 0;
    auto check = [&](float x, float y, float z) {
        float wx = world.m[0] * x + world.m[4] * y + world.m[8] * z + world.m[12], wy = world.m[1] * x + world.m[5] * y + world.m[9] * z + world.m[13],
              wz = world.m[2] * x + world.m[6] * y + world.m[10] * z + world.m[14];
        lift = std::max(lift, ground(wx, wz) - wy);
    };
    for (size_t i = 0; i + 2 < def->hull.size(); i += 3) check(def->hull[i], def->hull[i + 1], def->hull[i + 2]);
    for (auto& w : def->wheels)
        if (w.strength > 0) check(w.pos[0], w.pos[1] - w.radius, w.pos[2]);
    if (lift > 0 && !def->fixed) world = translate(0, lift + 0.05f, 0) * world;
    Veh v;
    v.id = phys.add_vehicle(*def, world), v.name = name, v.plane = def->plane, v.ship = def->ship, v.fixed = def->fixed, v.first = scene.size(), v.start = world;
    for (size_t i = 2; i < def->hull.size(); i += 3) v.len = std::max(v.len, std::fabs(def->hull[i]));
    for (DrawItem& item : build_object(con, vfs, name, Mat4::identity(), skipped)) ++v.parts, item.root = static_cast<int>(v.first), scene.push_back(std::move(item));
    v.wreck_first = scene.size();
    for (DrawItem& item : build_object(con, vfs, name, Mat4::identity(), skipped, nullptr, nullptr, true))
        ++v.wreck_parts, item.root = static_cast<int>(v.wreck_first), scene.push_back(std::move(item));
    v.hp = def->hitpoints, v.material = def->material;
    v.loss.critical = template_number(name, "criticaldamage", v.loss.critical), v.loss.burning = template_number(name, "hplostwhilecriticaldamage", v.loss.burning);
    v.loss.upside_down = template_number(name, "hplostwhileupsidedown", v.loss.upside_down);
    v.loss.from_water = template_number(name, "damagefromwater", 0) > 0, v.loss.water = template_number(name, "hplostwhiledamagefromwater", v.loss.water);
    if (const ConObject* t = object_template(name))
        for (auto& [k, a] : t->props)
            if (k == "addarmoreffect" && a.size() >= 3) {
                Veh::ArmorFx fx;
                fx.below = static_cast<float>(std::atof(a[0].c_str())), fx.effect = a[1];
                parse_vec3(a[2], fx.pos);
                if (std::isfinite(fx.below) && fx.below >= 0) v.armor_fx.push_back(fx);  // -1: in water (not drawn)
            }
    {  // effects on parts: each addTemplate placed by the setPosition / setRotation after it; none under weapons
        std::function<void(const std::string&, const Mat4&, int)> walk = [&](const std::string& n, const Mat4& at, int depth) {
            const ConObject* t = object_template(n);
            if (!t || depth > 12) return;
            std::string type = lower(t->type);
            if (type == "effectbundle") return void(v.part_fx.push_back({lower(n), at, -1}));
            if (type == "firearms" || type == "handfirearms") return;
            std::vector<std::pair<std::string, std::array<float, 6>>> kids;
            for (auto& [k, a] : t->props) {
                if (a.empty()) continue;
                if (k == "addtemplate") kids.push_back({a[0], {}});
                else if (k == "setposition" && !kids.empty()) parse_vec3(a[0], kids.back().second.data());
                else if (k == "setrotation" && !kids.empty()) parse_vec3(a[0], kids.back().second.data() + 3);
            }
            for (auto& [kn, pr] : kids) walk(kn, at * translate(pr[0], pr[1], pr[2]) * rotation_ypr(pr[3], pr[4], pr[5]), depth + 1);
        };
        walk(name, Mat4::identity(), 0);
    }
    for (const SeatDef& sd : def->seats) {
        Seat st;
        st.weapon = sd.weapon, st.pco = sd.name;
        for (const SeatDef::Gun& g : sd.guns) st.guns.push_back({g, Mat4::identity(), false, 0});
        std::copy(sd.exit, sd.exit + 3, st.exit), std::copy(sd.pos, sd.pos + 3, st.pos);
        st.at = sd.at, st.show = sd.show;
        // Seat poses (animationStatesVehicle.con): a seat's own states, else sitting / standing by its flags.
        st.lower = !sd.lower.empty() ? sd.lower : sd.show == 3 ? "lb_standinvehicle" : "lb_sitinvehicle";
        st.upper = !sd.upper.empty() ? sd.upper : "ub_sitinvehicle";
        st.ammo = Ammo::full(sd.weapon);
        st.alt = sd.alt, st.alt_ammo = Ammo::full(sd.alt);
        v.seats.push_back(st);
    }
    if (v.seats.empty()) v.seats.push_back(Seat{}), v.seats[0].weapon = def->weapon, v.seats[0].guns.push_back({{def->weapon, 0, false}, Mat4::identity(), false, 0}), v.seats[0].ammo = Ammo::full(def->weapon), std::copy(def->exit, def->exit + 3, v.seats[0].exit);
    // Ships carry spawn points (FletcherSoldierSpawn): owned by the spawner's team when it has teamOnVehicle 1.
    if (team_on > 0) {
        std::vector<NestedSpawn> found;
        nested_spawns(name, Mat4::identity(), 0, found);
        for (auto& [at, group, para] : found) {
            SpawnPt sp;
            sp.veh = static_cast<int>(vehicles.size()), sp.team = team_on, sp.group = group, sp.para = para;
            sp.local[0] = at.m[12], sp.local[1] = at.m[13], sp.local[2] = at.m[14];
            spawn_points.push_back(sp);
        }
    }
    vehicles.push_back(v);
    find_depots(name, Mat4::identity(), static_cast<int>(vehicles.size()) - 1, 0);
}

// The SpawnPoint templates under template `n` (addTemplate children, setPosition / setRotation), each with its
// transform from `at` and its setGroup.
void Game::nested_spawns(const std::string& n, Mat4 at, int depth, std::vector<NestedSpawn>& out) const {
    const ConObject* t = object_template(n);
    if (!t || depth > 12) return;
    if (lower(t->type) == "spawnpoint") {
        NestedSpawn s{at, -1, false};
        for (auto& [k, a] : t->props)
            if (k == "setgroup" && !a.empty()) s.group = std::atoi(a[0].c_str());
            else if (k == "setspawnasparatroper" && !a.empty()) s.para = std::atoi(a[0].c_str()) != 0;
        out.push_back(s);
        return;
    }
    std::string child;
    float pos[3] = {}, rot[3] = {};
    auto flush = [&] {
        if (!child.empty()) nested_spawns(child, at * translate(pos[0], pos[1], pos[2]) * rotation_ypr(rot[0], rot[1], rot[2]), depth + 1, out);
        child.clear(), pos[0] = pos[1] = pos[2] = rot[0] = rot[1] = rot[2] = 0;
    };
    for (auto& [k, a] : t->props) {
        if (a.empty()) continue;
        if (k == "addtemplate") flush(), child = a[0];
        else if (k == "setposition" && !child.empty()) parse_vec3(a[0], pos);
        else if (k == "setrotation" && !child.empty()) parse_vec3(a[0], rot);
    }
    flush();
}

float Game::target_distance(const Target& tg, const float p[3]) const {
    float d2 = 0;
    for (int k = 0; k < 3; ++k) {
        float e = std::max({tg.lo[k] - p[k], 0.0f, p[k] - tg.hi[k]});
        d2 += e * e;
    }
    return std::sqrt(d2);
}

// shortcut: the wreck replaces the object at once; its collision stays (static bodies are not removed) and its
// armour effect (addArmorEffect, smoke) is not shown.
void Game::hurt_target(Target& tg, float dmg) {
    if (opt.client || tg.down || !(dmg > 0)) return;
    tg.hp -= dmg;
    if (tg.hp > 0) return;
    tg.down = true;
    for (size_t s : tg.intact) scene[s].world = translate(0, -10000, 0);
    for (auto& [s, w] : tg.wreck) scene[s].world = w;
    note(tg.name + " destroyed");
    std::printf("%s destroyed\n", tg.name.c_str());
}

const ConObject* Game::object_template(const std::string& n) const {
    auto& ot = con.templates["objecttemplate"];
    auto it = ot.find(lower(n));
    return it == ot.end() ? nullptr : &it->second;
}

// A number a template sets, or `none`
float Game::template_number(const std::string& n, const char* key, float none) const {
    if (const ConObject* o = object_template(n))
        for (auto& [k, a] : o->props)
            if (k == key && !a.empty())
                if (const float x = static_cast<float>(std::atof(a[0].c_str())); std::isfinite(x) && x >= 0) none = x;
    return none;
}

float Game::full_hp(const Veh& v) const { return std::max(1.0f, template_number(v.name, "maxhitpoints", hitpoints(v.name))); }

float Game::hitpoints(const std::string& n) const {
    const ConObject* t = object_template(n);
    float hp = 30;
    if (t)
        for (auto& [k, a] : t->props)
            if (k == "hitpoints" && !a.empty()) hp = static_cast<float>(std::atof(a[0].c_str()));
    return std::isfinite(hp) && hp > 0 ? hp : 30.0f;
}

size_t Game::add_weapon_items(const std::string& weapon) {
    if (weapon.empty()) return 0;
    size_t n = 0;
    for (DrawItem& item : build_object(con, vfs, weapon, translate(0, -10000, 0), skipped))
        if (!item.bone.empty()) ++n, scene.push_back(std::move(item));  // parts on a bone only: the held model
    return n;
}

std::vector<std::string> Game::kit_weapons(int tm, int kt) const {
    std::vector<std::string> w;
    auto k = kits.find({tm, kt});
    if (const ConObject* t = k != kits.end() ? object_template(k->second) : nullptr)
        for (auto& [m, a] : t->props)
            if (m == "addtemplate" && !a.empty() && !weapon_def(con, a[0]).name.empty()) w.push_back(a[0]);
    return w;
}

void Game::parachute_of(const std::string& tmpl) {
    const ConObject* st = object_template(tmpl);
    if (!st) return;
    float drag = 0, mass = 100;
    for (auto& [k, a] : st->props)
        if (k == "setparachutedrag" && !a.empty()) drag = static_cast<float>(std::atof(a[0].c_str()));
        else if (k == "mass" && !a.empty()) mass = std::max(1.0f, static_cast<float>(std::atof(a[0].c_str())));
        else if (k == "center1phands" && !a.empty()) parse_vec3(a[0], hands);
        else if (k == "set1pfov" && !a.empty()) if (const float v = static_cast<float>(std::atof(a[0].c_str())); v > 0 && v < 3) hands_fov = v;
    chute_k = std::isfinite(drag) ? std::max(0.0f, drag) / mass : 0.0f;
}

std::string Game::primary(int tm, int kt) const {  // the kit's first weapon with a projectile
    for (const std::string& w : kit_weapons(tm, kt))
        if (const WeaponDef d = weapon_def(con, w); !d.heals && !d.detonates && !d.looks) return w;
    return "";
}

size_t Game::slot_of(const std::vector<std::pair<WeaponDef, Ammo>>& kit, int key) {
    return static_cast<size_t>(std::find_if(kit.begin(), kit.end(), [&](const auto& w) { return w.first.item == key + 1 && (!w.first.spent || w.second.left()); }) - kit.begin());
}

size_t Game::charge_slot(const std::vector<std::pair<WeaponDef, Ammo>>& kit, size_t slot, const Ammo& ammo, bool alt, int key) {
    if (slot >= kit.size()) return slot;
    const auto pack = [](const WeaponDef& w) { return w.bounce && w.near <= 0 && w.ttl > 60; };
    const WeaponDef& held = kit[slot].first;
    size_t other = slot;
    if (pack(held) && (alt || key + 1 == held.item || !ammo.left()))
        while (other = (other + 1) % kit.size(), other != slot && !kit[other].first.detonates) {}
    else if (held.detonates && alt)
        while (other = (other + 1) % kit.size(), other != slot && !(pack(kit[other].first) && kit[other].second.left())) {}
    else if (held.spent && !ammo.left())  // the last grenade: back to the kit's first weapon with rounds (BFSoldier::selectBestLoadedWeapon)
        for (other = 0; other < kit.size() && (other == slot || !kit[other].second.left()); ++other) {}
    return other < kit.size() ? other : slot;
}

std::vector<std::string> Game::weapon_icons() const {
    std::vector<std::string> icons;
    if (const ConObject* t = object_template(kit_template(team, opt.kit)))
        for (const auto& [m, a] : t->props)
            if (m == "addweaponicon" && !a.empty()) icons.push_back(menu_texture(a[0]));
    return icons;
}

void Game::menu_sound(int patch) { sounds.push_back({soldier_tmpl, {cam.x, cam.y, cam.z}, -1, false, false, "menu/menusound.ssc", patch}); }

bool Game::choose_weapon(GameInput& in) {
    if (in.wheel && opt.spawn_screen && (spawn.open || player_dead)) spawn.kit = (spawn.kit + (in.wheel > 0 ? 1 : 4)) % 5;  // the spawn screen's kits
    if (player < 0 || player_dead || cur >= 0 || spawn.open) return weapon_bar_.until = -1, false;
    if (in.wheel) {
        weapon_bar_.turn(in.wheel, static_cast<int>(weapon_icons().size()), hand.item, now);
        wheel_sound_ = weapon_bar_.open(now);
    }
    if (!in.fire || !weapon_bar_.open(now) || weapon_bar_.by_key) return false;
    in.fire = false;
    if (weapon_bar_.chosen == hand.item || slot_of(loadout, weapon_bar_.chosen - 1) >= loadout.size()) weapon_bar_.until = -1;
    else in.select = weapon_bar_.chosen - 1;  // select() closes the bar
    return true;
}

void Game::select(size_t i) {
    if (i >= loadout.size() || i == slot) return;
    hand_ammo.reload_until = -1;  // switching away cancels a reload: before it is put away, or it comes back loaded
    loadout[slot].second = hand_ammo;
    slot = i, hand = loadout[i].first, hand_ammo = loadout[i].second, raised_ = now;  // hand_next: once the last shot is over
    zoomed = false, windup_ = {};
    weapon_bar_.took(hand.item, now), menu_sound(2);
}

void Game::refill_loadout() {
    for (auto& [w, a] : loadout) a = Ammo::full(w);
    if (slot < loadout.size()) hand_ammo = loadout[slot].second;
}

void Game::equip_player(int kit) {
    const std::vector<std::string> w = kit_weapons(team, kit);
    if (w.empty() || own_armory_.empty()) return refill_loadout();
    opt.kit = kit, slot = 0;
    loadout.clear(), loadout_items.clear();
    for (const std::string& name : w) {
        const WeaponDef d = weapon_def(con, name);
        loadout.push_back({d, Ammo::full(d)}), loadout_items.push_back(own_armory_[lower(name)]);
    }
    hand = loadout[0].first, hand_ammo = loadout[0].second;
}

void Game::move_spawns() {
    for (SpawnPt& sp : spawn_points) {
        if (sp.veh < 0) continue;
        Mat4 m = phys.transform(vehicles[static_cast<size_t>(sp.veh)].id);
        for (int i = 0; i < 3; ++i) sp.pos[i] = m.m[i] * sp.local[0] + m.m[4 + i] * sp.local[1] + m.m[8 + i] * sp.local[2] + m.m[12 + i];
        sp.yaw = std::atan2(m.m[8], m.m[10]) * 57.29578f;
    }
}

// A soldier at a spawn point, beside whoever still stands on it
void Game::appear(int character, const SpawnPt& sp) {
    const float at[3] = {sp.pos[0], sp.pos[1] + 0.2f, sp.pos[2]};
    float free[3];
    phys.free_place(at, sp.veh >= 0 && !sp.para, free);
    phys.place_character(character, free[0], free[1], free[2], sp.veh >= 0 ? vehicles[static_cast<size_t>(sp.veh)].id : -1);
    phys.set_character_active(character, true);
    if (sp.para && chute_k > 0) phys.open_parachute(character, chute_k);
}

int Game::spawn_team(const SpawnPt& sp, int who) const {
    if (auto o = group_only_.find(sp.group); o != group_only_.end() && o->second != who) return 0;  // onlyForHuman / onlyForAI
    if (sp.veh >= 0) return vehicles[static_cast<size_t>(sp.veh)].wrecked ? 0 : sp.team;
    for (auto& f : game.flags)
        if (f.group == sp.group) return f.team;
    auto g = group_team_.find(sp.group);  // shortcut: a flag's owner wins over groupTeam (precedence unverified)
    return g != group_team_.end() ? g->second : 0;
}

// E: get into the nearest vehicle within reach (shortcut: 5 m + half its length, not the EntryPoint radius);
// again: out at its setSoldierExitLocation.
const char* Game::control_map() const {  // the gunners' seats of aircraft are VCLand
    if (cur < 0) return "defaultplayerinputcontrolmap";
    return vehicles[static_cast<size_t>(cur)].plane && seat == 0 ? "airplayerinputcontrolmap" : "landseaplayerinputcontrolmap";
}

int Game::vehicle_at(const float p[3]) const {
    int at = -1;
    float best = 0;
    for (size_t i = 0; i < vehicles.size(); ++i) {
        Mat4 t = phys.transform(vehicles[i].id);
        float dx = t.m[12] - p[0], dz = t.m[14] - p[2], margin = 5 + vehicles[i].len * 0.5f - std::sqrt(dx * dx + dz * dz);
        if (margin >= 0 && (at < 0 || margin > best)) at = static_cast<int>(i), best = margin;
    }
    return at;
}

// Where who leaves a seat stands. Off a stationary gun, back where he manned it: half a metre over its setSoldierExitLocation is in
// the roof of many bunkers, and left him on top; and a bot may be on a tower or in a bunker the path map does not cover.
void Game::exit_place(const Veh& v, const Seat& s, const float from[3], float out[3]) const {
    if (v.fixed) return void(std::copy(from, from + 3, out));
    const Mat4 t = phys.transform(v.id);
    for (int i = 0; i < 3; ++i) out[i] = t.m[i] * s.exit[0] + t.m[4 + i] * s.exit[1] + t.m[8 + i] * s.exit[2] + t.m[12 + i];
    out[1] += 0.5f;
}

void Game::get_in_out() {
    if (player < 0) return;
    if (cur >= 0) {
        Veh& v = vehicles[static_cast<size_t>(cur)];
        float e[3];
        exit_place(v, v.seats[static_cast<size_t>(seat)], manned_from_, e);
        if (seat == 0) phys.drive(v.id, 0, 0);
        if (seat == 0 && !v.wrecked && troop_boat(v)) ashore(v, game_time());
        phys.look(v.id, 0, 0, seat);
        v.seats[static_cast<size_t>(seat)].who = -2;
        bool empty = true;
        for (const Seat& s : v.seats) empty = empty && s.who == -2;
        if (empty) v.team = 0, v.left_at = now;
        phys.place_character(player, e[0], e[1], e[2]);
        phys.set_character_active(player, true);
        run_over_at_[player] = now + 1;  // 2 s before a vehicle can run him over: the one he left may still be rolling
        std::printf("out of %s at %.1f %.1f %.1f\n", v.name.c_str(), e[0], e[1], e[2]);
        cur = -1;
        return;
    }
    float p[3];
    phys.character_position(player, p);
    cur = vehicle_at(p);
    if (cur < 0) return;
    // The driver's seat if free, else the first free one (shortcut: any seat from any entry point, by distance).
    Veh& v = vehicles[static_cast<size_t>(cur)];
    seat = -1;
    for (size_t i = 0; i < v.seats.size() && seat < 0; ++i)
        if (v.seats[i].who == -2) seat = static_cast<int>(i);
    if (seat < 0 || (v.team && v.team != team)) return void(cur = -1);  // full, or crewed by the other team
    v.seats[static_cast<size_t>(seat)].who = -1, v.team = team, std::copy(p, p + 3, manned_from_);
    phys.set_character_active(player, false);
    std::printf("in %s, seat %d of %zu\n", v.name.c_str(), seat + 1, v.seats.size());
}

// F1..F8: move to another free seat of the same vehicle.
int Game::next_seat() const {
    if (cur < 0) return -1;
    const auto& seats = vehicles[static_cast<size_t>(cur)].seats;
    for (size_t k = 1; k < seats.size(); ++k)
        if (const size_t s = (static_cast<size_t>(seat) + k) % seats.size(); seats[s].who == -2) return static_cast<int>(s);
    return -1;
}

void Game::take_seat(int s) {
    if (cur < 0) return;
    Veh& v = vehicles[static_cast<size_t>(cur)];
    if (s < 0 || static_cast<size_t>(s) >= v.seats.size() || s == seat || v.seats[static_cast<size_t>(s)].who != -2) return;
    if (seat == 0) phys.drive(v.id, 0, 0);
    phys.look(v.id, 0, 0, seat);
    v.seats[static_cast<size_t>(seat)].who = -2, v.seats[static_cast<size_t>(s)].who = -1, seat = s;
    std::printf("seat %d of %zu\n", seat + 1, v.seats.size());
}

// On foot, relative to the camera; speeds measured on the Berlin recording: ahead kRunSpeed, sideways and back
// kSideSpeed, a third of it walking, kCrouchSpeed crouched whatever the way. Crawling is 1/6 of a run.
// pace: how far along ahead and right, up to +-127; a held key adds 20 per action of 1/30 s, a released one takes 12
// off, and the speed goes with its square (as the original, checked against its server's soldier).
void Game::walk(float forward, float right, bool jump, bool slow, float dt) {
    move_f = forward, move_r = right;
    if (player_dead) pace_[0] = pace_[1] = 0;
    if (player >= 0) walk(player, pace_, cam.yaw, posture, forward, right, jump, slow, dt);
}

void Game::walk(int ch, float (&pace)[2], float yaw, int pose, float forward, float right, bool jump, bool slow, float dt) {
    const auto towards = [dt](float& p, float key) {
        if (key == 0) p = p > 0 ? std::max(p - 360 * dt, 0.0f) : std::min(p + 360 * dt, 0.0f);
        else p = key > 0 ? std::min(std::max(p, 0.0f) + 600 * dt, 127.0f) : std::max(std::min(p, 0.0f) - 600 * dt, -127.0f);
        return p * std::fabs(p) / (127 * 127);
    };
    forward = towards(pace[0], forward), right = towards(pace[1], right);
    const float low = pose == 2 ? kRunSpeed / 6 : kCrouchSpeed, side = pose ? low : kSideSpeed;
    const float ahead = pose ? low : forward > 0 ? kRunSpeed : kSideSpeed;  // also the most both together reach
    forward *= ahead, right *= side;
    const float sp = std::min(1.0f, ahead / std::max(std::sqrt(forward * forward + right * right), 0.01f)) * (slow && !pose ? 1 / 3.0f : 1.0f);
    jump = jump && pose == 0;
    float fx = std::sin(yaw), fz = std::cos(yaw);
    if (phys.parachute_open(ch)) return phys.steer(ch, fx * kParachute, fz * kParachute, false, dt);  // no keys: it takes him where he faces
    if (const auto s = strides_.find(ch); s != strides_.end() && s->second.falling) return phys.steer(ch, 0, 0, false, dt);
    phys.steer(ch, (fx * forward + fz * right) * sp, (fz * forward - fx * right) * sp, jump, dt);
}

// Fire the controlled vehicle's weapon from its posed barrel, or the soldier's along the camera. t: game time.
Ammo Ammo::full(const WeaponDef& w) {
    Ammo a;
    a.unlimited = w.mag_size <= 0;
    a.rounds = w.mag_size, a.spare = std::max(0, w.mags - 1);
    return a;
}

bool Ammo::supply(float r, const WeaponDef& w) {
    if (unlimited || w.mag_size <= 0) return false;
    int most = std::max(0, w.mags - 1), had = spare;
    if (most == 0 && rounds < w.mag_size) {  // one magazine (most vehicle guns): it fills round by round
        refill += r;
        int n = static_cast<int>(refill);
        refill -= static_cast<float>(n), rounds = std::min(w.mag_size, rounds + n);
        return false;
    }
    if (spare >= most) {
        refill = 0;
        return false;
    }
    refill += r;
    while (refill >= static_cast<float>(w.mag_size) && spare < most) refill -= static_cast<float>(w.mag_size), ++spare;
    return spare > had;
}

bool Ammo::take(float t) {
    if (unlimited) return true;
    if (reloading(t) || rounds <= 0) return false;
    --rounds;
    return true;
}

// FireArms::Fire and handleUpdate: at full heat a pull of the trigger starts the rest, in which it does not cool either
bool Ammo::take(float t, const WeaponDef& w) {
    if (w.heat > 0 && (heat >= 1 || t < rest_until)) {
        if (t >= rest_until) rest_until = t + w.heat_delay;
        return false;
    }
    if (!take(t)) return false;
    heat += w.heat, cool_from = t + w.interval - 1 / 60.0f - 1e-3f;  // the original cools one of its 1/30 s steps between two shots
    return true;
}

bool Windup::step(const WeaponDef& w, const Ammo& a, bool pull, bool hold, float t, float dt, float next, bool& began) {
    began = false;
    if (w.fire_delay <= 0) return power = 1, pull;
    if (leaves_at >= 0) return t >= leaves_at && (leaves_at = -1, gone_at = t, true);
    if (t < next || a.reloading(t) || (!a.unlimited && a.rounds <= 0)) return power = 0, false;
    if (pull) power = 1;
    else if (hold && w.charge > 0) return power = std::min(1.0f, power + w.charge * dt * 30), false;
    else if (power <= 0.01f) return power = 0, false;
    leaves_at = t + w.fire_delay, began = true;
    return false;
}

void Ammo::reload(float t, const WeaponDef& w) {
    if (!unlimited && !reloading(t) && reload_until < 0 && spare > 0 && rounds < (w.clip_only ? 1 : w.mag_size)) reload_until = t + w.reload;
}

void Ammo::tick(float t, const WeaponDef& w, float step) {
    if (t >= cool_from && t >= rest_until) heat = std::max(0.0f, heat - w.cool * step);
    if (unlimited) return;
    if (w.heals) {  // its charge comes back by reloadTime rounds, whole, at each of the original's 30 updates a second
        refill += step * 30 * std::floor(w.reload);
        const int n = static_cast<int>(refill);
        refill -= static_cast<float>(n), rounds = std::min(w.mag_size, rounds + n);
        return;
    }
    if (reload_until >= 0 && t >= reload_until) {
        // rounds left in the old magazine are lost, as in the original (FireArms::ReloadFinished, hasMag 1)
        rounds = w.mag_size, --spare, reload_until = -1;
    }
    if (rounds <= 0) reload(t, w);  // autoReload is 0 on many weapons; reloading on empty spares a key press
}

float Deviation::update(const WeaponDef& w, int pose, bool forward, bool side, bool airborne, float ticks) {
    float m = w.dev_mod[std::clamp(pose, 0, 2)];
    // add (already x m) for this tick: past the max the value holds at it, else it grows by add x m less the decay
    // and stays within 0..max x m; with nothing added it decays to 0
    auto grow = [&](float& acc, float add, float max, float decay) {
        float cap = max * m, dec = decay / m * ticks;
        if (!(add > 0)) acc = std::max(0.0f, acc - dec);
        else if (acc >= cap) acc = std::max(acc - dec, cap);
        else acc = std::clamp(acc + add * m * ticks - dec, 0.0f, cap);
    };
    grow(speed, ((forward ? w.speed_dev[1] : 0.0f) + (side ? w.speed_dev[2] : 0.0f)) * m, w.speed_dev[0], w.speed_dev[3]);
    grow(turn, 0, w.turn_dev[0], w.turn_dev[3]);
    grow(misc, airborne ? w.misc_dev[1] * m : 0.0f, w.misc_dev[0], w.misc_dev[2]);
    fire = std::max(0.0f, fire - w.fire_dev[2] / m * ticks);
    return total = fire + w.min_dev + speed + turn + misc;
}

// The spread of a shot, by the action it was fired with: FireArms::fireBarrel takes a seed from a table by the action's
// number (plus the barrel's; -1 for a weapon without numbered ones), so client and server send it the same way. The
// table's 1,024 entries are rand() of Microsoft's C library from srand(1), checked against the retail client; the word
// after it, which 0x200 reads, is 100 there.
void shot_spread(int number, float& across, float& up) {
    static const std::vector<uint32_t> seeds = [] {
        std::vector<uint32_t> t(1025, 100);
        uint32_t s = 1;
        for (size_t i = 0; i < 1024; ++i) s = s * 214013u + 2531011u, t[i] = s >> 16 & 0x7fff;
        return t;
    }();
    const auto unit = [&](uint32_t i) {
        const uint64_t x = uint64_t{(i + seeds[i]) & 0x7fffffff} * 24112 % 0x7fffffff * 26143 % 0x7fffffff;
        return static_cast<float>((x >> 7 | 1) + 1) / 16777216.0f * 2 - 1;
    };
    const uint32_t i = static_cast<uint32_t>(number) & 0x3ff;
    up = unit(i), across = unit(i + 0x200 > 0x400 ? i - 0x200 : i + 0x200);
}

// The original's shots drop later than their velocity says. A point (PointPhysicsNode) flies its first step of 1/30 s
// without gravity and the rest in quarters: as if gravity began 0.875 steps late. From a vehicle fireBarrel also takes
// two steps of gravity off the speed it passes on.
float shot_lift(const WeaponDef& w, bool aboard) {
    return kGravity / 30 * ((w.bounce ? 0 : 0.875f * w.gravity) + (aboard && w.root_speed ? 2 : 0));
}

// FireArms::fireBarrel: the velocity gains the barrel's right and up axes x velocity / 100 x a uniform in
// [-dev, dev] each, so dev is in cm per metre (its 100: the Mac client's constant).
void death_camera(Camera& cam, const float body[3], float t, const float* killer) {
    const float rise = std::min(t, 3.0f), turn = killer ? std::clamp((t - 3) / 2, 0.0f, 1.0f) : 0.0f;
    cam.x = body[0], cam.y = body[1] + 1 + 29 * std::sin(rise / 3 * 1.57f), cam.z = body[2];
    float up[3] = {std::cos(rise / 2) * (1 - turn), turn, std::sin(rise / 2) * (1 - turn)}, d[3] = {0, body[1] - cam.y, 0};
    for (int i = 0; i < 3 && killer; ++i) d[i] += (killer[i] - body[i]) * turn;
    const auto unit = [](float* v) {
        const float l = std::max(1e-6f, std::hypot(v[0], v[1], v[2]));
        for (int i = 0; i < 3; ++i) v[i] /= l;
    };
    unit(d);
    for (int i = 0; i < 3; ++i) d[i] += 1e-3f * up[i];  // straight down has no heading: a hair towards the picture's top
    unit(d);
    float x[3] = {up[1] * d[2] - up[2] * d[1], up[2] * d[0] - up[0] * d[2], up[0] * d[1] - up[1] * d[0]};
    unit(x);
    Mat4 m = Mat4::identity();
    for (int i = 0; i < 3; ++i) m.m[i] = x[i], m.m[4 + i] = d[(i + 1) % 3] * x[(i + 2) % 3] - d[(i + 2) % 3] * x[(i + 1) % 3], m.m[8 + i] = d[i];
    cam.yaw = std::atan2(d[0], d[2]), cam.pitch = std::atan2(d[1], std::hypot(d[0], d[2])), cam.roll = lean_of(m);
}

void Recoil::shot(const WeaponDef& w, int number) {
    if (!w.recoils) return;
    constexpr uint64_t kM = 2147483647;
    uint64_t x = static_cast<uint32_t>(number) & kM;
    const auto next = [&] { return x = x * 24112 % kM * 26143 % kM; };
    const auto draw = [&](const float r[2]) { return r[0] + (r[1] - r[0]) * static_cast<float>((next() >> 7 | 1) + 1) / 16777216.0f; };
    next();
    up = draw(w.recoil_up), side = draw(w.recoil_side);
    left = w.recoil_back ? 20 : 8;
}

void Recoil::kick(const WeaponDef& w, int posture, float axis, float& turn, float& lift) {
    // The retail client's two tables, by the steps left: with setGoBackOnRecoil it goes up 0.75 and comes down as much
    constexpr float kBack[21] = {0, 0.02f, 0.03f, 0.05f, 0.07f, 0.09f, 0.12f, 0.12f, 0.09f, 0.07f, 0.05f, 0.03f, 0.01f, -0.01f, -0.03f, -0.05f, -0.07f, -0.1f, -0.13f, -0.16f, -0.2f};
    constexpr float kStays[9] = {0, -0.01f, -0.03f, -0.05f, -0.07f, -0.1f, -0.13f, -0.16f, -0.2f};
    turn = lift = 0;
    if (!w.recoils) left = 0;
    if (left <= 0) return;
    const float part = (w.recoil_back ? kBack[std::min(left, 20)] : kStays[std::min(left, 8)]) * w.dev_mod[std::clamp(posture, 0, 2)];
    turn = side * part * axis, lift = -up * part * kUpAxis;
    --left;
}

void Game::recoil(int number, float axis, float& turn, float& up) {
    if (cur >= 0 || player_dead) recoil_.left = 0, kicked_ = false;
    if (std::exchange(kicked_, false)) recoil_.shot(hand, number);
    recoil_.kick(hand, posture, axis, turn, up);
    cam.yaw += turn / 57.29578f, cam.pitch = std::clamp(cam.pitch + up / 57.29578f, -1.5f, 1.5f);
}

void deviate(float vel[3], float dev, std::mt19937& rng, int number, const Mat4* axes) {
    if (!(dev > 0)) return;
    float s = std::sqrt(vel[0] * vel[0] + vel[2] * vel[2]), v = std::sqrt(s * s + vel[1] * vel[1]);
    if (!(v > 1e-6f)) return;
    float f[3] = {vel[0] / v, vel[1] / v, vel[2] / v};
    float r[3] = {s > 1e-6f ? vel[2] / s : 1.0f, 0, s > 1e-6f ? -vel[0] / s : 0.0f};  // horizontal, across the shot
    float u[3] = {f[1] * r[2] - f[2] * r[1], f[2] * r[0] - f[0] * r[2], f[0] * r[1] - f[1] * r[0]};
    if (axes) std::copy(axes->m, axes->m + 3, r), std::copy(axes->m + 4, axes->m + 7, u);
    float a, b;
    if (number >= 0) {
        shot_spread(number, a, b);
    } else {
        std::uniform_real_distribution<float> du(-1, 1);
        a = du(rng), b = du(rng);
    }
    a *= dev / 100 * v, b *= dev / 100 * v;
    for (int i = 0; i < 3; ++i) vel[i] += r[i] * a + u[i] * b;
}

// A destroyed vehicle comes back at its spawner after MinSpawnDelay + (MaxSpawnDelay - MinSpawnDelay) x (1 - players /
// maximum), the dedicated server's ObjectSpawner::calcSpawnDelay (fewer players, longer waits). shortcut: counted from
// its destruction.
void Game::respawn_vehicles() {
    float players = static_cast<float>(bots.size() + (player >= 0 ? 1 : 0)), share = 1 - std::min(1.0f, players / static_cast<float>(opt.max_players));
    for (size_t i = 0; i < vehicles.size(); ++i) {
        Veh& v = vehicles[i];
        if (!v.wrecked || v.respawn_max < 0 || now - v.wrecked_at < v.respawn_min + (v.respawn_max - v.respawn_min) * share) continue;
        const VehicleDef* d = def_for(v.name);
        phys.reset_vehicle(v.id, v.start);
        v.used = false, v.lost.left = v.lost.time_to_live;
        v.wrecked = false, ++v.life, v.team = 0, v.no_pilot_until = 0, v.left_at = -1e9f, v.hit_until = -1, v.hp = d ? d->hitpoints : v.hp, v.gear_down = true, v.gear_moving = 0;
        for (Seat& st : v.seats) st.who = -2, st.ammo = Ammo::full(st.weapon), st.alt_ammo = Ammo::full(st.alt);
        ++respawned_vehicles;
    }
}

// The SupplyDepots under template n placed at `at` (in vehicle veh's space, unless -1). Defaults: the Mac client's template.
void Game::find_depots(const std::string& n, const Mat4& at, int veh, int depth) {
    const ConObject* t = object_template(n);
    if (!t || depth > 12) return;
    if (lower(t->type) == "supplydepot") {
        Depot d;
        d.veh = veh, std::copy(at.m + 12, at.m + 15, d.pos);
        const auto rate = [](const std::string& s) {
            const float x = static_cast<float>(std::atof(s.c_str()));
            return std::isfinite(x) ? std::max(0.0f, x) : 0.0f;
        };
        for (auto& [k, a] : t->props) {
            if (a.empty()) continue;
            if (k == "radius") d.radius = rate(a[0]);
            else if (k == "team") d.team = std::atoi(a[0].c_str());
            else if (k == "workonsoldiers") d.soldiers = std::atoi(a[0].c_str()) != 0;
            else if (k == "workonvehicles") d.vehicles = std::atoi(a[0].c_str()) != 0;
            else if (k == "sethealth" && a.size() >= 2) d.health = rate(a[1]);
            else if (k == "addammotype" && a.size() >= 3) d.ammo[std::atoi(a[0].c_str())] = rate(a[2]);
            else if (k == "addvehicletype" && a.size() >= 3) d.repairs[lower(a[0])] = rate(a[2]);
        }
        if (d.soldiers || d.vehicles) depots.push_back(std::move(d));
        return;
    }
    std::vector<std::pair<std::string, std::array<float, 6>>> kids;
    for (auto& [k, a] : t->props) {
        if (a.empty()) continue;
        if (k == "addtemplate") kids.push_back({a[0], {}});
        else if (k == "setposition" && !kids.empty()) parse_vec3(a[0], kids.back().second.data());
        else if (k == "setrotation" && !kids.empty()) parse_vec3(a[0], kids.back().second.data() + 3);
    }
    for (auto& [kn, pr] : kids) find_depots(kn, at * translate(pr[0], pr[1], pr[2]) * rotation_ypr(pr[3], pr[4], pr[5]), veh, depth + 1);
}

// Whether depot d works at p: on a half-track or a ship it moves along, and ends with it
bool Game::in_depot(const Depot& d, const float p[3]) const {
    Mat4 at = translate(d.pos[0], d.pos[1], d.pos[2]);
    if (d.veh >= 0) {
        const Veh& v = vehicles[static_cast<size_t>(d.veh)];
        if (v.wrecked) return false;
        at = phys.transform(v.id) * at;
    }
    const float x = p[0] - at.m[12], y = p[1] - at.m[13], z = p[2] - at.m[14];
    return x * x + y * y + z * z <= d.radius * d.radius;
}

// What depots give: ammunition and soldiers' hit points by the second, vehicles' at each of a depot's updates, every
// half second (Mac client SupplyDepot::update, repairVehicle; SupplyDepotTemplate's 0.5).
void Game::supply(float step) {
    auto at = [&](const float p[3], int tm, Ammo& ammo, const WeaponDef& w, float& hp, float full, const std::string& tmpl, int source) {
        for (const Depot& d : depots) {
            if (!d.soldiers || (d.team && d.team != tm) || !in_depot(d, p)) continue;
            auto r = d.ammo.find(w.ammo_type);
            if (r != d.ammo.end() && ammo.supply(r->second * step, w))  // a magazine more: SoldierRefillAmmo
                sounds.push_back({tmpl, {p[0], p[1] + 1, p[2]}, source, false, false, "soldierrefillammo.ssc", 0});
            hp = std::min(full, hp + d.health * step);
        }
    };
    if (player >= 0 && !player_dead && cur < 0) {
        float p[3];
        phys.character_position(player, p);
        at(p, team, hand_ammo, hand, player_hp, hitpoints(soldier_tmpl), soldier_tmpl, -1);
    }
    for (size_t i = 0; i < bots.size(); ++i)
        if (Bot& b = bots[i]; !b.dead) at(b.pos, b.team, b.ammo, b.weapon, b.hp, hitpoints(b.tmpl), b.tmpl, static_cast<int>(i));
    repair_wait_ += step;
    const bool repairs = repair_wait_ > 0.5f;
    if (repairs) repair_wait_ = 0;
    for (Veh& v : vehicles) {
        if (v.wrecked) continue;
        Mat4 m = phys.transform(v.id);
        for (const Depot& d : depots) {
            if (!d.vehicles || (d.team && v.team && d.team != v.team) || !in_depot(d, m.m + 12)) continue;
            for (Seat& st : v.seats) {
                if (auto r = d.ammo.find(st.weapon.ammo_type); r != d.ammo.end()) st.ammo.supply(r->second * step, st.weapon);
                if (auto r = d.ammo.find(st.alt.ammo_type); !st.alt.name.empty() && r != d.ammo.end()) st.alt_ammo.supply(r->second * step, st.alt);
            }
            if (!repairs) continue;
            if (auto r = d.repairs.find(lower(v.name)); r != d.repairs.end()) v.hp = std::max(v.hp, std::min(full_hp(v), v.hp + r->second));
        }
    }
}

int Game::nearest_depot(const float pos[3], int tm, const WeaponDef& w) const {
    int best = -1;
    float bd = 1e30f;
    for (size_t i = 0; i < depots.size(); ++i) {
        const Depot& d = depots[i];
        float dx = pos[0] - d.pos[0], dz = pos[2] - d.pos[2];
        if (!d.soldiers || d.veh >= 0 || (d.team && d.team != tm) || !d.ammo.count(w.ammo_type) || dx * dx + dz * dz >= bd) continue;
        bd = dx * dx + dz * dz, best = static_cast<int>(i);
    }
    return best;
}

// Where what was thrown is now. shortcut: a grenade tumbles by the way it goes, and what is laid lies level
void Game::follow_thrown() {
    for (auto i = thrown_.begin(); i != thrown_.end();) {
        Throw& th = i->second;
        float p[3];
        if (th.over && now > th.until) {
            i = thrown_.erase(i);
            continue;
        }
        if (!th.over && phys.shot_position(i->first, p)) {
            float* was = th.at.m + 12;
            if (!th.flat && !opt.client) {
                th.turned = std::remainder(th.turned + 60 * std::hypot(p[0] - was[0], p[1] - was[1], p[2] - was[2]), 360.0f);
                th.at = rotation_ypr(0, th.turned, 0);
            }
            std::copy(p, p + 3, th.at.m + 12);
        } else if (!th.over) {
            th.over = true, th.until = now + 2;
        }
        ++i;
    }
}

// Before each step of the effects: the shells in flight, nose first, and their trails with them.
void Game::follow_shells() {
    if (shells_.empty()) return;
    std::vector<int> ids;
    std::vector<float> pv;
    phys.projectile_ids(ids);
    phys.projectiles(pv);
    std::set<int> live;
    for (size_t i = 0; i < ids.size() && 6 * i + 5 < pv.size(); ++i) {
        auto s = shells_.find(ids[i]);
        if (s == shells_.end()) continue;
        live.insert(ids[i]);
        const float *p = &pv[6 * i], *v = p + 3;
        s->second.at = translate(p[0], p[1], p[2]) * facing(v);
        if (s->second.trail >= 0) effects.move(s->second.trail, s->second.at, v);
    }
    for (auto s = shells_.begin(); s != shells_.end();) {
        if (live.count(s->first)) { ++s; continue; }
        if (s->second.trail >= 0) effects.stop(s->second.trail);
        s = shells_.erase(s);
    }
}

std::vector<MeshParticle> Game::effect_meshes() const {
    std::vector<MeshParticle> out = effects.meshes();
    for (const auto& [id, s] : shells_) out.push_back({s.at, &s.mesh, {1, 1, 1, 1}});
    for (const auto& [id, th] : thrown_)
        if (!th.over && !th.mesh.empty()) out.push_back({th.at, &th.mesh, {1, 1, 1, 1}});
    return out;
}

// Mines go off when a vehicle comes within explodeNearEnemyDistance (any vehicle: friendly ones too); bots' packs once
// they are clear of them, people's by the detonator (set_off).
void Game::placed_charges() {
    follow_thrown();
    for (size_t i = 0; i < placed.size();) {
        float p[3];
        if (!phys.shot_position(placed[i].shot, p)) {
            placed[i] = placed.back(), placed.pop_back();
            continue;
        }
        bool go = false;
        if (placed[i].owner >= 0 && placed[i].near <= 0) {  // a bot's pack: once it is out of the blast, or after 20 s
            const Bot& o = bots[static_cast<size_t>(placed[i].owner)];
            float dx = o.pos[0] - p[0], dz = o.pos[2] - p[2], r = placed[i].radius + 1;
            go = !o.human && !o.dead && (dx * dx + dz * dz > r * r || now - placed[i].at > 20);
        }
        for (const Veh& v : vehicles) {
            if (go || placed[i].near <= 0 || v.wrecked) continue;
            Mat4 m = phys.transform(v.id);
            float dx = m.m[12] - p[0], dy = m.m[13] - p[1], dz = m.m[14] - p[2];
            // shortcut: from the vehicle's centre
            float r = placed[i].near + v.len;  // len: the hull's half length
            go = dx * dx + dy * dy + dz * dz < r * r;
        }
        if (go) phys.explode(placed[i].shot);
        ++i;
    }
}

void Game::set_off(int owner) {
    for (const Placed& p : placed)
        if (p.owner == owner && p.near <= 0) phys.explode(p.shot);
}

// The alternate trigger in a vehicle: the seat's bomb rack drops one, from its rack part (else under the hull).
void Game::fire_alt(float t) {
    if (cur < 0) return;
    Veh& v = vehicles[static_cast<size_t>(cur)];
    Seat& st = v.seats[static_cast<size_t>(seat)];
    drop(v, st, t, team);
}

bool Game::drop(Veh& v, Seat& st, float t, int tm, int number) {
    const WeaponDef& w = st.alt;
    if (v.wrecked || w.name.empty() || t < st.next_alt || !st.alt_ammo.take(t, w)) return false;
    st.next_alt = t + w.interval;
    volley(v, static_cast<size_t>(&st - v.seats.data()), true, tm, number);
    return true;
}

bool Game::fire_seat(Veh& v, size_t s, int tm, float t, int number) {
    Seat& st = v.seats[s];
    const WeaponDef& w = st.weapon;
    if (v.wrecked || w.name.empty() || t < st.next_fire || !st.ammo.take(t, w)) return false;
    st.next_fire = t + w.interval;
    volley(v, s, false, tm, number);
    if (w.shakes && cur >= 0 && &v == &vehicles[static_cast<size_t>(cur)] && static_cast<int>(s) == seat) jolt_.set("firemachinegunshake");
    return true;
}

// FireArms::Fire and fireBarrel: all barrels at once, as many as there are rounds (the caller took the first), or one in
// turn. shortcut: guns on one trigger share the first one's rounds, rate and spread; retail's are alike in all 78 levels.
void Game::volley(Veh& v, size_t s, bool alt, int tm, int number, float astray) {
    Seat& st = v.seats[s];
    const WeaponDef& first = alt ? st.alt : st.weapon;
    Ammo& ammo = alt ? st.alt_ammo : st.ammo;
    Deviation& dev = alt ? st.alt_dev : st.dev;
    const int each = first.rounds_a_shot(), left = ammo.unlimited ? each : std::min(each, ammo.rounds + 1);
    if (!ammo.unlimited) ammo.rounds = std::max(0, ammo.rounds - (each - 1));
    float heard[3] = {};
    bool any = false;
    for (Gun& g : st.guns) {
        if (g.alt != alt) continue;
        const WeaponDef& w = g.def;
        const Mat4 at = g.placed ? g.at : phys.transform(v.id) * (alt ? translate(0, -1.5f, 0) : translate(0, 0, v.len));
        const int n = static_cast<int>(w.barrels.size());
        for (int k = 0; k < (w.in_turn || !n ? 1 : std::min(n, left)); ++k) {
            const int barrel = !n ? -1 : w.in_turn ? static_cast<int>(g.turn++ % static_cast<size_t>(n)) : k;
            float p[3] = {w.from[0], w.from[1], w.from[2]};
            Mat4 m = at;
            if (n) {
                const WeaponDef::Barrel& b = w.barrels[static_cast<size_t>(barrel)];
                m = at * rotation_ypr(b.rot[0], b.rot[1], b.rot[2]);
                for (int i = 0; i < 3; ++i) p[i] += b.pos[i];
            }
            float pos[3], vel[3], d[3];
            for (int i = 0; i < 3; ++i) {
                pos[i] = m.m[12 + i] + m.m[i] * p[0] + m.m[4 + i] * p[1] + m.m[8 + i] * p[2];
                d[i] = m.m[8 + i];
            }
            const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (!(l > 1e-6f)) continue;
            for (int i = 0; i < 3; ++i) d[i] /= l, vel[i] = d[i] * w.velocity;
            deviate(vel, dev.total + astray, rng, number < 0 ? -1 : std::max(0, number + barrel), &m);
            fire(w, pos, vel, v.id, -1, tm, static_cast<int>(s));
            effect(w.muzzle, pos, d, false);
            if (!any) std::copy(pos, pos + 3, heard), any = true;
        }
    }
    dev.shot(first);
    if (any) sounds.push_back({first.name, {heard[0], heard[1], heard[2]}, 100000 + 16 * v.id + static_cast<int>(s)});
}

void Game::fire(float t, float power) {
    if (cur >= 0) {
        fire_seat(vehicles[static_cast<size_t>(cur)], static_cast<size_t>(seat), team, t);
    } else if (player >= 0 && hand.heals) {
        if (player_dead) return;
        float p[3];
        phys.character_position(player, p);
        heal(t, p, team, soldier_tmpl, player_hp, hand, hand_ammo, hand_next, last_shot, -1);
    } else if (player >= 0 && !hand.name.empty() && !hand.looks && t >= hand_next && hand_ammo.take(t, hand)) {
        hand_next = t + hand.interval;
        if (hand.detonates) return last_shot = t, set_off(-1);
        float p[3], d[3] = {std::sin(cam.yaw) * std::cos(cam.pitch), std::sin(cam.pitch), std::cos(cam.yaw) * std::cos(cam.pitch)}, pos[3], vel[3];
        phys.character_position(player, p);
        for (int i = 0; i < 3; ++i) pos[i] = p[i] + (i == 1 ? eye_height() : 0.0f) + d[i] * 0.6f, vel[i] = d[i] * hand.velocity * power;
        deviate(vel, hand_dev.total, rng);
        hand_dev.shot(hand);
        if (hand.unzoom > 0) unzoomed_until_ = t + hand.unzoom;
        kicked_ = true;
        int id = fire(hand, pos, vel, -1, player, team);
        if (hand.fire_delay <= 0) last_shot = t;  // else since the arm began to swing
        if (!first_person) effect(hand.muzzle, pos, d, false);  // shortcut: none in first person (the 1p gun is drawn apart)
        if (id >= 0 && hand.bounce && hand.ttl > 60) placed.push_back({id, hand.near, -1, hand.radius, t, hand.projectile});  // not a grenade: waits for a trigger
        sounds.push_back({hand.name, {pos[0], pos[1], pos[2]}, -1});
    }
}

// Engineer bots (shortcut: rules guessed, the original AI's are unread): an explosive pack dropped within 6 m of a
// vehicle with an enemy aboard, set off once the bot is out of its blast; a landmine within 20 m of a flag its
// team holds, one every 30 s, at most a magazine's worth lying at once.
void Game::lay_charges(Bot& b, size_t bi, float t) {
    if (t < b.next_mine) return;
    auto place = [&](const WeaponDef& w, Ammo& a, float wait) {
        if (!a.take(t)) return false;
        float pos[3] = {b.pos[0], b.pos[1] + 0.5f, b.pos[2]}, vel[3] = {0, -1, 0};
        int id = fire(w, pos, vel, -1, b.ch, b.team);
        if (id >= 0) placed.push_back({id, w.near, static_cast<int>(bi), w.radius, t, w.projectile});
        sounds.push_back({w.name, {pos[0], pos[1], pos[2]}, static_cast<int>(bi)});
        b.next_mine = t + wait;
        return true;
    };
    auto near2d = [&](const float* q, float r) { return (q[0] - b.pos[0]) * (q[0] - b.pos[0]) + (q[2] - b.pos[2]) * (q[2] - b.pos[2]) < r * r; };
    if (!b.pack.name.empty()) {
        std::vector<int> enemy;  // vehicles with an enemy aboard
        if (cur >= 0 && team != b.team && !player_dead) enemy.push_back(cur);
        for (const Bot& o : bots)
            if (!o.dead && o.veh >= 0 && o.team != b.team) enemy.push_back(o.veh);
        for (int vi : enemy) {
            const Veh& v = vehicles[static_cast<size_t>(vi)];
            Mat4 m = phys.transform(v.id);
            float q[3] = {m.m[12], m.m[13], m.m[14]};
            if (!v.wrecked && near2d(q, 6 + v.len) && place(b.pack, b.packs, 5)) return void(++packs_laid);
        }
        for (const Target& tg : targets_)  // an attacker at an objective target
            if (!tg.down && b.team == attacker_ && target_distance(tg, b.pos) < 4 && place(b.pack, b.packs, 5)) return void(++packs_laid);
    }
    if (!b.mine.name.empty()) {
        int lying = 0;
        for (const Placed& pl : placed) lying += pl.owner == static_cast<int>(bi) && pl.near > 0;
        if (lying >= std::max(1, b.mine.mag_size)) return;
        for (const ConquestFlag& f : game.flags)
            if (f.team == b.team && near2d(f.pos, 20) && place(b.mine, b.mines, 30)) return void(++mines_laid);
    }
}

// Medic pack and wrench ("healing type"): a use takes roundOfFire of the charge, which comes back by itself
// (Ammo::tick), and needs more than reloadTime of it (Mac client FireArms::Fire, BFSoldier::handleMessage).
// Medic pack (BFSoldier::useMedPack): each use heals the first hurt teammate within healDistance by healFactor hit
// points, else the medic itself by selfHealFactor (the soldier template's, CommonSoldierData.inc: 10 m, 0.25, 0.15;
// hit points per use inferred). The healed soldier plays SoldierHealedByMedic, at most once a second.
void Game::heal(float t, const float p[3], int tm, const std::string& tmpl, float& hp, const WeaponDef& pack, Ammo& ammo, float& next, float& shot, int source) {
    if (t < next || (!ammo.unlimited && ammo.rounds <= static_cast<int>(pack.reload))) return;
    const auto used = [&] {
        if (!ammo.unlimited) ammo.rounds = std::max(0, ammo.rounds - static_cast<int>(1 / pack.interval + 0.5f));
        next = t + pack.interval, shot = t;
        sounds.push_back({pack.name, {p[0], p[1] + 1, p[2]}, source});
    };
    if (lower(pack.name) == "repairpack") {
        if (mend(p, tm, tmpl, source)) used();
        return;
    }
    const float dist = template_number(tmpl, "healdistance", 10), other = template_number(tmpl, "healfactor", 0.25f), self = template_number(tmpl, "selfhealfactor", 0.15f);
    float *whose = nullptr, at[3] = {p[0], p[1], p[2]};  // the hurt one's hit points; else its own
    int who = source;
    const std::string* of = &tmpl;
    const auto hurt = [&](const float q[3], float left, const std::string& kind) {
        const float v[3] = {q[0] - p[0], q[1] - p[1], q[2] - p[2]};
        return left < hitpoints(kind) && v[0] * v[0] + v[1] * v[1] + v[2] * v[2] <= dist * dist;
    };
    if (float q[3]; source >= 0 && player >= 0 && !player_dead && cur < 0 && team == tm) {
        phys.character_position(player, q);
        if (hurt(q, player_hp, soldier_tmpl)) whose = &player_hp, who = -1, of = &soldier_tmpl, std::copy(q, q + 3, at);
    }
    for (size_t i = 0; i < bots.size() && !whose; ++i) {
        Bot& b = bots[i];
        if (&b.hp == &hp || b.dead || b.veh >= 0 || b.team != tm || !hurt(b.pos, b.hp, b.tmpl)) continue;
        whose = &b.hp, who = static_cast<int>(i), of = &b.tmpl, std::copy(b.pos, b.pos + 3, at);
    }
    const float full = hitpoints(*of);
    if (!whose && hp >= full) return;  // nobody to heal: the pack is not used
    used();
    float& left = whose ? *whose : hp;
    left = std::min(full, left + (whose ? other : self));
    if (source < 0) recover_ = 1, recover_until_ = t + 1, recovered_ = left / full;
    if (t - healed_sound_ < 1) return;
    healed_sound_ = t;
    sounds.push_back({*of, {at[0], at[1] + 1, at[2]}, who, false, false, "soldierhealedbymedic.ssc", 0});
}

// One use of the wrench (Mac client BFSoldier::useRepairPack); false: nothing to do there. Crouched it takes up a mine
// or explosive pack within disarmMinesDistance, anyone's, and a round of it if the soldier's kit has them. Else the
// nearest damaged vehicle of its side or nobody's within repairDistance of its hull gets repairFactor hit points; a
// ship at its critical damage is beyond it. shortcut: the hull's half length for the original's bounding radius.
bool Game::mend(const float p[3], int tm, const std::string& tmpl, int source) {
    const auto apart = [&](const float q[3]) {
        const float x = q[0] - p[0], y = q[1] - p[1], z = q[2] - p[2];
        return x * x + y * y + z * z;
    };
    if ((source < 0 ? posture : bots[static_cast<size_t>(source)].posture) == 1) {
        const float reach = template_number(tmpl, "disarmminesdistance", 2);
        for (size_t i = 0; i < placed.size(); ++i) {
            float q[3];
            if (!phys.shot_position(placed[i].shot, q) || apart(q) > reach * reach) continue;
            for (auto& [w, left] : source < 0 ? loadout : bots[static_cast<size_t>(source)].loadout)
                if (w.projectile == placed[i].projectile) left.supply(1, w);
            phys.explode(placed[i].shot, false);
            placed.erase(placed.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
        return false;
    }
    const float reach = template_number(tmpl, "repairdistance", 2);
    Veh* best = nullptr;
    float near = 0, critical = 0;
    for (Veh& v : vehicles) {
        if (v.wrecked || (v.team && v.team != tm) || v.hp >= full_hp(v)) continue;
        const float d = apart(phys.transform(v.id).m + 12), c = template_number(v.name, "criticaldamage", 0);
        if (d > (reach + v.len) * (reach + v.len) || (v.ship && v.hp <= c)) continue;
        if (best && (d >= near || v.len > best->len)) continue;
        best = &v, near = d, critical = c;
    }
    if (!best) return false;
    const float full = full_hp(*best);
    if (!opt.client) best->hp = std::min(full, best->hp + template_number(tmpl, "repairfactor", 0.15f));
    if (source < 0) recover_ = 2, recover_until_ = now + 1, recovered_ = (best->hp - critical) / std::max(1.0f, full - critical);
    return true;
}

void Game::ear_velocity(float out[3]) const {
    std::fill(out, out + 3, 0.0f);
    if (cur >= 0) phys.velocity(vehicles[static_cast<size_t>(cur)].id, out);
    else if (player >= 0 && !player_dead) phys.character_velocity(player, out);
}

std::vector<Game::LoopSound> Game::loop_sounds(float dt) {
    std::vector<LoopSound> out;
    std::vector<int> done;
    auto add = [&](size_t vi) {
        Veh& v = vehicles[vi];
        if (v.wrecked || std::find(done.begin(), done.end(), v.id) != done.end()) return;
        done.push_back(v.id);
        auto& parts = sound_parts_[v.name];
        if (parts.empty()) {  // the tree in Physics' walk order, so occurrences match its joints
            std::map<std::string, int> seen;
            std::function<void(const std::string&, int)> walk = [&](const std::string& n, int depth) {
                auto& ts = con.templates["objecttemplate"];
                auto it = ts.find(lower(n));
                if (it == ts.end() || depth > 12) return;
                const ConObject& o = it->second;
                std::string type = lower(o.type), name = lower(o.name);
                int occ = seen[name]++;
                bool own = std::any_of(o.props.begin(), o.props.end(), [](const auto& p) { return p.first == "loadsoundscript"; });
                if (own && (type == "engine" || type == "animatedbundle" || type == "rotationalbundle" || type == "wing" || type == "landinggear"))
                    parts.push_back({name, type, occ});
                for (auto& [k, a] : o.props)
                    if (k == "addtemplate" && !a.empty()) walk(a[0], depth + 1);
            };
            walk(v.name, 0);
            if (parts.empty()) parts.push_back({"", "", -1});  // marks "looked, none"
        }
        Mat4 m = phys.transform(v.id);
        float speed = std::fabs(phys.speed(v.id)), prev = part_speed_.count(v.id) ? part_speed_[v.id] : speed;
        float accel = dt > 0 ? (speed - prev) / dt : 0.0f;
        part_speed_[v.id] = speed;
        float vel[3];
        phys.velocity(v.id, vel);
        const size_t first = out.size();
        // Mac client Engine::updateSound: the state's size, and the angle of the nose below the horizon over 90 degrees.
        // The state's jumps at a gear change are evened out over about 0.1 s (ours: the original's state is integrated).
        float steer;
        const float state = std::fabs(opt.client ? v.revs : phys.engine(v.id, steer).state);
        v.revs_heard += (state - v.revs_heard) * std::min(1.0f, dt * 10);
        const float dive = std::asin(std::clamp(-m.m[9], 0.0f, 1.0f)) / 1.5707963f;
        for (size_t i = 0; i < parts.size(); ++i) {
            const SoundPart& p = parts[i];
            if (p.tmpl.empty()) continue;
            long long key = static_cast<long long>(v.id) * 256 + static_cast<long long>(i);
            if (p.type == "landinggear") {  // only while it moves (patch 0 going up, 1 down); a new key each way
                if (v.gear_moving > 0) out.push_back({key + (v.gear_down ? 0 : 128), p.tmpl, {m.m[12], m.m[13], m.m[14]}, 0, speed, accel, v.gear_down ? 1 : 0});
                continue;
            }
            float control = 0;
            if (p.type == "engine") {
                control = v.revs_heard;
            } else if (p.type == "rotationalbundle") {  // turning rate from the joint's rotation since the last call
                Mat4 j = phys.joint(v.id, p.tmpl, p.occurrence);
                auto last = part_turn_.find(key);
                if (last != part_turn_.end() && dt > 0) {
                    const float* a = last->second.m;
                    float tr = a[0] * j.m[0] + a[1] * j.m[1] + a[2] * j.m[2] + a[4] * j.m[4] + a[5] * j.m[5] + a[6] * j.m[6] +
                               a[8] * j.m[8] + a[9] * j.m[9] + a[10] * j.m[10];
                    control = std::acos(std::clamp((tr - 1) / 2, -1.0f, 1.0f)) * 57.29578f / dt;
                }
                part_turn_[key] = j;
            }
            out.push_back({key, p.tmpl, {m.m[12], m.m[13], m.m[14]}, control, speed, accel});
        }
        for (size_t i = first; i < out.size(); ++i) std::copy(vel, vel + 3, out[i].vel), out[i].dive = dive;
    };
    if (cur >= 0 && seat == 0) add(static_cast<size_t>(cur));
    for (auto& [ch, s] : strides_)  // falling soldiers: the wind (patch 0) and a scream (patch 1, from 3.3 s)
        if (s.active && s.falling)
            for (int pa = 0; pa < 2; ++pa)
                out.push_back({(1LL << 42) + 2LL * ch + pa, s.tmpl, {s.pos[0], s.pos[1], s.pos[2]}, 0, 0, 0, pa, "soldierfallinghigh.ssc"});
    for (const Bot& b : bots)
        if (!b.dead && b.veh >= 0 && b.vseat == 0) add(static_cast<size_t>(b.veh));
    if (!ambient_found_) {  // placed map objects whose parts loop a script of their own: flags, towers, coastline
        ambient_found_ = true;
        auto& ts = con.templates["objecttemplate"];
        std::function<void(const std::string&, const float*, int)> walk = [&](const std::string& n, const float* at, int depth) {
            auto it = ts.find(lower(n));
            if (it == ts.end() || depth > 8) return;
            std::string type = lower(it->second.type);
            if (type == "objectspawner" || type == "playercontrolobject" || type == "supplydepot") return;  // vehicles; refills are events
            bool own = std::any_of(it->second.props.begin(), it->second.props.end(), [](const auto& p) { return p.first == "loadsoundscript"; });
            if (own && (type == "animatedbundle" || type == "bundle" || type == "areaobject" || type == "simpleobject" || type == "rotationalbundle"))
                ambient_.push_back({lower(it->second.name), {at[0], at[1], at[2]}});
            for (auto& [k, a] : it->second.props)
                if (k == "addtemplate" && !a.empty()) walk(a[0], at, depth + 1);
        };
        for (const ConObject& inst : con.instances) {
            float p[3] = {};
            for (auto& [k, a] : inst.props)
                if (k == "absoluteposition" && !a.empty()) parse_vec3(a[0], p);
            walk(inst.name, p, 0);
        }
    }
    for (size_t i = 0; i < ambient_.size(); ++i) {
        const auto& [tmpl, at] = ambient_[i];
        out.push_back({(1LL << 41) + static_cast<long long>(i), tmpl, {at[0], at[1], at[2]}, 0, 0, 0});
    }
    if (!flying_.empty()) {  // shells and rockets in flight: their projectile template's own script
        std::vector<int> ids;
        std::vector<float> pv;
        phys.projectile_ids(ids);
        phys.projectiles(pv);
        std::map<int, std::string> live;
        for (size_t i = 0; i < ids.size() && 6 * i + 5 < pv.size(); ++i) {
            auto f = flying_.find(ids[i]);
            if (f == flying_.end()) continue;
            const float* q = &pv[6 * i];
            float sp = std::sqrt(q[3] * q[3] + q[4] * q[4] + q[5] * q[5]);
            out.push_back({(1LL << 40) + ids[i], f->second, {q[0], q[1], q[2]}, 0, sp, 0});
            std::copy(q + 3, q + 6, out.back().vel);
            live.insert(*f);
        }
        flying_ = std::move(live);  // forget shots that ended
    }
    return out;
}

// GameServer::handleCollisionLandOrWater. shortcut: what is not the terrain counts as material 0, like most of it.
float Game::fall_damage(int character, const std::string& tmpl) {
    float cos = 1, drop = 0, p[3];
    const float v = phys.take_landing(character, &cos, &drop);
    if (!(v > 8)) return 0;
    phys.character_position(character, p);
    const int m = std::fabs(p[1] - ground(p[0], p[2])) < 0.5f ? ground_material(p[0], p[2]) : 0;
    const float d = damage.damage(m, 40) * fall_share(v, cos, drop) * template_number(tmpl, "speedmod", 0.5f);
    return d > 1 ? d : 0.0f;
}

void Game::open_chute(int character) {
    const auto s = strides_.find(character);
    if (chute_k > 0 && s != strides_.end() && s->second.falling) phys.open_parachute(character, chute_k);
}

// Swimming, ladders, free falls, an open parachute and jumps (animations/AnimationStates{Swim,Climb,Parachute}.con,
// Lb_StandJump / Lb_RunJump): their states replace the walking ones; the swim, ladder and fall states hide the weapon
// (c_AsmHideWeapon). shortcut: one climb cycle (Ladder1, 1B down, Idle1) loops; the start, end and exit states and
// the swim start / end are not played.
bool Game::motion_states(int ch, float forward, SoldierView& v) const {
    auto it = strides_.find(ch);
    if (ch < 0 || it == strides_.end()) return false;
    const Stride& s = it->second;
    auto both = [&](const std::string& m) { v.lower = "lb_" + m, v.upper = "ub_" + m, v.weapon.clear(), v.held_parts = 0; };
    int ladder = phys.character_ladder(ch);
    if (s.swim) both(forward > 0.1f ? "swimforward" : forward < -0.1f ? "swimbackward" : "floating");
    else if (ladder) both(ladder == 1 ? "climbladder1" : ladder == -1 ? "climbladder1b" : "climbladderidle1");
    else if (s.flight) both(s.flight > 0 ? "explosionforward" : "explosionbackward");
    else if (down(ch)) {
        const bool rising = now - s.down_at >= 1;
        both(std::string(s.on_face ? "explosionlandfrontsurvive" : "explosionlandbacksurvive") + (rising ? "standup" : ""));
        v.lower_hold = v.upper_hold = s.down_at + (rising ? 1.0f : 0.0f);
    }
    else if (s.falling) both("parachutefall");
    else if (phys.parachute_open(ch)) v.lower = "lb_parachuteidle";
    else if (!phys.character_on_ground(ch) && now - s.jumped < 1.5f) v.lower = s.moving ? "lb_runjump" : "lb_standjump", v.lower_hold = s.jumped;
    else return false;
    return true;
}

void Game::arm_states(SoldierView& v, const std::string& w, const WeaponDef& def, const Ammo& ammo, float shot, int pose, float raised) const {
    if (ammo.reloading(now)) {
        v.upper = (pose == 2 ? "ub_liereload" : "ub_standreload") + w, v.upper_hold = ammo.reload_until - def.reload;
        v.weapon = "weaponreload" + w, v.weapon_hold = v.upper_hold, v.span = def.reload;
    } else if (now - shot < std::max(0.25f, def.interval * 1.5f)) {  // looping fire states while shots keep coming
        v.upper = (pose == 2 ? "ub_liefire" : "ub_fire") + w;
        v.weapon = "weaponfire" + w;
        // fireOnce weapons (pistols, rifles, bazooka): their fire states play once (c_AsmPlayOnce), from the shot; looped
        // at the clock's phase the pistol's slide could show anywhere in its travel
        if (def.fire_once) v.upper_hold = v.weapon_hold = shot;
    } else if (now - raised < 1) {  // just taken in hand: a second, which a shot cuts short
        v.upper = (pose == 2 ? "ub_lieraiseweapon" : pose == 1 ? "ub_crouchraiseweapon" : "ub_standraiseweapon") + w, v.upper_hold = raised;
    }
    // Empty with no magazine left (an empty one with spares starts reloading): WeaponOutOfAmmo<w>, played once from
    // the last shot and held at its end, locks the pistol's slide / the bolt back.
    if (ammo.rounds == 0 && !ammo.reloading(now)) v.weapon = "weaponoutofammo" + w, v.weapon_hold = shot, v.span = 0;
}

void Game::give_up() {
    if (player < 0 || player_dead || opt.client) return;  // shortcut: not on a server, whose protocol for it is not read
    if (cur >= 0) get_in_out();
    kill_line(nullptr, opt.player_name, team), player_hp = 0, player_dies();
}

// The dedicated server's killPlayer: the dead one's death, and the kill or the team kill (their own death too) of who did it.
void Game::score_death(Tally& victim, int victim_team, const Killer* k) {
    ++victim.deaths, victim.score += game.worth.death;
    if (!k || k->name.empty()) return;
    Tally& by = *tally_of(k->who);
    if (k->team != victim_team) ++by.kills;
    by.score += k->team != victim_team ? game.worth.kill : game.worth.team_kill;
}

void Game::player_dies(int tag, const Killer* k, const float* from, bool head) {
    player_dead = true, player_died_at = game_time(), respawn_at = next_wave(game_time());
    killer_ = k ? k->who : -1;
    phys.character_position(player, player_died);  // the camera stays with the body
    falls(player, player_died, cam.yaw * 57.29578f, posture, from, head);
    score_death(own_tally_, team, k);
    game.death(team, tag, opt.death_cost);
    std::printf("you died\n");
}

// A hurt soldier's voice: SoldierKilled when it dies, else SoldierHitDamage at most once a second
// (SoldierSound.inc setHitDamageFrequency 1.0; its random 0.2 left out).
void Game::voice(int ch, const float pos[3], const std::string& tmpl, int source, bool killed) {
    float& last = strides_[ch].voiced;
    if (!killed && now - last < 1) return;
    last = now;
    sounds.push_back({tmpl, {pos[0], pos[1] + 1.5f, pos[2]}, source, false, false, killed ? "soldierkilled.ssc" : "soldierhitdamage.ssc", 0});
}

// Hits (the original's GameServer::handleCollisionForProjectile, handleExplosion and handleExplosionOnObject): damage =
// hit material vs the armour face met (else the vehicle's material), less at an angle and, for some weapons, far away.
// The explosion material (material2) hits everything else within the projectile's radius, falling off linearly to 0 at
// its edge; a soldier (material 40, whatever part) by how much of it the explosion sees. Damage to the shooter's own team (shots carry the shooter's team as their tag) is scaled
// by the friendly-fire ratio, as the dedicated server's GameServer::calcDamage: a soldier, or a vehicle with a crew of
// that team; an empty vehicle takes it all. shortcut: the four ratios (soldier, vehicle, each direct and splash) are one.
int hit_side(const Mat4& at, const float from[3]) {
    float ahead = 0, right = 0;
    for (int i = 0; i < 3; ++i) right += at.m[i] * (from[i] - at.m[12 + i]), ahead += at.m[8 + i] * (from[i] - at.m[12 + i]);
    return static_cast<int>(std::lround(std::atan2(right, ahead) * 4 / 3.14159265f) + 8) % 8;
}

// How a soldier dies (the original's BFSoldier::handleDamage), and its body falls on.
void Game::falls(int ch, const float pos[3], float yaw, int pose, const float* from, bool head) {
    Stride& s = strides_[ch];
    const float a = yaw / 57.29578f;
    const bool behind = from && (from[0] - pos[0]) * std::sin(a) + (from[2] - pos[2]) * std::cos(a) < 0;
    s.death = phys.parachute_open(ch) ? "parachutedie" : phys.character_swimming(ch) ? "dieswim" : s.falling ? "diehitground"
            : pose == 2 ? "dielie" : pose == 1 ? (behind ? "diebackcrouch" : "diechestcrouch")
            : head ? "diehead" : rng() % 4 == 0 ? "dieslow" : behind ? "diebackstand" : "diecheststand";
    s.dead_at = now;
    phys.drop_body(ch);
}

bool Game::down(int ch) const {
    const auto s = strides_.find(ch);
    return s != strides_.end() && now - s->second.down_at < 3;  // ExplosionLand...Survive at 1 cycle a second, ...StandUp at 0.5
}

// BFSoldier::handleDamage: struck on the chest or in the back, only the upper body shows it. shortcut: nobody lets go
// of a ladder for it.
void Game::flinch(int ch, const float pos[3], float yaw, int pose, const float* from) {
    Stride& s = strides_[ch];
    const float a = yaw / 57.29578f;
    const bool behind = from && (from[0] - pos[0]) * std::sin(a) + (from[2] - pos[2]) * std::cos(a) < 0;
    s.hit_at = now, s.hit = pose == 2 ? "hitlie" : std::string(behind ? "hitback" : "hitchest") + (pose == 1 ? "crouch" : "stand");
}

void Game::flinching(int ch, float shot, SoldierView& v) const {
    const auto s = strides_.find(ch);
    if (s != strides_.end() && now - s->second.hit_at < 1 && shot < s->second.hit_at) v.upper = "ub_" + s->second.hit, v.upper_hold = s->second.hit_at, v.span = 0;
}

void Game::bodies() {
    if (opt.client) return;  // show_fall()
    auto fly = [&](int ch, float yaw, bool dead) {
        Stride& s = strides_[ch];
        const bool down = phys.character_on_ground(ch) || phys.character_swimming(ch);
        if (s.flight && down && now - s.thrown > 0.1f) {
            if (dead) s.death = s.flight > 0 ? "explosionlandfront" : "explosionlandback", s.dead_at = now;
            else if (!phys.character_swimming(ch)) s.down_at = now, s.on_face = s.flight > 0;
            s.flight = 0;
        } else if (!s.flight && now - s.thrown < 0.2f && !phys.parachute_open(ch)) {  // above 8 m/s, as BFSoldier::handleUpdate
            float v[3];
            phys.character_velocity(ch, v);
            if (std::hypot(v[0], v[1], v[2]) > 8) s.flight = v[0] * std::sin(yaw) + v[2] * std::cos(yaw) > 0 ? 1 : -1;
        }
    };
    if (player >= 0 && cur < 0 && (!player_dead || player_life_)) {
        if (player_dead) phys.character_position(player, player_died);
        fly(player, cam.yaw, player_dead);
    }
    for (Bot& b : bots)
        if (b.veh < 0 && b.life) {
            if (b.dead) phys.character_position(b.ch, b.pos);
            fly(b.ch, b.yaw / 57.29578f, b.dead);
        }
}

void Game::death_view(int ch, float at, SoldierView& v) const {
    const auto it = strides_.find(ch);
    const int flight = it == strides_.end() ? 0 : it->second.flight;
    const std::string how = flight > 0 ? "explosionforward" : flight < 0 ? "explosionbackward" : it == strides_.end() ? "diecheststand" : it->second.death;
    v.lower = "lb_" + how, v.upper = "ub_" + how, v.weapon.clear(), v.held_parts = 0;
    if (flight) return;
    if (at < 0 || opt.shot) v.hold = -1000;
    else v.lower_hold = v.upper_hold = at;
}

void Game::hurt(Bot& b, float d, int tag, const Killer* k, const float* from, bool head) {
    if (opt.client) return;  // the server says who is hurt
    if (b.human && from && d > 0) {
        Mat4 at = rotation_ypr(b.yaw, 0, 0);
        std::copy(b.pos, b.pos + 3, at.m + 12);
        struck_.push_back({static_cast<int>(&b - bots.data()), hit_side(at, from), std::min(1.0f, d / hitpoints(b.tmpl))});
    }
    if (d > 0 && k && !k->name.empty() && k->team != b.team) b.hit_by = k->who, b.hit_until = game_time() + 5, b.under.shot(game_time(), 50);  // ours: it knows who
    b.hp -= d;
    voice(b.ch, b.pos, b.tmpl, static_cast<int>(&b - bots.data()), b.hp <= 0);
    if (b.hp > 0 && d > 0 && b.veh < 0) flinch(b.ch, b.pos, b.yaw, b.posture, from);
    if (b.hp > 0) return;
    b.dead = true, b.died_at = game_time();
    b.killer = k ? k->who : -1, b.killed_with = k ? k->weapon : "", b.zoomed = false;
    phys.character_position(b.ch, b.pos);
    falls(b.ch, b.pos, b.yaw, b.posture, from, head);
    game.death(b.team, tag);
    score_death(b.tally, b.team, k);
    ++deaths[static_cast<size_t>(std::clamp(b.team, 0, 2))];
    if (tag == team) std::printf("%s (team %d) killed\n", b.tmpl.c_str(), b.team);
    kill_line(k, b.name, b.team);
}

void Game::wreck(Veh& v) {
    v.wrecked = true, v.wrecked_at = now, ++wrecks;
    const Mat4 m = phys.transform(v.id);
    for (const Veh::ArmorFx& fx : v.armor_fx)
        if (fx.below == 0) effect(fx.effect, m.m + 12);
}

void Game::apply_hits() {
    auto ff = [&](int tag, int target_team) { return tag == target_team ? opt.friendly_fire : 1.0f; };
    auto hurt_player = [&](float d, int tag, const Killer* k = nullptr, const float* from = nullptr, bool head = false) {
        if (opt.client) return;
        if (cur >= 0 && d >= player_hp) get_in_out();  // shot in his seat, he falls beside it
        player_hp -= d;
        std::printf("you are hit: %.1f hp left\n", std::max(0.0f, player_hp));
        float p[3];
        phys.character_position(player, p);
        voice(player, p, soldier_tmpl, -1, player_hp <= 0);
        if (cur < 0 && player_hp > 0) flinch(player, p, cam.yaw * 57.29578f, posture, from);
        if (player_hp <= 0) kill_line(k, opt.player_name, team), player_dies(tag, k, from, head);
    };
    auto hurt_bot = [&](Bot& b, float d, int tag, const Killer* k, const float* from, bool head = false) {
        if (!opt.client && b.veh >= 0 && d >= b.hp) leave(b);  // as the player
        hurt(b, d, tag, k, from, head);
    };
    auto hurt_vehicle = [&](size_t i, float d, int armour, int tag, const Killer* k, const float* from) {
        Veh& v = vehicles[i];
        if (opt.client) return;
        for (const Seat& st : v.seats)  // the crew is told of it too
            if (st.who >= 0 && bots[static_cast<size_t>(st.who)].human && from && d > 0)
                struck_.push_back({st.who, hit_side(phys.transform(v.id), from), std::min(1.0f, d / hitpoints(v.name))});
        // Harm nobody did (a crash, fire, water) is the doing of who hit it in the 2 s before (Armor::setLastHitPlayer)
        if (k) v.hit_by = *k, v.hit_tag = tag, v.hit_until = now + 2;
        else if (now < v.hit_until) k = &v.hit_by, tag = v.hit_tag;
        v.hp -= d;
#ifndef NDEBUG  // Debug builds only: hundreds of hits per battle flood the console
        std::printf("hit %s (armour %d): %.1f damage, %.1f hp left\n", v.name.c_str(), armour, d, std::max(0.0f, v.hp));
#else
        static_cast<void>(armour);
#endif
        if (v.hp > 0) return;
        wreck(v);
        std::printf("%s destroyed\n", v.name.c_str());
        for (Seat& st : v.seats)
            if (st.who >= 0) {
                Bot& cb = bots[static_cast<size_t>(st.who)];
                leave(cb);
                hurt(cb, 1e6f, tag, k);
            }
        if (static_cast<int>(i) == cur && player >= 0) get_in_out(), kill_line(k, opt.player_name, team), player_dies(tag, k);  // the crew dies with it
        phys.drive(v.id, 0, 0);
    };
    for (const Physics::Hit& h : phys.take_hits()) {
        for (Bot& b : bots)
            if (!b.dead && !b.human && b.veh < 0 && b.team != h.tag && std::hypot(h.pos[0] - b.pos[0], h.pos[1] - b.pos[1], h.pos[2] - b.pos[2]) < 10) b.under.shot(now, 5);
        if (auto th = thrown_.find(h.shot); th != thrown_.end()) th->second.exploded = true;
        if (auto fx = end_effects.find(h.shot); fx != end_effects.end()) {
            effect(fx->second, h.pos);
            end_effects.erase(fx);
        } else {  // the MaterialManager's effect for what it hit: ricochets, blood, shell explosions
            // shortcut: a static object counts as the ground material under it (hits do not carry the face material)
            int target = h.character >= 0 ? (h.height > 1.45f ? 40 : h.height > 0.85f ? 41 : 42) : ground_material(h.pos[0], h.pos[2]);
            for (const Veh& v : vehicles)
                if (h.vehicle >= 0 && v.id == h.vehicle) target = h.armor >= 0 ? h.armor : v.material;
            std::string fx2 = damage.effect(h.material, target);
            if (fx2.empty() && h.material2 >= 0) fx2 = damage.effect(h.material2, target);
            if (!fx2.empty()) effect(fx2, h.pos);
        }
        bool splash = h.radius > 0 && h.material2 >= 0;
        auto who = killers_.find(h.shot);
        const Killer* k = who == killers_.end() ? nullptr : &who->second;
        // A shot comes from who fired it, a blast from where it went off
        const float* shooter = k && k->who >= 0 ? bots[static_cast<size_t>(k->who)].pos : h.pos;
        // Who shot is told of a direct hit, by a mark on the crosshair: not of a blast, nor of a vehicle nobody has
        // (the original's GameServer::giveDamage)
        auto mark = [&](float d) {
            if (opt.client || d <= 0.01f || !k || k->name.empty()) return;
            if (k->who < 0) mark_hit();
            else if (bots[static_cast<size_t>(k->who)].human) marks_.push_back(k->who);
        };
        const float flown = k ? std::hypot(h.pos[0] - k->from[0], h.pos[1] - k->from[1], h.pos[2] - k->from[2]) : 0;
        const float range = k ? range_share(k->min_damage, k->lose_from, k->lose_to, flown) : 1;
        // The angle does not count on soldiers: their angleMod is 1 (CommonSoldierData.inc)
        auto direct = [&](int target) { return damage.damage(h.material, target) * range; };
        // Body part by hit height: head 40, chest 41, limbs 42 (setSkeletonCollisionBone materials).
        // shortcut: heights stand in for the bones; arms count as chest.
        int part = h.height > 1.45f ? 40 : h.height > 0.85f ? 41 : 42;
        if (h.character >= 0 && h.character == player) {
            float hh = cur >= 0 ? h.height : h.height * 1.8f / (posture == 2 ? 0.7f : posture == 1 ? 1.2f : 1.8f);  // as if standing
            part = hh > 1.45f ? 40 : hh > 0.85f ? 41 : 42;
            if (!player_dead) hurt_player(direct(part) * ff(h.tag, team), h.tag, k, shooter, part == 40);
        } else if (h.character >= 0) {
            for (Bot& b : bots)
                if (b.ch == h.character && !b.dead) {
                    float hh = h.height * 1.8f / body_height(b.posture);  // as if standing
                    const float d = direct(hh > 1.45f ? 40 : hh > 0.85f ? 41 : 42);
                    mark(d);
                    hurt_bot(b, d * ff(h.tag, b.team), h.tag, k, shooter, part == 40);
                }
        } else if (h.vehicle >= 0) {
            for (size_t i = 0; i < vehicles.size(); ++i)
                if (vehicles[i].id == h.vehicle && !vehicles[i].wrecked) {
                    int target = h.armor >= 0 ? h.armor : vehicles[i].material;
                    const VehicleDef* def = def_for(vehicles[i].name);
                    const float d = direct(target) * angle_share(h.cos, def ? def->angle_mod : 0);
                    if (vehicles[i].team) mark(d);
                    hurt_vehicle(i, d * ff(h.tag, vehicles[i].team), target, h.tag, k, shooter);
                }
        }
        for (Target& tg : targets_) {  // objective targets: a hit on (or within 0.5 m of) the box, and the blast
            float d = target_distance(tg, h.pos), dmg = d < 0.5f ? direct(tg.material) : 0.0f;
            if (splash && d < h.radius) dmg += damage.damage(h.material2, tg.material) * (1 - d / h.radius);
            hurt_target(tg, dmg);
        }
        if (!splash) continue;
        float blast[3];  // off the surface, so that this does not hide it
        for (int i = 0; i < 3; ++i) blast[i] = h.pos[i] + 0.1f * h.normal[i];
        auto falloff = [&](const float q[3], float lift) {
            const float d[3] = {q[0] - blast[0], q[1] + lift - blast[1], q[2] - blast[2]};
            return blast_share(d, h.radius, k ? k->y_mod : 1);
        };
        auto soldier = [&](int ch, const float feet[3], int pose, int aboard = -1) {
            float f = ch == h.character ? 0 : falloff(feet, 1);
            if (f <= 0) return 0.0f;
            const Exposure e = exposure(pose);
            int seen = 0;
            for (int i = 0; i < e.count; ++i) {
                const float to[3] = {feet[0] + e.points[i][0], feet[1] + 1 + e.points[i][1], feet[2]};
                seen += phys.line_of_sight(blast, to, -1, ch, aboard) && (aboard < 0 || !phys.shielded(aboard, blast, to));
            }
            return f * static_cast<float>(seen) * e.each;
        };
        // It throws what it hurts: an acceleration for one step of 1/30 s (the original's GameServer::handleExplosionOnObject)
        if (player >= 0 && !player_dead && (cur >= 0 || h.character != player)) {  // GameClient::handleExplosion: anyone it reaches
            float q[3];
            phys.character_position(player, q);
            if (cur >= 0) std::copy_n(phys.transform(vehicles[static_cast<size_t>(cur)].id).m + 12, 3, q);
            if (std::hypot(q[0] - blast[0], q[1] + (cur < 0) - blast[1], q[2] - blast[2]) < h.radius) blasted_ = true;
        }
        const float force = (k ? k->force : 150) / 30;
        auto way = [&](const Mat4& at, bool man, float out[3]) {
            const float d[3] = {at.m[12] - blast[0], (at.m[13] - blast[1]) * (k ? k->y_mod : 1), at.m[14] - blast[2]};
            const float part = std::hypot(d[0], d[1], d[2]) / h.radius;
            blast_way(d, at, man ? 5 * std::max(0.0f, 1 - part) : -1, out);
            return !man || part <= 0.5f;
        };
        auto throw_man = [&](int ch, const float feet[3], float yaw, float share) {
            float by[3];
            if (opt.client || share <= 0 || !way(translate(feet[0], feet[1] + 1, feet[2]) * rotation_ypr(yaw, 0, 0), true, by)) return;
            for (float& x : by) x *= std::min(force * share, 10.0f);
            phys.push_character(ch, by), strides_[ch].thrown = now;
        };
        if (player >= 0 && !player_dead && cur < 0) {
            float q[3];
            phys.character_position(player, q);
            const float f = soldier(player, q, posture), d = damage.damage(h.material2, 40);
            if (d > 0) throw_man(player, q, cam.yaw * 57.29578f, f * ff(h.tag, team));
            if (f > 0) hurt_player(damage.damage(h.material2, 40) * f * ff(h.tag, team), h.tag, k, h.pos);
        }
        for (Bot& b : bots)
            if (!b.dead && b.veh < 0)  // crews are inside their vehicle
                if (float f = soldier(b.ch, b.pos, b.posture) * ff(h.tag, b.team), d = damage.damage(h.material2, 40); f * d > 0) {
                    throw_man(b.ch, b.pos, b.yaw, f);
                    hurt(b, d * f, h.tag, k, h.pos);
                }
        for (size_t i = 0; i < vehicles.size(); ++i)  // crews in seats that show them; those inside are safe
            for (size_t n = 0; n < vehicles[i].seats.size(); ++n) {
                const Seat* st = shown_seat(static_cast<int>(i), static_cast<int>(n));
                if (!st || st->who == -2) continue;
                const Mat4 at = seated(static_cast<int>(i), *st);
                const int who = st->who;
                const float f = soldier(who == -1 ? player : bots[static_cast<size_t>(who)].ch, at.m + 12, 0, vehicles[i].id);
                if (f <= 0) continue;
                const float d = damage.damage(h.material2, 40) * f;
                if (who == -1) hurt_player(d * ff(h.tag, team), h.tag, k, h.pos);
                else hurt_bot(bots[static_cast<size_t>(who)], d * ff(h.tag, bots[static_cast<size_t>(who)].team), h.tag, k, h.pos);
            }
        for (size_t i = 0; i < vehicles.size(); ++i) {
            if (vehicles[i].wrecked || vehicles[i].id == h.vehicle) continue;
            Mat4 m = phys.transform(vehicles[i].id);
            float q[3] = {m.m[12], m.m[13], m.m[14]};
            const float f = falloff(q, 0), d = damage.damage(h.material2, vehicles[i].material) * f * ff(h.tag, vehicles[i].team);
            if (f <= 0) continue;
            if (const VehicleDef* def = def_for(vehicles[i].name); def && d > 0 && !opt.client) {
                float by[3];
                way(m, false, by);
                for (float& x : by) x *= std::min(force * f * def->push_mod, def->push_max / 30);
                phys.push_vehicle(vehicles[i].id, blast, by);
            }
            hurt_vehicle(i, d, vehicles[i].material, h.tag, k, h.pos);
        }
    }
    if (opt.client) return void(phys.take_crashes());
    // Hull impacts, as the Mac client's GameServer::handleCollisionLandOrWater (read from the decompilation):
    // damage(ground material, vehicle material) x speed^2 x |cos|^k x speedMod, k = 2 in water (material 1), 3 on land,
    // where under 1 hit point does nothing. Static objects by the face hit. shortcut: the Armor flag that allows water
    // impacts is unidentified; only aircraft take them (the table's water against light armour, ~800, would wreck a
    // Willys driving into the shallows).
    const auto driver = [&](const Veh& v) {  // whoever drives it, with the vehicle as the weapon
        Killer k{"", display(v.name), v.team};
        if (!v.seats.empty() && v.seats[0].who != -2) k.name = v.seats[0].who == -1 ? opt.player_name : bots[static_cast<size_t>(v.seats[0].who)].name, k.who = v.seats[0].who;
        return k;
    };
    for (const Physics::Crash& c : phys.take_crashes())
        for (size_t i = 0; i < vehicles.size(); ++i) {
            Veh& v = vehicles[i];
            if (v.id != c.vehicle || v.wrecked) continue;
            const VehicleDef* d = def_for(v.name);
            if (c.other >= 0) {  // rammed (handleCollisionObjectVsObject). shortcut: materials of the vehicles, not of the faces that met
                const auto o = std::find_if(vehicles.begin(), vehicles.end(), [&](const Veh& x) { return x.id == c.other; });
                if (o == vehicles.end()) continue;
                const float hit = damage.damage(o->material, v.material) * c.speed * c.speed * (d ? d->speed_mod : 0.05f) * angle_share(c.cos, d ? d->angle_mod : 0);
                const Killer k = driver(*o);
                if (hit > 1) std::printf("%s rammed by %s at %.1f m/s: %.0f damage\n", v.name.c_str(), o->name.c_str(), c.speed, hit);
                if (hit > 1) hurt_vehicle(i, hit * (o->team ? ff(o->team, v.team) : 1), v.material, o->team, k.name.empty() ? nullptr : &k, nullptr);
                continue;
            }
            int ground = c.water ? 1 : c.material >= 0 ? c.material : ground_material(c.pos[0], c.pos[2]);
            if (ground == 1 && !v.plane) continue;  // water (also terrain painted water): aircraft only
            float hit = damage.damage(ground, v.material) * c.speed * c.speed * std::pow(c.cos, c.water ? 2.0f : 3.0f) * (d ? d->speed_mod : 0.05f);
            if (c.water ? hit > 0 : hit > 1) hurt_vehicle(i, hit, v.material, 0, nullptr, nullptr);  // no direction told
        }
    // Badly damaged it burns down, on its back it breaks up, under water it drowns: once a second
    for (size_t i = 0; i < vehicles.size(); ++i) {
        Veh& v = vehicles[i];
        if (v.wrecked || now - v.loss_at < 1) continue;
        v.loss_at = now;
        const Mat4 m = phys.transform(v.id);
        const bool down = !v.fixed && m.m[13] - 2 * v.len < ground(m.m[12], m.m[14]) && phys.touching(v.id);
        if (const float d = v.loss.second(v.hp, m.m[5], down, m.m[13] < info.water_level); d > 0) hurt_vehicle(i, d, v.material, 0, nullptr, nullptr);
        // Left alone away from its spawner it falls apart, and comes back there
        const bool crewed = std::any_of(v.seats.begin(), v.seats.end(), [](const Seat& st) { return st.who != -2; });
        v.used |= crewed;
        // shortcut: only once somebody has used it; what a moving ship carries away from its spawner here is on it in the original
        if (v.wrecked || v.respawn_max < 0 || !v.used) continue;
        const auto within = [&](const float* p, float d) { return std::hypot(p[0] - m.m[12], p[1] - m.m[13], p[2] - m.m[14]) < d; };
        bool attended = crewed;
        if (float p[3]; player >= 0 && !player_dead && cur < 0) phys.character_position(player, p), attended |= within(p, v.len);
        for (const Bot& b : bots) attended |= !b.dead && b.veh < 0 && within(b.pos, v.len);
        if (const float d = v.lost.second(within(v.start.m + 12, v.lost.distance), attended, outside(m.m[12], m.m[14])); d > 0)
            hurt_vehicle(i, d, v.material, 0, nullptr, nullptr);
    }
    // Out of the world: the vehicle somebody is in takes it, once for each of its crew
    if (now - outside_at_ >= 1) {
        outside_at_ = now;
        const auto loss = [&](int veh, const float* pos, int& since) {
            const Mat4 m = veh >= 0 ? phys.transform(vehicles[static_cast<size_t>(veh)].id) : translate(pos[0], pos[1], pos[2]);
            const float d = outside_second(outside(m.m[12], m.m[14]), since);
            if (d > 0 && veh >= 0) hurt_vehicle(static_cast<size_t>(veh), d, vehicles[static_cast<size_t>(veh)].material, 0, nullptr, nullptr);
            return veh >= 0 ? 0.0f : d;
        };
        if (player >= 0 && !player_dead) {
            float p[3];
            phys.character_position(player, p);
            if (const float d = loss(cur, p, outside_s_); d > 0) hurt_player(d, 0);
        } else outside_s_ = 0;
        for (Bot& b : bots)
            if (b.dead) b.outside_s = 0;
            else if (const float d = loss(b.veh, b.pos, b.outside_s); d > 0) hurt(b, d, 0, nullptr, nullptr);
    }
    // Run over: a soldier on foot inside a moving vehicle's hull box (grown 0.4 m), ahead of its motion, takes
    // material damage x speed^2 x its speedMod from 8 m/s relative to it (its own speed counts beyond 8 m/s only), once a
    // second; credited to the crew's team (handleCollisionObjectVsObject). shortcut: boxes instead of the hull shape, met
    // squarely, and no more for a fall onto it.
    std::vector<std::pair<int, Bot*>> walkers;  // character ids on foot; nullptr: the player
    if (player >= 0 && cur < 0 && !player_dead) walkers.push_back({player, nullptr});
    for (Bot& b : bots)
        if (!b.dead && b.veh < 0) walkers.push_back({b.ch, &b});
    for (const Veh& v : vehicles) {
        if (v.wrecked) continue;
        float vel[3];
        phys.velocity(v.id, vel);
        if (vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2] < 9) continue;
        const VehicleDef* d = def_for(v.name);
        if (!d || d->hull.size() < 3) continue;
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (size_t k = 0; k + 2 < d->hull.size(); k += 3)
            for (int a = 0; a < 3; ++a) lo[a] = std::min(lo[a], d->hull[k + a]), hi[a] = std::max(hi[a], d->hull[k + a]);
        Mat4 m = phys.transform(v.id);
        for (auto& [ch, bot] : walkers) {
            float p[3], cv[3];
            phys.character_position(ch, p);
            phys.character_velocity(ch, cv);
            float rv[3] = {vel[0] - cv[0], vel[1] - cv[1], vel[2] - cv[2]};
            float sp = std::sqrt(rv[0] * rv[0] + rv[1] * rv[1] + rv[2] * rv[2]);
            if (sp < 8) continue;
            float r[3] = {p[0] - m.m[12], p[1] - m.m[13], p[2] - m.m[14]}, l[3];
            for (int a = 0; a < 3; ++a) l[a] = m.m[4 * a] * r[0] + m.m[4 * a + 1] * r[1] + m.m[4 * a + 2] * r[2];  // into the hull frame
            bool inside = l[0] > lo[0] - 0.4f && l[0] < hi[0] + 0.4f && l[2] > lo[2] - 0.4f && l[2] < hi[2] + 0.4f && l[1] > lo[1] - 1.8f && l[1] < hi[1] + 0.4f;
            if (!inside || phys.rides(ch, v.id) || r[0] * rv[0] + r[1] * rv[1] + r[2] * rv[2] <= 0) continue;
            auto last = run_over_at_.find(ch);
            if (last != run_over_at_.end() && now - last->second < 1) continue;
            run_over_at_[ch] = now;
            const auto along = [&](const float* a) { return std::fabs(a[0] * rv[0] + a[1] * rv[1] + a[2] * rv[2]) / sp; };
            const float speed = along(vel) + std::max(0.0f, along(cv) - 8);
            const float hit = damage.damage(v.material, 41) * speed * speed * template_number(bot ? bot->tmpl : soldier_tmpl, "speedmod", 0.05f);
            if (hit <= 1) continue;
            std::printf("run over by %s at %.1f m/s: %.0f damage\n", v.name.c_str(), sp, hit);
            const Killer rk = driver(v);
            if (bot) hurt(*bot, hit * ff(v.team, bot->team), v.team, &rk, m.m + 12);
            else hurt_player(hit * ff(v.team, team), v.team, &rk);
        }
    }
}

// AI (shortcut: no squads, no strategic AI; numbers guessed; routes and vehicles: see route() and the crew code below). Every 0.3 s a bot picks the nearest
// opponent (bot or player) in its view (in_view, sight_); with one it turns, waits 0.7 s and fires its kit weapon in
// bursts of one or two with aim_error plus the weapon's deviation. Otherwise it runs (its share of kRunSpeed) straight
// for the nearest flag its team does not hold (main bases cannot change hands) and waits there. The dead come back after 10 s (the
// player after 3) on a spawn point their team owns. Then the flags and tickets move on. t: game time.
// Bots as crew. shortcut: all numbers guessed; large ships only manned, never sailed; seats by order, not EntryPoint.
void Game::seat_point(const Veh& v, size_t s, float out[3]) const {
    Mat4 m = phys.transform(v.id);
    const float* p = v.seats[s].pos;
    for (int i = 0; i < 3; ++i) out[i] = m.m[i] * p[0] + m.m[4 + i] * p[1] + m.m[8 + i] * p[2] + m.m[12 + i];
    out[1] += 1.0f;  // the head over the seat
}

const Game::Seat* Game::shown_seat(int veh, int s) const {
    if (veh < 0 || s < 0) return nullptr;
    const Veh& v = vehicles[static_cast<size_t>(veh)];
    const Seat& st = v.seats[static_cast<size_t>(s)];
    return v.wrecked || !st.show ? nullptr : &st;
}

// The SeatObject marks the pelvis: the model's origin goes the pose's pelvis height below it (sitting 0.83 m, standing
// 1.0 m, measured on 3PWillySitLower / 3PStandLower); checked on a Willys: both seated, facing forward.
Mat4 Game::seat_place(const Seat& st) { return st.at * translate(0, st.show == 3 ? -1.0f : -0.83f, 0); }

Mat4 Game::seated(int veh, const Seat& st) const { return phys.transform(vehicles[static_cast<size_t>(veh)].id) * seat_place(st); }

void Game::seat_crews() {
    std::vector<Physics::Seated> crew;
    for (size_t i = 0; i < vehicles.size(); ++i)
        for (size_t n = 0; n < vehicles[i].seats.size(); ++n)
            if (const Seat* st = shown_seat(static_cast<int>(i), static_cast<int>(n)); st && st->who != -2) {
                Seat& s = vehicles[i].seats[n];
                s.at = phys.seat_at(vehicles[i].id, n), std::copy(s.at.m + 12, s.at.m + 15, s.pos);
                crew.push_back({st->who == -1 ? player : bots[static_cast<size_t>(st->who)].ch, vehicles[i].id, seat_place(*st), st->show != 3});
            }
    phys.set_seated(std::move(crew));
}

void Game::refresh_muzzles(Veh& v) {  // as pose() does, for runs that do not draw
    const ObjectPlan& plan = tree_at(v.name, phys.transform(v.id), nullptr, false, [&](const std::string& n, int o) { return phys.joint(v.id, n, o); });
    place_guns(v, plan.nodes, plan.items);
}

// The object's tree at `world`; good until the next call for the same object.
// How far a vehicle reaches; of a mesh, the farthest corner of its box counts (Mac client LocalBoundingBox::calcRadius).
float Game::size_of(const std::string& name) {
    const auto [it, fresh] = sizes_.try_emplace(name, 0.0f);
    if (!fresh) return it->second;
    const ObjectPlan& plan = tree_at(name, Mat4::identity());
    std::vector<float> r(plan.nodes.size());
    for (size_t i = 0; i < plan.items.size(); ++i) {
        const std::string& mesh = plan.items[i].mesh;
        if (mesh.size() < 3 || mesh.compare(mesh.size() - 3, 3, ".sm") != 0 || !vfs.has(mesh)) continue;
        const SmMesh m = sm_parse(vfs.read(mesh));
        float far = 0;
        for (int k = 0; k < 3; ++k) far += std::max(m.bbox[k] * m.bbox[k], m.bbox[k + 3] * m.bbox[k + 3]);
        float& own = r[plan.item_nodes[i]];
        own = std::max(own, std::sqrt(far));
    }
    return it->second = reach(plan.nodes, std::move(r));
}

const ObjectPlan& Game::tree_at(const std::string& name, const Mat4& world, bool (*hide)(const std::string&), bool wreck, const JointFn& joint) {
    const auto [it, anew] = plans_.try_emplace({name, hide, wreck});
    if (anew) it->second = plan_object(con, vfs, name, skipped, hide, wreck);
    it->second.place(world, joint);
    return it->second;
}

// Seats may hold the same weapon (a destroyer's front and rear turrets): each takes its own visit of the template.
void Game::place_guns(Veh& v, const std::vector<Node>& nodes, const std::vector<DrawItem>& parts) {
    std::map<std::string, int> seen;
    for (const Node& n : nodes) {
        if (n.type != "firearms") continue;
        const int nth = seen[n.name]++;
        for (Seat& st : v.seats)
            for (Gun& g : st.guns)
                if (g.nth == nth && g.def.name == n.name) g.at = n.world, g.placed = true;
    }
    for (Seat& st : v.seats) {
        const auto g = std::find_if(st.guns.begin(), st.guns.end(), [](const Gun& x) { return !x.alt; });
        if (g == st.guns.end() || !g->placed) continue;
        st.muzzle = g->at;
        st.has_muzzle = st.has_muzzle || std::any_of(parts.begin(), parts.end(), [&](const DrawItem& d) { return d.owner == g->def.name; });
    }
}

// A bot with nothing to shoot boards a vehicle within 10 m: an empty land vehicle's driver seat, or a free armed
// seat of one its team already crews. Checked every 3 s.
void Game::board(Bot& b, float t) {
    if (t < b.board_at || game.carrying(static_cast<int>(&b - bots.data())) >= 0) return;  // flag carriers stay on foot
    b.board_at = t + 3;
    for (size_t vi = 0; vi < vehicles.size(); ++vi) {
        Veh& v = vehicles[vi];
        bool boat = troop_boat(v), big = v.ship && !boat;
        // A stationary gun only with someone to shoot at: man_gun()
        if (v.wrecked || v.fixed || (v.team && v.team != b.team)) continue;
        Mat4 m = phys.transform(v.id);
        float dx = m.m[12] - b.pos[0], dz = m.m[14] - b.pos[2];
        if (dx * dx + dz * dz > (10 + v.len) * (10 + v.len) || v.hp <= v.loss.critical || (!v.ship && m.m[5] < kTipped)) continue;
        int s = -1, aboard = 0;
        for (const Seat& st : v.seats) aboard += st.who != -2;
        if (v.seats[0].who == -2 && !v.team && !big) s = 0;
        // Landing craft also take passengers. Larger ships (gunboats, destroyers, carriers) are not sailed: bots man
        // their guns from within 10 m of the seat, at most 2 a ship (shortcut: guessed, so most stay in the fight).
        for (size_t k = 1; k < v.seats.size() && s < 0 && (v.team || big) && (!big || aboard < 2); ++k) {
            if (v.seats[k].who != -2 || (!boat && v.seats[k].weapon.name.empty())) continue;
            float q[3];
            seat_point(v, k, q);
            float sx = q[0] - b.pos[0], sy = q[1] - b.pos[1], sz = q[2] - b.pos[2];
            if (!big || sx * sx + sy * sy + sz * sz < 10 * 10) s = static_cast<int>(k);
        }
        if (s < 0) continue;
        if (s == 0 && (t < v.no_pilot_until || (v.plane && !runway_clear(vi)))) continue;
        if (v.plane && s == 0 && want_plane(vi) != static_cast<int>(&b - bots.data()) && want_plane(vi) >= 0) continue;
        b.want_veh = -1, b.airborne = false, b.jams = 0, b.takeoff_heading = std::atan2(m.m[8], m.m[10]), b.takeoff_until = t + 40;
        v.seats[static_cast<size_t>(s)].who = static_cast<int>(&b - bots.data()), v.team = b.team;
        b.veh = static_cast<int>(vi), b.vseat = s, b.path.clear(), b.path_goal = -1, ++boardings;
        phys.set_character_active(b.ch, false), phys.walk(b.ch, 0, 0, false);
        if (phys.set_posture(b.ch, 0)) b.posture = 0;
        return;
    }
    // None at hand: the nearest empty one no other bot walks to, for at most 30 s (guessed). BBChange::calculateUrgency
    // looks within 50 m (BFEnvironment::getHardware) and halves a vehicle's worth out there; one just left is worth
    // little for 15 s. shortcut: the nearest in place
    // of the strongest, and aircraft from 80 m, guessed.
    if (b.want_veh >= 0) return;
    float best = 1e30f;
    for (size_t vi = 0; vi < vehicles.size(); ++vi) {
        const Veh& v = vehicles[vi];
        if (v.wrecked || v.team || v.fixed || v.ship || v.seats.empty() || v.seats[0].who != -2 || v.hp <= v.loss.critical || t < v.no_pilot_until || t - v.left_at < 15) continue;
        const Mat4 m = phys.transform(v.id);
        const float far = std::hypot(m.m[12] - b.pos[0], m.m[14] - b.pos[2]);
        if (far > (v.plane ? 80 : 50) || far >= best || m.m[5] < kTipped || want_plane(vi) >= 0 || (v.plane && !runway_clear(vi))) continue;
        best = far, b.want_veh = static_cast<int>(vi), b.want_until = t + 30;
    }
}

// Stuck: feels for a way, past what never moves, back to the way it was going at least 4 m on; without one, to where the
// map knows a way to its goal. shortcut: one bot at a time; the others side-step meanwhile.
void Game::feel(Bot& b, const float goal[3], float within) {
    // Back where it was: that way led nowhere, one that leads further on
    b.feel_far = std::hypot(b.pos[0] - b.felt_from[0], b.pos[2] - b.felt_from[1]) < 8 ? std::min(b.feel_far * 2, 16.0f) : 4;
    b.felt_from[0] = b.pos[0], b.felt_from[1] = b.pos[2];
    std::set<std::pair<int, int>> ahead;
    float from[2] = {b.pos[0], b.pos[2]}, aim[2] = {goal[0], goal[2]};
    for (size_t k = b.waypoint; k * 2 + 1 < b.path.size(); ++k) {
        const float dx = b.path[k * 2] - from[0], dz = b.path[k * 2 + 1] - from[1], l = std::hypot(dx, dz);
        for (float d = 0; d <= l; d += 0.5f) {
            const float x = from[0] + dx * d / std::max(l, 0.01f), z = from[1] + dz * d / std::max(l, 0.01f);
            if ((k > b.waypoint || b.waypoint > 0) && std::hypot(x - b.pos[0], z - b.pos[2]) > b.feel_far) {
                if (ahead.empty()) aim[0] = x, aim[1] = z;
                ahead.insert({static_cast<int>(x), static_cast<int>(z)});
            }
        }
        from[0] = b.path[k * 2], from[1] = b.path[k * 2 + 1];
    }
    if (within > 0) aim[0] = goal[0], aim[1] = goal[2];
    const std::array<float, 3> at = {goal[0], goal[1], goal[2]};
    const int area = nav_area(nav, goal[0], goal[2]), fine = nav_area(nav_fine, goal[0], goal[2]);
    const float x0 = b.pos[0], z0 = b.pos[2];
    feels_ = static_cast<int>(&b - bots.data()), feels_life_ = b.life, feels_until_ = now + 8;
    feeler_.start(b.pos, aim, [this](const float* p, float dx, float dz, float* to) { return phys.foothold(p, dx, dz, to); },
                  [this, ahead = std::move(ahead), area, fine, x0, z0, at, within, far = b.feel_far](const float* p) {
                      if (within > 0) return std::hypot(p[0] - at[0], p[1] - at[1], p[2] - at[2]) < within ? 2 : 0;
                      bool good = ahead.count({static_cast<int>(p[0]), static_cast<int>(p[2])}) > 0;
                      if (ahead.empty() && std::hypot(p[0] - x0, p[2] - z0) > far)
                          for (const auto& [g, a] : {std::pair(&nav, area), {&nav_fine, fine}})
                              if (const int x = static_cast<int>(p[0] / g->cell), z = static_cast<int>(p[2] / g->cell); a >= 0 && !g->at(x, z))
                                  good = good || g->area[static_cast<size_t>(z) * static_cast<size_t>(g->n) + static_cast<size_t>(x)] == a;
                      return !good ? 0 : std::fabs(p[1] - ground(p[0], p[2])) < 1.5f ? 2 : 1;
                  });
}

// At both shoulders, over what a step climbs. shortcut: 5 m ahead at most, enough past a corner.
bool Game::walkable(const Bot& b, float x, float z) const {
    float dx = x - b.pos[0], dz = z - b.pos[2];
    const float l = std::hypot(dx, dz);
    if (l < 0.1f) return true;
    dx /= l, dz /= l;
    const float far = std::min(l, 5.0f), ex = b.pos[0] + dx * far, ez = b.pos[2] + dz * far;
    for (float side : {-0.35f, 0.35f}) {
        const float a[3] = {b.pos[0] + dz * side, b.pos[1] + 0.6f, b.pos[2] - dx * side};
        const float to[3] = {ex + dz * side, std::max(ground(ex, ez), b.pos[1]) + 0.6f, ez - dx * side};
        if (!phys.line_of_sight(a, to, b.ch, -1, -1)) return false;
    }
    return true;
}

// The original's bots go straight to a stationary gun near them when its strength against the enemies its view reaches is
// above their weapon's, and with no enemy known when it looks to where one of the enemy's areas is
// (calculateVehicleUrgency, setUseNoPathfindingToGetToObject). shortcut: against its one target, by harm done a second in
// place of the AI's own table (setStrength), and within 10 m; it watches for 30 s, guessed.
bool Game::man_gun(Bot& b, float t, const float target[3], int target_veh, bool watch) {
    if (t < b.board_at || game.carrying(static_cast<int>(&b - bots.data())) >= 0) return false;
    if (!watch) b.board_at = t + 1;
    int material = 41;  // a soldier's chest
    for (const Veh& v : vehicles)
        if (v.id == target_veh) material = v.material;
    const auto worth = [&](const WeaponDef& w) {
        return w.name.empty() ? 0.0f : (damage.damage(w.material, material) + (w.material2 >= 0 ? damage.damage(w.material2, material) : 0)) / std::max(w.interval, 0.02f);
    };
    for (size_t vi = 0; vi < vehicles.size(); ++vi) {
        Veh& v = vehicles[vi];
        if (!v.fixed || v.wrecked || v.seats.size() != 1 || v.seats[0].who != -2 || (v.team && v.team != b.team) || v.hp <= v.loss.critical) continue;
        float q[3];
        seat_point(v, 0, q);
        const float near = std::hypot(q[0] - b.pos[0], q[1] - b.pos[1], q[2] - b.pos[2]);
        const float d[3] = {target[0] - q[0], target[1] - q[1], target[2] - q[2]}, far = std::hypot(d[0], d[1], d[2]);
        if (near > 10 || far < 10 || (!watch && far > 250) || worth(v.seats[0].weapon) <= worth(b.weapon)) continue;
        // Whether it turns and tilts that far
        const Mat4 m = phys.transform(v.id);
        const float yaw = std::atan2(m.m[0] * d[0] + m.m[1] * d[1] + m.m[2] * d[2], m.m[8] * d[0] + m.m[9] * d[1] + m.m[10] * d[2]) * 57.29578f;
        const float pitch = std::asin(std::clamp((m.m[4] * d[0] + m.m[5] * d[1] + m.m[6] * d[2]) / far, -1.0f, 1.0f)) * 57.29578f;
        bool turns = false, tilts = false;
        for (const auto& [part, j] : def_for(v.name)->joints)
            for (int i = 0; i < 3; ++i) {
                if (j.speed[i] == 0) continue;
                const bool round = j.mx[i] <= j.mn[i];
                if (j.input[i] == JointDef::LookX) turns |= round || (std::fabs(yaw) < std::max(-j.mn[i], j.mx[i]));
                if (j.input[i] == JointDef::LookY) tilts |= round || (std::fabs(pitch) < std::max(-j.mn[i], j.mx[i]));
            }
        if (!turns || !tilts) continue;
        v.seats[0].who = static_cast<int>(&b - bots.data()), v.team = b.team;
        b.want_veh = -1, b.veh = static_cast<int>(vi), b.vseat = 0, b.path.clear(), b.path_goal = -1, b.manned_at = watch ? t + 20 : t, ++guns_manned;
        std::copy(b.pos, b.pos + 3, b.manned_from);
        // It spawned in the gun (Battle of Britain's radar towers): put there to serve it, and walled in without it
        if (b.walked_at < 0 && near < 5) b.manned_at = 1e9f;
        phys.set_character_active(b.ch, false), phys.walk(b.ch, 0, 0, false);
        if (phys.set_posture(b.ch, 0)) b.posture = 0;
        return true;
    }
    return false;
}

// No other vehicle in the 60 m ahead of a parked aircraft's nose, as wide as both (aircraft parked in a row on a deck
// wait for the one in front). shortcut: straight ahead only, no taxiing round obstacles.
bool Game::runway_clear(size_t vi) const {
    Mat4 m = phys.transform(vehicles[vi].id);
    float fx = m.m[8], fz = m.m[10], fl = std::sqrt(fx * fx + fz * fz);
    if (fl < 1e-3f) return true;
    fx /= fl, fz /= fl;
    for (size_t k = 0; k < vehicles.size(); ++k) {
        if (k == vi || vehicles[k].wrecked) continue;
        Mat4 o = phys.transform(vehicles[k].id);
        float rx = o.m[12] - m.m[12], rz = o.m[14] - m.m[14], along = rx * fx + rz * fz, side = std::fabs(rx * fz - rz * fx);
        if (along > 0 && along < 60 && side < (vehicles[k].len + vehicles[vi].len) * 0.5f) return false;
    }
    return true;
}

int Game::want_plane(size_t vi) const {
    for (size_t i = 0; i < bots.size(); ++i)
        if (bots[i].want_veh == static_cast<int>(vi) && !bots[i].dead) return static_cast<int>(i);
    return -1;
}

void Game::leave(Bot& b) {
    if (b.veh < 0) return;
    Veh& v = vehicles[static_cast<size_t>(b.veh)];
    Seat& st = v.seats[static_cast<size_t>(b.vseat)];
    st.who = -2;
    if (b.vseat == 0) phys.drive(v.id, 0, 0);
    phys.look(v.id, 0, 0, b.vseat);
    float e[3];
    exit_place(v, st, b.manned_from, e);
    phys.place_character(b.ch, e[0], e[1], e[2]);
    phys.set_character_active(b.ch, true);
    run_over_at_[b.ch] = now + 1;  // as the player's exit: not run over by the vehicle it just left
    bool empty = true;
    for (const Seat& s : v.seats) empty = empty && s.who == -2;
    if (empty) v.team = 0, v.left_at = now;
    b.veh = b.vseat = -1;
}

// What an engineer or medic bot goes to mend: of its side's soldiers on foot, or of the standing vehicles of its side or nobody's under 95 % of their hit points, the
// one with the most damage for its distance (Mac client BBMedicAssist::calculateUrgency; its SCurve as a logistic).
// shortcut: within 60 m, and not one on the move; which it knows of, the radio's calls and their weight against its
// other errands are the original's own. The player is a patient as any other (index: the number of bots).
int Game::patient(const Bot& b) const {
    int best = -1;
    float most = 0;
    if (lower(b.wrench.name) != "repairpack") {
        const auto weigh = [&](int who, const float p[3], float part) {
            const float far = std::hypot(p[0] - b.pos[0], p[1] - b.pos[1], p[2] - b.pos[2]);
            if (part >= 0.95f || far > 60) return;
            if (const float worth = (1 + std::exp(-9.3f * (part - 0.5f))) / std::max(far, 1.0f); worth > most) most = worth, best = who;
        };
        for (size_t i = 0; i < bots.size(); ++i)
            if (const Bot& o = bots[i]; &o != &b && !o.dead && o.veh < 0 && o.team == b.team) weigh(static_cast<int>(i), o.pos, o.hp / hitpoints(o.tmpl));
        if (player >= 0 && !player_dead && cur < 0 && team == b.team) {
            float p[3];
            phys.character_position(player, p);
            weigh(static_cast<int>(bots.size()), p, player_hp / hitpoints(soldier_tmpl));
        }
        return best;
    }
    for (size_t i = 0; i < vehicles.size(); ++i) {
        const Veh& v = vehicles[i];
        const float part = v.hp / full_hp(v);
        if (v.wrecked || v.ship || (v.team && v.team != b.team) || part >= 0.95f) continue;
        const Mat4 m = phys.transform(v.id);
        const float x = m.m[12] - b.pos[0], y = m.m[13] - b.pos[1], z = m.m[14] - b.pos[2], far = std::sqrt(x * x + y * y + z * z);
        if (far > 60 || m.m[5] < kTipped || phys.speed(v.id) > 1) continue;
        if (const float worth = (1 + std::exp(-9.3f * (part - 0.5f))) / std::max(far, 1.0f); worth > most) most = worth, best = static_cast<int>(i);
    }
    return best;
}

// Landing craft at the beach, or a vehicle hopelessly stuck: everyone gets out (and boards nothing for a minute).
void Game::disembark(Veh& v, float t) {
    phys.drive(v.id, 0, 0);
    for (Seat& st : v.seats)
        if (st.who >= 0 && !bots[static_cast<size_t>(st.who)].human) {
            Bot& cb = bots[static_cast<size_t>(st.who)];
            leave(cb);
            cb.board_at = t + 60;
        }
}

// The player's landing craft: the bots aboard get out where the bow is in wading depth (our rule: what the original's
// passengers do is unread).
void Game::ashore(Veh& v, float t) {
    Mat4 m = phys.transform(v.id);
    const float* x = v.seats[0].exit;
    float ex = m.m[0] * x[0] + m.m[4] * x[1] + m.m[8] * x[2] + m.m[12], ez = m.m[2] * x[0] + m.m[6] * x[1] + m.m[10] * x[2] + m.m[14];
    if (ground(ex, ez) > info.water_level - 2) disembark(v, t);
}

// A crew member: the driver heads for the flag (tank map route), every armed seat turns its gun onto the target and fires.
void Game::crew(Bot& b, float t, float step, const float* target, int target_veh) {
    Veh& v = vehicles[static_cast<size_t>(b.veh)];
    Seat& st = v.seats[static_cast<size_t>(b.vseat)];
    Mat4 m = phys.transform(v.id);
    std::copy(m.m + 12, m.m + 15, b.pos);
    b.moving = false;
    if (target && !st.weapon.name.empty()) {
        // At soldiers a tank's coaxial gun, at vehicles its cannon: to the original's AI the first is worth 12 against infantry,
        // the second 10 or 12 (setStrength; seven tanks of bf1942 have both), and its drivers hardly fire a shell at them
        const bool coaxial = target_veh < 0 && !v.plane && st.weapon.interval > 1 && !st.alt.name.empty() && st.alt.interval <= 1 && st.alt_ammo.left();
        const WeaponDef& gun = coaxial ? st.alt : st.weapon;
        Ammo& ammo = coaxial ? st.alt_ammo : st.ammo;
        float& next = coaxial ? st.next_alt : st.next_fire;
        if (t >= v.muzzles_at) refresh_muzzles(v), v.muzzles_at = t + 0.1f;
        Mat4 mz = st.has_muzzle ? st.muzzle : m;
        float f[3] = {mz.m[8], mz.m[9], mz.m[10]}, o[3] = {mz.m[12], mz.m[13], mz.m[14]};
        float d[3] = {target[0] - o[0], target[1] - o[1], target[2] - o[2]};
        float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (dist > 1 && fl > 1e-4f) {
            float tof = dist / std::max(gun.velocity, 1.0f);
            d[1] += 0.5f * kGravity * gun.gravity * tof * tof - shot_lift(gun, true) * tof;  // lead the drop
            float yaw_err = std::remainder(std::atan2(d[0], d[2]) - std::atan2(f[0], f[2]), 6.2831853f) * 57.29578f;
            float pitch_err = (std::atan2(d[1], std::sqrt(d[0] * d[0] + d[2] * d[2])) - std::asin(std::clamp(f[1] / fl, -1.0f, 1.0f))) * 57.29578f;
            // Mouse right turns right, mouse down lowers the gun (the player's mapping).
            phys.aim(v.id, yaw_err, -pitch_err, b.vseat);
            float tol = v.plane && b.vseat == 0 ? 6.0f : 3.0f;  // a pilot's fixed guns: a wider cone (guessed)
            if (std::fabs(yaw_err) < tol && std::fabs(pitch_err) < tol && dist < 250 && t >= next && ammo.take(t, gun)) {
                // Automatic weapons in bursts, at aircraft without rest: measured on a retail server, whose gunners hold the trigger
                // for 2 to 7 ticks and rest for a second or several. shortcut: the rest is fitted to the pulls a minute there
                const bool flying = v.plane || std::any_of(vehicles.begin(), vehicles.end(), [&](const Veh& o) { return o.id == target_veh && o.plane; });
                auto some = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(rng); };
                if (t > st.burst_until + 0.3f) st.burst_until = t + some(2, 8) / 30;
                next = t + gun.interval;
                if (gun.interval <= 1 && !flying && next > st.burst_until) next = t + some(0.5f, 10);
                // At soldiers the original's crews stray more, with single shots those of the other seats most (EntryTrigger::execute,
                // EntryTriggerContinously::execute; there 1 by a flag left unread)
                volley(v, static_cast<size_t>(b.vseat), coaxial, b.team, -1, aim_error(opt.ai_skill, t - b.aimed_at, 5, target_veh >= 0 ? 0.0f : gun.interval <= 1 ? 3.0f : b.vseat == 0 ? 10.0f : 30.0f));
                b.last_shot = t;
            }
        }
    } else {
        phys.look(v.id, 0, 0, b.vseat);
    }
    if (v.fixed) {  // left when it has had nothing to shoot at for a while
        if (t - std::max(b.last_shot, b.manned_at) > 10) leave(b), b.board_at = t + 60;
        return;
    }
    // Burning or on its side it is worth less to the original's bots than going on foot (Mac client BBChange), where a
    // soldier can walk (isBailAllowed: not at sea). shortcut: planes are flown to the end.
    if (!v.ship && !v.plane && (v.hp <= v.loss.critical || (m.m[5] < kTipped && phys.touching(v.id)))) return disembark(v, t);
    if (b.vseat != 0) return;
    if (v.plane) return fly(b, t, target);
    // Driving: the nearest flag its team does not hold that its vehicle map connects to (else straight off cliffs
    // toward one it cannot reach); stop 15 m from it. None: where its orders send it, to guard; who drives nothing that
    // shoots gets out there, or at once without orders. Stuck: back out for 2 s.
    bool boat = troop_boat(v);
    const NavGrid& grid = boat ? boat_nav : tank_nav;
    const int here = boat ? -1 : nav_area(grid, b.pos[0], b.pos[2]);
    const ConquestFlag* goal = nullptr;
    float best = 1e30f;
    for (const ConquestFlag& fl : game.flags) {
        float g = (fl.pos[0] - b.pos[0]) * (fl.pos[0] - b.pos[0]) + (fl.pos[2] - b.pos[2]) * (fl.pos[2] - b.pos[2]);
        if (fl.team != b.team && !fl.locked && g < best && (here < 0 || nav_leads(grid, b.pos[0], b.pos[2], fl.pos[0], fl.pos[2]))) best = g, goal = &fl;
    }
    if (!goal && here >= 0 && game.ctf.empty() && std::any_of(game.flags.begin(), game.flags.end(), [&](const ConquestFlag& fl) { return fl.team != b.team && !fl.locked; })) {
        v.no_pilot_until = t + 300;  // as a hopeless vehicle: nobody drives it toward flags it cannot reach
        return disembark(v, t);
    }
    const float* gp = goal ? goal->pos : nullptr;
    int gi = goal ? static_cast<int>(goal - game.flags.data()) : -1;
    float post[3] = {};
    if (!goal && !boat && game.ctf.empty()) {
        const int area = sai_on ? sai.order(static_cast<int>(&b - bots.data())) : -1;
        if (area >= 0) {
            sai.order_position(area, "tank", post);
            std::swap(post[1], post[2]);  // x, z
            if (here < 0 || nav_leads(grid, b.pos[0], b.pos[2], post[0], post[2])) {
                gp = post, gi = static_cast<int>(game.flags.size()) + 1000 + area;
                best = (gp[0] - b.pos[0]) * (gp[0] - b.pos[0]) + (gp[2] - b.pos[2]) * (gp[2] - b.pos[2]);
            }
        }
        const bool armed = std::any_of(v.seats.begin(), v.seats.end(), [](const Seat& s) { return s.who != -2 && !s.weapon.name.empty(); });
        if (!armed && (!gp || best < 15 * 15)) {
            v.no_pilot_until = t + 300;
            return disembark(v, t);
        }
    }
    bool ctf = false;
    for (const CtfFlag& e : game.ctf)  // CTF: drive to the enemy flag's base, and get out there to take it on foot
        if (e.team != b.team) {
            gp = e.base, gi = static_cast<int>(game.flags.size() + 1 + (&e - game.ctf.data())), ctf = true;
            best = (gp[0] - b.pos[0]) * (gp[0] - b.pos[0]) + (gp[2] - b.pos[2]) * (gp[2] - b.pos[2]);
        }
    if (boat && gp && best < 40 * 40) return disembark(v, t);
    if (ctf && best < 15 * 15) return phys.drive(v.id, 0, 0), leave(b), b.board_at = t + 60, void();
    if (!gp || (!boat && (best < 15 * 15 || target))) {  // there, or fighting: hold (landing craft keep going)
        phys.drive(v.id, 0, 0);
        b.check_at = t + 3, b.check_pos[0] = b.pos[0], b.check_pos[1] = b.pos[2];  // standing by choice is no jam
        return;
    }
    bool stuck = false;
    if (t >= b.check_at && t >= b.reverse_until) {  // under 2 m in 3 s
        float mx = b.pos[0] - b.check_pos[0], mz = b.pos[2] - b.check_pos[1];
        stuck = mx * mx + mz * mz < 4;
        if (stuck && b.jams++ == 0) b.jam_pos[0] = b.pos[0], b.jam_pos[1] = b.pos[2];
        if (std::hypot(b.pos[0] - b.jam_pos[0], b.pos[2] - b.jam_pos[1]) > 20) b.jams = 0;  // past it, not only backed off
        b.check_at = t + 3, b.check_pos[0] = b.pos[0], b.check_pos[1] = b.pos[2];
    }
    if (boat && b.jams >= 2) return disembark(v, t);  // beached (or aground): everybody out
    if (b.jams >= 4) {  // hopeless (parked vehicles, rocks): on foot, and no boarding for a minute
        v.no_pilot_until = t + 300, b.jams = 0;  // the crew too: a driverless vehicle keeps its team, nobody would drive it
        return disembark(v, t);
    }
    if (stuck) b.reverse_until = t + 3, b.replan_at = 0;
    if (grid.n > 0 && ways_.room() && (gi != b.path_goal || (stuck && t >= b.replan_at)))
        b.way = ways_.ask({&grid}, b.pos[0], b.pos[2], gp[0], gp[2]), b.way_goal = b.path_goal = gi, b.replan_at = t + 5, b.way_out = false;
    float tx = gp[0], tz = gp[2];
    while (b.waypoint * 2 + 1 < b.path.size()) {
        float wx = b.path[b.waypoint * 2], wz = b.path[b.waypoint * 2 + 1];
        if ((wx - b.pos[0]) * (wx - b.pos[0]) + (wz - b.pos[2]) * (wz - b.pos[2]) > 6 * 6) {
            tx = wx, tz = wz;
            break;
        }
        ++b.waypoint;
    }
    for (const Veh& o : vehicles) {  // a big ship between a landing craft and its goal (the one it hung on): round its nearer end
        if (!boat || !o.ship || o.len < 20) continue;  // shortcut: a clearance for the widest hull (carriers, 22 m to a side), not each ship's own
        const Mat4 s = phys.transform(o.id);
        const float dx = b.pos[0] - s.m[12], dz = b.pos[2] - s.m[14], gx = tx - s.m[12], gz = tz - s.m[14];
        const float side = dx * s.m[0] + dz * s.m[2], along = dx * s.m[8] + dz * s.m[10];
        const float side_to = gx * s.m[0] + gz * s.m[2], along_to = gx * s.m[8] + gz * s.m[10];
        if (std::fabs(side) > 40 || side * side_to >= 0) continue;
        const float crossing = along + (along_to - along) * side / (side - side_to);
        if (std::fabs(crossing) > o.len + 10) continue;
        const float out = std::copysign(45.0f, side), end = std::copysign(o.len + 20, along_to - along);
        tx = s.m[12] + s.m[0] * out + s.m[8] * end, tz = s.m[14] + s.m[2] * out + s.m[10] * end;
        break;
    }
    float heading = std::atan2(m.m[8], m.m[10]), want = std::atan2(tx - b.pos[0], tz - b.pos[2]);
    float err = std::remainder(want - heading, 6.2831853f) * 57.29578f;
    if (t < b.reverse_until) phys.drive(v.id, -1.0f, t < b.reverse_until - 1.5f ? 0.0f : (err > 0 ? -1.0f : 1.0f));  // straight back, then turning
    else phys.drive(v.id, std::fabs(err) < 45 ? 1.0f : 0.3f, std::clamp(err / 30, -1.0f, 1.0f));
    (void)step;
}

// A pilot: full throttle down the runway or deck, pulling up from 30 m/s until 30 m up. Then a bank-to-turn
// autopilot toward the nearest flag its team does not hold, 100 m over the highest ground up to 5 s ahead. A target
// within 60 deg of the nose and 500 m: it points the nose at it (crew() fires the fixed guns once aligned), pulling out
// under 40 m plus 2.5 s of its sink rate. With bombs left and the target on the ground it flies over it level instead.
// Stuck for 12 s (also after coming down) or not up after 40 s: it gets out, and bots leave that aircraft alone for
// 5 minutes (shortcut: no taxiing; parked aircraft facing a wall never get off).
// shortcut: our own controller with guessed gains and heights (the original's AI flight is unread); no landing.
void Game::fly(Bot& b, float t, const float* target) {
    Veh& v = vehicles[static_cast<size_t>(b.veh)];
    Mat4 m = phys.transform(v.id);
    const float X[3] = {m.m[0], m.m[1], m.m[2]}, Z[3] = {m.m[8], m.m[9], m.m[10]}, P[3] = {m.m[12], m.m[13], m.m[14]};
    float speed = phys.speed(v.id), hl = std::sqrt(Z[0] * Z[0] + Z[2] * Z[2]);
    float fx = hl > 1e-3f ? Z[0] / hl : 0, fz = hl > 1e-3f ? Z[2] / hl : 1;
    auto floor_at = [&](float x, float z) { return std::max(ground(x, z), info.water_level); };
    float floor_h = floor_at(P[0], P[2]);
    for (float ahead = 1; ahead <= 5; ++ahead) floor_h = std::max(floor_h, floor_at(P[0] + fx * speed * ahead, P[2] + fz * speed * ahead));
    float alt = P[1] - floor_h;
    float sink = std::max(0.0f, -Z[1] * speed);  // m/s downwards along the nose
    float low = 40 + 2.5f * sink;                // pull out with room for the dive
    if (t >= b.check_at) {  // under 2 m in 3 s, four checks in a row: the take-off failed (or it came down), get out
        float mx = P[0] - b.check_pos[0], mz = P[2] - b.check_pos[1];
        b.jams = mx * mx + mz * mz < 4 ? b.jams + 1 : 0;
        b.check_at = t + 3, b.check_pos[0] = P[0], b.check_pos[1] = P[2];
        if (b.jams >= 4 || (!b.airborne && t > b.takeoff_until))
            return phys.drive(v.id, 0, 0), leave(b), v.no_pilot_until = t + 300, b.board_at = t + 60, b.jams = 0, void();
    }
    b.airborne = b.airborne || alt > 30;
    if (!b.airborne) {  // the take-off run (runway or deck), rudder holding the heading it got in with
        float hold = std::remainder(b.takeoff_heading - std::atan2(fx, fz), 6.2831853f);
        return phys.drive(v.id, 1, std::clamp(hold, -1.0f, 1.0f), speed < 30 ? 0.0f : -0.5f, 0);
    }
    // Objective mode: an attacker with bombs left goes for the nearest standing target (our rule; the original's
    // bombers follow the level's ai/ strategies, unread).
    float objective[3];
    if (const Seat& st0 = v.seats[0]; game.mode == 5 && b.team == attacker_ && !st0.alt.name.empty() && st0.alt_ammo.rounds > 0) {
        float tb = 1e30f;
        for (const Target& tg : targets_) {
            float g = (tg.centre(0) - P[0]) * (tg.centre(0) - P[0]) + (tg.centre(2) - P[2]) * (tg.centre(2) - P[2]);
            if (!tg.down && g < tb) tb = g, objective[0] = tg.centre(0), objective[1] = tg.lo[1], objective[2] = tg.centre(2);
        }
        if (tb < 1e30f) target = objective;
    }
    float goal[3] = {P[0] + fx * 100, P[1], P[2] + fz * 100}, best = 1e30f;
    for (const ConquestFlag& f : game.flags) {
        float g = (f.pos[0] - P[0]) * (f.pos[0] - P[0]) + (f.pos[2] - P[2]) * (f.pos[2] - P[2]);
        if (f.team != b.team && g < best) best = g, std::copy(f.pos, f.pos + 3, goal);
    }
    float d[3] = {goal[0] - P[0], goal[1] - P[1], goal[2] - P[2]};
    float want_pitch = std::clamp((100 - alt) * 0.01f, -0.25f, 0.35f);  // nose up, radians
    bool attack = false, bomb_run = false;
    if (target) {
        float e[3] = {target[0] - P[0], target[1] - P[1], target[2] - P[2]};
        float dist = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        float off = std::remainder(std::atan2(e[0], e[2]) - std::atan2(fx, fz), 6.2831853f);
        const Seat& st0 = v.seats[0];
        bomb_run = !st0.alt.name.empty() && st0.alt_ammo.rounds > 0 && target[1] - floor_at(target[0], target[2]) < 4;
        if (bomb_run) std::copy(e, e + 3, d);  // bombs on a ground target: fly over it level, the drop below releases them
        else if (dist < 500 && alt > low && std::fabs(off) < 1.05f)
            attack = true, std::copy(e, e + 3, d), want_pitch = std::atan2(e[1], std::sqrt(e[0] * e[0] + e[2] * e[2]));
    }
    if (alt < low) want_pitch = std::max(want_pitch, 0.3f);
    float err = std::remainder(std::atan2(d[0], d[2]) - std::atan2(fx, fz), 6.2831853f);  // + target to the right
    float roll_now = std::asin(std::clamp(-X[1], -1.0f, 1.0f)), pitch_now = std::asin(std::clamp(Z[1], -1.0f, 1.0f));
    // Banks up to 45 deg (70 attacking), wings level while low or while the nose sinks well under where it should be.
    bool sinking = pitch_now < want_pitch - 0.3f;
    float bank = attack ? 1.2f : 0.8f;
    float gain = attack ? 3.0f : bomb_run ? 4.0f : 1.5f;  // a bomb run lines up tightly
    float want_roll = alt < low || sinking ? 0.0f : std::clamp(err * gain, -bank, bank);
    float roll = std::clamp((want_roll - roll_now) * 2, -1.0f, 1.0f);
    // Bombs: released when their fall (no drag) lands them within 20 m of a target on the ground. shortcut: guessed.
    if (Seat& st = v.seats[0]; target && !st.alt.name.empty() && target[1] - floor_at(target[0], target[2]) < 4) {
        float vel[3];
        phys.velocity(v.id, vel);
        float h = P[1] - 1.5f - target[1], disc = vel[1] * vel[1] + 2 * kGravity * h;
        if (h > 5 && disc >= 0) {
            float tf = (vel[1] + std::sqrt(disc)) / kGravity, ix = P[0] + vel[0] * tf - target[0], iz = P[2] + vel[2] * tf - target[2];
            if (ix * ix + iz * iz < 20 * 20 && drop(v, st, t, b.team)) ++bombs;
        }
    }
    float pull = (want_pitch - pitch_now) * 3 + 1.2f * (1 - std::cos(roll_now));  // banked: more pull holds the height
    float pitch = std::clamp(-pull, -1.0f, 1.0f);
    phys.drive(v.id, 1, std::clamp(err * (bomb_run ? 4.0f : 1.0f), -1.0f, 1.0f), pitch, roll);
}

void Game::think(float t, float step) {
    move_spawns();
    for (PathFinder::Way& w : ways_.step())
        for (Bot& b : bots)  // unless it has asked for another since, or died or changed between feet and wheels
            if (b.way == w.id && b.path_goal == b.way_goal) b.path = std::move(w.path), b.waypoint = 0, b.way = 0;
    if (sai_on && !game.winner) {
        std::vector<Sai::Unit> units;
        for (size_t i = 0; i < bots.size(); ++i)
            if (!bots[i].dead) units.push_back({bots[i].human ? -1 : static_cast<int>(i), bots[i].team, bots[i].pos[0], bots[i].pos[2]});
        if (player >= 0 && !player_dead) {
            float p[3];
            phys.character_position(player, p);
            units.push_back({-1, team, p[0], p[2]});  // seen, never ordered
        }
        std::vector<Sai::ControlPoint> cps;
        for (const ConquestFlag& f : game.flags) cps.push_back({f.pos[0], f.pos[2], f.team});
        std::string was[3] = {"", sai.strategy(1), sai.strategy(2)};
        sai.update(t, units, cps, game.tickets.data(), rng);
        for (int tm = 1; tm <= 2; ++tm)
            if (sai.strategy(tm) != was[tm]) std::printf("team %d strategy: %s\n", tm, sai.strategy(tm).c_str());
    }
    const auto served = [&](const SpawnPt& sp) {  // a gun's own, for its gunner, who is there
        const Veh* v = sp.veh >= 0 ? &vehicles[static_cast<size_t>(sp.veh)] : nullptr;
        return v && v->fixed && v->seats[0].who != -2 && std::hypot(sp.local[0], sp.local[2]) < 1;
    };
    auto owned_spawn = [&](int tm, int who, int group = 0) -> const SpawnPt* {
        std::vector<const SpawnPt*> c;
        for (const SpawnPt& sp : spawn_points)
            if (spawn_team(sp, who) == tm && (who == 1 || !served(sp))) c.push_back(&sp);
        if (who == 2 && sai_on && !c.empty()) {
            std::map<int, std::array<float, 3>> at;
            for (const SpawnPt* sp : c) at[sp->group][0] += sp->pos[0], at[sp->group][1] += sp->pos[2], ++at[sp->group][2];
            group = sai.spawn_group(tm, at, rng);
        }
        if (group && std::any_of(c.begin(), c.end(), [&](const SpawnPt* sp) { return sp->group == group; }))  // else it was lost meanwhile
            c.erase(std::remove_if(c.begin(), c.end(), [&](const SpawnPt* sp) { return sp->group != group; }), c.end());
        return c.empty() ? nullptr : c[std::uniform_int_distribution<size_t>(0, c.size() - 1)(rng)];
    };
    if (player >= 0 && player_dead && t >= respawn_at && !game.winner && spawn_request() != 0)
        if (const SpawnPt* sp = owned_spawn(team, 1, std::max(0, spawn_request()))) {
            appear(player, *sp);
            ++player_life_, player_dead = false, player_hp = hitpoints(soldier_tmpl), cam.yaw = sp->yaw * 3.14159265f / 180.0f, cam.pitch = 0;
            equip_player(spawn.kit);
            if (phys.set_posture(player, 0)) posture = 0, lying = false;
            std::printf("respawned\n");
        }
    for (Bot& b : bots) {
        if (!b.dead && b.veh < 0) phys.character_position(b.ch, b.pos);
        if (!b.dead || t < next_wave(b.died_at) || game.winner || (b.human ? !b.wants_spawn : !opt.bots)) continue;
        const SpawnPt* sp = owned_spawn(b.team, b.human ? 1 : 2, b.human ? b.spawn_group : 0);
        if (!sp) continue;
        if (b.human) equip(b), b.wants_spawn = b.lying = false, b.pitch = 0;
        ++b.life;
        appear(b.ch, *sp);
        b.dead = false, b.hp = hitpoints(b.tmpl), b.yaw = sp->yaw, b.target = -2, b.seen_at = -1;
        b.ammo = Ammo::full(b.weapon), b.grenades = Ammo::full(b.grenade), b.side_ammo = Ammo::full(b.sidearm);
        b.dev = {}, b.pace[0] = b.pace[1] = 0;
        b.mines = Ammo::full(b.mine), b.packs = Ammo::full(b.pack), b.wrench_charge = Ammo::full(b.wrench), b.patient = -1;
        if (phys.set_posture(b.ch, 0)) b.posture = 0;
        // Measured on a retail server: who died lying lies down again at once 105 times in 185, and each life runs at its own
        // speed, evenly from 0.7 to 1. The original seems to keep the pose last asked for; where it draws the speed is unread.
        std::uniform_real_distribution<float> share(0, 1);
        if (share(rng) > 0.57f) b.pose = 0;
        b.pose_at = t + 10, b.hold = true, b.speed = 0.7f + 0.3f * share(rng), b.under.shots.clear();
        b.veh = b.vseat = -1, b.want_veh = -1, b.path.clear(), b.felt.clear(), b.path_goal = -1, b.walked_at = b.cover_until = -1;
        phys.character_position(b.ch, b.pos);
    }
    float ppos[3] = {};
    int pveh = -1;
    bool palive = player >= 0 && !player_dead;
    if (palive && cur >= 0) {
        Mat4 m = phys.transform(vehicles[static_cast<size_t>(cur)].id);
        ppos[0] = m.m[12], ppos[1] = m.m[13] + 1, ppos[2] = m.m[14], pveh = vehicles[static_cast<size_t>(cur)].id;
    } else if (palive) {
        phys.character_position(player, ppos);
        ppos[1] += kAimHeight;
    }
    for (size_t bi = 0; bi < bots.size(); ++bi) {
        Bot& b = bots[bi];
        if (b.dead) continue;
        if (game.winner) {
            phys.walk(b.ch, 0, 0, false), b.moving = false;
            continue;
        }
        if (b.veh < 0)
            if (const float d = fall_damage(b.ch, b.tmpl); d > 0) hurt(b, d, 0);
        if (b.dead) continue;
        if (b.veh < 0 && down(b.ch)) {
            phys.walk(b.ch, 0, 0, false), b.moving = b.lying = false, b.move_f = b.move_r = 0;
            b.in.select = b.in.seat = -1, b.in.use = b.in.prone = false;
            continue;
        }
        if (b.veh < 0 && !b.human) open_chute(b.ch);  // ours: at once, the original AI's moment is unread
        float eye[3] = {b.pos[0], b.pos[1] + body_height(b.posture) - 0.2f, b.pos[2]};
        int own_veh = b.veh >= 0 ? vehicles[static_cast<size_t>(b.veh)].id : -1;
        if (b.veh >= 0) seat_point(vehicles[static_cast<size_t>(b.veh)], static_cast<size_t>(b.vseat), eye);
        else b.dev.update(b.weapon, b.posture, b.human ? b.move_f != 0 : b.moving, b.move_r != 0, !phys.character_on_ground(b.ch), step * 30);
        if (b.human) {
            drive_human(b, bi, t, step);
            continue;
        }
        // Whether its weapon barely hurts that vehicle. shortcut: more than 10 hits to destroy it, guessed; the original AI's rule is unread
        auto barely = [&](int vi) { return damage.damage(b.weapon.material, vehicles[static_cast<size_t>(vi)].material) * 10 < vehicles[static_cast<size_t>(vi)].hp; };
        // On foot, against such a vehicle: at the one of its crew who shows (the original's setHasExposedSoldier)
        auto exposed = [&](int who, float out[3]) {
            const int vi = who == -1 ? cur : bots[static_cast<size_t>(who)].veh, si = who == -1 ? seat : bots[static_cast<size_t>(who)].vseat;
            const Seat* st = shown_seat(vi, si);
            if (b.veh >= 0 || !st || vehicles[static_cast<size_t>(vi)].plane || !barely(vi)) return false;
            const Mat4 at = seated(vi, *st);
            for (int i = 0; i < 3; ++i) out[i] = at.m[12 + i] + 1.3f * at.m[4 + i];  // his chest
            return !phys.shielded(vehicles[static_cast<size_t>(vi)].id, eye, out);
        };
        auto aim_point = [&](int who, float out[3], int& ch, int& veh) {
            if (exposed(who, out)) return ch = -1, veh = vehicles[static_cast<size_t>(who == -1 ? cur : bots[static_cast<size_t>(who)].veh)].id, void();
            if (who == -1) return std::copy(ppos, ppos + 3, out), ch = cur >= 0 ? -1 : player, veh = pveh, void();
            const Bot& o = bots[static_cast<size_t>(who)];
            if (o.veh >= 0) {  // crew: aim at the vehicle
                const Veh& ov = vehicles[static_cast<size_t>(o.veh)];
                Mat4 om = phys.transform(ov.id);
                return out[0] = om.m[12], out[1] = om.m[13] + 1, out[2] = om.m[14], ch = -1, veh = ov.id, void();
            }
            out[0] = o.pos[0], out[1] = o.pos[1] + kAimHeight, out[2] = o.pos[2], ch = o.ch, veh = -1;
        };
        if (t >= b.next_look) {  // nearest visible opponent; line of sight checked for the three nearest
            b.next_look = t + opt.look_every;
            const int was = std::exchange(b.target, -2);
            std::vector<std::pair<float, int>> cand;
            auto d2 = [&](const float* q) {
                return (q[0] - b.pos[0]) * (q[0] - b.pos[0]) + (q[1] - b.pos[1]) * (q[1] - b.pos[1]) + (q[2] - b.pos[2]) * (q[2] - b.pos[2]);
            };
            if (palive && team != b.team) cand.push_back({d2(ppos), -1});
            for (size_t oi = 0; oi < bots.size(); ++oi)
                if (!bots[oi].dead && bots[oi].team != b.team) cand.push_back({d2(bots[oi].pos), static_cast<int>(oi)});
            std::sort(cand.begin(), cand.end());
            // A soldier on foot leaves alone a vehicle its weapon barely hurts (rifles against tanks and half-tracks),
            // else it stands and fires at it for good instead of running for its flag.
            auto harmless = [&](int who, float d) {
                int vi = who == -1 ? cur : bots[static_cast<size_t>(who)].veh;
                if (b.veh >= 0 || vi < 0 || b.weapon.name.empty()) return false;
                float q[3];
                return barely(vi) && (d > 120 * 120 || !exposed(who, q));
            };
            cand.erase(std::remove_if(cand.begin(), cand.end(), [&](const auto& c) { return harmless(c.second, c.first); }), cand.end());
            // shortcut: pilots see 400 m (800 m with bombs left, room to line up a run; guessed), the rest as far as the level says
            bool pilot = b.veh >= 0 && b.vseat == 0 && vehicles[static_cast<size_t>(b.veh)].plane;
            const Seat* ps = pilot ? &vehicles[static_cast<size_t>(b.veh)].seats[0] : nullptr;
            float range = !pilot ? sight_ : !ps->alt.name.empty() && ps->alt_ammo.rounds > 0 ? 800.0f : 400.0f;
            for (size_t c = 0, looks = 0; c < cand.size() && looks < 3 && cand[c].first < range * range; ++c) {
                float q[3];
                int ch, veh;
                aim_point(cand[c].second, q, ch, veh);
                const float off = std::remainder(std::atan2(q[0] - b.pos[0], q[2] - b.pos[2]) * 57.29578f - b.yaw, 360.0f);
                if (b.veh < 0 && cand[c].second != was && !(cand[c].second == b.hit_by && t < b.hit_until) && !in_view(off, std::sqrt(cand[c].first) / range)) continue;
                ++looks;
                if (phys.line_of_sight(eye, q, b.ch, ch, veh, own_veh)) {
                    b.target = cand[c].second;
                    break;
                }
            }
            if (b.target != was) b.aimed_at = t;
        }
        if (b.target == -1 && !palive) b.target = -2;
        if (b.target >= 0 && bots[static_cast<size_t>(b.target)].dead) b.target = -2;
        if (b.veh >= 0) {
            float q[3];
            int ch = -1, veh = -1;
            if (b.target != -2) aim_point(b.target, q, ch, veh);
            crew(b, t, step, b.target != -2 ? q : nullptr, veh);
            continue;
        }
        lay_charges(b, bi, t);
        // BAPAComponentSoldierPose: every 10 s, and when it turns to a new enemy, it lies down if the fire it is under is more
        // than a threshold drawn anew, but not in water; else it stands. shortcut: not crouched where the enemy controls the area
        if (const bool fresh = b.target != -2 && b.seen_at < 0 && b.pose == 0 && t >= b.on_until; fresh || t >= b.pose_at) {
            auto some = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(rng); };
            const float deep = info.water_level - b.pos[1];
            b.pose_at = t + 10, b.hold = some(0, 1) < 0.66f;
            b.pose = b.under.at(t) <= some(1, 15) * some(1, 6) || deep > 0.4f ? 0 : deep > 0 ? 1 : 2;
        }
        if (b.posture != b.pose && (!b.pose || phys.character_on_ground(b.ch)) && phys.set_posture(b.ch, b.pose)) b.posture = b.pose;
        const float pace = b.speed * (b.posture == 2 ? kRunSpeed / 6 : b.posture ? kCrouchSpeed : kRunSpeed);
        if (b.target != -2 && t >= b.on_until) {
            float q[3];
            int ch, veh;
            aim_point(b.target, q, ch, veh);
            float d[3] = {q[0] - eye[0], q[1] - eye[1], q[2] - eye[2]}, dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (b.seen_at < 0) b.seen_at = t, b.draws = veh < 0 && b.weapon.radius > 0 && rng() % 2, b.throws = rng() % 8 == 0;
            if (man_gun(b, t, q, veh)) continue;
            b.yaw = std::atan2(d[0], d[2]) * 57.29578f, b.moving = false;
            phys.walk(b.ch, 0, 0, false);
            b.ammo.tick(t, b.weapon, step), b.side_ammo.tick(t, b.sidearm, step);
            bool side = on_sidearm(b, t);
            const WeaponDef& gun = side ? b.sidearm : b.weapon;
            Ammo& gun_ammo = side ? b.side_ammo : b.ammo;
            if (bool r = gun_ammo.reloading(t); r && !b.was_reloading) sounds.push_back({gun.name, {b.pos[0], b.pos[1] + 1.5f, b.pos[2]}, static_cast<int>(bi), true});
            b.was_reloading = gun_ammo.reloading(t);
            // A grenade at soldiers 5-20 m away (weaponTemplate.minRange, maxRange), in one fight of 8 (fits a retail server's
            // 0.05 per bot and minute in Berlin; how it chooses is unread), at most every 8 s: the low arc that lands on them.
            float hd = std::sqrt(d[0] * d[0] + d[2] * d[2]), v = b.grenade.velocity, gr = kGravity;
            float disc = v * v * v * v - gr * (gr * hd * hd + 2 * d[1] * v * v);
            if (b.throws && !b.grenade.name.empty() && veh < 0 && hd > 5 && hd < 20 && disc > 0 && t >= b.next_grenade && t - b.seen_at > 1.5f &&
                b.grenades.take(t)) {
                b.next_grenade = t + 8;
                float tan_a = (v * v - std::sqrt(disc)) / (gr * hd), ca = 1 / std::sqrt(1 + tan_a * tan_a), sa = tan_a * ca;
                float dir[3] = {d[0] / hd * ca, sa, d[2] / hd * ca}, pos[3], vel[3];
                for (int i = 0; i < 3; ++i) pos[i] = eye[i] + dir[i] * 0.5f, vel[i] = dir[i] * v;
                deviate(vel, aim_error(opt.ai_skill, t - b.aimed_at), rng);
                fire(b.grenade, pos, vel, -1, b.ch, b.team);
                sounds.push_back({b.grenade.name, {pos[0], pos[1], pos[2]}, static_cast<int>(bi)});
                ++grenades_thrown;
                continue;
            }
            if (dist > 0.5f && t - b.seen_at > 0.7f && t >= b.next_fire && !gun.name.empty() && gun_ammo.take(t, gun)) {
                b.next_fire = t + gun.interval;
                // The original aims at the bone it saw him by, one at random (pickSoldierRandomSensePosition): so its shots stray by
                // metres, as far at 50 m as at 20, less closer by. shortcut: drawn from a spread measured on a retail server, not our bones
                if (veh < 0) {
                    const int pose = b.target < 0 ? posture : bots[static_cast<size_t>(b.target)].posture;
                    std::normal_distribution<float> stray(0, 1);
                    const float side = stray(rng) * (gun.interval < 0.3f ? 0.85f : 0.3f) * std::min(dist / 18, 1.0f) / std::max(std::hypot(d[0], d[2]), 0.1f), dx = d[0];
                    d[0] += d[2] * side, d[2] -= dx * side;
                    d[1] += (pose == 2 ? 0.6f : pose == 1 ? 0.9f : 1.2f) - kAimHeight + 0.5f * stray(rng);
                }
                float dir[3] = {d[0] / dist, d[1] / dist, d[2] / dist}, pos[3], vel[3];
                for (int i = 0; i < 3; ++i) pos[i] = eye[i] + dir[i] * 0.6f, vel[i] = dir[i] * gun.velocity;
                // weaponTemplate.deviation: 2 for the snipers' rifles, 5 for the rest
                deviate(vel, b.dev.total + aim_error(opt.ai_skill, t - b.aimed_at, gun.scope.empty() ? 5.0f : 2.0f), rng);
                b.dev.shot(gun);
                fire(gun, pos, vel, -1, b.ch, b.team);
                effect(gun.muzzle, pos, dir, false);
                b.last_shot = t;
                sounds.push_back({gun.name, {pos[0], pos[1], pos[2]}, static_cast<int>(bi)});
                // BBPFireInfantery: a burst is never followed by another at once: a grenade, cover, closing in or a new plan.
                // shortcut: of those ours goes on towards its goal (half the time, 2-20 s) or waits (1.5-12 s); no cover yet. The times
                // are fitted to the pauses between bursts of a retail server's bots, not read
                if (--b.burst <= 0) {
                    auto some = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(rng); };
                    b.burst = static_cast<int>(some(1, 2.99f));  // measured on a retail server: the code's 2-5, or 10, are pulls of the trigger
                    std::vector<std::array<float, 2>> taken;
                    for (const Bot& o : bots)
                        if (!o.dead && t < o.cover_until && &o != &b) taken.push_back({o.cover_at[0], o.cover_at[1]});
                    if (some(0, 1) < cover_urge(dist) && take_cover(covers_, nav_fine, b.pos[0], b.pos[2], q[0], q[2], taken, b.cover_at)) {
                        b.cover_until = b.on_until = b.pose_at = t + 20, b.pose = 0, b.hold = false, ++b.covers, b.cover_look = 0;  // gives up on the way then
                        b.danger[0] = q[0], b.danger[1] = q[1], b.danger[2] = q[2], b.danger_ch = ch;
                    } else if (some(0, 1) < 0.5f) b.on_until = t + some(2, 20);
                    else b.next_fire = t + some(1.5f, 12);
                }
            }
            continue;
        }
        b.seen_at = -1;
        if (!b.wrench.name.empty()) {
            b.wrench_charge.tick(t, b.wrench, step);
            if (t >= b.next_patient) b.patient = patient(b), b.next_patient = t + 1;
        }
        for (const ConquestFlag& f : game.flags)
            if (f.team != b.team && b.veh < 0 && b.patient < 0) man_gun(b, t, f.pos, -1, true);
        if (b.patient < 0 && b.veh < 0) board(b, t);
        if (b.veh >= 0) continue;
        // The flag it already runs for, while it can still take it; else the nearest one its team does not hold
        // (two flags at about the same distance would otherwise swap goals every step).
        const ConquestFlag* goal = nullptr;
        float best = 1e30f;
        if (b.path_goal >= 0 && static_cast<size_t>(b.path_goal) < game.flags.size()) {
            const ConquestFlag& f = game.flags[static_cast<size_t>(b.path_goal)];
            if (f.team != b.team && !f.locked)
                goal = &f, best = (f.pos[0] - b.pos[0]) * (f.pos[0] - b.pos[0]) + (f.pos[2] - b.pos[2]) * (f.pos[2] - b.pos[2]);
        }
        if (!goal)
            for (const ConquestFlag& f : game.flags) {  // one it can reach first
                if (f.team == b.team || f.locked) continue;
                float g = (f.pos[0] - b.pos[0]) * (f.pos[0] - b.pos[0]) + (f.pos[2] - b.pos[2]) * (f.pos[2] - b.pos[2]);
                if (nav.n > 0 && !nav_leads(nav_fine, b.pos[0], b.pos[2], f.pos[0], f.pos[2])) g += 1e9f;
                if (g < best) best = g, goal = &f;
            }
        float gpos[3] = {}, arrive = 8;
        int gi = -1;
        if (goal) std::copy(goal->pos, goal->pos + 3, gpos), arrive = std::min(8.0f, 0.7f * goal->radius), gi = static_cast<int>(goal - game.flags.data());
        // Strategic AI order: its area's control point while the team does not hold it (ours: the order position may
        // lie outside the flag radius), else a point in the area, as the server's order: a random one open on the
        // infantry path-finding map (20 tries), else the area's Infantry order position; reached within 0.25 x the
        // area's extent + 1 m. shortcut: the server's points span -0.5 to +0.3 of the extent (read as is, unexplained);
        // ours are centred.
        if (int ar = sai_on ? sai.order(static_cast<int>(&b - bots.data())) : -1; ar >= 0) {
            const Sai::Area& a = sai.areas[static_cast<size_t>(ar)];
            const ConquestFlag* cf = a.cp >= 0 && static_cast<size_t>(a.cp) < game.flags.size() ? &game.flags[static_cast<size_t>(a.cp)] : nullptr;
            if (cf && cf->team != b.team && !cf->locked) {
                std::copy(cf->pos, cf->pos + 3, gpos), gi = static_cast<int>(cf - game.flags.data()), arrive = std::min(8.0f, 0.7f * cf->radius);
            } else {
                if (b.order_area != ar) {
                    b.order_area = ar;
                    sai.order_position(ar, "infantry", b.order_at);
                    std::uniform_real_distribution<float> u(-1, 1);
                    for (int k = 0; k < 20 && nav.n > 0; ++k) {
                        float x = a.centre[0] + a.half[0] * u(rng), z = a.centre[1] + a.half[1] * u(rng);
                        if (!nav.at(static_cast<int>(x / nav.cell), static_cast<int>(z / nav.cell))) {
                            b.order_at[0] = x, b.order_at[1] = z;
                            break;
                        }
                    }
                }
                const float* q = b.order_at;
                gpos[0] = q[0], gpos[1] = ground(q[0], q[1]), gpos[2] = q[1];
                arrive = 0.5f * std::min(a.half[0], a.half[1]) + 1;
                gi = static_cast<int>(game.flags.size() + depots.size() + vehicles.size() + bots.size()) + 1000 + ar;
            }
            best = (gpos[0] - b.pos[0]) * (gpos[0] - b.pos[0]) + (gpos[2] - b.pos[2]) * (gpos[2] - b.pos[2]);
            goal = cf;
        }
        // TDM: flags only move spawns, so it hunts the nearest living enemy instead (shortcut: our rule, the original
        // bots' TDM strategy is unread); its route is replanned every 5 s as the enemy moves.
        bool hunting = false;
        if (game.mode == 3) {
            float hb = 1e30f;
            int hi = -1;
            auto consider = [&](const float* q, int id) {
                float g = (q[0] - b.pos[0]) * (q[0] - b.pos[0]) + (q[2] - b.pos[2]) * (q[2] - b.pos[2]);
                if (g < hb) hb = g, hi = id, std::copy(q, q + 3, gpos);
            };
            for (const Bot& e : bots)
                if (!e.dead && e.team != b.team) consider(e.pos, static_cast<int>(&e - bots.data()));
            if (player >= 0 && !player_dead && team != b.team) {
                float q[3];
                phys.character_position(player, q);
                consider(q, static_cast<int>(bots.size()));
            }
            if (hi >= 0) hunting = true, best = hb, arrive = 15, gi = static_cast<int>(game.flags.size() + depots.size() + vehicles.size()) + hi;
        }
        // CTF: a carrier runs home; every third bot goes for its own flag while it is away (to return it or catch the
        // carrier), the rest for the enemy flag. shortcut: our rule, the original bots' CTF strategy is unread.
        for (size_t k = 0; k < game.ctf.size(); ++k) {
            const CtfFlag& own = game.ctf[k];
            if (own.team != b.team) continue;
            int bi = static_cast<int>(&b - bots.data()), id = static_cast<int>(game.flags.size() + depots.size() + vehicles.size() + bots.size()) + 1;
            const CtfFlag* to = nullptr;
            if (game.carrying(bi) >= 0) to = &own, std::copy(own.base, own.base + 3, gpos), arrive = 1;
            else if (!own.home && own.carrier != bi && bi % 3 == 0) to = &own, std::copy(own.pos, own.pos + 3, gpos), arrive = 1;
            else
                for (const CtfFlag& e : game.ctf)
                    if (e.team != b.team && e.carrier != bi) to = &e, std::copy(e.pos, e.pos + 3, gpos), arrive = 1;
            if (!to) break;
            hunting = true, gi = id + static_cast<int>(to - game.ctf.data());
            best = (gpos[0] - b.pos[0]) * (gpos[0] - b.pos[0]) + (gpos[2] - b.pos[2]) * (gpos[2] - b.pos[2]);
            break;
        }
        // Objective mode: attackers go for the nearest standing target (to its side), defenders guard it from 20 m.
        // shortcut: our rule, the original bots' objective strategy (the level ai/ files) is unread.
        if (game.mode == 5 && attacker_) {
            const Target* to = nullptr;
            float tb = 1e30f;
            for (const Target& tg : targets_) {
                float g = (tg.centre(0) - b.pos[0]) * (tg.centre(0) - b.pos[0]) + (tg.centre(2) - b.pos[2]) * (tg.centre(2) - b.pos[2]);
                if (!tg.down && g < tb) tb = g, to = &tg;
            }
            if (to) {
                gpos[0] = to->centre(0), gpos[1] = to->lo[1], gpos[2] = to->centre(2), best = tb, hunting = false;
                arrive = (b.team == attacker_ ? 2.0f : 20.0f) + std::max(to->hi[0] - to->lo[0], to->hi[2] - to->lo[2]) / 2;
                gi = static_cast<int>(game.flags.size() + depots.size() + vehicles.size() + bots.size()) + 100 + static_cast<int>(to - targets_.data());
            }
        }
        // Out of spare magazines: to the nearest depot of its team that has its ammunition, and wait there until full.
        bool dry = !b.ammo.unlimited && b.ammo.spare == 0 && b.ammo.rounds < std::max(1, b.weapon.mag_size / 2);
        if (int di = dry ? nearest_depot(b.pos, b.team, b.weapon) : -1; di >= 0) {
            const Depot& d = depots[static_cast<size_t>(di)];
            std::copy(d.pos, d.pos + 3, gpos), gi = static_cast<int>(game.flags.size()) + di, arrive = d.radius * 0.7f;
            best = (gpos[0] - b.pos[0]) * (gpos[0] - b.pos[0]) + (gpos[2] - b.pos[2]) * (gpos[2] - b.pos[2]);
        }
        if (b.want_veh >= 0) {  // still free: walk to it (board() gets in within reach)
            const Veh& v = vehicles[static_cast<size_t>(b.want_veh)];
            Mat4 vm = phys.transform(v.id);
            if (t > b.want_until) b.want_veh = -1, b.board_at = t + 60;  // not reached in 30 s
            else if (v.wrecked || v.team || v.seats[0].who != -2) b.want_veh = -1;
            else {
                gpos[0] = vm.m[12], gpos[1] = vm.m[13], gpos[2] = vm.m[14], arrive = 3;
                gi = static_cast<int>(game.flags.size() + depots.size()) + b.want_veh;
                best = (gpos[0] - b.pos[0]) * (gpos[0] - b.pos[0]) + (gpos[2] - b.pos[2]) * (gpos[2] - b.pos[2]);
                b.board_at = std::min(b.board_at, t + 0.5f);
            }
        }
        if (b.patient >= 0 && !hunting) {
            float reach;  // the pack works on the way there too: whom it follows may be running
            if (lower(b.wrench.name) != "repairpack") {
                if (static_cast<size_t>(b.patient) < bots.size()) std::copy(bots[static_cast<size_t>(b.patient)].pos, bots[static_cast<size_t>(b.patient)].pos + 3, gpos);
                else phys.character_position(player, gpos);
                arrive = 3, reach = template_number(b.tmpl, "healdistance", 10);
                if (t >= b.replan_at) b.path_goal = -1;
            } else {
                const Veh& v = vehicles[static_cast<size_t>(b.patient)];
                const Mat4 vm = phys.transform(v.id);
                std::copy(vm.m + 12, vm.m + 15, gpos), reach = arrive = v.len + 1;
            }
            gi = static_cast<int>(game.flags.size() + depots.size()) + b.patient;
            best = (gpos[0] - b.pos[0]) * (gpos[0] - b.pos[0]) + (gpos[2] - b.pos[2]) * (gpos[2] - b.pos[2]);
            if (best <= reach * reach) {
                b.yaw = std::atan2(gpos[0] - b.pos[0], gpos[2] - b.pos[2]) * 57.29578f;
                heal(t, b.pos, b.team, b.tmpl, b.hp, b.wrench, b.wrench_charge, b.next_mend, b.mended_at, static_cast<int>(bi));
            }
        }
        if (t < b.cover_until) {
            gpos[0] = b.cover_at[0], gpos[1] = ground(gpos[0], b.cover_at[1]), gpos[2] = b.cover_at[1], arrive = 1;
            gi = static_cast<int>(game.flags.size() + depots.size() + vehicles.size() + bots.size()) + 2000 + b.covers;
            best = (gpos[0] - b.pos[0]) * (gpos[0] - b.pos[0]) + (gpos[2] - b.pos[2]) * (gpos[2] - b.pos[2]);
            if (best <= 1 && t >= b.cover_look) {  // there: it faces the danger, as low as it takes to be out of its sight, or gives up
                if (b.cover_look == 0) b.cover_until = b.on_until = b.pose_at = t + std::uniform_real_distribution<float>(2, 8)(rng);
                b.cover_look = t + 0.5f, b.yaw = std::atan2(b.danger[0] - b.pos[0], b.danger[2] - b.pos[2]) * 57.29578f;
                const auto seen = [&](float high) {
                    const float top[3] = {b.pos[0], b.pos[1] + high, b.pos[2]};
                    return phys.line_of_sight(b.danger, top, b.danger_ch, b.ch, -1);
                };
                b.pose = !seen(1.6f) ? 0 : !seen(1) ? 1 : 2;
                if (b.pose == 2 && seen(0.4f)) b.cover_until = b.on_until = b.pose_at = t;
            }
        }
        // There on the map, but the flag is on another floor or up a hill: out of its reach, so it feels for the way up
        const ConquestFlag* up = gi >= 0 && static_cast<size_t>(gi) < game.flags.size() ? &game.flags[static_cast<size_t>(gi)] : nullptr;
        if (up && (up->team == b.team || best > arrive * arrive || std::hypot(up->pos[0] - b.pos[0], up->pos[1] - b.pos[1], up->pos[2] - b.pos[2]) < up->radius)) up = nullptr;
        if (up && b.felt.empty() && feels_ < 0 && t >= b.feel_at) feel(b, gpos, 0.7f * up->radius);
        b.moving = gi >= 0 && (best > arrive * arrive || !b.felt.empty() || feels_ == static_cast<int>(bi));
        if (b.posture == 2 && b.hold) b.moving = false;  // shortcut: measured (they lie still two thirds of the time), not read
        if (!b.moving) {
            if (b.posture != 2 && b.patient < 0 && t >= b.cover_until && t >= b.glance_at) b.yaw += b.glance_at > 0 ? 90.0f : 0.0f, b.glance_at = t + 2;  // the original looks where it has not for longest
            phys.walk(b.ch, 0, 0, false);
            continue;
        }
        // Route on the infantry map: planned when the goal changes, and again when stuck (at most every 5 s).
        bool stuck = false;
        if (t - b.walked_at > 0.1f) b.check_at = t + 2, b.check_pos[0] = b.pos[0], b.check_pos[1] = b.pos[2];  // it stood and fought: not stuck
        b.walked_at = t;
        if (t >= b.check_at) {  // under 2 m in 2 s
            float mx = b.pos[0] - b.check_pos[0], mz = b.pos[2] - b.check_pos[1];
            stuck = mx * mx + mz * mz < 4 * (pace / kRunSpeed) * (pace / kRunSpeed);
            if (!b.felt.empty()) stuck = mx * mx + mz * mz < 0.25f && b.felt_at == b.felt_was;  // round tight corners
            b.felt_was = b.felt_at;
            b.check_at = t + 2, b.check_pos[0] = b.pos[0], b.check_pos[1] = b.pos[2];
        }
        if (feels_ == static_cast<int>(bi)) {  // it stands while it feels for a way
            std::vector<float> way;
            if (feels_life_ != b.life || std::hypot(b.pos[0] - b.felt_from[0], b.pos[2] - b.felt_from[1]) > 1) feels_ = -1;
            else if (!feeler_.look(40, way)) {
                phys.walk(b.ch, 0, 0, false), b.check_at = t + 2;
                continue;
            } else {
                feels_ = -1, b.felt = std::move(way), b.felt_at = 0, b.check_at = t + 2;
                if (b.felt.empty()) b.feel_at = t + 15, stuck = true;
            }
        } else if (stuck && b.felt.empty() && t >= b.feel_at && feels_ < 0 && nav.n > 0) {
            feel(b, gpos), stuck = false;
        }
        if (!b.felt.empty()) {
            if (stuck) b.felt.clear(), b.feel_at = t + 5;
            while (b.felt_at * 2 < b.felt.size() && std::hypot(b.felt[b.felt_at * 2] - b.pos[0], b.felt[b.felt_at * 2 + 1] - b.pos[2]) < 0.35f) ++b.felt_at;
            if (b.felt_at * 2 < b.felt.size()) {
                const float fx = b.felt[b.felt_at * 2] - b.pos[0], fz = b.felt[b.felt_at * 2 + 1] - b.pos[2], fl = std::hypot(fx, fz);
                b.yaw = std::atan2(fx, fz) * 57.29578f;
                phys.walk(b.ch, fx / fl * pace, fz / fl * pace, false);
                continue;
            }
            b.felt.clear(), b.path_goal = -1;  // on from here by the map
        }
        const bool lost = nav.n > 0 && (gi != b.path_goal || ((stuck || hunting) && t >= b.replan_at));
        if (lost && !ways_.room()) b.check_at = stuck ? t : b.check_at;  // in the next step; on along the old way until then
        else if (lost) {
            b.way = ask_route(b.ch, b.pos, gpos[0], gpos[2]), b.way_goal = b.path_goal = gi, b.replan_at = t + 5;
            b.way_out = std::exchange(stuck, false);  // the sidestep waits for the answer, and is for when there is none
        } else if (!b.way && std::exchange(b.way_out, false)) stuck = b.path.empty();
        float tx = gpos[0], tz = gpos[2];
        while (b.waypoint * 2 + 1 < b.path.size()) {
            float wx = b.path[b.waypoint * 2], wz = b.path[b.waypoint * 2 + 1];
            // Reached at 2.5 m only if the way on from here is free: else it cut corners into the wall beside a door
            const float left = std::hypot(wx - b.pos[0], wz - b.pos[2]);
            const bool last = b.waypoint * 2 + 3 >= b.path.size();
            if (left > 2.5f || (left > 0.6f && !walkable(b, last ? gpos[0] : b.path[b.waypoint * 2 + 2], last ? gpos[2] : b.path[b.waypoint * 2 + 3]))) {
                tx = wx, tz = wz;
                break;
            }
            ++b.waypoint;
        }
        float gx = tx - b.pos[0], gz = tz - b.pos[2], gl = std::sqrt(gx * gx + gz * gz);
        if (gl < 1e-3f) gx = 0, gz = 1, gl = 1;
        gx /= gl, gz /= gl;
        // Still stuck: sidestep at right angles for 1.5 s, a random side.
        if (stuck && t > b.detour_until)
            ++detours, b.detour_until = t + 1.5f, b.detour_side = std::uniform_int_distribution<int>(0, 1)(rng) ? 1.0f : -1.0f;
        if (t < b.detour_until) std::tie(gx, gz) = std::make_pair(gz * b.detour_side, -gx * b.detour_side);
        b.yaw = std::atan2(gx, gz) * 57.29578f;
        phys.walk(b.ch, gx * pace, gz * pace, t < b.detour_until);  // jumping while stuck helps over low walls
    }
    for (Veh& v : vehicles)
        for (Seat& st : v.seats) {
            st.ammo.tick(t, st.weapon, step), st.alt_ammo.tick(t, st.alt, step);
            st.dev.update(st.weapon, 0, false, false, false, step * 30), st.alt_dev.update(st.alt, 0, false, false, false, step * 30);
        }
    if (feels_ >= 0 && (t > feels_until_ || bots[static_cast<size_t>(feels_)].dead)) feels_ = -1;  // it took to fighting, or to a vehicle
    supply(step);
    respawn_vehicles();
    // Who stands at each flag.
    std::vector<std::array<int, 3>> present(game.flags.size(), std::array<int, 3>{0, 0, 0});
    const auto near = [](const ConquestFlag& f, const float* q) {
        float dx = q[0] - f.pos[0], dy = q[1] - f.pos[1], dz = q[2] - f.pos[2];
        return dx * dx + dy * dy + dz * dz <= f.radius * f.radius;
    };
    for (size_t i = 0; i < game.flags.size(); ++i) {
        const ConquestFlag& f = game.flags[i];
        for (const Bot& b : bots)
            if (!b.dead && near(f, b.pos)) ++present[i][static_cast<size_t>(std::clamp(b.team, 0, 2))];
        if (palive && near(f, ppos)) ++present[i][static_cast<size_t>(std::clamp(team, 0, 2))];
    }
    if (!game.ctf.empty()) {  // CTF: soldier ids are bot indices, the player kCtfPlayer
        std::vector<CtfSoldier> alive;
        for (const Bot& b : bots)
            if (!b.dead) alive.push_back({static_cast<int>(&b - bots.data()), b.team, {b.pos[0], b.pos[1], b.pos[2]}, b.veh < 0});
        if (palive) alive.push_back({kCtfPlayer, team, {ppos[0], ppos[1], ppos[2]}, cur < 0});
        for (const std::string& ev : game.update_ctf(step, alive)) std::printf("[%.0f s] %s\n", t, ev.c_str()), note(ev);
        for (auto [id, points] : game.awards) tally_of(id == kCtfPlayer ? -1 : id)->score += points;
    }
    std::vector<int> owners;
    for (const ConquestFlag& f : game.flags) owners.push_back(f.team);
    auto enemy_area = [&] {  // what the enemy's flags weigh: at 100 our tickets bleed
        int sum = 0;
        for (const ConquestFlag& f : game.flags) sum += f.team == 3 - team ? f.area_value : 0;
        return sum;
    };
    bool bleeding_before = enemy_area() >= 100;
    float tickets_before = game.tickets[static_cast<size_t>(std::clamp(team, 1, 2))];
    for (const std::string& ev : game.update(step, present)) std::printf("[%.0f s] %s\n", t, ev.c_str());
    for (size_t i = 0; i < owners.size(); ++i) {  // a flag taken: an attack for each of its new side near it (the server's ControlPoint)
        const ConquestFlag& f = game.flags[i];
        if (f.team == owners[i] || !f.team) continue;
        const auto attack = [&](Tally& who) { who.score += game.worth.attack, game.score[static_cast<size_t>(f.team)] += game.worth.attack; };
        for (Bot& b : bots)
            if (!b.dead && b.team == f.team && near(f, b.pos)) attack(b.tally);
        if (palive && team == f.team && near(f, ppos)) attack(own_tally_);
    }
    if (game.mode == 5) {
        std::map<std::string, float> health;
        for (const Target& tg : targets_) health[tg.name] = tg.down ? 0.0f : tg.hp / tg.max_hp;
        for (const Objective& o : game.objectives)  // a target that never appeared (not placed): untouched
            if (o.kind == 0 && !health.count(o.target)) health[o.target] = 1;
        for (const std::string& ev : game.update_objectives(step, health)) std::printf("[%.0f s] %s\n", t, ev.c_str()), note(ev);
    }
    for (size_t i = 0; i < owners.size(); ++i)
        if (game.flags[i].team != owners[i]) flag_line(game.flags[i], owners[i]);
    // Announcements to the player's team, GamePlay.ssc patches: 2 AutoLoseTickets when the team's tickets start bleeding (the enemy's flags reach areaValue 100), 3 TicketLow when its tickets drop
    // to a fifth of the start (Mac client: Score::checkTicketLow, re-armed above it; its last-5 % sound left out).
    if (player < 0) return;
    if (!bleeding_before && enemy_area() >= 100 && game.tickets_count()) announce(2);
    float tickets = game.tickets[static_cast<size_t>(std::clamp(team, 1, 2))];
    if (tickets_start_ <= 0) tickets_start_ = tickets_before;
    if (tickets_before > tickets_start_ / 5 && tickets <= tickets_start_ / 5 && tickets > tickets_start_ / 20) announce(3);
    // 4 OutOfCombatArea when the player (or the vehicle he is in) leaves the world, once per leaving; apply_hits deals
    // the damage.
    if (!player_dead) {
        float p[3];
        if (cur >= 0) {
            Mat4 m = phys.transform(vehicles[static_cast<size_t>(cur)].id);
            p[0] = m.m[12], p[2] = m.m[14];
        } else {
            phys.character_position(player, p);
        }
        bool out = outside(p[0], p[2]);
        if (out && !outside_) announce(4), note("You are outside the combat area"), std::printf("[%.0f s] player outside the combat area\n", t);
        outside_ = out;
    }
}

void Game::announce(int patch) {
    float p[3] = {cam.x, cam.y, cam.z};
    if (player >= 0 && !player_dead && cur < 0) phys.character_position(player, p);
    sounds.push_back({soldier_tmpl, {p[0], p[1] + 1.5f, p[2]}, -1, false, false, "bf1942/game/gameplay.ssc", patch});
}

// The radio menu (key layout from the Mac client's Radio::handleRadioInput, per the decompilation; F1 = first key
// inferred): F1-F7 open a category, then F1-F7 send one of its messages. Team radio plays the radio crackle
// (GamePlay.ssc patch 5) and menu/MenuRadioSound.ssc; local messages the sender's SoldierVoice.ssc, heard around it.
namespace {
struct RadioMsg {
    int key;           // F-key in the category, 0-based
    const char* text;  // lexicon RADIO_HEADING_<text> (menu), RADIO_<text> (feed)
    int radio, voice;  // MenuRadioSound / SoldierVoice patch, -1 none
    const char* in_vehicle = nullptr;  // the message instead in a vehicle of vehicle_kind (0 any, 1 ship, 2 aircraft)
    int vehicle_kind = 0, vehicle_voice = -1, vehicle_number = 0;
};
const std::vector<std::pair<const char*, std::vector<RadioMsg>>>& radio_menus() {
    static const std::vector<std::pair<const char*, std::vector<RadioMsg>>> menus = {
        {"RADIO_CONFIRM", {{0, "ROGER", 0, -1}, {1, "NEGATIVE", 1, -1}}},
        {"RADIO_REQUEST", {{0, "PICKUP", 6, -1}, {1, "REINFORCEMENT", 7, -1}, {2, "ANTITANK_SUPPORT", 8, -1}, {3, "NAVAL_SUPPORT", 9, -1},
                           {4, "AIR_SUPPORT", 10, -1}, {5, "ARTILLERY_READY", 11, -1}, {6, "APC_SUPPORT", 13, -1}}},
        {"RADIO_ENEMY_SPOTTED", {{0, "ARMOR_SPOTTED", 14, -1}, {1, "INFANTRY_SPOTTED", 15, -1}, {2, "UNIT_SPOTTED", 16, -1}, {3, "SHIP_SPOTTED", 17, -1},
                                 {4, "SUBMARINE_SPOTTED", 18, -1}, {5, "AIRPLANE_SPOTTED", 19, -1}, {6, "SCOUT_SPOTTED", 20, -1}}},
        {"RADIO_GAME", {}},  // conquest: control points, built in radio_items
        {"LOCAL_CONFIRM", {{2, "LOCAL_DEFENDING", -1, 0}, {3, "LOCAL_ATTACKING", -1, 1}, {4, "LOCAL_ROGER", -1, 3}, {5, "LOCAL_NEGATIVE", -1, 2}}},
        {"LOCAL_ALARMS", {{0, "LOCAL_WAIT", -1, 4}, {1, "LOCAL_FIRE", -1, 19}, {2, "LOCAL_HOLD_FIRE", -1, 18}, {3, "LOCAL_FIRE_IN_HOLE", -1, 9},
                          {4, "LOCAL_MEDIC", -1, 20, "LOCAL_NEED_REPAIRS", 0, 21, 54}, {5, "LOCAL_TAKE_COVER", -1, 10, "LOCAL_CHECK_YOUR_SIX", 2, 11, 52},
                          {6, "LOCAL_BAIL_OUT", -1, 12, "LOCAL_ABANDON_SHIP", 1, 13, 53}}},
        {"LOCAL_TACTICS", {{0, "LOCAL_COVER_ME", -1, 14}, {1, "LOCAL_HOLD_POSITION", -1, 15}, {2, "LOCAL_GO_FOR_ENEMY_FLAG", -1, 16},
                           {3, "LOCAL_FALL_BACK", -1, 17}, {4, "LOCAL_STICK_TOGETHER", -1, 7, "LOCAL_GET_IN", 0, 8, 51},
                           {5, "LOCAL_FOLLOW_ME", -1, 6}, {6, "LOCAL_GO", -1, 5}}},
    };
    return menus;
}
constexpr int kRadioFirst[] = {1, 8, 15, 22, 27, 36, 43};  // the original's number of each category's F1; 22-28 the control points
}  // namespace

namespace {
// A message's button in menu/texture/radio (icon_<name>); the lexicon key's words, shortened as the files are named.
std::string radio_icon(const std::string& text) {
    static const std::map<std::string, std::string> names = {
        {"ROGER", "roger"}, {"NEGATIVE", "negative"}, {"PICKUP", "pickup"}, {"REINFORCEMENT", "reinforcement"},
        {"ANTITANK_SUPPORT", "at_support"}, {"NAVAL_SUPPORT", "naval_support"}, {"AIR_SUPPORT", "air_support"},
        {"ARTILLERY_READY", "art_ready"}, {"APC_SUPPORT", "apc_support"}, {"ARMOR_SPOTTED", "armor_spotted"},
        {"INFANTRY_SPOTTED", "inf_spotted"}, {"UNIT_SPOTTED", "unit_spotted"}, {"SHIP_SPOTTED", "ship_spotted"},
        {"SUBMARINE_SPOTTED", "sub_spotted"}, {"AIRPLANE_SPOTTED", "air_spotted"}, {"SCOUT_SPOTTED", "scout_spotted"},
        {"LOCAL_DEFENDING", "defending"}, {"LOCAL_ATTACKING", "attacking"}, {"LOCAL_ROGER", "roger"}, {"LOCAL_NEGATIVE", "negative"},
        {"LOCAL_WAIT", "wait"}, {"LOCAL_FIRE", "fire"}, {"LOCAL_HOLD_FIRE", "hold_fire"}, {"LOCAL_FIRE_IN_HOLE", "fire_hole"},
        {"LOCAL_MEDIC", "medic"}, {"LOCAL_NEED_REPAIRS", "need_repairs"}, {"LOCAL_TAKE_COVER", "take_cover"},
        {"LOCAL_CHECK_YOUR_SIX", "take_cover"}, {"LOCAL_BAIL_OUT", "bail_out"}, {"LOCAL_ABANDON_SHIP", "bail_out"},
        {"LOCAL_COVER_ME", "cover_me"}, {"LOCAL_HOLD_POSITION", "hold"}, {"LOCAL_GO_FOR_ENEMY_FLAG", "get_enemy_flag"},
        {"LOCAL_FALL_BACK", "fall_back"}, {"LOCAL_STICK_TOGETHER", "stick_together"}, {"LOCAL_GET_IN", "get_in"},
        {"LOCAL_FOLLOW_ME", "follow"}, {"LOCAL_GO", "go"}};
    auto it = names.find(text);
    return "icon_" + (it != names.end() ? it->second : std::string("cancel"));
}
}  // namespace

std::string Game::word(const std::string& key) const {
    auto it = words.find(key);
    return it != words.end() ? it->second : key;
}

// The open category's messages as they apply now: index = F-key, empty text = nothing on that key.
std::vector<Game::RadioLine> Game::radio_items() const {
    std::vector<RadioLine> items(7);
    if (radio_menu_ < 0) return items;
    int kind = cur < 0 ? -1 : vehicles[static_cast<size_t>(cur)].ship ? 1 : vehicles[static_cast<size_t>(cur)].plane ? 2 : 0;
    if (radio_menu_ == 3) {  // conquest: F1-F3 control points 1-3, F4 the closest, F5-F7 points 4-6; attack or defend by owner
        float p[3] = {cam.x, cam.y, cam.z};
        if (player >= 0 && cur < 0) phys.character_position(player, p);
        int closest = -1;
        float bd = 1e30f;
        for (size_t i = 0; i < game.flags.size(); ++i) {
            float dx = game.flags[i].pos[0] - p[0], dz = game.flags[i].pos[2] - p[2];
            if (dx * dx + dz * dz < bd) bd = dx * dx + dz * dz, closest = static_cast<int>(i);
        }
        for (int k = 0; k < 7; ++k) {
            int f = k == 3 ? closest : k < 3 ? k : k - 1;
            if (f < 0 || f >= static_cast<int>(game.flags.size())) continue;
            RadioLine& it = items[static_cast<size_t>(k)] = radio_line(kRadioFirst[3] + f, team);
            if (k == 3) it.shown = word("RADIO_CLOSEST_CONTROLPOINT");
        }
        return items;
    }
    for (const RadioMsg& m : radio_menus()[static_cast<size_t>(radio_menu_)].second) {
        bool swap = m.in_vehicle && kind >= 0 && (m.vehicle_kind == 0 || m.vehicle_kind == kind);
        items[static_cast<size_t>(m.key)] = {swap ? m.in_vehicle : m.text, "", "", m.radio, swap ? m.vehicle_voice : m.voice,
                                             swap ? m.vehicle_number : kRadioFirst[radio_menu_] + m.key};
    }
    return items;
}

Game::RadioLine Game::radio_line(int number, int tm) const {
    if (const int f = number - kRadioFirst[3]; f >= 0 && f < 7) {
        if (f >= static_cast<int>(game.flags.size())) return {};
        const ConquestFlag& flag = game.flags[static_cast<size_t>(f)];
        const bool own = flag.team == tm;
        return {own ? "DEFEND" : "ATTACK", flag.name, flag.name, own ? 22 : 21, -1, number};
    }
    for (size_t c = 0; c < radio_menus().size(); ++c)
        for (const RadioMsg& m : radio_menus()[c].second) {
            if (kRadioFirst[c] + m.key == number) return {m.text, "", "", m.radio, m.voice, number};
            if (m.in_vehicle && m.vehicle_number == number) return {m.in_vehicle, "", "", m.radio, m.vehicle_voice, number};
        }
    // CTF's and the artillery call, which our menu does not send
    static const std::map<int, std::pair<const char*, int>> others = {{55, {"LOCAL_GO_FOR_ENEMY_FLAG", 2}}, {56, {"LOCAL_PROTECT_FLAG", 3}},
        {57, {"LOCAL_GET_FLAG_BACK", 5}}, {58, {"LOCAL_PROTECT_FLAGCARRIER", 4}}, {59, {"ARTILLERY_SUPPORT", 12}}};
    if (auto o = others.find(number); o != others.end()) return {o->second.first, "", "", o->second.second, -1, number};
    return {};
}

void Game::radio(int key) {
    if (now > radio_until_) radio_menu_ = -1;  // shortcut: the menu closes after 5 s untouched (timing unread)
    if (key < 0 || player < 0 || player_dead) return;
    if (radio_menu_ < 0) {
        if (key < 7) radio_menu_ = key, radio_until_ = now + 5;
        else if (key == 7) radio_bar_ = !radio_bar_;  // F8: the category row on / off
        return;
    }
    auto items = radio_items();
    radio_menu_ = -1;
    if (key >= 7 || items[static_cast<size_t>(key)].text.empty()) return;  // nothing on that key: closes the menu
    if (!radio_limit_.pass(now)) return;
    const RadioLine& m = items[static_cast<size_t>(key)];
    float p[3];
    if (cur < 0) phys.character_position(player, p);
    else std::copy_n(phys.transform(vehicles[static_cast<size_t>(cur)].id).m + 12, 3, p);
    radio_sent_ = m.number;
    say(m, opt.player_name, team, soldier_tmpl, p, -1);
}

void Game::say(const RadioLine& m, const std::string& name, int tm, const std::string& tmpl, const float at[3], int source) {
    if (m.radio >= 0) {
        announce(5);
        const float* ear = sounds.back().pos;
        const std::array<float, 3> p = {ear[0], ear[1], ear[2]};
        sounds.push_back({tmpl, p, -1, false, false, "menu/menuradiosound.ssc", m.radio});
    } else {
        sounds.push_back({tmpl, {at[0], at[1] + 1.5f, at[2]}, source, false, false, "soldiervoice.ssc", m.voice});
        if (tm != team) return;  // the enemy's voice is heard, not read
    }
    const std::string text = name + ": " + word("RADIO_" + m.text) + (m.extra.empty() ? "" : " " + m.extra);
    std::printf("radio: %s\n", text.c_str());
    note(text);
}

void Game::step(float t, float dt, const GameInput& keys) {
    now = t;
    GameInput in = keys;
    if (cur < 0 && !player_dead && down(player)) in.forward = in.right = 0, in.jump = in.use = in.fire = in.alt_fire = in.reload = in.prone = false, in.select = -1, in.wheel = 0;
    if (!opt.client) sounds.clear();  // a client's: Follower, before show() adds to them
    move_f = move_r = 0;
    if (in.use && !opt.client) get_in_out();
    if (opt.spawn_screen && player >= 0) {
        if (player_dead != was_dead_) was_dead_ = spawn.open = player_dead;
        if (game.winner) spawn.open = false;
        if (spawn.chosen) {
            const auto all = spawn_groups();
            const auto g = all.find(spawn.group);
            if (g == all.end() || !g->second.active || g->second.team != team) spawn.chosen = false, spawn.lost = true;
        }
    }
    if (std::exchange(wheel_sound_, false)) menu_sound(1);
    radio(in.radio);
    if (in.view && cur >= 0) gunner_view = !gunner_view;  // --drive has no player
    if (player >= 0) {
        if (cur < 0 && !player_dead)
            hand_dev.update(hand, posture, in.forward != 0, in.right != 0, !phys.character_on_ground(player), dt * 30);
        if (cur >= 0 || player_dead) windup_ = {};
        if (cur < 0 && !player_dead && windup_.leaves_at < 0) {
            const size_t next = charge_slot(loadout, slot, hand_ammo, in.alt_fire && !alt_held_, in.select);
            select(next != slot || in.select < 0 ? next : slot_of(loadout, in.select));
        }
        if (in.prone) lying = !lying;
        if (in.select == 8 && cur < 0 && !player_dead) open_chute(player);  // the original's key, 9
        if (float d = fall_damage(player, soldier_tmpl); d > 0 && !player_dead && !opt.client) {
            player_hp -= d;
            std::printf("fall: %.1f damage\n", d);
            float p[3];
            phys.character_position(player, p);
            voice(player, p, soldier_tmpl, -1, player_hp <= 0);
            if (player_hp <= 0) kill_line(nullptr, opt.player_name, team), player_dies();
        }
        if (int want = lying ? 2 : in.crouch ? 1 : 0; cur < 0 && !player_dead && want != posture && phys.set_posture(player, want)) posture = want;
        placed_charges();
        hand_ammo.tick(t, hand, dt);
        if (in.reload) hand_ammo.reload(t, hand);
        if (bool r = hand_ammo.reloading(t); r && !was_reloading && !player_dead) {
            float p[3];
            phys.character_position(player, p);
            sounds.push_back({hand.name, {p[0], p[1] + 1.5f, p[2]}, -1, true});
        }
        was_reloading = hand_ammo.reloading(t);
    }
    bool pull = in.fire && !(cur < 0 && hand.fire_once && fire_held);  // fireOnce: one round per click on foot
    fire_held = in.fire;
    const bool own_shots = !player_dead && !(opt.client && cur >= 0);  // a client's vehicle fires when the server says so
    if (cur >= 0) {
        if (pull && own_shots) fire(t);
    } else if (own_shots) {
        bool began;
        const bool leaves = windup_.step(hand, hand_ammo, pull, in.alt_fire, t, dt, hand_next, began);
        if (began) last_shot = t;
        if (leaves) fire(t, windup_.power);
        if (leaves && hand.fire_delay > 0) windup_.power = 0;
    }
    if (in.alt_fire && own_shots) fire_alt(t);
    for (action_dt_ += opt.client ? 0 : dt; action_dt_ >= 1.0f / 30; action_dt_ -= 1.0f / 30) {  // a client's: with each action sent
        float turn, up;
        recoil(++actions_, turn_axis(in.forward, in.right), turn, up);
    }
    // On foot the alternate trigger (right mouse) toggles the weapon's zoom (zoomFov); a vehicle, death, a reload
    // or another weapon drops it. shortcut: toggled, not held (the original's behaviour unread).
    if (cur < 0 && in.alt_fire && !alt_held_ && hand.zoom_fov > 0) zoomed = !zoomed;
    alt_held_ = in.alt_fire;
    if (cur >= 0 || player_dead || hand_ammo.reloading(t)) zoomed = false;
    cam.fov = zoom_view() ? hand.zoom_fov : 1.0f;
    if (cur >= 0 && !vehicles[static_cast<size_t>(cur)].wrecked) {
        Veh& v = vehicles[static_cast<size_t>(cur)];
        if (in.seat >= 0 && !opt.client) take_seat(in.seat);
        if (seat == 0 && in.pitch > 0 && troop_boat(v) && !opt.client) ashore(v, t);  // the ramp (c_PIPitch) goes down; before drive(): it zeroes the controls
        if (seat == 0) phys.drive(v.id, in.throttle, in.yaw, in.pitch, in.roll);
        if (!opt.client) phys.look(v.id, in.look_x, in.look_y, seat);
        walk(0, 0, false, false, dt);
    } else {
        walk(in.forward, in.right, in.jump, in.slow, dt);
    }
    if (!opt.client) think(t, dt);
    seat_crews(), bodies();
    phys.step(dt);
    apply_hits();
    footsteps(t, dt);
    landing_gear(dt);
    armor_effects();
    follow_shells();
    effects.step(dt);
}

// An effect at pos with its z axis ("Dof") along dir; without one, up (shortcut: impacts face up, not along the hit
// surface's normal, which hits do not carry). sound: also its sound script (EffectBundle loadSoundScript).
void Game::effect(const std::string& name, const float pos[3], const float dir[3], bool sound) {
    if (name.empty() || opt.server) return;  // seen and heard by the clients
    if (sound) sounds.push_back({name, {pos[0], pos[1], pos[2]}, -1, false, true});
    float z[3] = {0, 1, 0};
    if (dir) {
        float l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (l > 1e-6f) z[0] = dir[0] / l, z[1] = dir[1] / l, z[2] = dir[2] / l;
    }
    float ref[3] = {0, 1, 0};
    if (std::fabs(z[1]) > 0.9f) ref[1] = 0, ref[2] = 1;
    float x[3] = {ref[1] * z[2] - ref[2] * z[1], ref[2] * z[0] - ref[0] * z[2], ref[0] * z[1] - ref[1] * z[0]};
    float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    for (float& c : x) c /= xl;
    float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    Mat4 m = Mat4::identity();
    for (int i = 0; i < 3; ++i) m.m[i] = x[i], m.m[4 + i] = y[i], m.m[8 + i] = z[i], m.m[12 + i] = pos[i];
    effects.spawn(name, m);
}

// Damage smoke and fire (addArmorEffect) while a vehicle's hit points are below their mark, on its body; a wreck
// burns on for 30 s (guessed: the original wreck's lifetime is unread). Part effects (dust, exhaust, bow waves) run
// while it has a driver and is not wrecked, over the ground materials they list (addWorkOnMaterial; 1: water) and
// within 1.5 m of that surface (shortcut: parts at their rest position, suspension travel ignored).
void Game::armor_effects() {
    std::vector<char> driven(vehicles.size(), 0);
    if (cur >= 0 && seat == 0 && !player_dead) driven[static_cast<size_t>(cur)] = 1;
    for (const Bot& b : bots)
        if (!b.dead && b.veh >= 0 && b.vseat == 0) driven[static_cast<size_t>(b.veh)] = 1;
    for (size_t vi = 0; vi < vehicles.size(); ++vi) {
        Veh& v = vehicles[vi];
        if (v.armor_fx.empty() && v.part_fx.empty()) continue;
        Mat4 m = phys.transform(v.id);
        float sp = phys.speed(v.id), vel[3] = {m.m[8] * sp, m.m[9] * sp, m.m[10] * sp};
        for (Veh::PartFx& fx : v.part_fx) {
            Mat4 at = m * fx.local;
            bool want = driven[vi] && !v.wrecked;
            if (const EffectDef* d = want ? effects.lookup(fx.effect) : nullptr; d && !d->materials.empty()) {
                float x = at.m[12], y = at.m[13], z = at.m[14];
                bool wet = info.water_level > ground(x, z) && y - info.water_level < 1.5f;
                bool on_ground = y - ground(x, z) < 1.5f && !wet;
                int mat = ground_material(x, z);
                want = std::any_of(d->materials.begin(), d->materials.end(), [&](int k) { return k == 1 ? wet : on_ground && k == mat; });
            }
            if (want && (fx.id < 0 || !effects.alive(fx.id))) fx.id = effects.spawn(fx.effect, at, vel);
            else if (want) effects.move(fx.id, at, vel);
            else if (fx.id >= 0) effects.stop(fx.id), fx.id = -1;
        }
        for (Veh::ArmorFx& fx : v.armor_fx) {
            if (fx.below <= 0) continue;
            bool want = v.hp < fx.below && !(v.wrecked && now - v.wrecked_at > 30);
            Mat4 at = m * translate(fx.pos[0], fx.pos[1], fx.pos[2]);
            if (want && (fx.id < 0 || !effects.alive(fx.id))) fx.id = effects.spawn(fx.effect, at);  // again if it ran out
            else if (want) effects.move(fx.id, at);
            else if (fx.id >= 0) effects.stop(fx.id), fx.id = -1;
        }
    }
}

void Game::demo(float sim_seconds) {
    move_f = move_r = 0;
    sounds.clear();
    if (player >= 0) demo_play(sim_seconds);
    else if (cur >= 0) demo_vehicle();
}

// --shot with --play: settle, shoot at the nearest enemy, run 2 s, get into the nearest vehicle, drive 2 s, get out,
// then sim_seconds of conquest; prints the track, the game and how far the parked vehicles moved while settling.
void Game::demo_play(float sim_seconds) {
    auto tick = [&] {
        hand_ammo.tick(now, hand, 1.0f / 60);
        think(now, 1.0f / 60);
        seat_crews(), bodies();
        phys.step(1.0f / 60);
        apply_hits();
        armor_effects();
        follow_shells();
        effects.step(1.0f / 60);
        now += 1.0f / 60;
    };
    auto track = [&](const char* what) {
        float p[3];
        phys.character_position(player, p);
        std::printf("%s: soldier %.1f %.1f %.1f%s\n", what, p[0], p[1], p[2], cur >= 0 ? " (in a vehicle)" : "");
    };
    for (int i = 0; i < 60; ++i) walk(0, 0, false, false), tick();
    track("start");
    for (int i = 0; i < 120; ++i) {  // aim at the nearest living enemy within 150 m and fire
        float p[3], best = 150 * 150;
        phys.character_position(player, p);
        const Bot* tgt = nullptr;
        for (const Bot& b : bots) {
            float d = (b.pos[0] - p[0]) * (b.pos[0] - p[0]) + (b.pos[2] - p[2]) * (b.pos[2] - p[2]);
            if (!b.dead && b.team != team && d < best) best = d, tgt = &b;
        }
        if (!tgt) break;
        float dx = tgt->pos[0] - p[0], dy = tgt->pos[1] + 1.2f - (p[1] + 1.5f), dz = tgt->pos[2] - p[2];
        cam.yaw = std::atan2(dx, dz), cam.pitch = std::atan2(dy, std::sqrt(dx * dx + dz * dz));
        walk(0, 0, false, false);
        fire(now);
        tick();
    }
    for (int i = 0; i < 120; ++i) walk(1, 0, false, false), tick();
    walk(0, 0, false, false);
    track("ran 2 s");
    const bool aboard = cur >= 0;  // started in the --drive vehicle: stays in
    if (!aboard) get_in_out();
    for (int i = 0; i < 120 && cur >= 0; ++i) {
        phys.drive(vehicles[static_cast<size_t>(cur)].id, 1, 0);
        fire(now);
        tick();
    }
    if (!aboard) get_in_out();
    for (int i = 0; i < 60; ++i) tick();
    track("end");
    for (int i = 0; i < static_cast<int>(sim_seconds * 60) && !game.winner; ++i) walk(0, 0, false, false), tick();
    int alive = 0, running = 0;
    for (const Bot& b : bots) alive += !b.dead, running += !b.dead && b.moving;
    std::printf("after %.0f s: %d of %zu bots alive, %d running for a flag; flags held %d / %d; tickets %.1f / %.1f, score %d / %d, captures %d / %d%s; player %s; "
                "bot deaths %d / %d; stuck sidesteps %d; grenades %d, mines %d, packs %d, bombs %d; boardings %d, stationary guns %d, wrecks %d, vehicles back %d\n",
                now, alive, bots.size(), running, game.owned(1), game.owned(2), game.tickets[1], game.tickets[2], game.score[1], game.score[2], game.captures[1], game.captures[2],
                game.winner ? (game.winner == 1 ? ", team 1 won" : game.winner == 2 ? ", team 2 won" : ", draw") : "", player_dead ? "dead" : "alive", deaths[1], deaths[2],
                detours, grenades_thrown, mines_laid, packs_laid, bombs, boardings, guns_manned, wrecks, respawned_vehicles);
    // Parked vehicles after 5 s: those pushed away (spawned inside something) or tipped over.
    int moved = 0, tipped = 0;
    for (size_t i = 0; i < vehicles.size(); ++i) {
        if (static_cast<int>(i) == cur) continue;
        Mat4 t = phys.transform(vehicles[i].id);
        const Mat4& w = vehicles[i].start;
        float dx = t.m[12] - w.m[12], dy = t.m[13] - w.m[13], dz = t.m[14] - w.m[14];
        if (dx * dx + dy * dy + dz * dz > 4) ++moved, std::printf("  moved: %s %.1f %.1f %.1f\n", vehicles[i].name.c_str(), dx, dy, dz);
        if (t.m[5] < 0.7f) ++tipped, std::printf("  tipped: %s up %.2f\n", vehicles[i].name.c_str(), t.m[5]);
    }
    std::printf("parked vehicles: %zu, moved > 2 m: %d, tipped: %d\n", vehicles.size(), moved, tipped);
}

// --shot with --drive: settles 2 s, drives 4 s (last 2 s steering right) firing from 2 s; aircraft: 20 s take-off,
// pulling up from 12 s to 16 s. Prints the track.
void Game::demo_vehicle() {
    const Veh& v = vehicles[static_cast<size_t>(cur)];
    int steps = v.plane ? 1200 : 360;
    for (int i = 0; i < steps; ++i) {
        if (v.plane) phys.drive(v.id, i < 120 ? 0.0f : 1.0f, 0, i >= 720 && i < 960 ? -0.4f : 0.0f);
        else phys.drive(v.id, i < 120 ? 0.0f : 1.0f, i < 240 || opt.fire_ahead ? 0.0f : 1.0f);
        if (!opt.fire_ahead) phys.look(v.id, i >= 120 ? 1.0f : 0.0f, i >= 120 ? -1.0f : 0.0f);  // turrets swing round, guns up
        if (i >= 120 && i % 20 == 0) refresh_muzzles(vehicles[static_cast<size_t>(cur)]), fire(static_cast<float>(i) / 60.0f);
        seat_crews(), bodies();
        phys.step(1.0f / 60);
        apply_hits();
        armor_effects();
        follow_shells();
        effects.step(1.0f / 60);
        Mat4 t = phys.transform(v.id);
        if (i % 30 == 29) std::printf("t %.1f s: pos %.1f %.1f %.1f, up %.2f %.2f %.2f, speed %.1f m/s\n", (i + 1) / 60.0, t.m[12], t.m[13], t.m[14], t.m[4], t.m[5], t.m[6], phys.speed(v.id));
    }
}

void Game::pose() {
    // Every vehicle's parts (wheels, turrets, control surfaces, propellers); destroyed ones show their wreck.
    const Mat4 hidden = translate(0, -10000, 0);
    if (!cockpits_hidden_) {  // static objects' cockpit insides (vehicles hide theirs each pose)
        for (DrawItem& it : scene)
            if (it.cockpit == 2) it.world = hidden;
        cockpits_hidden_ = true;
    }
    for (const FlagItem& fi : flag_items_)  // shortcut: neutral shows no flag and capture does not lower it (unverified)
        scene[fi.item].world = fi.flag < game.flags.size() && game.flags[fi.flag].team == scene[fi.item].team ? fi.world : hidden;
    for (size_t k = 0; k < game.ctf.size() && k < ctf_items_.size(); ++k) {
        const CtfFlag& f = game.ctf[k];
        const std::vector<DrawItem>& parts = tree_at(f.tmpl, translate(f.pos[0], f.pos[1], f.pos[2])).items;
        for (size_t i = 0; i < parts.size() && i < ctf_items_[k].second; ++i) scene[ctf_items_[k].first + i].world = parts[i].world;
    }
    for (Veh& v : vehicles) {
        Mat4 t = phys.transform(v.id);
        bool mine = static_cast<int>(&v - vehicles.data()) == cur && !v.wrecked;
        const ObjectPlan& plan = tree_at(v.name, v.wrecked ? hidden : t, nullptr, false, [&](const std::string& n, int o) { return phys.joint(v.id, n, o); });
        const std::vector<Node>& nodes = plan.nodes;
        const std::vector<DrawItem>& parts = plan.items;
        place_guns(v, nodes, parts);
        std::set<std::string> own;  // the nodes of the player's seat
        if (mine) {  // the seat's eye: the first Camera below its PlayerControlObject, not inside another seat's
            has_eye_ = false;
            const std::string want = seat >= 0 && static_cast<size_t>(seat) < v.seats.size() ? v.seats[static_cast<size_t>(seat)].pco : "";
            size_t at = 0;
            while (at < nodes.size() && nodes[at].name != want) ++at;
            if (at == nodes.size()) at = 0;
            for (size_t k = at + 1; k < nodes.size() && nodes[k].depth > nodes[at].depth; ++k) {
                if (nodes[k].type == "playercontrolobject") {
                    int d = nodes[k].depth;
                    while (k + 1 < nodes.size() && nodes[k + 1].depth > d) ++k;
                    continue;
                }
                own.insert(nodes[k].name);
                if (nodes[k].type == "camera" && !has_eye_) {
                    eye_ = nodes[k].world, has_eye_ = true;
                    // The eye stands off the point the camera turns about (Mac client RotationalBundle::handleUpdate).
                    float pivot[3] = {};
                    if (auto o = con.templates["objecttemplate"].find(nodes[k].name); o != con.templates["objecttemplate"].end())
                        for (const auto& [key, a] : o->second.props)
                            if (key == "setpivotposition" && !a.empty()) parse_vec3(a[0], pivot);
                    eye_ = eye_ * translate(pivot[0], pivot[1], pivot[2]);
                }
            }
        }
        // First person in a cockpit: the vehicle's own outside would wall the eye in (no back-face culling), so only
        // the seat's weapons and its cockpit inside are drawn; elsewhere cockpit insides are hidden.
        // A seat without a cockpit of its own (a tank's roof gunner) sees the vehicle from outside, as the original.
        const auto cockpit = [&](const DrawItem& p) { return p.cockpit == 2 && own.count(p.owner) != 0; };
        bool inside = mine && gunner_view && has_eye_ && std::any_of(parts.begin(), parts.end(), cockpit);
        const Seat* my_seat = mine && seat >= 0 && static_cast<size_t>(seat) < v.seats.size() ? &v.seats[static_cast<size_t>(seat)] : nullptr;
        for (size_t i = 0; i < parts.size() && i < v.parts; ++i) {
            DrawItem& it = scene[v.first + i];
            it.world = parts[i].world;
            if (it.uv_speed[0] != 0 || it.uv_speed[1] != 0) {
                // The Mac client adds speed x the side's track speed (m/s) at every picture; 60 a second is ours. Its sign
                // is against u on the ground side of every mesh, so the offset is taken away.
                const float x = (it.world.m[12] - t.m[12]) * t.m[0] + (it.world.m[13] - t.m[13]) * t.m[1] + (it.world.m[14] - t.m[14]) * t.m[2];
                for (int k = 0; k < 2; ++k) it.uv[k] = std::fmod(-60 * it.uv_speed[k] * phys.track_run(v.id, x), 1.0f);
            }
            if (inside) {
                const auto holds = [&](const Gun& g) {  // the gun, or what it is mounted on
                    return parts[i].owner == g.def.name || std::any_of(nodes.begin(), nodes.end(), [&](const Node& n) {
                        return n.name == g.def.name && n.parent >= 0 && own.count(parts[i].owner) && nodes[static_cast<size_t>(n.parent)].name == parts[i].owner;
                    });
                };
                bool keep = cockpit(parts[i]) || (my_seat && std::any_of(my_seat->guns.begin(), my_seat->guns.end(), holds));
                if (!keep) scene[v.first + i].world = hidden;
            } else if (parts[i].cockpit == 2) {
                scene[v.first + i].world = hidden;
            }
        }
        if (!v.wrecked && !v.wreck_shown) continue;  // hidden already
        v.wreck_shown = v.wrecked;
        const std::vector<DrawItem>& wreck = tree_at(v.name, v.wrecked ? t : hidden, nullptr, true).items;
        for (size_t i = 0; i < wreck.size() && i < v.wreck_parts; ++i) scene[v.wreck_first + i].world = wreck[i].world;
    }
    cam.roll = 0;
    if (cur >= 0) {
        const Veh& v = vehicles[static_cast<size_t>(cur)];
        const Mat4 t = phys.transform(v.id);
        const Seat* st = seat >= 0 && static_cast<size_t>(seat) < v.seats.size() ? &v.seats[static_cast<size_t>(seat)] : nullptr;
        if (gunner_view && !has_eye_) {  // no Camera of its own: from just behind its weapon, else over the hull
            const Mat4& m = st && st->has_muzzle ? st->muzzle : t;
            const float flat = std::max(1e-3f, std::hypot(m.m[8], m.m[10]));
            cam.x = m.m[12] - 0.3f * m.m[8] / flat, cam.y = m.m[13] + (st && st->has_muzzle ? 0.4f : 2), cam.z = m.m[14] - 0.3f * m.m[10] / flat;
            cam.yaw = std::atan2(m.m[8], m.m[10]), cam.pitch = std::atan2(m.m[9], flat);
        }
        // From outside, as the original's Camera::getTransformation (view mode 12): behind the hull, wherever its guns point,
        // by 1.2 times its size and the more the faster it goes, looking at the seat's eye. It glides out from there.
        if (gunner_view) chase_[0] = chase_[1] = chase_[2] = 0;
        else {
            const float eye[3] = {has_eye_ ? eye_.m[12] : t.m[12], has_eye_ ? eye_.m[13] : t.m[13] + 2, has_eye_ ? eye_.m[14] : t.m[14]};
            const float back = 1.2f * size_of(v.name), part = opt.shot ? 1 : 1 - std::exp(-2 * std::clamp(now - chased_at_, 0.0f, 0.1f));
            float speed[3];
            phys.velocity(v.id, speed);
            for (int i = 0; i < 3; ++i) chase_[i] += (back * (0.3f * t.m[4 + i] - t.m[8 + i]) - 0.6f * speed[i] - chase_[i]) * part;
            cam.x = eye[0] + chase_[0], cam.z = eye[2] + chase_[2], cam.y = std::max(eye[1] + chase_[1], ground(cam.x, cam.z) + 1);
            const float d[3] = {eye[0] - cam.x, eye[1] - cam.y, eye[2] - cam.z};
            cam.yaw = std::atan2(d[0], d[2]), cam.pitch = std::atan2(d[1], std::hypot(d[0], d[2]));
        }
        chased_at_ = now;
        if (gunner_view && has_eye_) {  // the seat's Camera node: position, facing (turret yaw, gun pitch) and lean
            const Mat4& e = eye_;
            float fl = std::sqrt(e.m[8] * e.m[8] + e.m[10] * e.m[10]);
            cam.x = e.m[12], cam.y = e.m[13], cam.z = e.m[14];
            cam.yaw = std::atan2(e.m[8], e.m[10]), cam.pitch = std::atan2(e.m[9], fl), cam.roll = lean_of(e);
        }
    }
    soldiers.clear();
    if (player >= 0) {
        float p[3];
        phys.character_position(player, p);
        if (player_dead) std::copy(player_died, player_died + 3, p);  // the character itself is parked far below the world
        if (!player_dead || !player_life_) {
            if (std::exchange(death_seen_, -1.0f) >= 0) killer_ = -1;
        } else if (death_seen_ < 0) {
            death_seen_ = now, body_yaw_ = cam.yaw, std::copy(p, p + 3, body_at_);
        }
        // The soldier faces the camera direction; hidden far below while in a vehicle or seen in first person.
        bool fp = first_person && cur < 0 && !player_dead;
        // seated where the seat shows its soldier (Willys, gunners on top); not in the seat's first-person view, where the
        // body stood in front of the eye
        const Seat* in_seat = gunner_view ? nullptr : shown_seat(cur, seat);
        Mat4 w = in_seat ? seated(cur, *in_seat)
                 : cur >= 0 || fp || (player_dead && !player_life_) ? translate(0, -10000, 0) : translate(p[0], p[1], p[2]) * rotation_ypr((death_seen_ >= 0 ? body_yaw_ : cam.yaw) * 57.29578f, 0, 0);
        const std::vector<DrawItem>& parts = tree_at(soldier_tmpl, w, hide_1p).items;
        for (size_t i = 0; i < parts.size() && i < sol_parts; ++i) scene[sol_first + i].world = parts[i].world;
        if (phys.character_on_ground(player) || cur >= 0) {  // in the air: keep the last state
            const char* base = posture == 2 ? "lb_lie" : posture == 1 ? "lb_crouch" : "";
            if (*base)
                lower_state = std::string(base) + (move_f > 0.1f ? "forward" : move_f < -0.1f ? "backward"
                                                 : move_r > 0.1f ? "straferight" : move_r < -0.1f ? "strafeleft" : "");
            else
                lower_state = move_f > 0.1f ? "lb_runforward" : move_f < -0.1f ? "lb_runbackward"
                            : move_r > 0.1f ? "lb_straferight" : move_r < -0.1f ? "lb_strafeleft" : "lb_stand";
        }
        // Upper body: the held weapon's state (copyState2 names them by weapon: Ub_StandAimBar1918).
        std::string held = cur < 0 ? hand.name : "";
        std::string upper = posture == 2 ? "ub_lie" + held : posture == 1 ? "ub_crouch" + held
                          : std::fabs(move_f) > 0.1f || std::fabs(move_r) > 0.1f ? "ub_runforward" + held : "ub_standaim" + held;
        SoldierView me;
        me.first = sol_first, me.parts = sol_parts, me.lower = lower_state, me.upper = held.empty() ? "" : upper;
        if (!held.empty()) arm_states(me, held, hand, hand_ammo, last_shot, posture, raised_);
        if (!first_person) flinching(player, last_shot, me);  // the states have no first-person animation
        if (cur < 0 && slot < loadout_items.size()) me.held_first = loadout_items[slot].first, me.held_parts = windup_.empty_hand(hand, now) ? 0 : loadout_items[slot].second;
        if (in_seat) me.lower = in_seat->lower, me.upper = in_seat->upper, me.half = in_seat->show == 2, me.weapon.clear();
        else if (player_dead) death_view(player, strides_[player].dead_at, me);
        else if (cur < 0) motion_states(player, move_f, me);  // after the held weapon: swim / ladder / fall states hide it
        // First person: the 1p arms and body hang from the camera at the eye (center1pHands + the weapon's soldierCameraPosition), with the states'
        // first-person animations; the held weapon follows their right hand.
        Mat4 eye = translate(p[0], p[1] + eye_height(), p[2]) * rotation_ypr(cam.yaw * 57.29578f, -cam.pitch * 57.29578f, 0);
        // through a scope the arms and weapon are not drawn (shortcut: soldierZoomPosition, the zoomed weapon's offset, is not applied)
        Mat4 rig = fp && !(zoom_view() && !hand.scope.empty()) ? eye * translate(hands[0] + hand.cam_pos[0], hands[1] + hand.cam_pos[1], hands[2] + hand.cam_pos[2]) : translate(0, -10000, 0);
        const std::vector<DrawItem>& fparts = tree_at(soldier_tmpl, rig, hide_3p).items;
        for (size_t i = 0; i < fparts.size() && i < fp_parts; ++i) scene[fp_first + i].world = fparts[i].world;
        if (fp) {
            SoldierView mine = me;
            mine.first = fp_first, mine.parts = fp_parts, mine.first_person = true, mine.fov = hands_fov;
            mine.muzzle = hand.muzzle, mine.shot = last_shot;
            std::copy(hand.muzzle_pos, hand.muzzle_pos + 3, mine.muzzle_pos);
            soldiers.push_back(mine);
        } else {
            soldiers.push_back(me);
        }
        shake(me.lower, me.upper);
        if (chute_parts) {
            bool open = cur < 0 && phys.parachute_open(player);
            // The model's origin is its harness: at the shoulders (1.3 m, fitted by eye on a screenshot).
            Mat4 cw = open ? translate(p[0], p[1] + 1.3f, p[2]) * rotation_ypr(cam.yaw * 57.29578f, 0, 0) : translate(0, -10000, 0);
            const std::vector<DrawItem>& cp = tree_at("Parachute", cw).items;
            for (size_t i = 0; i < cp.size() && i < chute_parts; ++i) scene[chute_first + i].world = cp[i].world;
        }
        if (fp) {
            cam.x = eye.m[12], cam.y = eye.m[13], cam.z = eye.m[14];
        } else if (death_seen_ >= 0) {
            // shortcut: stays there; after 10 s the original goes on to other players
            const float t = now - death_seen_;
            if (const size_t k = static_cast<size_t>(killer_); killer_ >= 0 && k < bots.size() && t < 5) {  // where they are until then
                if (bots[k].veh < 0) std::copy(bots[k].pos, bots[k].pos + 3, killer_at_);
                else std::copy_n(phys.transform(vehicles[static_cast<size_t>(bots[k].veh)].id).m + 12, 3, killer_at_);
            }
            death_camera(cam, body_at_, t, killer_ >= 0 ? killer_at_ : nullptr);
        } else if (cur < 0) {  // over the shoulder: --shot, before the first spawn, soldiers without first-person parts
            float dx = std::sin(cam.yaw) * std::cos(cam.pitch), dy = std::sin(cam.pitch), dz = std::cos(cam.yaw) * std::cos(cam.pitch);
            cam.x = p[0] - dx * 4.5f, cam.y = p[1] + eye_height() + 0.2f - dy * 4.5f, cam.z = p[2] - dz * 4.5f;
        }
    }
    for (Bot& b : bots) {  // running, standing or fallen, facing where they go or aim; crews are not drawn (shortcut)
        if (!b.dead && b.veh < 0) phys.character_position(b.ch, b.pos);
        const Seat* bseat = b.dead ? nullptr : shown_seat(b.veh, b.vseat);
        Mat4 bw = bseat ? seated(b.veh, *bseat)
                  : b.veh >= 0 ? translate(0, -10000, 0) : translate(b.pos[0], b.pos[1], b.pos[2]) * rotation_ypr(b.yaw, 0, 0);
        const std::vector<DrawItem>& parts = tree_at(b.tmpl, bw, hide_1p).items;
        for (size_t i = 0; i < parts.size() && i < b.parts; ++i) scene[b.first + i].world = parts[i].world;
        SoldierView v;
        const InHand held = in_hand(b, now);
        v.first = b.first, v.parts = b.parts, v.held_first = held.first, v.held_parts = held.parts;
        if (b.dead) death_view(b.ch, b.ch >= 0 ? strides_[b.ch].dead_at : -1, v), soldiers.push_back(v);
        else {
            soldier_view(b, v);
            soldiers.push_back(v);
        }
    }
}

std::string Game::kit_word(int kit, const std::string& prop) const {
    if (const ConObject* t = object_template(kit_template(team, kit)))
        for (const auto& [m, a] : t->props)
            if (m == prop && a.size() >= 2) {  // the first argument is the kit's place in the list
                std::string v = a[1];
                v.erase(std::remove(v.begin(), v.end(), '"'), v.end());
                return v;
            }
    return "";
}

// The Mac client's getPlayersSortedByScore: score, kills, fewer deaths; ours keeps the places' order where it goes by the
// time of joining.
std::vector<ScoreRow> Game::scores() const {
    std::vector<ScoreRow> out;
    if (player >= 0) out.push_back({opt.player_name, team, opt.kit, own_ping_, own_tally_, true, player_dead, true});
    for (size_t i = 0; i < bots.size(); ++i) {
        const Bot& b = bots[i];
        if (opt.client && std::none_of(shown_places_.begin(), shown_places_.end(), [&](const auto& p) { return p.second == i; })) continue;
        out.push_back({b.name, b.team, b.kit, b.ping, b.tally, opt.client ? b.person : b.human, b.dead, false});
    }
    std::stable_sort(out.begin(), out.end(), [](const ScoreRow& a, const ScoreRow& b) {
        return std::tuple(-a.tally.score, -a.tally.kills, a.tally.deaths) < std::tuple(-b.tally.score, -b.tally.kills, b.tally.deaths);
    });
    return out;
}

std::array<int, 5> Game::kit_counts() const {
    std::array<int, 5> n{};
    for (const Bot& b : bots)
        if (!b.dead && b.team == team && b.kit >= 0 && b.kit < 5) ++n[static_cast<size_t>(b.kit)];
    return n;
}

std::string Game::minimap_icon(const std::string& tmpl, float* size) const {
    std::string tex;
    if (const ConObject* t = object_template(tmpl))
        for (auto& [k, a] : t->props) {
            if (a.empty()) continue;
            if (k == "setminimapicon") tex = menu_texture(a[0]);
            else if (k == "setminimapiconsize" && size) {
                float v = static_cast<float>(std::atof(a[0].c_str()));
                if (std::isfinite(v) && v > 0 && v <= 128) *size = v;
            }
        }
    return tex;
}

void Game::shake(const std::string& lower, const std::string& upper) {
    const float dt = std::clamp(now - shaken_at_, 0.0f, 0.1f);
    if (blasted_) jolt_.set("bigexplosion");
    else if (player_hp < shaken_hp_) jolt_.set(player_dead ? "dieshake" : "hitshake");
    shaken_at_ = now, shaken_hp_ = player_hp, blasted_ = false, view_shake_ = {};
    if (cur < 0 && !player_dead) {
        legs_shake_.set(lower), legs_shake_.add(shakes_, dt, view_shake_);
        arms_shake_.set(upper), arms_shake_.add(shakes_, dt, view_shake_);
    }
    if (!jolt_.add(shakes_, dt, view_shake_)) jolt_ = {};
}

Camera Game::seen() const {
    Camera c = cam;
    if (player < 0 || !(cur >= 0 ? gunner_view : first_person || player_dead)) return c;  // shortcut: the views from outside stand still, unread
    const float fx = std::sin(cam.yaw), fz = std::cos(cam.yaw), up = std::cos(cam.pitch), ahead = std::sin(cam.pitch);
    const float *s = view_shake_.shift, *t = view_shake_.turn;
    c.x += s[0] * fz - s[1] * ahead * fx + s[2] * up * fx;
    c.y += s[1] * up + s[2] * ahead;
    c.z += -s[0] * fx - s[1] * ahead * fz + s[2] * up * fz;
    constexpr float kRad = 3.14159265f / 180;
    c.pitch -= t[0] * kRad, c.yaw += t[1] * kRad, c.roll += t[2] * kRad;
    return c;
}

HudInfo Game::hud_info() const {
    HudInfo h;
    if (player < 0) return h;
    float full = std::max(1.0f, hitpoints(soldier_tmpl));
    h.on = true, h.team = team, h.hp = static_cast<int>(std::ceil(std::max(0.0f, player_hp) * 100 / full));  // percent
    h.winner = game.winner;
    h.hit = std::max(0.0f, 1 - (now - marked_));
    if (weapon_bar_.open(now) && cur < 0 && !player_dead) h.weapon_icons = weapon_icons(), h.weapon_chosen = weapon_bar_.chosen;
    // teammates in sight within 100 m (range guessed), named above the head (2 m)
    if (!player_dead || cur >= 0) {
        Mat4 vp = perspective(cam.fov, 1.0f, 0.5f, 4000.0f) * view(cam.x, cam.y, cam.z, cam.yaw, cam.pitch, cam.roll);
        const float eye[3] = {cam.x, cam.y, cam.z};
        for (const Bot& b : bots) {
            if (b.dead || b.team != team || b.ch < 0) continue;
            float p[3];
            phys.character_position(b.ch, p);
            p[1] += 2.0f;
            float dx = p[0] - cam.x, dy = p[1] - cam.y, dz = p[2] - cam.z;
            if (dx * dx + dy * dy + dz * dz > 100 * 100) continue;
            float cx = vp.m[0] * p[0] + vp.m[4] * p[1] + vp.m[8] * p[2] + vp.m[12], cy = vp.m[1] * p[0] + vp.m[5] * p[1] + vp.m[9] * p[2] + vp.m[13];
            float cw = vp.m[3] * p[0] + vp.m[7] * p[1] + vp.m[11] * p[2] + vp.m[15];
            if (cw < 0.5f || std::fabs(cx / cw) > 3 || std::fabs(cy / cw) > 1) continue;
            if (!phys.line_of_sight(eye, p, player, b.ch, b.veh >= 0 ? vehicles[static_cast<size_t>(b.veh)].id : -1, cur >= 0 ? vehicles[static_cast<size_t>(cur)].id : -1)) continue;
            h.tags.push_back({cx / cw, cy / cw, b.name, cw});
        }
        std::sort(h.tags.begin(), h.tags.end(), [](const HudInfo::Tag& a, const HudInfo::Tag& b) { return a.far < b.far; });
    }
    if (player_dead) h.spawn_in = std::max(0, static_cast<int>(std::ceil(respawn_at - now)));
    h.big_map = big_map || spawn.open, h.spawn_open = spawn.open;
    std::copy(combat_area_, combat_area_ + 4, h.map_area);
    if (opt.spawn_screen && !words.empty()) {
        h.spawn_timer = word("TIME_TO_SPAWN");
        h.spawn_text = word(spawn.chosen ? "RESPAWN_SPAWN_POINT_SELECTED" : spawn.lost ? "RESPAWN_SPAWN_POINT_LOST" : "RESPAWN_SPAWN_POINT_NOT_SELECTED");
    }
    if (spawn.open)
        for (const auto& [number, g] : spawn_groups())
            if (g.active && g.team == team)
                h.spawns.push_back({number, g.x * info.world_size, g.z * info.world_size, spawn.chosen && spawn.group == number});
    for (int t = 0; t < 2; ++t)  // shortcut: TDM and CTF show the team score there (the original's HUD in them unmeasured)
        h.tickets[t] = game.tickets_count() || game.mode == 5 ? static_cast<int>(game.tickets[t + 1]) : game.mode == 1 ? game.captures[t + 1] : game.score[t + 1],
        h.flags[t] = game.owned(t + 1);
    h.weapon = hand.name, h.outside = cur >= 0 && !gunner_view;
    if (cur < 0) h.spread = hand_dev.total / 100 / std::tan(cam.fov / 2);  // cm per m over the view's half height
    if (zoom_view()) h.scope = hand.scope;
    if (!hand_ammo.unlimited) h.rounds = hand_ammo.rounds, h.spare = hand_ammo.spare, h.reloading = hand_ammo.reloading(now);
    // HUD textures: the kit's health bar (by its name: GB_Assault -> assault), the weapon's magazine
    if (auto k = kits.find({team, opt.kit}); k != kits.end()) {
        std::string kn = lower(k->second), cls;
        for (const char* c : {"scout", "assault", "medic", "engineer"})
            if (kn.find(c) != std::string::npos) cls = c;
        if (kn.find("antitank") != std::string::npos || kn.find("_at") != std::string::npos) cls = "at";
        if (!cls.empty()) h.health_empty = "menu/texture/ingame/healthbar_empty_" + cls + "_64x64", h.health_full = "menu/texture/ingame/healthbar_full_" + cls + "_64x64";
    }
    if (const ConObject* st = object_template(soldier_tmpl)) {
        const char* want = cur < 0 && posture == 2 ? "setsoldierproneicon" : cur < 0 && posture == 1 ? "setsoldiercrouchicon" : "setsoldierstandingicon";
        for (auto& [k, a] : st->props)
            if (k == want && !a.empty()) h.soldier_icon = menu_texture(a[0]);
    }
    std::string kind;
    if (const ConObject* w = cur < 0 ? object_template(hand.name) : nullptr)
        for (auto& [k, a] : w->props) {
            if (a.empty()) continue;
            if (k == "setammobar") h.ammo_empty = menu_texture(a[0]);
            else if (k == "sethudammotype") kind = lower(a[0]);
            else if (k == "setammoicon") h.ammo_icon = menu_texture(a[0]);
            else if (k == "sethasmag") h.ammo_mags = std::atoi(a[0].c_str()) != 0;
            else if (k == "setammobarfill") h.ammo_full = menu_texture(a[0]);
            else if (k == "setamombarposx" || k == "setammobarposx") h.ammo_x = std::clamp(static_cast<float>(std::atof(a[0].c_str())), -64.0f, 64.0f);
            else if (k == "setamombarposy" || k == "setammobarposy") h.ammo_y = std::clamp(static_cast<float>(std::atof(a[0].c_str())), -64.0f, 64.0f);
            else if (k == "setammobarsize") h.ammo_rows = std::isfinite(std::atof(a[0].c_str())) ? static_cast<float>(std::atof(a[0].c_str())) : 0.0f;
        }
    if (h.ammo_full.empty()) h.ammo_empty.clear();
    if (kind.rfind("aticon", 0) != 0) h.ammo_icon.clear();
    h.ammo_bar = kind == "aticonandreloadbar" ? 1 : kind == "aticonandheatbar" ? 2 : kind == "aticonandstrengthbar" ? 3 : 0;
    h.power = windup_.power;
    h.ammo_number = h.ammo_bar != 1 && h.ammo_bar != 2 && kind != "aticonnotext";
    if (cur < 0 && h.ammo_icon.empty() && h.ammo_empty.empty()) h.weapon.clear();  // ATNone, a knife's: nothing is shown
    for (int t = 1; t <= 2; ++t)
        if (team_skins.count(t)) h.flag_tex[t - 1] = minimap_icon(team_skins.at(t), nullptr);
    if (cur >= 0) {  // the seat's HUD: setVehicleIcon, setVehicleIconPos, its weapons' icons and bar kinds
        const Veh& v = vehicles[static_cast<size_t>(cur)];
        h.vehicle_frac = std::clamp(v.hp / full_hp(v), 0.0f, 1.0f);
        int n = 2;
        std::string icon[2], bar[2];
        if (const ConObject* t = object_template(v.seats[static_cast<size_t>(seat)].pco))
            for (auto& [k, a] : t->props) {
                if (a.empty()) continue;
                if (k == "setvehicleicon") h.vehicle_icon = menu_texture(a[0]);
                else if (k == "setvehicleiconpos") {
                    float p[3] = {};
                    parse_vec3(a[0], p);
                    h.seat_x = p[0], h.seat_y = p[1];
                } else if (k == "setnumberofweaponicons") n = std::clamp(std::atoi(a[0].c_str()), 0, 2);
                else if (k == "setprimaryammoicon") icon[0] = menu_texture(a[0]);
                else if (k == "setsecondaryammoicon") icon[1] = menu_texture(a[0]);
                else if (k == "setprimaryammobar") bar[0] = lower(a[0]);
                else if (k == "setsecondaryammobar") bar[1] = lower(a[0]);
            }
        const Seat& st = v.seats[static_cast<size_t>(seat)];
        for (int i = 0; i < n; ++i)
            if (!icon[i].empty()) {
                HudInfo::VehicleWeapon vw{icon[i], bar[i].find("reload") != std::string::npos ? 1 : bar[i].find("heat") != std::string::npos ? 2 : 0};
                // the primary is the seat's weapon, the secondary its alternate (a tank's coaxial gun, bombs)
                const Ammo& am = i == 0 ? st.ammo : st.alt_ammo;
                const WeaponDef& wd = i == 0 ? st.weapon : st.alt;
                vw.heat = std::min(am.heat, 1.0f);
                if (!wd.name.empty() && !am.unlimited)
                    vw.rounds = am.rounds, vw.frac = std::clamp(static_cast<float>(am.rounds) / static_cast<float>(std::max(1, wd.mag_size)), 0.0f, 1.0f);
                h.vehicle_weapons.push_back(vw);
            }
    }
    h.mag = hand.mag_size;
    if (cur < 0 && hand.heals && now < recover_until_) h.recover = recover_, h.recovered = std::clamp(recovered_, 0.0f, 1.0f);
    if (!player_dead) {  // at a depot: what it gives (Mac client SupplyDepot::show*IconInMenu)
        const auto at = player_position();
        for (const Depot& d : depots) {
            if ((d.team && d.team != team) || !(cur < 0 ? d.soldiers : d.vehicles) || !in_depot(d, at.data())) continue;
            const auto stocks = [&](const WeaponDef& w) { return !w.name.empty() && d.ammo.count(w.ammo_type) > 0; };
            if (cur < 0) {
                h.depot_heals |= d.health > 0;
                for (const auto& [w, left] : loadout) h.depot_ammo |= stocks(w);
            } else {
                const Veh& v = vehicles[static_cast<size_t>(cur)];
                h.depot_repairs |= d.repairs.count(lower(v.name)) > 0;
                h.depot_ammo |= stocks(v.seats[static_cast<size_t>(seat)].weapon) || stocks(v.seats[static_cast<size_t>(seat)].alt);
            }
        }
    }
    if (cur >= 0) {
        const Veh& v = vehicles[static_cast<size_t>(cur)];
        h.vehicle = v.name, h.vehicle_hp = static_cast<int>(std::ceil(std::max(0.0f, v.hp)));
        h.weapon = v.seats[static_cast<size_t>(seat)].weapon.name, h.rounds = -1, h.reloading = false;
        if (const Seat& st = v.seats[static_cast<size_t>(seat)]; st.has_muzzle && defs.count(lower(v.name)) && defs.at(lower(v.name)) && defs.at(lower(v.name))->tracked) {
            Mat4 hull = phys.transform(v.id);  // the gun's direction in the hull's frame
            const float* d = st.muzzle.m + 8;
            float lx = d[0] * hull.m[0] + d[1] * hull.m[1] + d[2] * hull.m[2], lz = d[0] * hull.m[8] + d[1] * hull.m[9] + d[2] * hull.m[10];
            h.turret_yaw = std::atan2(lx, lz);
        }
        if (v.seats.size() > 1) h.vehicle += "  seat " + std::to_string(seat + 1) + "/" + std::to_string(v.seats.size());
    }
    // minimap: flags (the owner's national flag, else a grey circle), vehicles with an icon (crew team colour,
    // empty ones grey), teammates on foot and the player (shortcut: enemies are never shown)
    h.world = info.world_size, h.map_drawn = map_drawn_;
    const float ally[4] = {0.55f, 0.75f, 1, 1}, axis[4] = {1, 0.55f, 0.45f, 1}, grey[4] = {0.85f, 0.85f, 0.85f, 1}, white[4] = {1, 1, 1, 1};
    auto colour = [&](int t) { return t == 1 ? axis : t == 2 ? ally : grey; };
    auto icon = [&](float x, float z, float yaw, const std::string& tex, float size, const float* c) {
        MapIcon ic;
        ic.x = x, ic.z = z, ic.yaw = yaw, ic.tex = tex, ic.size = size;
        std::copy(c, c + 4, ic.rgba);
        h.icons.push_back(ic);
    };
    for (const ConquestFlag& f : game.flags) {
        float size = 16;
        std::string tex = f.team && team_skins.count(f.team) ? minimap_icon(team_skins.at(f.team), &size) : "";
        if (tex.empty()) icon(f.pos[0], f.pos[2], 0, "menu/texture/minimap/map_circle", 16, colour(f.team));
        else icon(f.pos[0], f.pos[2], 0, tex, 16, white);
    }
    for (size_t vi = 0; vi < vehicles.size(); ++vi) {
        const Veh& v = vehicles[vi];
        float size = 16;
        std::string tex = minimap_icon(v.name, &size);
        if (v.wrecked || tex.empty() || (v.team && v.team != team)) continue;
        Mat4 m = phys.transform(v.id);
        icon(m.m[12], m.m[14], std::atan2(m.m[8], m.m[10]), tex, size, colour(v.team));
    }
    // Teammates on foot: the soldier arrow turned to their heading, in the team colour (maintainer captures).
    for (const Bot& b : bots)
        if (!b.dead && b.veh < 0 && b.team == team)
            icon(b.pos[0], b.pos[2], b.yaw * 3.14159265f / 180.0f, "menu/texture/minimap/minimap_icon_soldier_16x16", 16, colour(team));
    // The player: minimap_icon_ring_32x32 (a dark disc with an arrow) turned to the view, 32 units across as on the
    // captures; in a vehicle its icon (drawn above) sits in the ring.
    float pp[3] = {cam.x, cam.y, cam.z};
    if (cur >= 0) {
        Mat4 m = phys.transform(vehicles[static_cast<size_t>(cur)].id);
        pp[0] = m.m[12], pp[2] = m.m[14];
    } else if (!player_dead) {
        phys.character_position(player, pp);
    }
    if (!player_dead) {
        const MapIcon* mine = nullptr;  // the player's vehicle icon, if any: drawn again over the ring
        for (const MapIcon& ic : h.icons)
            if (cur >= 0 && ic.x == pp[0] && ic.z == pp[2]) mine = &ic;
        MapIcon again = mine ? *mine : MapIcon{};
        icon(pp[0], pp[2], cam.yaw, "menu/texture/minimap/minimap_icon_ring_32x32", 64, white);
        if (mine) h.icons.push_back(again);
    }
    for (const ConquestFlag& f : game.flags) h.flag_teams.push_back(f.team);
    h.map_x = pp[0], h.map_z = pp[2];
    h.radio_bar = radio_bar_;
    if (radio_menu_ >= 0 && now <= radio_until_) {
        h.radio_open = radio_menu_;
        auto items = radio_items();
        for (size_t i = 0; i < items.size(); ++i) {
            const RadioLine& it = items[i];
            HudInfo::RadioButton b;
            if (!it.text.empty()) {
                b.label = word("RADIO_HEADING_" + it.text) + (it.shown.empty() ? "" : " " + it.shown);
                if (radio_menu_ == 3)  // conquest points: icon_controlpoint_1-3, the closest, 5-7 by key
                    b.label = it.shown, b.icon = std::string("menu/texture/radio/icon_controlpoint_") + (i == 3 ? "closest" : std::to_string(i + 1));
                else b.icon = "menu/texture/radio/" + radio_icon(it.text);
            }
            h.radio_row.push_back(b);
        }
        h.radio_row.push_back({"menu/texture/radio/icon_cancel", word("RADIO_HEADING_CANCEL")});
    } else {
        for (size_t i = 0; i < radio_menus().size(); ++i)
            h.radio_row.push_back({"menu/texture/radio/icon_f" + std::to_string(i + 1), word(std::string("RADIO_HEADING_") + radio_menus()[i].first)});
        h.radio_row.push_back({"menu/texture/radio/icon_f8", word("RADIO_HEADING_ON_OFF")});
    }
    for (const auto& [t, m] : feed)
        if (now - t < 6) h.feed.push_back(m);
    if (h.feed.size() > 5) h.feed.erase(h.feed.begin(), h.feed.end() - 5);
    return h;
}

}  // namespace obf
