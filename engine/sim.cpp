// Headless game runner: loads a level and runs the scripted demo of obf_mapview --shot without a window or GL.
// usage: obf_sim <BF1942_DIR> <mod> <level> (--play <team or soldier> [--kit 0-4] | --drive <vehicle> [--fire-ahead])
//        [--cam x y z yaw pitch] [--mode conquest|ctf|tdm|coop|objectivemode|singleplayeraxis|singleplayerallied] [--skirmish skill ratio lives bots% [cpu%]] [--score-limit n] [--time-limit min] [--friendly-fire percent] [--max-players n] [--sim seconds] [--nav-check]
//        obf_sim <BF1942_DIR> <mod> <level> --net <loss %> [--mode m] [--max-players n] [--sim seconds]: a server and two clients in one
//        process over a link that loses packets; compares what the clients were shown with the game. Fails on a difference.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "conscript.h"
#include "game.h"
#include "netgame.h"

using namespace obf;

// A server and two clients, the second joining later, in simulated time: 60 ms each way, `loss` of the packets lost.
// People walk, shoot and get into vehicles. At the end the game stands still for 3 s and both must show its exact state.
// window: a client's game, played by the first client as obf_mapview does; made once its side is known.
static int net_check(const Con& con, Game& game, const std::string& level, const std::string& mode, float seconds, float loss,
                     const std::function<std::unique_ptr<Game>(int team)>& window) {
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
    // An original client picks a group on its map: each side needs an active one among those the level lists
    int no_group = 0;
    const std::set<int> listed = spawn_group_numbers(con);
    const auto groups = game.spawn_groups();
    for (int t = 1; t <= 2; ++t)
        if (std::none_of(groups.begin(), groups.end(), [&](const auto& g) { return g.second.active && g.second.team == t && listed.count(g.first); }))
            std::printf("team %d has no spawn group to pick\n", t), ++no_group;
    std::vector<std::unique_ptr<Side>> sides;
    uint32_t now = 0;
    size_t bytes = 0, packets = 0, biggest = 0, seen = 0, rode = 0, shots_heard = 0;
    double off = 0, worst = 0;
    size_t died = 0, told_before = 0;         // since the second one plays: deaths; those it was told of up to then
    std::vector<char> down;
    bool counting = false;
    std::unique_ptr<Game> shown;
    std::map<std::array<int, 3>, int> heard;  // at the standstill: hearer, sender, message
    bool late = false;             // it came back as the server stopped, in the air: ours falls to the ground
    bool spoke = false;            // the first one's window said "roger" by its keys
    int chosen[2] = {};            // the side each client changed to
    int levels = 0, level_of = 0;  // levels the clients were told to load; how many when `shown` was made
    Follower follow;
    const int moving = static_cast<int>(seconds * kTickRate), still = 90;
    // Half-way, and as people spawn (every 25 s) if there is time: with objects made whose creation is still to be told
    const int round = moving / 2 < 750 ? moving / 2 : moving / 2 / 750 * 750;
    for (int tick = 0; tick < moving + still; ++tick) {
        // The last third of a second arrives: a client walks people on until it hears again, and here they are compared
        const bool lossy = tick < moving + still - 10;
        now = static_cast<uint32_t>(tick * 1000 / 30) + 1;
        if (tick == 0 || tick == moving / 3)
            sides.push_back(std::make_unique<Side>(Side{Client({1, 1}, "", now), GameClient("Tester " + std::to_string(sides.size() + 1), 0, [&](const std::string&, const std::string&) { return ++levels, &con; }),
                                                        {2, static_cast<uint16_t>(sides.size() + 1)}, {}, {}, 0}));
        if (tick == round) {  // a new round on the same ground: everyone starts over
            const auto all = game.soldier_states();
            for (size_t i = 0; i < all.size(); ++i) {
                died += counting && !all[i].dead;  // all are told dead as the round is cleared
                if (all[i].human) game.remove_human(static_cast<int>(i));
            }
            host.start(con, game);
        }
        for (auto& s : sides) {
            for (; !s->up.empty() && s->up.front().first <= now; s->up.pop_front()) srv.receive(parse(s->up.front().second.data), s->at, now);
            for (; !s->down.empty() && s->down.front().first <= now; s->down.pop_front()) s->link.receive(parse(s->down.front().second.data), {1, 1}, now);
            s->link.update(now);
            for (const Event& e : s->link.events) s->view.receive(e);
            s->link.events.clear();
            for (const auto& [who, number] : s->view.radio)
                if (tick >= moving) ++heard[{s->view.me(), who, number}];
            if (s != sides.front()) s->view.radio.clear();  // the first one's go to its game
            const auto all = s->view.soldiers();
            const auto me = all.find(s->view.me());
            const bool dead = me == all.end() || me->second.dead, scout = s != sides.front();  // the second one always a scout
            if (s->view.playing() && dead && ++s->wait % 60 == 1) s->view.spawn(scout ? 0 : static_cast<int>(rng() % 5));
            if (s->view.playing() && me != all.end() && tick < moving) {  // before the new round, which keeps the sides, and after it
                if (s == sides.front() && shown && level_of == levels && tick == moving / 4) shown->side_wish = 3 - me->second.team, chosen[0] = shown->side_wish;
                if (scout && tick == moving * 3 / 4) chosen[1] = 3 - me->second.team, s->view.change_side(chosen[1]);
            }
            GameInput in;
            const bool on_foot = dead || me->second.veh < 0;
            const int beat = tick % 300;
            if (!dead && tick < moving) {
                if (!on_foot) ++rode;
                in.forward = 1, in.throttle = 1, in.yaw = 0.3f, in.look_x = 0.2f, in.fire = beat % 60 < 20, in.jump = beat % 90 == 0;
                in.use = beat % 30 == 0 && (on_foot || beat == 0), in.crouch = beat > 240, in.select = beat == 100 ? 1 : beat == 200 ? 2 : scout ? (beat == 110 ? 4 : -1) : beat == 140 ? 3 : -1;  // 4: its binocular; 3: grenadess, used at 120
                in.alt_fire = beat == 215;  // the sniper's scope: the view turns at a tenth
            }
            if (tick == moving - 10 && s == sides.front()) late = dead;
            if (tick == moving + 2) spoke = s == sides.front() ? shown && !shown->dead() : spoke;  // its window may not know yet that it is back
            if (tick == moving + 2 || tick == moving + 3) in.radio = 0;  // the first one's keys: F1, F1, "roger"
            if (s == sides.front() && level_of != levels && s->view.playing() && me != all.end()) {
                shown.reset(), shown = window(me->second.team);
                follow = {}, shown->spawn.kit = 0, level_of = levels;
            }
            if (s == sides.front() && shown && level_of == levels) {
                if (!dead && on_foot && tick < moving) shown->cam.yaw += 2 / 57.29578f;
                for (int i = 0; i < 2; ++i) follow.step(s->view, s->link, *shown, in, static_cast<float>(tick * 2 + i + 1) / 60, 1 / 60.0f), in.use = false, in.radio = -1, shots_heard += static_cast<size_t>(std::count_if(shown->sounds.begin(), shown->sounds.end(), [](const auto& e) { return e.source >= 0 && !e.effect && e.script.empty(); }));
            } else {
                s->view.send(s->link, to_action(in, dead || tick >= moving ? 0.0f : 2.0f, 0, on_foot));
            }
            for (Datagram& d : s->link.out)
                if (!lossy || !lose()) s->up.push_back({now + 60, std::move(d)});
            s->link.out.clear();
        }
        if (tick == moving)
            for (auto& s : sides) s->view.say(1, true), s->view.say(36, false), s->view.say(35, false), s->view.say(1, false);
        srv.update(now);
        host.receive(srv);
        if (tick < moving) {
            host.actions();
            for (int i = 0; i < 2; ++i) game.serve((static_cast<float>(tick * 2 + i) + 1) / 60, 1 / 60.0f);
        }
        host.send(srv);
        const auto now_all = game.soldier_states();
        down.resize(now_all.size(), 1);
        // not while the new round's own messages are on their way
        if (!counting && sides.size() > 1 && sides[1]->view.playing() && (tick < round || tick > round + 30)) counting = true, told_before = sides[1]->view.deaths.size();
        for (size_t i = 0; i < down.size(); ++i) died += counting && now_all[i].dead && !down[i], down[i] = now_all[i].dead;
        for (Datagram& d : srv.out) {
            bytes += d.data.size(), ++packets, biggest = std::max(biggest, d.data.size());
            for (auto& s : sides)
                if (s->at == d.to && (!lossy || !lose())) s->down.push_back({now + 60, d});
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
    int wrong = no_group;
    const auto check = [&](size_t side, const std::string& what, double got, double want, double by) {
        if (std::fabs(got - want) <= by) return;
        if (++wrong <= 20) std::printf("client %zu: %s is %.3f, the server has %.3f\n", side + 1, what.c_str(), got, want);
    };
    // Their messages: one for each death but a team mate's, which has two. Those on their way as it began to play are few
    const auto& told = sides[1]->view.deaths;
    const auto lines = static_cast<size_t>(std::count_if(told.begin() + static_cast<long>(std::min(told_before, told.size())), told.end(), [](const auto& d) { return d.kind != 6; }));
    check(1, "deaths told", static_cast<double>(lines), static_cast<double>(died), 2);
    const auto soldiers = game.soldier_states();
    const auto vehicles = game.vehicle_states();
    for (size_t k = 0; k < sides.size(); ++k) {
        const GameClient& c = sides[k]->view;
        const auto men = c.soldiers();
        const auto cars = c.vehicles();
        if (chosen[k]) check(k, "side changed to", men.count(c.me()) ? men.at(c.me()).team : 0, chosen[k], 0);
        check(k, "playing", c.playing(), 1, 0), check(k, "updates of unknown objects", static_cast<double>(c.unknown), 0, 0);
        check(k, "number of players", static_cast<double>(men.size()), static_cast<double>(soldiers.size()), 0);
        check(k, "number of vehicles", static_cast<double>(cars.size()), static_cast<double>(vehicles.size()), 0);
        for (int t = 1; t <= 2; ++t) check(k, "tickets", c.tickets(t), std::ceil(game.rules().tickets[t]), 0);
        const auto flags = c.flag_teams();
        for (size_t i = 0; i < flags.size() && i < game.rules().flags.size(); ++i) check(k, "flag " + std::to_string(i), flags[i], game.rules().flags[i].team, 0);
        const auto scouts = c.scout_cameras();
        check(k, "scouts' cameras", static_cast<double>(scouts.size()), static_cast<double>(game.scout_cameras().size()), 0);
        for (const auto& [who, r] : game.scout_cameras()) {
            const auto s = scouts.find(who);
            if (s == scouts.end()) continue;
            const Mat4 at = net::from_quat(s->second.rotation);
            float to[3], along = 0;
            for (size_t i = 0; i < 3; ++i) to[i] = r.target[i] - r.at.m[12 + i], along += to[i] * r.at.m[8 + i];
            check(k, "scout camera looks at its target", along / std::hypot(to[0], to[1], to[2]), 1, 0.001);
            check(k, "scout camera's team", s->second.n[7], r.team, 0);
            for (size_t i = 0; i < 3; ++i) check(k, "scout camera", s->second.position[i], r.at.m[12 + i], 0.05), check(k, "scout camera's target", s->second.target[i], r.target[i], 0.05), check(k, "scout camera's view", at.m[8 + i], r.at.m[8 + i], 0.01);
        }
        const auto thrown = c.thrown();
        check(k, "grenades and mines", static_cast<double>(std::count_if(thrown.begin(), thrown.end(), [](const auto& x) { return !x.second.over; })),
              static_cast<double>(std::count_if(game.thrown().begin(), game.thrown().end(), [](const auto& x) { return !x.second.over; })), 0);
        for (const auto& [id, th] : thrown) {
            double near = th.over ? 0 : 1e9;
            for (const auto& [shot, r] : game.thrown())
                if (r.tmpl == th.tmpl && r.team == th.team) near = std::min(near, static_cast<double>(std::hypot(r.at.m[12] - th.at.m[12], r.at.m[13] - th.at.m[13], r.at.m[14] - th.at.m[14])));
            check(k, th.tmpl + " in its place", near, 0, 0.05);
        }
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
                if (auto q = r.ammo.find({same_seat(v.seats, w.first, r.seats), w.second}); q != r.ammo.end()) check(k, v.name + " " + w.second + " rounds", a[0], q->second[0], 0), check(k, v.name + " " + w.second + " magazines", a[1], a[1] < 0 ? -1 : q->second[0] < 0 ? std::max(a[1], 1) : q->second[1], 0);  // -1: the template sets no limit
        }
        for (const auto& [n, b] : men) {
            const SoldierState& r = soldiers[static_cast<size_t>(n)];
            const std::string who = "player " + std::to_string(n) + " ";
            check(k, who + "name", b.name == r.name, 1, 0), check(k, who + "team", b.team, r.team, 0), check(k, who + "dead", b.dead, r.dead, 0);
            check(k, who + "score", b.tally.score, r.tally.score, 0), check(k, who + "kills", b.tally.kills, r.tally.kills, 0), check(k, who + "deaths", b.tally.deaths, r.tally.deaths, 0);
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
    for (const auto& a : sides)
        for (const auto& b : sides) {
            const int i = a->view.me(), k = b->view.me();
            if (i < 0 || k < 0 || i == k) continue;
            const SoldierState &to = soldiers[static_cast<size_t>(i)], &from = soldiers[static_cast<size_t>(k)];
            const bool near = std::hypot(to.pos[0] - from.pos[0], to.pos[1] - from.pos[1], to.pos[2] - from.pos[2]) <= 70;
            const std::string what = "radio from player " + std::to_string(k) + ", message ";
            const size_t side = a == sides.front() ? 0 : 1;
            check(side, what + "1", heard[{i, k, 1}], from.dead || from.team != to.team ? 0 : b == sides.front() && spoke ? 2 : 1, 0);
            check(side, what + "36", heard[{i, k, 36}], !from.dead && near, 0), check(side, what + "35", heard[{i, k, 35}], 0, 0);
        }
    if (shown) {  // the first client's game against the server's: by name and by spawner
        std::map<std::string, const SoldierState*> named;
        const auto places = shown->soldier_states();
        for (const SoldierState& b : places)
            if (b.life) named[b.name] = &b;
        const int me = sides[0]->view.me();
        const auto cars = shown->vehicle_states();
        std::vector<int> twin(vehicles.size(), -1);  // the server's vehicle -> the shown one: of its template, the nearest
        for (size_t i = 0; i < vehicles.size(); ++i) {
            double near = 1e30;
            for (size_t k = 0; k < cars.size(); ++k) {
                const double d = std::hypot(vehicles[i].at.m[12] - cars[k].at.m[12], vehicles[i].at.m[13] - cars[k].at.m[13], vehicles[i].at.m[14] - cars[k].at.m[14]);
                if (lower(cars[k].name) == lower(vehicles[i].name) && d < near) near = d, twin[i] = static_cast<int>(k);
            }
        }
        const auto ridden = [&](int veh) { return veh < 0 ? -1 : twin[static_cast<size_t>(veh)]; };
        int wedged = 0;
        for (size_t i = 0; i < soldiers.size(); ++i) {
            const SoldierState& r = soldiers[i];
            const std::string who = "shown " + r.name + " ";
            if (static_cast<int>(i) == me) {
                check(0, who + "side", shown->hud_info().team, r.team, 0);
                check(0, who + "dead", shown->dead(), r.dead, 0), check(0, who + "vehicle", shown->riding(), ridden(r.veh), 0);
                check(0, who + "view off the server's, degrees", follow.worst_turn, 0, 5);  // Omaha: 4 for a moment
                check(0, who + "corrected by the server", follow.compared > 0 || r.dead || r.veh >= 0 || r.lower.find("fall") != std::string::npos, 1, 0);
                const auto p = shown->player_position();
                // Just crouched, ours is ahead by what it ran (Berlin, 0.87 m). Falling (it spawned as the server stopped), ours lands. Swimming against something, the frozen server's stroke stays held while ours still glides to a stop (Omaha, 0.22 m)
                const double glide = r.lower.find("swim") != std::string::npos || r.lower.find("crouch") != std::string::npos ? 0.3 : 0.1;
                for (size_t k = 0; k < 3 && !r.dead && r.veh < 0 && std::fabs(r.vel[1]) < 1; ++k) check(0, who + "position", p[k], r.pos[k], (k == 1 && late ? 10 : k == 1 && r.vel[1] < -0.1f ? (r.lower.find("fall") != std::string::npos ? 3 : 0.5) : glide) + 0.36 * std::hypot(r.vel[0], r.vel[1], r.vel[2]));  // ahead by what the server had yet to hear (0.2 s, and a lost packet's tick) and the 0.12 s' worth it takes to stop, all the way down if it was falling (0.5: off a kerb)
                continue;
            }
            auto b = named.find(r.name);
            if (r.dead) {
                if (b != named.end()) check(0, who + "dead", b->second->dead, 1, 0);
                continue;
            }
            check(0, who + "present", b != named.end(), 1, 0);
            if (b == named.end()) continue;
            const SoldierState& v = *b->second;
            check(0, who + "dead", v.dead, 0, 0), check(0, who + "vehicle", v.veh, ridden(r.veh), 0), check(0, who + "seat", v.seat, r.seat, 0);
            if (v.dead || r.veh >= 0) continue;
            // The game stopped in mid-run, so what it last said of their speed carries them on by up to a tick over its part;
            // the hull a swimmer was sliding along pushes it off by more
            const double slack = r.lower.find("swim") != std::string::npos || r.lower.find("float") != std::string::npos ? 2.5 : 0.25;
            // One a run may stand up to 2.7 m off: wedged between hulls (Coral Sea's deck) each side's physics
            // throws it elsewhere, and at a ledge or a ship's rail one side is over it already (Kursk; Wake, 2.54 m, gone a second later)
            const double by = slack + 0.12 * std::hypot(r.vel[0], r.vel[1], r.vel[2]);
            bool off = false;
            for (int k = 0; k < 3; ++k) off |= std::fabs(v.pos[k] - r.pos[k]) > by;
            if (off && std::hypot(v.pos[0] - r.pos[0], v.pos[1] - r.pos[1], v.pos[2] - r.pos[2]) < 2.7 && ++wedged == 1) continue;
            for (int k = 0; k < 3; ++k) check(0, who + "position", v.pos[k], r.pos[k], k == 1 && r.vel[1] < -0.1f ? std::max(by, 0.5) : by);  // spawned as the server stopped: ours lands, as above
            check(0, who + "weapon", lower(v.weapon) == lower(r.weapon), 1, 0), check(0, who + "rounds", v.rounds, r.rounds, 0);
        }
        for (size_t i = 0; i < vehicles.size(); ++i) {
            const VehicleState& car = cars[static_cast<size_t>(twin[i])];
            const std::string what = "shown " + vehicles[i].name + " ";
            check(0, what + "wrecked", car.wrecked, vehicles[i].wrecked, 0);
            // A ship aground slides along the bottom at up to 4 m/s, which its velocity does not tell
            const double slack = vehicles[i].springs.empty() ? 0.7 : 0.3;
            for (int k = 12; k < 15; ++k) check(0, what + "position", car.at.m[k], vehicles[i].at.m[k], slack + 0.12 * std::hypot(vehicles[i].vel[0], vehicles[i].vel[1], vehicles[i].vel[2]));
        }
        // Each of the server's lies in the window's game too
        for (const auto& [shot, r] : game.thrown()) {
            double near = r.over ? 0 : 1e9;
            for (const auto& [ours, th] : shown->thrown())
                if (!th.over && th.tmpl == r.tmpl) near = std::min(near, static_cast<double>(std::hypot(r.at.m[12] - th.at.m[12], r.at.m[13] - th.at.m[13], r.at.m[14] - th.at.m[14])));
            check(0, "shown " + r.tmpl, near, 0, 0.3);
        }
        std::printf("own soldier ahead of the server: %.3f m off on average, %.2f at worst (%zu)\n", follow.compared ? follow.off_sum / static_cast<double>(follow.compared) : 0.0,
                    static_cast<double>(follow.worst), follow.compared);
    } else {
        check(0, "a game to show", 0, 1, 0);
    }
    std::printf("net: %s, %.0f s, %.0f%% lost: %d differences; soldiers shown %.2f m off on average, %.2f at worst (%zu); %zu packets, %.1f KB/s a client, biggest %zu bytes; people rode %zu ticks; scouts' cameras %zu; hits told %zu; others' shots heard %zu; radio messages %zu; deaths told %zu of %zu\n",
                level.c_str(), seconds, loss * 100, wrong, seen ? off / static_cast<double>(seen) : 0.0, worst, seen, packets,
                static_cast<double>(bytes) / 1024 / (seconds + 3) / (5.0 / 3), biggest, rode, game.scout_cameras().size(), sides[0]->view.hits + sides[1]->view.hits, shots_heard, static_cast<size_t>(std::count_if(heard.begin(), heard.end(), [](const auto& h) { return h.second > 0; })), lines, died);
    return wrong ? 1 : 0;
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: obf_sim <BF1942_DIR> <mod> <level> (--play <team or soldier> [--kit 0-4] | --drive <vehicle> [--fire-ahead])\n"
                             "       [--cam x y z yaw pitch] [--mode conquest|ctf|tdm|coop|objectivemode|singleplayeraxis|singleplayerallied] [--skirmish skill ratio lives bots%% [cpu%%]] [--score-limit n] [--time-limit min] [--friendly-fire percent] [--max-players n] [--sim seconds] [--nav-check]\n"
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
        int skirmish[5] = {0, 0, 0, 0, 20};  // --skirmish: skill, ratio, lives, percentage of bots, of CPU (may be left out)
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
                for (int k = 0; k < 5 && (k < 4 || (i + 1 < argc && argv[i + 1][0] != '-')); ++k) skirmish[k] = std::atoi(argv[++i]);
            }
            else if (!std::strcmp(argv[i], "--sim") && i + 1 < argc) sim_seconds = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 36000.0f);
            else if (!std::strcmp(argv[i], "--cam") && i + 5 < argc) {
                cam = {std::stof(argv[i + 1]), std::stof(argv[i + 2]), std::stof(argv[i + 3]), std::stof(argv[i + 4]), std::stof(argv[i + 5])};
                i += 5;
            }
        }
        if (skirmish[0]) opt.skirmish(std::atoi(opt.play.c_str()), skirmish[0], skirmish[1], skirmish[2], skirmish[3], skirmish[4]);
        Level level(argv[1], argv[2], argv[3], mode);
        std::vector<DrawItem> scene = level.scene, shown;
        Game game(level.vfs, level.con, level.ground, level.info, scene, level.spawns, opt, cam, true);
        if (opt.server)
            return net_check(level.con, game, argv[3], mode, sim_seconds, loss, [&](int team) {
                GameOptions o;
                o.client = true, o.bots = false, o.max_players = 64, o.play = std::to_string(team);
                shown = level.scene;
                return std::make_unique<Game>(level.vfs, level.con, level.ground, level.info, shown, level.spawns, o, Camera{}, true);
            });
        game.print_weapon();
        game.demo(sim_seconds);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
