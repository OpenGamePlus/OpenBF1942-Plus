// Headless transport-level server (and test client) for the original game's protocol: accepts connections, keeps
// them alive and logs every connection event. It sends no game data yet, so an original client that connects then
// waits for the game's events. See docs/guides/test-original-client.md.
// usage: obf_server [--port 14567] [--password p] [--seconds n]
//        obf_server --connect a.b.c.d:port [--password p] [--seconds n]
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <thread>

#include "netconn.h"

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

int main(int argc, char** argv) {
    uint16_t port = 14567;
    std::string password, connect;
    double seconds = 0;  // 0: until Ctrl+C
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--port") && i + 1 < argc) port = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--password") && i + 1 < argc) password = argv[++i];
        else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--connect") && i + 1 < argc) connect = argv[++i];
        else {
            std::fprintf(stderr, "usage: obf_server [--port 14567] [--password p] [--seconds n]\n"
                                 "       obf_server --connect a.b.c.d:port [--password p] [--seconds n]\n");
            return 2;
        }
    }
    std::signal(SIGINT, [](int) { stop = 1; });
    try {
        const auto t0 = std::chrono::steady_clock::now();
        auto clock = [&] {
            return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
        };
        auto flush = [&](std::vector<Event>& ev) {
            for (const Event& e : ev) log_event(clock(), e);
            ev.clear();
            std::fflush(stdout);
        };
        auto over = [&] { return stop || (seconds > 0 && clock() >= seconds * 1000); };
        if (!connect.empty()) {
            Socket s;
            Address to = Address::parse(connect);
            Client c(to, password, clock());
            std::printf("connecting from %s to %s\n", s.local().str().c_str(), to.str().c_str());
            uint32_t last_data = 0;
            while (!over() && c.state() != Client::Closed) {
                uint32_t now = clock();
                if (c.state() == Client::Connected && now - last_data >= 1000) {  // a test payload: stream-manager mask 0
                    BitWriter w;
                    w.u(0, 6);
                    c.send(w.bytes());
                    last_data = now;
                }
                pump(s, c, now);
                flush(c.events);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            c.disconnect();
            pump(s, c, clock());
            flush(c.events);
            return 0;
        }
        Socket s(Address{0, port});
        Server srv;
        srv.password = password;
        std::printf("obf_server listening on %s (transport only: no game data is sent)\n", s.local().str().c_str());
        while (!over()) {
            pump(s, srv, clock());
            flush(srv.events);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        while (!srv.links().empty()) srv.disconnect(srv.links().front().id);
        pump(s, srv, clock());
        flush(srv.events);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "obf_server: %s\n", e.what());
        return 1;
    }
    return 0;
}
