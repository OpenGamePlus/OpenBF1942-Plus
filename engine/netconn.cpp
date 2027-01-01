#include "netconn.h"

#include <algorithm>

namespace obf::net {

Datagram Link::make(Packet p) const {
    p.connection = id;
    if (p.type != Data) p.seq = seq;  // pings, pongs and the rest repeat the last data sequence (unverified)
    p.ack = std::max(acks.last, 0), p.ack_bits = acks.bits;
    return {peer, encode(p)};
}

namespace {

Packet of(int type) {
    Packet p;
    p.type = type;
    return p;
}

Event event(Event::Kind k, const Link& l, const Packet& p = {}) { return {k, l.peer, l.id, p, 0, false, {}}; }

// Sent three times, as the original does both ways (all at once here: its spacing is not measured)
void goodbye(const Link& l, uint32_t reason, std::vector<Datagram>& out) {
    Packet p = of(Disconnect);
    p.reason = reason;
    for (int i = 0; i < 3; ++i) out.push_back(l.make(p));
}

bool send_data(Link& l, const std::vector<uint8_t>& payload, std::vector<Datagram>& out) {
    if (l.next_seq() < 0) return false;
    Packet p = of(Data);
    l.seq = (l.seq + 1) & 63;
    p.seq = l.seq, p.payload = payload;
    l.sent_data = true, l.owes = false;
    out.push_back(l.make(p));
    return true;
}

// The peer's acknowledgement: what became of each data packet since the last one it reported on.
void confirm(Link& l, const Packet& p, std::vector<Event>& events) {
    const int ahead = (p.ack - l.confirmed) & 63;
    if (ahead > ((l.seq - l.confirmed) & 63)) return;  // stale, or a packet never sent
    for (int k = ahead - 1; k >= 0; --k) {
        Packet q = of(Data);
        q.seq = l.confirmed = (l.confirmed + 1) & 63;
        events.push_back(event(k < 32 && (p.ack_bits >> k & 1) ? Event::Delivered : Event::Lost, l, q));
    }
}

// Ping / pong / data / disconnect on an open link; false when the peer has closed it.
bool handle(Link& l, const Packet& p, uint32_t now, std::vector<Datagram>& out, std::vector<Event>& events) {
    l.last_heard = now;
    if (p.type == Ping || p.type == Pong) {
        if (p.flag == 1) l.acks.received(p.seq, false);
        confirm(l, p, events);
    }
    if (p.type == Ping) {
        Packet r = of(Pong);
        r.echo = p.time, r.time = now, r.flag = l.sent_data, r.pad = l.server ? 5 : 0;
        out.push_back(l.make(r));
        events.push_back(event(Event::Ping, l, p));
    } else if (p.type == Pong) {
        Event e = event(Event::Pong, l, p);
        e.rtt = now - p.echo;
        l.rtt = static_cast<int>(e.rtt);
        events.push_back(e);
    } else if (p.type == Data) {
        int before = l.acks.last;
        l.acks.received(p.seq);
        if (!l.owes) l.owes = true, l.owes_since = now;
        // delivered when newer than the last; repeats and late packets are dropped, the stream managers cope with gaps
        if (l.acks.last != before) confirm(l, p, events), events.push_back(event(Event::Data, l, p));
    } else if (p.type == Disconnect) {
        goodbye(l, p.reason, out);
        events.push_back(event(Event::Disconnected, l, p));
        return false;
    }
    return true;
}

// Keep-alive and timeout; false when the peer has been silent too long.
bool tick(Link& l, uint32_t now, std::vector<Datagram>& out, std::vector<Event>& events) {
    if (now - l.last_heard >= (l.open ? kTimeout : kHalfOpen)) {
        events.push_back(event(Event::TimedOut, l));
        return false;
    }
    if (l.open && (now - l.last_ping >= kPingInterval || (l.owes && now - l.owes_since >= kReportWithin))) {
        Packet p = of(Ping);
        p.time = now, p.flag = l.sent_data;
        out.push_back(l.make(p));
        l.last_ping = now, l.owes = false;
    }
    return true;
}

}  // namespace

Link* Server::find(const Address& a) {
    for (Link& l : links_)
        if (l.peer == a) return &l;
    return nullptr;
}

void Server::drop(const Address& a) {
    links_.erase(std::remove_if(links_.begin(), links_.end(), [&](const Link& l) { return l.peer == a; }), links_.end());
}

void Server::receive(const Packet& p, const Address& from, uint32_t now) {
    // Anybody may ask whether the server is there: the original's client does before it joins again on another level.
    // shortcut: the answer is the bare header, which is all that client looks at (WaitServer::update)
    if (!p.request && p.type == InfoRequest) return out.push_back({from, encode(of(Info))});
    Link* l = find(from);
    if (p.request) {
        if (l && !l->open) {  // our Accepted was lost: say it again
            Packet a = of(Accepted);
            a.given_id = l->id, a.time = now;
            out.push_back(l->make(a));
        }
        if (l) return;
        Link n;
        n.peer = from, n.server = true, n.last_heard = now;
        events.push_back({Event::Request, from, -1, p, 0, false, {}});
        uint32_t reason = 0;
        if (p.version < kTransportVersion) reason = kVersionOld;
        else if (p.version > kTransportVersion) reason = kVersionNew;
        else if (p.password != password) reason = kWrongPassword;
        else if (static_cast<int>(links_.size()) >= max_clients) reason = kFull;
        else {
            int id = 0;  // lowest free id: 0 for the first client, as recorded
            while (id < 256 && std::any_of(links_.begin(), links_.end(), [&](const Link& o) { return o.id == id; })) ++id;
            if (id == 256) reason = kNoFreeId;
            n.id = static_cast<uint8_t>(id);
        }
        if (reason) {
            Packet d = of(Denied);
            d.reason = reason;
            out.push_back(n.make(d));
            Event e = event(Event::Denied, n, d);
            e.id = -1, e.local = true;
            events.push_back(e);
            return;
        }
        Packet a = of(Accepted);
        a.given_id = n.id, a.time = now;
        out.push_back(n.make(a));
        events.push_back(event(Event::Accepted, n, a));
        links_.push_back(n);
        return;
    }
    if (!l) return;  // not connected (late copies of a disconnect, strangers)
    if (!l->open && p.connection == l->id && p.type != Disconnect) {  // whatever comes says it, should the Acknowledge be lost
        l->open = true, l->last_heard = now, l->last_ping = now - kPingInterval;  // first ping at the next update
        events.push_back(event(Event::Connected, *l, p));
    }
    if (p.type == Acknowledge) return;
    if (!handle(*l, p, now, out, events)) drop(from);
}

void Server::update(uint32_t now) {
    std::vector<Address> gone;
    for (Link& l : links_)
        if (!tick(l, now, out, events)) gone.push_back(l.peer);
    for (const Address& a : gone) drop(a);
}

bool Server::send(int id, const std::vector<uint8_t>& payload) {
    for (Link& l : links_)
        if (l.id == id) return send_data(l, payload, out);
    return false;
}

void Server::disconnect(int id, uint32_t reason) {
    for (Link& l : links_)
        if (l.id == id) {
            goodbye(l, reason, out);
            Packet p = of(Disconnect);
            p.reason = reason;
            Event e = event(Event::Disconnected, l, p);
            e.local = true;
            events.push_back(e);
            drop(Address(l.peer));  // a copy: drop erases l
            return;
        }
}

Client::Client(const Address& server, const std::string& password, uint32_t now, uint32_t version, const std::string& reconnect)
    : started_(now), last_request_(now) {
    link_.peer = server, link_.last_heard = now;
    request_.request = true, request_.version = version, request_.password = password, request_.reconnect = reconnect;
    out.push_back({server, encode(request_)});
}

void Client::receive(const Packet& p, const Address& from, uint32_t now) {
    if (from != link_.peer || state_ == Closed || p.request) return;
    if (p.type == Accepted) {  // again when our Acknowledge was lost
        if (state_ == Connecting) {
            link_.id = p.given_id, link_.open = true, link_.last_heard = now, link_.last_ping = now - kPingInterval;
            state_ = Connected;
            events.push_back(event(Event::Connected, link_, p));
        }
        out.push_back(link_.make(of(Acknowledge)));
        return;
    }
    if (state_ == Connecting) {
        if (p.type == Denied) {
            state_ = Closed;
            events.push_back(event(Event::Denied, link_, p));
        }
        return;
    }
    if (!handle(link_, p, now, out, events)) state_ = Closed;
}

void Client::update(uint32_t now) {
    if (state_ == Closed) return;
    if (state_ == Connecting) {
        if (now - started_ >= kTimeout) {
            state_ = Closed;
            events.push_back(event(Event::TimedOut, link_));
        } else if (now - last_request_ >= kRequestInterval) {
            out.push_back({link_.peer, encode(request_)});
            last_request_ = now;
        }
        return;
    }
    if (!tick(link_, now, out, events)) state_ = Closed;
}

bool Client::send(const std::vector<uint8_t>& payload) { return state_ == Connected && send_data(link_, payload, out); }

void Client::disconnect(uint32_t reason) {
    if (state_ != Connected) {
        state_ = Closed;
        return;
    }
    goodbye(link_, reason, out);
    Packet p = of(Disconnect);
    p.reason = reason;
    Event e = event(Event::Disconnected, link_, p);
    e.local = true;
    events.push_back(e);
    state_ = Closed;
}

}  // namespace obf::net
