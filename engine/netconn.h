// Transport-layer connections of the original game, both roles: handshake, keep-alive, data numbering and
// acknowledgements, timeout, disconnect. Pure state machines: packets in, datagrams and events out, the clock (ms) is
// passed in; `pump` wires one to a udp::Socket. Spec: docs/formats/network.md "Transport" and "Our connections".
// No resends here: the peer's acknowledgements become a Delivered or Lost event for every data packet sent, in order,
// and the stream managers above send again what matters (EventQueue in replica.h).
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "net.h"
#include "udp.h"

namespace obf::net {

constexpr uint32_t kTransportVersion = 0x1002;
constexpr uint32_t kPingInterval = 3000;  // ms, each way (recorded)
// Data received is reported by a ping when no data of ours has gone back for this long: the original client, while it has
// nothing to send, pings on receiving data if its last ping is some 200 ms old
constexpr uint32_t kReportWithin = 200;
// shortcut: a silent peer is dropped after 30 s, a value of ours (the original's not measured); measure it before mixed games
constexpr uint32_t kTimeout = 30000;
constexpr uint32_t kHalfOpen = 5000;  // ours: a place asked for and never taken up is free again, or anybody could fill a server
// shortcut: the client resends its request every second, a value of ours (one request was enough in the recordings)
constexpr uint32_t kRequestInterval = 1000;
constexpr uint32_t kQuitReason = 13;  // disconnect reason when the client quits, both ways (recorded)
constexpr uint32_t kLevelReason = 25;  // the server goes on to another level: join again (Mac client, gameStatusEndGame)
enum DeniedReason : uint32_t { kFull = 2, kNoFreeId = 7, kWrongPassword = 17, kVersionOld = 23, kVersionNew = 24 };

struct Datagram {
    Address to;
    std::vector<uint8_t> data;
};

struct Event {
    enum Kind { Request, Accepted, Denied, Connected, Data, Ping, Pong, Disconnected, TimedOut, Malformed, Delivered, Lost } kind;
    Address peer;
    int id = -1;          // connection id (-1 before one is given)
    // the packet behind the event (Request: its fields; Denied / Disconnected: the reason; Delivered / Lost: the
    // sequence of ours that the peer has or has not received)
    Packet packet;
    uint32_t rtt = 0;     // Pong: round trip of our ping (ms)
    bool local = false;   // Denied / Disconnected: decided by this side
    std::string error;    // Malformed: why
};

// One established connection seen from either side.
struct Link {
    Address peer;
    uint8_t id = 0;
    bool server = false;       // the server's pongs carry 5 in their padding byte (recorded)
    bool open = false;         // server: Acknowledge received; client: Accepted received
    bool sent_data = false;    // ping / pong flag
    int seq = 0;               // last data sequence sent (the first data packet carries 1, as recorded)
    int confirmed = 0;         // last data sequence the peer has reported on
    Acks acks;                 // data received from the peer
    uint32_t last_heard = 0, last_ping = 0;
    bool owes = false;         // data received since our last data or ping...
    uint32_t owes_since = 0;   // ...the first of it
    int rtt = -1;              // ms, from the last pong

    // The sequence the next data packet will carry; -1 while none can go: not open, or 30 packets without a report
    int next_seq() const { return open && ((seq + 1 - confirmed) & 63) < 31 ? (seq + 1) & 63 : -1; }
    // Header filled: id, last sequence sent, acknowledgement of the peer's data
    Datagram make(Packet p) const;
};

class Server {
public:
    std::string password;
    int max_clients = 64;
    std::vector<Datagram> out;
    std::vector<Event> events;

    void receive(const Packet& p, const Address& from, uint32_t now);
    void update(uint32_t now);  // pings, timeouts
    bool send(int id, const std::vector<uint8_t>& payload);  // false: next_seq() is -1
    void disconnect(int id, uint32_t reason = kQuitReason);
    const std::vector<Link>& links() const { return links_; }

private:
    std::vector<Link> links_;
    Link* find(const Address& a);
    void drop(const Address& a);
};

class Client {
public:
    enum State { Connecting, Connected, Closed };
    std::vector<Datagram> out;
    std::vector<Event> events;

    Client(const Address& server, const std::string& password, uint32_t now, uint32_t version = kTransportVersion, const std::string& reconnect = "");
    void receive(const Packet& p, const Address& from, uint32_t now);
    void update(uint32_t now);  // request resends, pings, timeout
    bool send(const std::vector<uint8_t>& payload);
    void disconnect(uint32_t reason = kQuitReason);
    State state() const { return state_; }
    const Link& link() const { return link_; }

private:
    State state_ = Connecting;
    Link link_;
    Packet request_;
    uint32_t started_, last_request_;
};

// Feeds the connection every datagram waiting on the socket (malformed ones become Malformed events), runs its
// timers and sends what it queued. Never blocks.
template <class Conn>
void pump(Socket& s, Conn& c, uint32_t now) {
    std::vector<uint8_t> d;
    Address from;
    while (s.receive(d, from)) {
        try {
            c.receive(parse(d), from, now);
        } catch (const std::runtime_error& e) {
            c.events.push_back({Event::Malformed, from, -1, {}, 0, false, e.what()});
        }
    }
    c.update(now);
    for (const Datagram& o : c.out) s.send(o.to, o.data);
    c.out.clear();
}

}  // namespace obf::net
