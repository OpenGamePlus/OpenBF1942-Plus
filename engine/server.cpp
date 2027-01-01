// Dedicated server without a window. With a game and a level it runs that game and shows it to our clients over the
// original's protocol; without them it only holds connections, for tests with the original client (it then waits for the
// game's events). --connect is a test client: with a game it joins, spawns, walks about and logs what it is shown.
// See docs/guides/test-original-client.md.
// usage: obf_server <BF1942_DIR> <mod> <level> [--mode m] [--name s] [--max-players n] [--time-limit min] [--no-bots] [--maplist file [--rounds n]] [--port 14567] [--password p] [--seconds n]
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
#include <random>
#include <string>
#include <thread>
#include <utility>

#include "netconn.h"
#include "netgame.h"

using namespace obf;
using namespace obf::net;

static volatile std::sig_atomic_t stop = 0;

static void log_event(uint32_t now, const Event& e) {
    if (e.kind == Event::Delivered || e.kind == Event::Lost) return;
    const Packet& p = e.packet;
    std::string message = p.message;  // the peer's words: no line breaks or terminal codes of its own in the log
    std::replace_if(message.begin(), message.end(), [](char c) { return static_cast<unsigned char>(c) < 32 || c == 127; }, '?');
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
                        message.empty() ? "" : ", message: ", message.c_str());
            break;
        case Event::TimedOut: std::printf("timed out\n"); break;
        case Event::Delivered: case Event::Lost: break;
        case Event::Malformed: std::printf("malformed datagram: %s\n", e.error.c_str()); break;
    }
}

// One round of a level with everything it is built from
struct Round {
    Level level;
    Game game;

    Round(const std::string& dir, const std::string& mod, const std::string& name, const std::string& mode, const GameOptions& opt)
        : level(dir, mod, name, mode), game(level.vfs, level.con, level.ground, level.info, level.scene, level.spawns, opt, Camera{}, true) {}
};

static const char* const kUsage =
    "usage: obf_server <BF1942_DIR> <mod> <level> [--mode m] [--name s] [--max-players n] [--time-limit min] [--no-bots] [--maplist file [--rounds n]] [--port 14567] [--password p] [--seconds n]\n"
    "                  [--score-limit n] [--spawn-time s] [--ticket-ratio %] [--friendly-fire %] [--ai-skill 0-100] [--ai-cpu %] [--axis-ratio n] [--allied-ratio n]\n"
    "       obf_server [--port 14567] [--password p] [--seconds n]\n"
    "       obf_server [<BF1942_DIR> <mod>] --connect a.b.c.d:port [--name s] [--team 1|2] [--password p] [--seconds n]\n";

int main(int argc, char** argv) {
    uint16_t port = 14567;
    std::string password, connect, mode = "conquest", name;
    std::vector<std::string> what;  // <BF1942_DIR> <mod> <level>
    GameOptions opt;
    opt.server = true;
    std::string maplist;
    int rounds = 1;  // on each level of the list; -1: for ever
    int team = 0;
    double seconds = 0;  // 0: until Ctrl+C
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--port") && i + 1 < argc) {
            const int n = std::atoi(argv[++i]);
            if (n < 1 || n > 65535) std::fprintf(stderr, "obf_server: --port %s: 1 to 65535\n", argv[i]), what.assign(4, "");
            port = static_cast<uint16_t>(n);
        }
        else if (!std::strcmp(argv[i], "--password") && i + 1 < argc) password = argv[++i];
        else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--connect") && i + 1 < argc) connect = argv[++i];
        else if (!std::strcmp(argv[i], "--mode") && i + 1 < argc) mode = lower(argv[++i]);
        else if (!std::strcmp(argv[i], "--name") && i + 1 < argc) name = argv[++i];
        else if (!std::strcmp(argv[i], "--team") && i + 1 < argc) team = std::clamp(std::atoi(argv[++i]), 0, 2);
        else if (!std::strcmp(argv[i], "--max-players") && i + 1 < argc) opt.max_players = std::clamp(std::atoi(argv[++i]), 2, 64);
        else if (!std::strcmp(argv[i], "--time-limit") && i + 1 < argc) opt.time_limit = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 600.0f);
        else if (!std::strcmp(argv[i], "--maplist") && i + 1 < argc) maplist = argv[++i];
        else if (!std::strcmp(argv[i], "--rounds") && i + 1 < argc) rounds = std::max(-1, std::atoi(argv[++i])), rounds = rounds == 0 ? 1 : rounds;
        else if (!std::strcmp(argv[i], "--score-limit") && i + 1 < argc) opt.score_limit = std::max(0, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--spawn-time") && i + 1 < argc) opt.spawn_time = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 999.0f);
        else if (!std::strcmp(argv[i], "--ticket-ratio") && i + 1 < argc) opt.ticket_ratio = std::clamp(static_cast<float>(std::atof(argv[++i])), 10.0f, 1000.0f) / 100;
        else if (!std::strcmp(argv[i], "--friendly-fire") && i + 1 < argc) opt.friendly_fire = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 200.0f) / 100;
        else if (!std::strcmp(argv[i], "--ai-skill") && i + 1 < argc) opt.ai_skill = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 100.0f) / 100;
        else if (!std::strcmp(argv[i], "--ai-cpu") && i + 1 < argc) opt.look_every = 6.0f / static_cast<float>(std::clamp(std::atoi(argv[++i]), 5, 100));  // as GameOptions::skirmish
        else if (!std::strcmp(argv[i], "--axis-ratio") && i + 1 < argc) opt.team_ratio[0] = static_cast<float>(std::clamp(std::atoi(argv[++i]), 1, 10));
        else if (!std::strcmp(argv[i], "--allied-ratio") && i + 1 < argc) opt.team_ratio[1] = static_cast<float>(std::clamp(std::atoi(argv[++i]), 1, 10));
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
        const uint32_t t0 = clock_ms();
        auto clock = [&] { return clock_ms() - t0; };
        float logged = 0;  // lines lately that anybody can cause, without a place here: 100 at once and 10 a second, or they fill the disk
        uint32_t logged_at = 0, unlogged = 0;
        auto flush = [&](std::vector<Event>& ev, bool data) {
            const uint32_t at = clock();
            logged = std::max(0.0f, logged - static_cast<float>(at - std::exchange(logged_at, at)) * 0.01f);
            if (unlogged && logged < 50) std::printf("[%8.3f] %u more requests and malformed datagrams\n", at / 1000.0, std::exchange(unlogged, 0));
            for (const Event& e : ev) {
                if (!data && (e.kind == Event::Data || e.kind == Event::Ping || e.kind == Event::Pong)) continue;
                if (e.kind == Event::Malformed || e.kind == Event::Request || e.kind == Event::Denied) {
                    if (logged >= 100) { ++unlogged; continue; }
                    ++logged;
                }
                log_event(at, e);
            }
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
            const GameClient::OnLevel load = [&](const std::string& level, const std::string& m) -> const Con* {
                std::printf("[%8.3f] the server plays %s (%s)\n", clock() / 1000.0, level.c_str(), m.c_str());
                con.reset(), vfs = std::make_unique<Vfs>();
                vfs->mount_mod(what[0], what[1]);
                con = std::make_unique<Con>(*vfs);
                con->load_level(level, m);
                return con.get();
            };
            const std::string called = name.empty() ? "Player" : name;
            GameClient g(called, team, load);
            uint32_t next = 0, said = 0, asked = 0;
            while (!over() && (c.state() != Client::Closed || !g.reconnect.empty())) {
                uint32_t now = clock();
                if (c.state() == Client::Closed) {  // on to the server's next level
                    std::printf("[%8.3f] joining again\n", now / 1000.0);
                    if (!g.next_mod.empty()) what[1] = g.next_mod;
                    c = Client(to, password, now, kTransportVersion, g.reconnect), g = GameClient(called, team, load);
                }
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
        // The game's server lists ask here: the local network's on 22000 to 22010 (the client asks them all), others on 23000
        std::vector<std::unique_ptr<Socket>> lists;
        if (!what.empty())
            for (const auto& [first, last] : {std::pair<int, int>(kLanFirst, kLanLast), std::pair<int, int>(kQueryFirst, kQueryLast)})
                for (int at = first; at <= last; ++at) try {
                        lists.push_back(std::make_unique<Socket>(Address{0, static_cast<uint16_t>(at)}));
                        break;
                    } catch (const std::runtime_error&) {  // taken, by another server: the next one, as the original
                    }
        float asked = 0;  // queries answered lately
        uint32_t asked_at = 0;
        std::vector<std::array<std::string, 3>> list;  // level, mode, mod; without a map list the level given, for ever
        if (!maplist.empty()) list = read_maplist(maplist);
        if (!maplist.empty() && list.empty()) throw std::runtime_error("the map list has no level");
        if (list.empty() && !what.empty()) list = {{what[2], mode, what[1]}};
        size_t at = 0;  // the entry in play; the next one follows it, round and round, as in the original's nextLevelInMaplist
        while (at < list.size() && lower(list[at][0]) != lower(what[2])) ++at;
        if (!list.empty() && at == list.size()) throw std::runtime_error(what[2] + " is not in the map list");
        int left = rounds;
        std::unique_ptr<GameServer> host;
        const auto serve = [&] {
            host = std::make_unique<GameServer>();
            if (!name.empty()) host->name = name;
            host->maps = list;
            if (!list.empty()) host->level = lower(list[at][0]), host->mode = list[at][1], host->mod = lower(list[at][2]);
        };
        serve();
        std::unique_ptr<Round> round;
        auto make = [&opt, &what](std::array<std::string, 3> entry) { return std::make_unique<Round>(what[0], entry[2], entry[0], entry[1], opt); };
        size_t playing = at;
        std::unique_ptr<Round> waiting;               // the next level, loaded, while people are told
        std::string reconnect;                        // 4 letters, kept while the server runs
        for (std::random_device any; reconnect.size() < 4;) reconnect += static_cast<char>('A' + any() % 26);
        std::future<std::unique_ptr<Round>> coming;  // the next round, loading: a server silent for that long loses its clients
        auto begin = [&](std::unique_ptr<Round> fresh) {
            host->start(fresh->level.con, fresh->game);
            round = std::move(fresh);
        };
        if (!what.empty()) {
            begin(make(list[at]));
        }
        std::printf("obf_server listening on %s (%s)\n", s.local().str().c_str(), what.empty() ? "transport only: no game data is sent" : (host->level + ", " + host->mode).c_str());
        std::fflush(stdout);
        // The caller's SIGTERM too (the menu ends its server so); from here on only, so that a level still loading ends at once
        std::signal(SIGTERM, [](int) { stop = 1; });
        const float step = 1 / (2 * kTickRate);  // the game's steps: two a tick
        // shortcut: the game's times are floats, which stand still after some five days: a round that long with nobody
        // here starts anew. One that people never leave is not; count its time in doubles when somebody plays for days
        const float idle = 12 * 3600;
        float t = 0;
        uint32_t next = clock(), won = 0, leaving = 0, slow = 0;
        size_t failed = 0;
        while (!over()) {
            pump(s, srv, clock());
            std::vector<Event> events = what.empty() ? std::exchange(srv.events, {}) : host->receive(srv);
            flush(events, what.empty());
            const uint32_t query_at = clock();
            asked = std::max(0.0f, asked - static_cast<float>(query_at - std::exchange(asked_at, query_at)) * 0.015f);
            std::vector<uint8_t> query;
            Address from;
            for (const auto& l : lists)
                while (l->receive(query, from)) {
                    if (asked >= 250) continue;  // at most 250 at once and 15 a second, as the original: answers outweigh questions
                    ++asked;
                    for (const std::string& a : host->answer(std::string(query.begin(), query.end()), srv, s.local().port)) l->send(from, {a.begin(), a.end()});
                }
            if (round && clock() >= next) {
                host->actions();
                for (int i = 0; i < 2 && !won; ++i) t += step, round->game.serve(t, step);
                host->send(srv);
                const uint32_t now = clock();
                next += next % 100 >= 66 ? 34 : 33;  // 30 a second: every three steps take 100 ms
                if (now > next + 250) next = now, ++slow;  // it cannot keep up: time slows down rather than pile up
                if (slow && now % 10000 < 40) std::printf("[%8.3f] the server fell behind %u times\n", now / 1000.0, slow), slow = 0;
                if (round->game.rules().winner && !won) {
                    won = std::max(now, 1u);
                    std::printf("[%8.3f] round over, winner %d; the next one in 10 s\n", now / 1000.0, round->game.rules().winner);
                    if (rounds != -1 && --left <= 0) at = (at + 1) % list.size(), left = rounds;
                    coming = std::async(std::launch::async, make, list[at]);
                }
                if (!won && t > idle && srv.links().empty()) {
                    won = std::max(now, 1u);
                    std::printf("[%8.3f] nobody here and a long round: it starts anew in 10 s\n", now / 1000.0);
                    coming = std::async(std::launch::async, make, list[at]);
                }
                if (won && !leaving && now - won >= 10000 && coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    try {
                        std::unique_ptr<Round> fresh = coming.get();
                        failed = 0;
                        if (list[at] == list[playing]) begin(std::move(fresh)), t = 0, won = 0, next = clock();
                        else waiting = std::move(fresh), leaving = now, host->leave(reconnect, lower(list[at][2]));
                    } catch (const std::exception& e) {  // a level that does not load: on to the next, as long as one does
                        std::fprintf(stderr, "obf_server: %s: %s\n", list[at][0].c_str(), e.what());
                        if (++failed >= list.size()) throw;
                        at = (at + 1) % list.size(), left = rounds;
                        coming = std::async(std::launch::async, make, list[at]);
                    }
                }
                // Another level: everybody was told, is put out a second later and joins again, as the original has it
                if (leaving && now - leaving >= 1000) {
                    while (!srv.links().empty()) srv.disconnect(srv.links().front().id, kLevelReason);
                    pump(s, srv, clock());
                    flush(srv.events, false);
                    serve(), begin(std::move(waiting));
                    playing = at, t = 0, won = leaving = 0, next = clock();
                    std::printf("[%8.3f] now playing %s, %s (%s)\n", clock() / 1000.0, host->level.c_str(), host->mode.c_str(), host->mod.c_str());
                }
            }
            rest();
        }
        while (!srv.links().empty()) srv.disconnect(srv.links().front().id);
        pump(s, srv, clock());
        flush(srv.events, true);
        if (coming.valid()) std::_Exit(0);  // a level half loaded: not waited for
    } catch (const std::exception& e) {
        std::fprintf(stderr, "obf_server: %s\n", e.what());
        return 1;
    }
    return 0;
}
