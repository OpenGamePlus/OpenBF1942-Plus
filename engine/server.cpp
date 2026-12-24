// Dedicated server without a window. With a game and a level it runs that game and shows it to our clients over the
// original's protocol; without them it only holds connections, for tests with the original client (it then waits for the
// game's events). --connect is a test client: with a game it joins, spawns, walks about and logs what it is shown.
// See docs/guides/test-original-client.md.
// usage: obf_server <BF1942_DIR> <mod> <level> [--mode m] [--name s] [--max-players n] [--time-limit min] [--no-bots] [--port 14567] [--password p] [--seconds n]
//        obf_server [--port 14567] [--password p] [--seconds n]
//        obf_server [<BF1942_DIR> <mod>] --connect a.b.c.d:port [--name s] [--team 1|2] [--password p] [--seconds n]
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include "netconn.h"
#include "netgame.h"

using namespace obf;
using namespace obf::net;

static volatile std::sig_atomic_t stop = 0;

static void log_event(uint32_t now, const Event& e) {
    if (e.kind == Event::Delivered || e.kind == Event::Lost) return;
    const Packet& p = e.packet;
    std::string who = e.peer.str() + (e.id >= 0 ? " id " + std::to_string(e.id) : "");
    std::printf("[%8.3f] %s ", now / 1000.0, who.c_str());
    switch (e.kind) {
        case Event::Request:  // the password stays out of the log
            std::printf("connection request: version 0x%x, unknown 0x%x, password %s, reconnect password %s\n", p.version,
                        p.request_unknown, p.password.empty() ? "none" : "given", p.reconnect.empty() ? "none" : "given");
            break;
        case Event::Accepted: std::printf("accepted, server clock %u\n", p.time); break;
        case Event::Denied: std::printf("denied, reason %u (%s)\n", p.reason, e.local ? "by us" : "by the server"); break;
        case Event::Connected:
            if (p.type == Accepted) std::printf("connected, given id %u, server clock %u\n", p.given_id, p.time);
            else std::printf("acknowledged: connected\n");
            break;
        case Event::Data: {
            int mask = -1;
            if (!p.payload.empty()) mask = static_cast<int>(BitReader(p.payload).u(6));
            std::printf("data seq %d, %zu bytes, stream managers 0x%02x, acks %d bits %08x\n", p.seq, p.payload.size(), mask,
                        p.ack, p.ack_bits);
            break;
        }
        case Event::Ping: std::printf("ping, clock %u, flag %u\n", p.time, p.flag); break;
        case Event::Pong: std::printf("pong, rtt %u ms, flag %u\n", e.rtt, p.flag); break;
        case Event::Disconnected:
            std::printf("disconnected by %s, reason %u%s%s\n", e.local ? "us" : "the peer", p.reason,
                        p.message.empty() ? "" : ", message: ", p.message.c_str());
            break;
        case Event::TimedOut: std::printf("timed out\n"); break;
        case Event::Delivered: case Event::Lost: break;
        case Event::Malformed: std::printf("malformed datagram: %s\n", e.error.c_str()); break;
    }
}

// One round of a level with everything it is built from
struct Round {
    Vfs vfs;
    TerrainInfo info;
    std::optional<Heightmap> ground;
    std::optional<Con> con;
    std::vector<DrawItem> scene;
    std::vector<SpawnPoint> spawns;
    std::unique_ptr<Game> game;

    Round(const std::string& dir, const std::string& mod, const std::string& level, const std::string& mode, const GameOptions& opt) {
        vfs.mount_mod(dir, mod);
        const auto t = vfs.read("bf1942/levels/" + lower(level) + "/init/terrain.con");
        info = parse_terrain_con(std::string(t.begin(), t.end()));
        ground = load_heightmap(vfs.read(info.heightmap + ".raw"), info.y_scale);
        con.emplace(vfs);
        con->load_level(level, mode);
        std::map<std::string, int> skipped;
        scene = build_scene(*con, vfs, skipped, [](const std::string& n) {  // as obf_mapview
            return n == "parachute" || n.rfind("1p", 0) == 0 || n.find("1pbody") != std::string::npos;
        }, &spawns);
        game = std::make_unique<Game>(vfs, *con, *ground, info, scene, spawns, opt, Camera{}, true);
    }
};

static const char* const kUsage =
    "usage: obf_server <BF1942_DIR> <mod> <level> [--mode m] [--name s] [--max-players n] [--time-limit min] [--no-bots] [--port 14567] [--password p] [--seconds n]\n"
    "       obf_server [--port 14567] [--password p] [--seconds n]\n"
    "       obf_server [<BF1942_DIR> <mod>] --connect a.b.c.d:port [--name s] [--team 1|2] [--password p] [--seconds n]\n";

int main(int argc, char** argv) {
    uint16_t port = 14567;
    std::string password, connect, mode = "conquest", name;
    std::vector<std::string> what;  // <BF1942_DIR> <mod> <level>
    GameOptions opt;
    opt.server = true;
    int team = 0;
    double seconds = 0;  // 0: until Ctrl+C
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--port") && i + 1 < argc) port = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--password") && i + 1 < argc) password = argv[++i];
        else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--connect") && i + 1 < argc) connect = argv[++i];
        else if (!std::strcmp(argv[i], "--mode") && i + 1 < argc) mode = lower(argv[++i]);
        else if (!std::strcmp(argv[i], "--name") && i + 1 < argc) name = argv[++i];
        else if (!std::strcmp(argv[i], "--team") && i + 1 < argc) team = std::clamp(std::atoi(argv[++i]), 0, 2);
        else if (!std::strcmp(argv[i], "--max-players") && i + 1 < argc) opt.max_players = std::clamp(std::atoi(argv[++i]), 2, 64);
        else if (!std::strcmp(argv[i], "--time-limit") && i + 1 < argc) opt.time_limit = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 600.0f);
        else if (!std::strcmp(argv[i], "--no-bots")) opt.bots = false;
        else if (argv[i][0] != '-' && what.size() < 3) what.push_back(argv[i]);
        else what.assign(4, "");  // not understood
    }
    if (what.size() != (connect.empty() ? 3u : 2u) && !what.empty()) {
        std::fputs(kUsage, stderr);
        return 2;
    }
    std::signal(SIGINT, [](int) { stop = 1; });
    try {
        const auto t0 = std::chrono::steady_clock::now();
        auto clock = [&] {
            return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
        };
        auto flush = [&](std::vector<Event>& ev, bool data) {
            for (const Event& e : ev)
                if (data || (e.kind != Event::Data && e.kind != Event::Ping && e.kind != Event::Pong)) log_event(clock(), e);
            ev.clear();
            std::fflush(stdout);
        };
        auto over = [&] { return stop || (seconds > 0 && clock() >= seconds * 1000); };
        auto rest = [] { std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
        if (!connect.empty()) {
            Socket s;
            Address to = Address::parse(connect);
            Client c(to, password, clock());
            std::printf("connecting from %s to %s\n", s.local().str().c_str(), to.str().c_str());
            std::unique_ptr<Vfs> vfs;
            std::unique_ptr<Con> con;
            GameClient g(name.empty() ? "Player" : name, team, [&](const std::string& level, const std::string& m) -> const Con* {
                std::printf("[%8.3f] the server plays %s (%s)\n", clock() / 1000.0, level.c_str(), m.c_str());
                con.reset(), vfs = std::make_unique<Vfs>();
                vfs->mount_mod(what[0], what[1]);
                con = std::make_unique<Con>(*vfs);
                con->load_level(level, m);
                return con.get();
            });
            uint32_t next = 0, said = 0, asked = 0;
            while (!over() && c.state() != Client::Closed) {
                uint32_t now = clock();
                pump(s, c, now);
                if (!what.empty())
                    for (const Event& e : c.events) g.receive(e);
                flush(c.events, what.empty());
                now = clock();
                if (c.state() == Client::Connected && now >= next) {
                    next = std::max(next + (what.empty() ? 1000 : 33), now);
                    if (what.empty()) {  // a test payload: stream-manager mask 0
                        BitWriter w;
                        w.u(0, 6);
                        c.send(w.bytes());
                        continue;
                    }
                    const auto all = g.soldiers();
                    const auto me = all.find(g.me());
                    const bool dead = me == all.end() || me->second.dead;
                    if (g.playing() && dead && now - asked >= 2000) g.spawn(1), asked = now;
                    GameInput in;  // the walk: ahead in a wide circle, a burst every other second
                    if (!dead) in.forward = 1, in.fire = now / 1000 % 2 == 0, in.jump = now / 1000 % 5 == 0;
                    g.send(c, to_action(in, dead ? 0.0f : 1.0f, 0, true));
                    if (g.playing() && me != all.end() && now - said >= 1000) {
                        said = now;
                        const SoldierState& b = me->second;
                        const auto alive = std::count_if(all.begin(), all.end(), [](const auto& p) { return !p.second.dead; });
                        std::printf("[%8.3f] %s, team %d, %s at %.1f %.1f %.1f, %.0f hp, %s %d/%d; %zu players, %ld alive, %zu vehicles, tickets %.0f / %.0f, rtt %d ms, actions waiting %u\n",
                                    now / 1000.0, b.name.c_str(), b.team, b.dead ? "dead" : "alive", b.pos[0], b.pos[1], b.pos[2], b.hp, b.weapon.c_str(), b.rounds, b.mags,
                                    all.size(), static_cast<long>(alive), g.vehicles().size(), g.tickets(1), g.tickets(2), c.link().rtt, static_cast<unsigned>(g.waiting()));
                    }
                }
                rest();
            }
            c.disconnect();
            pump(s, c, clock());
            flush(c.events, what.empty());
            return 0;
        }
        Socket s(Address{0, port});
        Server srv;
        srv.password = password;
        srv.max_clients = opt.max_players;
        GameServer host;
        if (!name.empty()) host.name = name;
        std::unique_ptr<Round> round;
        auto make = [&] { return std::make_unique<Round>(what[0], what[1], what[2], mode, opt); };
        std::future<std::unique_ptr<Round>> coming;  // the next round, loading: a server silent for that long loses its clients
        auto begin = [&](std::unique_ptr<Round> fresh) {
            host.start(*fresh->con, *fresh->game);
            round = std::move(fresh);
        };
        if (!what.empty()) {
            host.level = lower(what[2]), host.mode = mode, host.mod = lower(what[1]);
            begin(make());
        }
        std::printf("obf_server listening on %s (%s)\n", s.local().str().c_str(), what.empty() ? "transport only: no game data is sent" : (host.level + ", " + mode).c_str());
        std::fflush(stdout);
        const float step = 1 / (2 * kTickRate);  // the game's steps: two a tick
        float t = 0;
        uint32_t next = clock(), won = 0, slow = 0;
        while (!over()) {
            pump(s, srv, clock());
            if (!what.empty())
                for (const Event& e : srv.events) host.receive(srv, e);
            flush(srv.events, what.empty());
            if (round && clock() >= next) {
                host.actions();
                for (int i = 0; i < 2 && !won; ++i) t += step, round->game->serve(t, step);
                host.send(srv);
                const uint32_t now = clock();
                next += now / 1000 != next / 1000 ? 34 : 33;  // 30 a second
                if (now > next + 250) next = now, ++slow;  // it cannot keep up: time slows down rather than pile up
                if (slow && now % 10000 < 40) std::printf("[%8.3f] the server fell behind %u times\n", now / 1000.0, slow), slow = 0;
                if (round->game->rules().winner && !won) {
                    won = std::max(now, 1u);
                    std::printf("[%8.3f] round over, winner %d; the next one in 10 s\n", now / 1000.0, round->game->rules().winner);
                    coming = std::async(std::launch::async, make);
                }
                if (won && now - won >= 10000 && coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready) begin(coming.get()), t = 0, won = 0, next = clock();
            }
            rest();
        }
        while (!srv.links().empty()) srv.disconnect(srv.links().front().id);
        pump(s, srv, clock());
        flush(srv.events, true);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "obf_server: %s\n", e.what());
        return 1;
    }
    return 0;
}
