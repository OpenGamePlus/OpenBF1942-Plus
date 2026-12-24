// Headless game runner: loads a level and runs the scripted demo of obf_mapview --shot without a window or GL.
// usage: obf_sim <BF1942_DIR> <mod> <level> (--play <team or soldier> [--kit 0-4] | --drive <vehicle> [--fire-ahead])
//        [--cam x y z yaw pitch] [--mode conquest|ctf|tdm|coop|objectivemode|singleplayeraxis|singleplayerallied] [--skirmish skill ratio lives bots%] [--score-limit n] [--time-limit min] [--friendly-fire percent] [--max-players n] [--sim seconds] [--nav-check]
//        obf_sim <BF1942_DIR> <mod> <level> --net <loss %> [--mode m] [--max-players n] [--sim seconds]: a server and two clients in one
//        process over a link that loses packets; compares what the clients were shown with the game. Fails on a difference.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "conscript.h"
#include "game.h"
#include "netgame.h"
#include "scene.h"
#include "terrain.h"
#include "vfs.h"

using namespace obf;

// A server and two clients, the second joining later, in simulated time: 60 ms each way, `loss` of the packets lost.
// People walk, shoot and get into vehicles. At the end the game stands still for 3 s and both must show its exact state.
static int net_check(const Con& con, Game& game, const std::string& level, const std::string& mode, float seconds, float loss) {
    using namespace net;
    struct Side {
        Client link;
        GameClient view;
        Address at;
        std::deque<std::pair<uint32_t, Datagram>> up, down;
        int wait = 0;
    };
    std::mt19937 rng(1942);
    const auto lose = [&] { return std::uniform_real_distribution<float>(0, 1)(rng) < loss; };
    Server srv;
    GameServer host;
    host.level = lower(level), host.mode = mode;
    host.start(con, game);
    std::vector<std::unique_ptr<Side>> sides;
    uint32_t now = 0;
    size_t bytes = 0, packets = 0, biggest = 0, seen = 0, rode = 0;
    double off = 0, worst = 0;
    const int moving = static_cast<int>(seconds * kTickRate), still = 90;
    for (int tick = 0; tick < moving + still; ++tick) {
        now = static_cast<uint32_t>(tick * 1000 / 30) + 1;
        if (tick == 0 || tick == moving / 3)
            sides.push_back(std::make_unique<Side>(Side{Client({1, 1}, "", now), GameClient("Tester " + std::to_string(sides.size() + 1), 0, [&](const std::string&, const std::string&) { return &con; }),
                                                        {2, static_cast<uint16_t>(sides.size() + 1)}, {}, {}, 0}));
        for (auto& s : sides) {
            for (; !s->up.empty() && s->up.front().first <= now; s->up.pop_front()) srv.receive(parse(s->up.front().second.data), s->at, now);
            for (; !s->down.empty() && s->down.front().first <= now; s->down.pop_front()) s->link.receive(parse(s->down.front().second.data), {1, 1}, now);
            s->link.update(now);
            for (const Event& e : s->link.events) s->view.receive(e);
            s->link.events.clear();
            const auto all = s->view.soldiers();
            const auto me = all.find(s->view.me());
            const bool dead = me == all.end() || me->second.dead;
            if (s->view.playing() && dead && ++s->wait % 60 == 1) s->view.spawn(static_cast<int>(rng() % 5));
            GameInput in;
            const bool on_foot = dead || me->second.veh < 0;
            const int beat = tick % 300;
            if (!dead && tick < moving) {
                if (!on_foot) ++rode;
                in.forward = 1, in.throttle = 1, in.yaw = 0.3f, in.look_x = 0.2f, in.fire = beat % 60 < 20, in.jump = beat % 90 == 0;
                in.use = beat % 30 == 0 && (on_foot || beat == 0), in.crouch = beat > 240, in.select = beat == 100 ? 1 : beat == 200 ? 2 : -1;
            }
            s->view.send(s->link, to_action(in, dead || tick >= moving ? 0.0f : 2.0f, 0, on_foot));
            for (Datagram& d : s->link.out)
                if (!lose()) s->up.push_back({now + 60, std::move(d)});
            s->link.out.clear();
        }
        srv.update(now);
        for (const Event& e : srv.events) host.receive(srv, e);
        srv.events.clear();
        if (tick < moving) {
            host.actions();
            for (int i = 0; i < 2; ++i) game.serve((static_cast<float>(tick * 2 + i) + 1) / 60, 1 / 60.0f);
        }
        host.send(srv);
        for (Datagram& d : srv.out) {
            bytes += d.data.size(), ++packets, biggest = std::max(biggest, d.data.size());
            for (auto& s : sides)
                if (s->at == d.to && !lose()) s->down.push_back({now + 60, d});
        }
        srv.out.clear();
        if (tick % 30 == 0 && tick < moving) {
            const auto real = game.soldier_states();
            for (const auto& s : sides)
                for (const auto& [n, b] : s->view.soldiers()) {
                    const SoldierState& r = real[static_cast<size_t>(n)];
                    if (b.dead || r.dead || r.veh >= 0) continue;
                    const double d = std::hypot(b.pos[0] - r.pos[0], b.pos[1] - r.pos[1], b.pos[2] - r.pos[2]);
                    off += d, worst = std::max(worst, d), ++seen;
                }
        }
    }
    int wrong = 0;
    const auto check = [&](size_t side, const std::string& what, double got, double want, double by) {
        if (std::fabs(got - want) <= by) return;
        if (++wrong <= 20) std::printf("client %zu: %s is %.3f, the server has %.3f\n", side + 1, what.c_str(), got, want);
    };
    const auto soldiers = game.soldier_states();
    const auto vehicles = game.vehicle_states();
    for (size_t k = 0; k < sides.size(); ++k) {
        const GameClient& c = sides[k]->view;
        const auto men = c.soldiers();
        const auto cars = c.vehicles();
        check(k, "playing", c.playing(), 1, 0), check(k, "updates of unknown objects", static_cast<double>(c.unknown), 0, 0);
        check(k, "number of players", static_cast<double>(men.size()), static_cast<double>(soldiers.size()), 0);
        check(k, "number of vehicles", static_cast<double>(cars.size()), static_cast<double>(vehicles.size()), 0);
        for (int t = 1; t <= 2; ++t) check(k, "tickets", c.tickets(t), std::ceil(game.rules().tickets[t]), 0);
        const auto flags = c.flag_teams();
        for (size_t i = 0; i < flags.size() && i < game.rules().flags.size(); ++i) check(k, "flag " + std::to_string(i), flags[i], game.rules().flags[i].team, 0);
        std::map<uint16_t, size_t> number;  // the client's vehicle -> the server's: made in the same order, but those that came back
        for (const auto& [id, v] : cars) {
            size_t best = vehicles.size();
            double near = 1;
            for (size_t i = 0; i < vehicles.size(); ++i) {
                const double d = std::hypot(vehicles[i].at.m[12] - v.at.m[12], vehicles[i].at.m[13] - v.at.m[13], vehicles[i].at.m[14] - v.at.m[14]);
                if (lower(vehicles[i].name) == v.name && d < near) near = d, best = i;
            }
            check(k, v.name + " in its place", best < vehicles.size(), 1, 0);
            if (best == vehicles.size()) continue;
            number[id] = best;
            const VehicleState& r = vehicles[best];
            check(k, v.name + " hp", v.hp, r.wrecked ? 0 : std::ceil(r.hp), 1);
            for (int i = 0; i < 12; ++i) check(k, v.name + " rotation", v.at.m[i], r.at.m[i], 0.02);
            for (const auto& [part, a] : v.angles)
                if (auto q = r.angles.find({same_seat(v.seats, part.first, r.seats), part.second}); q != r.angles.end())
                    for (size_t i = 0; i < 3; ++i) check(k, v.name + " " + part.second, std::remainder(a[i] - q->second[i], 360.0f), 0, 1);
            for (const auto& [w, a] : v.ammo)
                if (auto q = r.ammo.find({same_seat(v.seats, w.first, r.seats), w.second}); q != r.ammo.end()) check(k, v.name + " " + w.second + " rounds", a[0], q->second[0], 0);
        }
        for (const auto& [n, b] : men) {
            const SoldierState& r = soldiers[static_cast<size_t>(n)];
            const std::string who = "player " + std::to_string(n) + " ";
            check(k, who + "name", b.name == r.name, 1, 0), check(k, who + "team", b.team, r.team, 0), check(k, who + "dead", b.dead, r.dead, 0);
            check(k, who + "kills", b.kills, r.kills, 0), check(k, who + "deaths", b.deaths, r.deaths, 0);
            if (b.dead || r.dead) continue;
            check(k, who + "hp", b.hp, std::ceil(r.hp), 0), check(k, who + "in a vehicle", b.veh >= 0, r.veh >= 0, 0);
            if (b.veh >= 0 && r.veh >= 0) {
                const auto v = number.find(static_cast<uint16_t>(b.veh));
                check(k, who + "vehicle", v == number.end() ? -1 : static_cast<double>(v->second), r.veh, 0);
                if (v != number.end()) check(k, who + "seat", same_seat(cars.at(v->first).seats, b.seat, vehicles[v->second].seats), r.seat, 0);
                continue;
            }
            for (int i = 0; i < 3; ++i) check(k, who + "position", b.pos[i], r.pos[i], 0.05);
            // 0.7: near 180 degrees the original's 16-bit quaternion is up to 0.6 off, and changes under 0.06 are not sent
            check(k, who + "yaw", std::remainder(b.yaw - r.yaw, 360.0f), 0, 0.7), check(k, who + "pitch", b.pitch, r.pitch, 1);
            check(k, who + "weapon " + b.weapon + " for " + r.weapon, lower(b.weapon) == lower(r.weapon), 1, 0);
            check(k, who + "rounds", b.rounds, r.rounds, 0);
            check(k, who + "animation " + b.lower + " for " + r.lower, b.lower == r.lower, 1, 0);
        }
    }
    std::printf("net: %s, %.0f s, %.0f%% lost: %d differences; soldiers shown %.2f m off on average, %.2f at worst (%zu); %zu packets, %.1f KB/s a client, biggest %zu bytes; people rode %zu ticks\n",
                level.c_str(), seconds, loss * 100, wrong, seen ? off / static_cast<double>(seen) : 0.0, worst, seen, packets,
                static_cast<double>(bytes) / 1024 / (seconds + 3) / (5.0 / 3), biggest, rode);
    return wrong ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: obf_sim <BF1942_DIR> <mod> <level> (--play <team or soldier> [--kit 0-4] | --drive <vehicle> [--fire-ahead])\n"
                             "       [--cam x y z yaw pitch] [--mode conquest|ctf|tdm|coop|objectivemode|singleplayeraxis|singleplayerallied] [--skirmish skill ratio lives bots%%] [--score-limit n] [--time-limit min] [--friendly-fire percent] [--max-players n] [--sim seconds] [--nav-check]\n"
                             "       obf_sim <BF1942_DIR> <mod> <level> --net <loss %%> [--mode m] [--max-players n] [--sim seconds]\n");
        return 2;
    }
    try {
        GameOptions opt;
        opt.shot = true;
        Camera cam;
        std::string mode = "conquest";
        float sim_seconds = 10;
        float loss = -1;  // --net, 0-1
        int skirmish[4] = {};  // --skirmish: skill, ratio, lives, percentage of bots
        for (int i = 4; i < argc; ++i) {
            if (!std::strcmp(argv[i], "--play") && i + 1 < argc) opt.play = argv[++i];
            else if (!std::strcmp(argv[i], "--drive") && i + 1 < argc) opt.drive = argv[++i];
            else if (!std::strcmp(argv[i], "--kit") && i + 1 < argc) opt.kit = std::clamp(std::atoi(argv[++i]), 0, 4);
            else if (!std::strcmp(argv[i], "--fire-ahead")) opt.fire_ahead = true;
            else if (!std::strcmp(argv[i], "--nav-check")) opt.nav_check = true;
            else if (!std::strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
            else if (!std::strcmp(argv[i], "--score-limit") && i + 1 < argc) opt.score_limit = std::max(0, std::atoi(argv[++i]));
            else if (!std::strcmp(argv[i], "--time-limit") && i + 1 < argc) opt.time_limit = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 600.0f);
            else if (!std::strcmp(argv[i], "--max-players") && i + 1 < argc) opt.max_players = std::clamp(std::atoi(argv[++i]), 2, 64);
            else if (!std::strcmp(argv[i], "--friendly-fire") && i + 1 < argc) opt.friendly_fire = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 200.0f) / 100;
            else if (!std::strcmp(argv[i], "--net") && i + 1 < argc) loss = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 90.0f) / 100, opt.server = true;
            else if (!std::strcmp(argv[i], "--skirmish") && i + 4 < argc) {
                for (int k = 0; k < 4; ++k) skirmish[k] = std::atoi(argv[++i]);
            }
            else if (!std::strcmp(argv[i], "--sim") && i + 1 < argc) sim_seconds = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 36000.0f);
            else if (!std::strcmp(argv[i], "--cam") && i + 5 < argc) {
                cam = {std::stof(argv[i + 1]), std::stof(argv[i + 2]), std::stof(argv[i + 3]), std::stof(argv[i + 4]), std::stof(argv[i + 5])};
                i += 5;
            }
        }
        if (skirmish[0]) opt.skirmish(std::atoi(opt.play.c_str()), skirmish[0], skirmish[1], skirmish[2], skirmish[3]);
        Vfs vfs;
        vfs.mount_mod(argv[1], argv[2]);
        std::string lvl = "bf1942/levels/" + lower(argv[3]) + "/";
        auto t = vfs.read(lvl + "init/terrain.con");
        TerrainInfo info = parse_terrain_con(std::string(t.begin(), t.end()));
        Heightmap hm = load_heightmap(vfs.read(info.heightmap + ".raw"), info.y_scale);
        Con con(vfs);
        con.load_level(argv[3], mode);
        std::map<std::string, int> skipped;
        std::vector<SpawnPoint> spawns;
        std::vector<DrawItem> scene = build_scene(con, vfs, skipped, [](const std::string& t) {  // as obf_mapview
            return t == "parachute" || t.rfind("1p", 0) == 0 || t.find("1pbody") != std::string::npos;
        }, &spawns);
        Game game(vfs, con, hm, info, scene, spawns, opt, cam, true);
        if (opt.server) return net_check(con, game, argv[3], mode, sim_seconds, loss);
        game.print_weapon();
        game.demo(sim_seconds);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
