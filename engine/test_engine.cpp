// Engine unit tests on synthetic data (no game files). Run via ctest.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "playerinput.h"
#include "touch.h"
#include "workers.h"
#include "anim.h"
#include "audio.h"
#include "bink.h"
#include "shake.h"
#include "hostgame.h"
#include "hud.h"
#include "conscript.h"
#include "cdkey.h"
#include "cover.h"
#include "conquest.h"
#include "damage.h"
#include "effects.h"
#include "controls.h"
#include "game.h"
#include "sai.h"
#include "dds.h"
#include "mat.h"
#include "menu.h"
#include "netgame.h"
#include "meme.h"
#include "nav.h"
#include "physics.h"
#include "profile.h"
#include "scene.h"
#include "sm.h"
#include "rfa.h"
#include "net.h"
#include "netconn.h"
#include "replica.h"
#include "terrain.h"
#include "tm.h"
#include "udp.h"
#include "update.h"
#include "vfs.h"

using namespace obf;

template <class F>
static bool throws(F f) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

// Hands `c` every datagram of `out` addressed to `to`, as sent from `from` (through parse: the bytes are checked)
template <class Conn>
static int deliver(std::vector<net::Datagram>& out, const net::Address& to, Conn& c, const net::Address& from, uint32_t now) {
    int n = 0;
    for (auto it = out.begin(); it != out.end();) {
        if (it->to != to) {
            ++it;
            continue;
        }
        net::Packet p = net::parse(it->data);
        it = out.erase(it), ++n;
        c.receive(p, from, now);
    }
    return n;
}

static std::vector<net::Event> take(std::vector<net::Event>& ev, net::Event::Kind k) {
    std::vector<net::Event> r;
    for (const auto& e : ev)
        if (e.kind == k) r.push_back(e);
    ev.clear();
    return r;
}

static std::vector<uint8_t> lzo(std::vector<uint8_t> s, size_t n) { return lzo1x_decompress(s.data(), s.size(), n); }

// MemeFile pieces, as tools/test_meme.py builds them
static std::string meme_str(const std::string& s) { return std::string(1, static_cast<char>(s.size())) + s; }
static std::string meme_u32(uint32_t v) { return std::string{char(v), char(v >> 8), char(v >> 16), char(v >> 24)}; }
static std::string meme_f(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return meme_u32(u);
}
static std::string meme_rec(int name, int cls, const std::string& payload) {
    return meme_u32(static_cast<uint32_t>(8 + payload.size())) + std::string{char(name), 0, char(cls), 0} + payload;
}
static std::vector<uint8_t> meme_bytes(const std::string& s) { return {s.begin(), s.end()}; }

// Component lists from templates (the case of tools/test_bfnet.py), and every section written and read back.
static void test_replica() {
    using namespace obf::net;
    using C = Component;
    Vfs vfs;
    Con con(vfs);
    Con::Scope scope;
    const auto wheel = [](const std::string& n) {
        return "ObjectTemplate.create RotationalBundle " + n + "\nObjectTemplate.setNetworkableInfo Part\nObjectTemplate.setInputToYaw c_PIYaw\n";
    };
    con.execute("networkableInfo.createNewInfo Part\nnetworkableInfo.createNewInfo Unique\nnetworkableInfo.setIsUnique 1\n"
                "networkableInfo.createNewInfo Own\nnetworkableInfo.setForceNetworkableId 1\n"
                "ObjectTemplate.create Spring Susp\nObjectTemplate.setNetworkableInfo Unique\nObjectTemplate.create Spring Dummy\n" +
                wheel("WheelL") + wheel("WheelR") +
                "ObjectTemplate.create FireArms MG\nObjectTemplate.setNetworkableInfo Part\nObjectTemplate.magSize -1\nObjectTemplate.numOfMag 1\n"
                "ObjectTemplate.create PlayerControlObject Seat\nObjectTemplate.setNetworkableInfo Part\nObjectTemplate.addTemplate MG\n"
                "ObjectTemplate.create Engine Eng\nObjectTemplate.setNetworkableInfo Part\nObjectTemplate.setNumberOfGears 4\n"
                "ObjectTemplate.addTemplate Susp\nObjectTemplate.addTemplate Dummy\nObjectTemplate.addTemplate Susp\n"
                "ObjectTemplate.create PlayerControlObject Car\nObjectTemplate.networkableInfo Part\nObjectTemplate.hasMobilePhysics 1\n"
                "ObjectTemplate.hasArmor 1\nObjectTemplate.maxHitpoints 100\nObjectTemplate.addTemplate Eng\nObjectTemplate.addTemplate Seat\n"
                "ObjectTemplate.addTemplate WheelL\nObjectTemplate.addTemplate WheelR\n"
                "ObjectTemplate.create HandFireArms Gun\nObjectTemplate.setNetworkableInfo Own\nObjectTemplate.magSize 8\nObjectTemplate.numOfMag 4\n"
                "ObjectTemplate.create HandFireArms Knife\n"
                "ObjectTemplate.create Kit K\nObjectTemplate.setNetworkableInfo Part\nObjectTemplate.addTemplate Knife\nObjectTemplate.addTemplate Gun\n"
                "ObjectTemplate.create PlayerControlObject Loop\nObjectTemplate.addTemplate Loop\n", scope);
    const auto is = [](const Components& l, const std::vector<std::array<int, 3>>& want) {
        return std::equal(l.begin(), l.end(), want.begin(), want.end(),
                          [](const C& c, const std::array<int, 3>& w) { return c.kind == w[0] && c.a == w[1] && c.b == w[2]; });
    };
    auto car = components(con, "Car"), kit = components(con, "K");
    assert(car.size() == 2 && is(car[0], {{C::Body, 1, 100}, {C::Engine, 4, 0}, {C::Spring, 0, 0}, {C::Spring, 0, 0}, {C::Bundle, 0, 0}}));
    assert(is(car[1], {{C::Seat, 0, 0}, {C::Firearm, -1, 1}}));
    assert(kit.size() == 2 && is(kit[0], {{C::Kit, 0, 0}}) && is(kit[1], {{C::Firearm, 8, 4}}));
    assert(fresh(kit[1])[0].n[0] == 8 && fresh(kit[1])[0].n[1] == 4);  // no magazine at all crashes the original client when it fires
    assert(fresh(car[1])[1].n[0] == -1 && fresh(car[1])[1].n[1] == 1);
    assert(components(con, "Nothing").empty() && throws([&] { components(con, "Loop"); }));

    std::map<uint16_t, Object> ids{{1, {{{C::Player}}, {}}}, {520, {car[0], {}}}, {521, {car[1], {}}}, {600, {{{C::Soldier, 30}}, {}}}};
    const Lookup lookup = [&](uint16_t id) { auto it = ids.find(id); return it == ids.end() ? nullptr : &it->second; };
    Actions a;
    a.first = 41, a.list.resize(3);
    bool too_many = false;
    try {
        Actions four;
        BitWriter w;
        four.list.resize(4), write(w, four);
    } catch (const std::runtime_error&) {
        too_many = true;
    }
    assert(too_many);  // an original server has no room for them
    a.list[1].axis(kThrottle, 1), a.list[1].press(kFire), a.list[2].axis(kYaw, -99);
    assert(a.list[1].axes[3] == 2175 && a.list[2].axes[0] == 0);  // 2175: full throttle in the recording
    Events ev;
    ev.block = 7;
    ev.list = {{kCreateObject, {12, 600, 1}, {1, 2, 3, 90, 0, 0}, {}}, {kCreateObject, {12, 601, 0}, {}, {}},
               {kMap, {1, 2}, {}, {"berlin", "bf1942"}}, {kScoreMsg, {3, 0, 1, 2949, 0}, {}, {}}, {kWelcomeMsg, {0xffffffffu}, {}, {"hi"}},
               {kChatFragment, {0}, {}, {"abc"}}, {kSessionId, {}, {}, {"_ClientID_1"}}, {kDatabaseCompleteAck, {}, {}, {}}};
    Ghosts g;
    g.tick = 900, g.has_control = true;
    Control& c = g.control;
    c.input = -1, c.position = {1800, 40, 1700}, c.id = 600, c.baseline = 5, c.states.resize(1);
    c.states[0].mask = 0x85, c.states[0].position = {1800, 40, 1700}, c.states[0].rotation = {0, 0.6f, 0, -0.8f}, c.states[0].n[7] = 30;
    Ghost body;
    body.id = 520, body.initial = true, body.states.resize(5);
    body.states[0].mask = 0x17, body.states[0].position = {1500.25f, 38, 1720}, body.states[0].velocity = {-3, 0, 9}, body.states[0].n[4] = 73;
    body.states[1].mask = 0x18, body.states[1].n[3] = 3, body.states[1].f[4] = 0.5f, body.states[1].n[24] = 77;
    body.states[2].mask = 1, body.states[2].position = {0.1f, -0.2f, 0};
    body.states[4].mask = 1, body.states[4].f[0] = -0.25f;
    Ghost gun, score, gone;
    gun.id = 521, gun.states.resize(2), gun.states[1].mask = 3, gun.states[1].n[0] = -1, gun.states[1].n[1] = 1;
    score.id = 1, score.states.resize(1), score.states[0].mask = 0x800 | 0x800000, score.states[0].n[11] = -2, score.states[0].n[23] = 3;
    gone.id = 530, gone.kind = Ghost::Remove;
    g.list = {body, gun, score, gone};
    BitWriter w;
    w.u(7, 6), write(w, a), write(w, ev), write(w, g, lookup);
    int seen = 0;
    Payload p = read_payload(w.bytes(), lookup, [&](const Events& e) { seen = static_cast<int>(e.list.size()); });
    assert(seen == 8 && p.mask == 7 && p.actions.first == 41 && p.actions.list[1].button(kFire) && !p.actions.list[1].button(kUse));
    assert(std::fabs(p.actions.list[1].axis(kThrottle) - 1) < 0.01f && std::fabs(p.actions.list[0].axis(kThrottle)) < 0.01f);
    assert(p.events.block == 7 && p.events.list[0].f == ev.list[0].f && p.events.list[1].n == ev.list[1].n && p.events.list[2].s == ev.list[2].s);
    assert(p.events.list[3].n == ev.list[3].n && p.events.list[4].n[0] == 0xffffffffu && p.events.list[5].s[0] == "abc");
    assert(p.events.list[6].s[0].size() == 64 && p.events.list[6].s[0].c_str() == std::string("_ClientID_1"));
    const Control& q = p.ghosts.control;
    assert(q.input == -1 && q.position == c.position && q.states[0].n[7] == 30 && std::fabs(q.states[0].rotation[3] + 0.8f) < 1e-4f);
    {  // a control state against a whole one sent before: position, velocity and spin add up, the rest is as told
        Control d = c;
        d.delta = true, d.states[0].mask = 0x83, d.states[0].position = {1, 0, -2}, d.states[0].velocity = {0.5f, 0, 0}, d.states[0].n[7] = 12;
        Ghosts later;
        later.has_control = true, later.control = d;
        BitWriter w2;
        w2.u(4, 6), write(w2, later, lookup);
        assert(!read_payload(w2.bytes(), lookup).ghosts.control.whole);  // that state never came
        ids[600].baselines[5].resize(1), ids[600].baselines[5][0].position = {1800, 40, 1700}, ids[600].baselines[5][0].velocity = {0, 0, 3};
        const Control got = read_payload(w2.bytes(), lookup).ghosts.control;
        assert(got.whole && std::fabs(got.states[0].position[0] - 1801) < 1e-3f && std::fabs(got.states[0].position[2] - 1698) < 1e-3f);
        assert(std::fabs(got.states[0].velocity[0] - 0.5f) < 1e-3f && std::fabs(got.states[0].velocity[2] - 3) < 1e-3f && got.states[0].n[7] == 12);
    }
    const Ghost& r = p.ghosts.list[0];
    assert(r.initial && std::fabs(r.states[0].position[0] - 1500.25f) < 1e-3f && std::fabs(r.states[0].velocity[2] - 9) < 1e-3f && r.states[0].n[4] == 73);
    assert(r.states[1].n[3] == 3 && r.states[1].n[24] == 77 && std::fabs(r.states[2].position[1] + 0.2f) < 2e-3f && std::fabs(r.states[4].f[0] + 0.25f) < 1e-4f);
    assert(p.ghosts.list[1].states[1].n[0] == -1 && p.ghosts.list[1].states[1].n[1] == 1);
    assert(p.ghosts.list[2].states[0].n[11] == -2 && p.ghosts.list[2].states[0].n[23] == 3 && p.ghosts.list[3].kind == Ghost::Remove);

    ids.erase(521);  // unknown object: skipped by its length, the rest still read
    p = read_payload(w.bytes(), lookup);
    assert(!p.ghosts.list[1].known && p.ghosts.list[1].states.empty() && p.ghosts.list[2].states[0].n[11] == -2);
    ids[600].states.resize(1), ids[600].states[0].n[8] = 3;  // an update reads on top of what is known
    assert(read_payload(w.bytes(), lookup).ghosts.control.states[0].n[8] == 3);
    ids[520].parts.pop_back();  // a wrong list reads a wrong number of bits
    assert(throws([&] { read_payload(w.bytes(), lookup); }));
    assert(throws([&] { read_payload({0x02, 0x01, 0x00, 0x00, 0x00}, lookup); }));  // an unknown event
    for (size_t n = 0; n + 1 < w.bytes().size(); ++n) {  // cut anywhere: an error, never a read past the end
        std::vector<uint8_t> cut(w.bytes().begin(), w.bytes().begin() + static_cast<std::ptrdiff_t>(n));
        assert(throws([&] { read_payload(cut, lookup); }));
    }

    // What became of each data packet: one lost on the way, one lost at the end (a ping tells), a full window stops
    {
        const Address sa{0x7f000001, 1}, ca{0x7f000001, 2};
        Server srv;
        Client cl(sa, "", 0);
        const auto both = [&](uint32_t now) {
            srv.update(now), cl.update(now);
            for (int i = 0; i < 6; ++i) deliver(cl.out, sa, srv, ca, now), deliver(srv.out, ca, cl, sa, now);
        };
        both(0);
        assert(cl.state() == Client::Connected && cl.link().next_seq() == 1);
        std::string log;
        const auto collect = [&] {
            for (const Event& e : srv.events)
                if (e.kind == Event::Delivered || e.kind == Event::Lost) log += (e.kind == Event::Lost ? "-" : "+") + std::to_string(e.packet.seq);
            srv.events.clear();
        };
        for (int i = 1; i <= 4; ++i) {
            assert(srv.send(0, {static_cast<uint8_t>(i)}));
            if (i == 2 || i == 4) srv.out.clear();
            both(static_cast<uint32_t>(i));
        }
        cl.send({9});
        both(5), collect();
        assert(log == "+1-2+3");
        both(3000), both(3001), collect();
        assert(log == "+1-2+3-4");
        assert(srv.send(0, {5}));  // reported within 200 ms though the client has nothing to say
        both(3100), collect();
        assert(log == "+1-2+3-4");
        both(3300), both(3301), collect();
        assert(log == "+1-2+3-4+5");
        int sent = 0;
        while (srv.send(0, {1})) ++sent;
        assert(sent == 30 && srv.links()[0].next_seq() == -1);
    }

    // Reliable events: 60 through a link that loses every third packet, reported three packets late
    EventQueue q2;
    EventOrder order;
    std::vector<uint32_t> got;
    std::deque<std::pair<int, bool>> reports;
    for (uint32_t i = 0; i < 60; ++i) q2.push({kAck, {i}, {}, {}});
    for (int seq = 1; seq < 400 && !q2.idle(); ++seq) {
        Events e;
        if (q2.take(seq & 63, 14 + 39 * 2, e)) {  // two events a block
            assert(e.list.size() <= 2);
            if (seq % 3) {
                auto now = order.receive(e);
                for (const GameEvent& x : now) got.push_back(x.n[0]);
                assert(order.receive(e).empty());  // a repeat
            }
        }
        reports.push_back({seq & 63, seq % 3 != 0});
        if (reports.size() > 3) q2.report(reports.front().first, reports.front().second), reports.pop_front();
    }
    assert(got.size() == 60 && q2.idle());
    for (uint32_t i = 0; i < 60; ++i) assert(got[i] == i);
}

int main() {
    {  // workers: every index once, whatever the count, and again with the same threads
        Workers w;
        for (const size_t n : {0u, 1u, 3u, 1000u, 7u}) {
            std::vector<std::atomic<int>> seen(n);
            w.run(n, [&](size_t i) { ++seen[i]; });
            for (const auto& k : seen) assert(k == 1);
        }
    }
    {  // touch: two fingers at once, a short tap, the stick's ends and its rest
        touch::Pad p;
        p.size(1600, 800), p.buttons = {{"fire", "FIRE", -0.25f, -0.25f, 0.1f}};  // at 1400, 600
        p.down(7, 300, 500), p.move(7, 300 + 800 * p.stick_r, 490);
        assert(p.stick()[0] == 1 && p.stick()[1] == 0 && p.look()[0] == 0);
        p.down(9, 1390, 610), p.move(9, 1390, 650);
        assert(p.held("fire") && p.look()[1] == 0.05f && p.stick()[0] == 1);
        p.up(9);
        assert(p.held("fire"));
        p.next_frame();
        assert(!p.held("fire") && p.look()[1] == 0);
        p.up(7);
        assert(p.stick()[0] == 0);
        p.down(3, 1000, 300), p.move(3, 1080, 300);  // off everything: looks
        assert(!p.held("fire") && p.look()[0] == 0.1f && p.stick()[0] == 0);
        // moving them: a button and the stick at once, nothing held but the fixed one, kept and read back
        p.release(), p.editing = true, p.buttons.push_back({"done", "DONE", 0.5f, 0.1f, 0.05f, true});  // at 400, 80
        p.down(1, 1400, 600), p.move(1, 1000, 200), p.down(2, 280, 520), p.move(2, 360, 440), p.down(3, 400, 80), p.move(3, 500, 90);
        assert(!p.held("fire") && p.held("done") && p.stick()[0] == 0 && p.look()[0] == 0 && p.moved.size() == 2 && p.moved.count("stick"));
        p.release(), p.editing = false;
        touch::Pad q;
        q.size(1600, 800), q.buttons = p.buttons, q.layout(p.layout() + "broken\n1 x y\n");
        assert(q.moved == p.moved);
        q.down(1, 1000, 200);
        assert(q.held("fire"));
        q.release(), q.down(1, 1400, 600);
        assert(!q.held("fire"));
        q.release(), q.size(1000, 800), q.moved["fire"] = {-9, 9}, q.down(1, 0, 800);  // off this screen: at its edge
        assert(q.held("fire"));
    }

    {  // PlayerInput: keys and the touch screen together; what acts once per press, and the CROUCH that stays
        PlayerInput p;
        touch::Pad pad;
        pad.size(1600, 800), pad.buttons = {{"crouch", "", 0.5f, 0.5f, 0.1f}, {"c_pifire", "", 1.5f, 0.5f, 0.1f}};  // at 400 and 1200, 400
        const std::string foot = "defaultplayerinputcontrolmap";
        p.controls.maps[foot] = {{"c_piuse", {{"e", ""}}}, {"c_pithrottle", {{"w", "s"}}}, {"c_piaction", {{"space", ""}}}, {"c_pimenuselect3", {{"3", ""}}}, {"c_pimap", {{"m", ""}}}};
        p.controls.maps["defaultgamecontrolmap"] = {{"c_giingamemenu", {{"return", ""}}}, {"c_gishowscoreboard", {{"tab", ""}}}};
        std::set<std::string> keys;
        PlayerInput::Keys own;
        const float still[2] = {};
        const auto frame = [&] {
            const GameInput in = p.read(foot, [&](const std::string& k) { return keys.count(k) != 0; }, pad, still, 0.02f, false, false, own);
            pad.next_frame();
            return in;
        };
        keys = {"e", "w", "3", "m", "return", "tab"};
        GameInput in = frame();
        assert(in.use && in.forward == 1 && in.throttle == 1 && in.select == 2 && in.seat == 2 && own.map && own.menu && own.scores && !in.fire && !in.crouch);
        in = frame();  // still held
        assert(!in.use && in.forward == 1 && in.select == -1 && !own.map && !own.menu && own.scores);
        keys = {"s"};
        pad.down(1, 400, 400), pad.up(1), pad.down(2, 1200, 400);
        in = frame();
        assert(in.forward == -1 && in.crouch && in.fire && !own.scores);
        in = frame();
        assert(in.crouch && in.fire);  // the finger left CROUCH, which stays
        keys = {"space"}, pad.release();
        assert(frame().jump && !frame().crouch);  // a jump ends it
    }

    {  // terrain_patch: covers the patch once, its edges whole, whatever the step
        Heightmap hm;
        hm.n = 17, hm.y_scale = 1, hm.h.assign(17 * 17, 256);
        hm.h[8 * 17 + 8] = 512, hm.h[9 * 17 + 9] = 768;  // 1 and 2 m bumps, on a kept sample and off them
        for (int step : {2, 4}) {
            const auto [idx, off] = terrain_patch(hm, 0, 0, 16, step);
            int area = 0, edge = 0;
            for (size_t k = 0; k < idx.size(); k += 3) {
                int r[3], c[3];
                for (size_t q = 0; q < 3; ++q) r[q] = static_cast<int>(idx[k + q]) / 17, c[q] = static_cast<int>(idx[k + q]) % 17;
                const int a = (r[1] - r[0]) * (c[2] - c[0]) - (c[1] - c[0]) * (r[2] - r[0]);
                assert(a > 0), area += a;
                for (size_t q = 0; q < 3; ++q) edge += r[q] == 0 && r[(q + 1) % 3] == 0 && std::abs(c[q] - c[(q + 1) % 3]) == 1;
            }
            assert(area == 2 * 16 * 16 && edge == 16 && off > 1 && off <= 2);
        }
    }

    {  // what is drawn: a ball ahead, beside, behind, and one that reaches in from the side
        const Mat4 vp = perspective(1.0f, 1.5f, 0.1f, 1000) * view(10, 0, 10, 0, 0, 0);  // looks along +z
        const float ahead[3] = {10, 0, 60}, behind[3] = {10, 0, -40}, beside[3] = {110, 0, 20}, far_off[3] = {10, 0, 1200};
        assert(ball_in_view(vp, ahead, 0) && !ball_in_view(vp, behind, 5) && ball_in_view(vp, behind, 51));
        assert(!ball_in_view(vp, beside, 10) && ball_in_view(vp, beside, 95) && !ball_in_view(vp, far_off, 5));
    }
    assert(menu_texture("Load/Eastern2.tga") == "menu/texture/load/eastern2" && menu_texture("\"Ingame/x.tga\"") == "menu/texture/ingame/x");
    assert(menu_texture("../Bf1942/Levels/Wake/Menu/thumbnail.tga") == "bf1942/levels/wake/menu/thumbnail" && menu_texture("../../bf1942/levels/a/b.tga") == "bf1942/levels/a/b");
    test_replica();
    // Same streams as tools/test_rfa.py.
    auto a = lzo({20, 'a', 'b', 'c', 0x11, 0, 0}, 3);
    assert(std::string(a.begin(), a.end()) == "abc");
    auto b = lzo({21, 'a', 'b', 'c', 'd', (7 << 5) | (3 << 2), 0, 0x11, 0, 0}, 12);
    assert(std::string(b.begin(), b.end()) == "abcdabcdabcd");
    assert(throws([] { lzo({20, 'a', 'b', 'c', 0x11, 0, 0}, 4); }));
    assert(throws([] { lzo({20, 'a', 'b'}, 3); }));                   // truncated input
    assert(throws([] { lzo({18, 'a', 0x40 | (7 << 5), 9, 0x11, 0, 0}, 9); }));  // match before start

    // DXT1: c0 = white, c1 = black, indices 0,1,2,3 in the first row.
    uint8_t block[8] = {0xff, 0xff, 0x00, 0x00, 0xe4, 0, 0, 0};
    uint8_t px[16][4];
    dxt1_block(block, px);
    assert(px[0][0] == 255 && px[1][0] == 0 && px[2][0] == 170 && px[3][0] == 85 && px[4][0] == 255);

    auto t = parse_terrain_con(
        "rem x\nGeometryTemplate.worldSize 2048\ngeometrytemplate.yScale 0.6`\n"
        "GeometryTemplate.file bf1942\\levels\\X\\Heightmap\nGeometryTemplate.waterLevel 95\n");
    assert(t.world_size == 2048 && t.y_scale > 0.59f && t.y_scale < 0.61f && t.water_level == 95);
    assert(Vfs::key(t.heightmap) == "bf1942/levels/x/heightmap");
    assert(throws([] { parse_terrain_con("GeometryTemplate.yScale 1\n"); }));

    std::vector<uint8_t> raw(2 * 2 * 2, 0);
    raw[6] = 0x00, raw[7] = 0x01;  // row 1, col 1 = 256
    Heightmap h = load_heightmap(raw, 0.6f);
    assert(h.n == 2 && h.height(1, 1) > 0.59f && h.height(1, 1) < 0.61f && h.height(0, 1) == 0);
    assert(throws([] { load_heightmap(std::vector<uint8_t>(6), 1); }));

    // CON interpreter: same cases as tools/test_con.py.
    auto bytes = [](const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); };
    {  // the load order numbers the object templates; the first of a name stays
        Vfs v;
        v.add("bf1942/levels/lvl/init.con", bytes("ObjectTemplate.create Bundle Sky\n"));
        v.add("objects/b/objects.con", bytes("ObjectTemplate.create Bundle B\n"));
        v.add("objects/a/z.con", bytes("ObjectTemplate.create Bundle Z\nObjectTemplate.a 1\n"));
        v.add("objects/a/zz/geometries.con", bytes("ObjectTemplate.create Lod z\nObjectTemplate.a 2\n"));
        v.add("bf1942/levels/lvl/conquest.con", bytes("ObjectTemplate.create ControlPoint C\n"));
        Con c(v);
        c.load_level("Lvl");
        auto& t = c.templates["objecttemplate"];
        assert(t["sky"].id == 1 && t["z"].id == 2 && t["b"].id == 3 && t["c"].id == 4);
        assert(t["z"].type == "Bundle" && t["z"].props.size() == 1 && t["z"].props[0].second[0] == "1");
    }
    {
        Vfs v;
        v.add("lvl/sub/a.con", bytes("if v_arg1 == host\nObject.create A\nelse\nObject.create B\nendIf\n"));
        v.add("lvl/conquest/cp.con", bytes("Object.create Level"));
        v.add("x/y/cp.con", bytes("Object.create Script"));
        v.add("common/z.inc", bytes("Object.create Root"));
        Con c(v);
        Con::Scope sc;
        c.execute("ObjectTemplate.create Bundle Jeep\nObjectTemplate.addTemplate Wheel\nObjectTemplate.active jeep\n"
                  "ObjectTemplate.setPosition 1/2/3\nrem x\nremObject.create Z\nbeginrem\nObject.create Z\nendrem\n"
                  "run sub/a host\nrun sub/a.con client\nif a == b\nif c == c\nObject.create X\nendIf\nendIf\n",
                  sc, "lvl");
        auto& jeep = c.templates["objecttemplate"]["jeep"];
        assert(jeep.type == "Bundle" && jeep.props.size() == 2 && jeep.props[1].first == "setposition");
        assert(c.instances.size() == 2 && c.instances[0].name == "A" && c.instances[1].name == "B");
        c.level_dir = "lvl";
        c.run("x/y/gametypes.con");
        Con::Scope s2;
        c.execute("run conquest/cp\nrun ../y/cp\ninclude common/z.inc\n", s2, "x/y");
        assert(c.instances.size() == 5 && c.instances[2].name == "Level" && c.instances[3].name == "Script" &&
               c.instances[4].name == "Root");
        assert(c.missing["x/y/gametypes.con"] == 1);
        Con::Scope s3{{"v_arg1", "Tiger"}};
        c.execute("var v_name\necho v_arg1 -> v_name\nObject.create v_name\nTextureManager.alternativePath t/p\n", s3);
        assert(c.instances.back().name == "Tiger" && c.settings["texturemanager"][0].second[0] == "t/p");
        c.execute("renderer.fogStart 10\nGame.setViewDistance 300\nrenderer.fogEnd 200\n", s3);  // the view distance keeps its place among the fog's
        assert(c.settings["renderer"].size() == 3 && c.settings["renderer"][1].first == "setviewdistance" && c.settings["game"].size() == 1);
    }

    std::vector<uint8_t> small_mesh;
    // SM: minimal v10 file with one collision block, one LOD, one 3-vertex triangle list.
    {
        std::vector<uint8_t> d;
        auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) d.push_back(static_cast<uint8_t>(v >> (8 * i))); };
        auto f32 = [&](float f) { uint32_t v; std::memcpy(&v, &f, 4); u32(v); };
        u32(10), u32(0);
        for (int i = 0; i < 6; ++i) f32(0);
        d.push_back(0);                         // v10 byte
        // One collision block: 3 vertices (16 bytes each), 1 face, then a 4-byte "tree" the parser ignores.
        u32(1), u32(12 + 48 + 4 + 8 + 4), u32(0xEB97C2FA), u32(5), u32(3);
        for (int v = 0; v < 3; ++v) f32(static_cast<float>(v)), f32(0), f32(0), u32(50);
        u32(1), d.insert(d.end(), {0, 0, 1, 0, 2, 0, 50, 0}), u32(0);
        u32(1), u32(1), u32(4), d.insert(d.end(), {'M', 'a', 't', '0'});
        u32(0), u32(0), u32(0), u32(4), u32(0x411), u32(32), u32(3), u32(3), u32(0);
        for (int v = 0; v < 3; ++v)
            for (int k = 0; k < 8; ++k) f32(k == 0 ? static_cast<float>(v) : 0.0f);
        d.insert(d.end(), {0, 0, 1, 0, 2, 0});
        small_mesh = d;
        SmMesh m = sm_parse(d);
        assert(m.lods.size() == 1 && m.lods[0][0].name == "Mat0" && m.lods[0][0].vertex_count() == 3);
        assert(m.collision.size() == 1 && m.collision[0].faces.size() == 3 && m.collision[0].material[0] == 50);
        assert(m.collision[0].vertices[6] == 2.0f);
        uint8_t bad[] = {0xfa, 0xc2, 0x97, 0xeb, 5, 0, 0, 0, 1, 0, 0, 0};
        assert(throws([&] { collision_parse(bad, sizeof bad); }));  // vertex data missing
        assert(m.lods[0][0].vertices[16] == 2.0f && sm_triangles(m.lods[0][0]).size() == 3);
        d[d.size() - 2] = 7;  // index out of range
        assert(throws([&] { sm_parse(d); }));
        SmMaterial strip;
        strip.prim = 5;
        strip.indices = {0, 1, 2, 3, 3, 4};
        auto tris = sm_triangles(strip);
        assert((tris == std::vector<uint32_t>{0, 1, 2, 2, 1, 3}));
        auto rs = rs_parse("subshader \"Mat0\" \"StandardMesh/Default\"\n{\n\tlighting true;\n\tdepthWrite false;\n\ttexture \"texture/x_s\";\n}\n");
        assert(rs["mat0"]["depthwrite"] == "false");
        assert(rs["mat0"]["texture"] == "texture/x_s" && rs["mat0"]["shader"] == "StandardMesh/Default");
    }

    // Rotation: yaw 90 maps +x to -z (left-handed, D3DXMatrixRotationY); vec parsing tolerates junk.
    {
        Mat4 r = rotation_ypr(90, 0, 0);
        assert(std::fabs(r.m[0]) < 1e-6f && std::fabs(r.m[2] + 1) < 1e-6f);
        float v[3];
        parse_vec3("1315.69`/2/", v);
        assert(std::fabs(v[0] - 1315.69f) < 1e-3f && v[1] == 2 && v[2] == 0);
    }

    // TM: one triangle in group 2, an unsized "collision" block before the geometry (same as tools/test_tm.py).
    {
        std::vector<uint8_t> d;
        auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) d.push_back(static_cast<uint8_t>(v >> (8 * i))); };
        auto f32 = [&](float f) { uint32_t v; std::memcpy(&v, &f, 4); u32(v); };
        u32(3), u32(0), u32(8);
        for (int i = 0; i < 6; ++i) f32(0);
        d.resize(d.size() + 24, 0);
        u32(0), u32(1), u32(0), u32(1), u32(9);
        for (char c : std::string("texture/x")) d.push_back(static_cast<uint8_t>(c));
        u32(0), u32(0);
        d.insert(d.end(), {0xfa, 0xc2, 0x97, 0xeb, 7, 7, 7, 7, 7});
        u32(4);
        for (int v = 0; v < 4; ++v) {
            f32(static_cast<float>(v)), f32(0), f32(0), f32(0), f32(1), f32(0), u32(0x80808080);
            f32(0), f32(0), f32(0), f32(v == 3 ? 1.5f : 0.0f);
        }
        u32(3), d.insert(d.end(), {0, 0, 1, 0, 2, 0});
        TmMesh tm = tm_parse(d);
        assert(tm.groups[1].size() == 1 && tm.groups[1][0].texture == "texture/x" && tm.indices.size() == 3);
        assert(tm.vertices.size() == 40 && tm.vertices[30] == 3.0f && tm.vertices[39] == 1.5f);
        d[d.size() - 10] = 4;  // stored index count no longer matches the groups
        assert(throws([&] { tm_parse(d); }));
    }

    // Animation: same synthetic files as tools/test_anim.py.
    {
        std::vector<uint8_t> d;
        auto put = [&](const void* p, size_t n) { d.insert(d.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); };
        auto u16 = [&](uint16_t v) { put(&v, 2); };
        auto u32 = [&](uint32_t v) { put(&v, 4); };
        auto f32 = [&](float v) { put(&v, 4); };
        auto nm = [&](const std::string& s) { u16(static_cast<uint16_t>(s.size() + 1)); put(s.c_str(), s.size() + 1); };
        // Skeleton: Root at origin, Tip 1 m along x.
        u32(1), u32(2), nm("Root"), u16(0xffff);
        for (float f : {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f}) f32(f);
        nm("Tip   "), u16(0);  // padded, as the sniper rifles' scope bone
        for (float f : {1.f, 0.f, 0.f, 1.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f}) f32(f);
        Skeleton ske = ske_parse(d);
        assert(ske.size() == 2 && ske[1].name == "Tip" && ske[1].parent == 0 && ske[1].local.m[12] == 1.0f);
        {  // a half-body seat: what hangs from the pelvis lies on it, the back stays
            const Mat4 up = translate(0, 1, 0);
            const Skeleton man = {{"Root", -1, up}, {"Pelvis", 0, up}, {"Thigh", 1, up}, {"Foot", 2, up}, {"Spine", 0, up}, {"Head", 4, up}};
            auto w = pose(man, {}, 0);
            fold_tree(man, "Pelvis", w);
            assert(w[1].m[13] == 2 && w[2].m[13] == 2 && w[3].m[13] == 2 && w[4].m[13] == 2 && w[5].m[13] == 3);
        }
        // Skin: one vertex at (1, 0.5, 0) on Tip with offset (0, 0.5, 0).
        d.clear();
        u32(1), u32(1), f32(1), f32(0.5f), f32(0), d.push_back(1), u16(0), f32(1), f32(0), f32(0.5f), f32(0), u16(1), nm("Tip");
        Skin skin = skn_parse(d);
        assert(skin.bones.size() == 1 && skin.bones[0] == "Tip");
        // Weights as the original keeps them: under 0.01 dropped, heaviest first, more than two cut to two.
        auto infs = [](std::initializer_list<float> w) {
            std::vector<SkinInfluence> v;
            uint16_t b = 0;
            for (float x : w) v.push_back({b++, x, {0, 0, 0}});
            return v;
        };
        std::vector<SkinInfluence> w3 = infs({0.2f, 0.5f, 0.3f, 0.005f});
        skin_weights(w3);
        assert(w3.size() == 2 && w3[0].bone == 1 && w3[1].bone == 2 && std::fabs(w3[0].weight - 0.7f) < 1e-6f && w3[1].weight == 0.3f);
        std::vector<SkinInfluence> w0 = infs({0.001f, 0.002f});
        skin_weights(w0);
        assert(w0.size() == 2 && w0[0].weight == 0.5f && w0[1].weight == 0.5f);
        // Animation: Tip, 2 frames, 90 deg about z then identity, x = 2 m (prec 10).
        d.clear();
        u32(3), u16(1), nm("Tip"), u32(2), d.push_back(10), u16(17);
        auto lit = [&](int16_t a, int16_t b) { u16(3), d.push_back(2), d.push_back(0), put(&a, 2), put(&b, 2); };
        auto rep = [&](int16_t a) { u16(2), d.push_back(0x82), d.push_back(0), put(&a, 2); };
        lit(0, 0), rep(0), lit(23170, 0), lit(23170, 32767), rep(2 << 10), rep(0), rep(0);
        Animation a = baf_parse(d);
        assert(a.frames == 2 && std::fabs(a.channel(0, 4)[0] - 2.0f) < 1e-6f);
        std::vector<float> verts = {1, 0.5f, 0};
        auto map = skin_map(skin, verts, 3);
        std::vector<float> out;
        skin_apply(skin, map, bone_index(skin, ske), pose(ske, {}, 0), verts, 3, out);
        assert(std::fabs(out[0] - 1) < 1e-5f && std::fabs(out[1] - 0.5f) < 1e-5f);  // rest: unchanged
        skin_apply(skin, map, bone_index(skin, ske), pose(ske, {&a}, 0), verts, 3, out);
        assert(std::fabs(out[0] - 2.5f) < 1e-3f && std::fabs(out[1]) < 1e-3f);    // frame 0: rotated (conjugated), moved
        d.resize(d.size() - 2);
        assert(throws([&] { baf_parse(d); }));
    }

    // AnimationStateMachine: setOtherState before addAnimation, setActiveState + addTransitionWhenDone, copyState
    // propagation, and bolt-action fire -> reload chaining with weapon skeleton handoff and cycle guard.
    {
        const std::vector<std::pair<std::string, std::vector<std::string>>> calls = {
            {"createstate", {"Ub_FireNo4"}},
            {"addanimation", {"Animations/3p/No4/3PFireNo4.baf", "1.0", "c_AsmPlayOnce"}},
            {"addanimation", {"Animations/1p/No4/1PFireNo4.baf", "1.0", "c_AsmPlayOnce"}},
            {"copystate", {"K98", "No4"}},
            {"createstate", {"Ub_StandReloadNo4"}},
            {"setotherstate", {"c_AsmWeaponState", "WeaponReloadNo4"}},
            {"addanimation", {"Animations/3p/No4/3PReloadNo4.baf", "0.4", "c_AsmPlayOnce"}},
            {"addanimation", {"Animations/1p/No4/1PReloadNo4.baf", "0.4", "c_AsmPlayOnce"}},
            {"addtransitionwhendone", {"_POSE_"}},
            {"copystate", {"K98", "No4"}},
            {"createstate", {"WeaponReloadNo4"}},
            {"addanimation", {"Animations/Weapons/No4/No4Reload.baf", "0.4", "c_AsmPlayOnce"}},
            {"addtransitionwhendone", {"StopDummyState"}},
            {"setactivestate", {"WeaponReloadNo4"}},
            {"copystate2", {"No4Sniper", "No4"}},
            {"setactivestate", {"Ub_FireNo4"}},
            {"addtransitionwhendone", {"Ub_StandReloadNo4"}},
            {"setactivestate", {"Ub_FireK98"}},
            {"addtransitionwhendone", {"Ub_StandReloadK98"}},
            {"set1panimationspeed", {"Ub_FireNo4", "1.0"}},
            {"set1panimationspeed", {"Ub_StandReloadNo4", "0.6"}},
            {"createstate", {"Ub_LoopA"}},
            {"addanimation", {"a.baf", "2.0"}},
            {"addtransitionwhendone", {"Ub_LoopB"}},
            {"createstate", {"Ub_LoopB"}},
            {"addanimation", {"b.baf", "2.0"}},
            {"addtransitionwhendone", {"Ub_LoopA"}},
        };
        const auto has = [](const std::string& p) {
            return p.find("k98") != std::string::npos || p.find("no4") != std::string::npos;
        };
        const auto st = anim_states(calls, has);
        assert(st.at("ub_standreloadno4").baf == "animations/3p/no4/3preloadno4.baf");
        assert(st.at("ub_standreloadno4").baf1p == "animations/1p/no4/1preloadno4.baf");
        assert(st.at("ub_standreloadno4").weapon == "weaponreloadno4");
        assert(st.at("ub_standreloadno4").next.empty());  // _POSE_ is ignored
        assert(st.at("ub_standreloadk98").weapon == "weaponreloadk98");
        assert(st.at("weaponreloadno4").next.empty());  // StopDummyState is ignored
        assert(st.count("weaponreloadno4sniper") == 1);
        assert(st.at("ub_fireno4").next == "ub_standreloadno4");
        assert(st.at("ub_firek98").next == "ub_standreloadk98");

        const ResolvedUpper fire{"ub_fireno4", "weaponfireno4", 10.0f, 10.0f, 0.0f};
        const ResolvedUpper mid = resolve_upper(st, fire, true, -1.0f, 10.5f);
        assert(mid.upper == "ub_fireno4" && mid.weapon == "weaponfireno4" && mid.upper_hold == 10.0f);
        const ResolvedUpper bolt = resolve_upper(st, fire, true, -1.0f, 11.2f);
        assert(bolt.upper == "ub_standreloadno4" && bolt.weapon == "weaponreloadno4");
        assert(std::fabs(bolt.upper_hold - 11.0f) < 1e-5f && std::fabs(bolt.weapon_hold - 11.0f) < 1e-5f && bolt.span == 0.0f);
        // Death hold disables chaining; cyclic states stop within the hop limit.
        const ResolvedUpper dead = resolve_upper(st, fire, true, 10.0f, 12.0f);
        assert(dead.upper == "ub_fireno4");
        const ResolvedUpper cyc = resolve_upper(st, {"ub_loopa", "", 0.0f, -1.0f, 0.0f}, false, -1.0f, 10.0f);
        assert(cyc.upper == "ub_loopa" || cyc.upper == "ub_loopb");
    }

    // Regressions from the code review: malformed input must not crash.
    {
        std::string unclosed = "subshader \"a\" \"b\" {" + std::string(300000, 'x');
        assert(rs_parse(unclosed).empty());  // std::regex used to overflow the stack here
        auto rs = rs_parse("subshader \"M\" \"S\" { texture \"t/x\" ; }");
        assert(rs["m"]["texture"] == "t/x");  // trailing space before ';' (matches tools/sm.py)
        Vfs v;
        v.add("loop.con", std::vector<uint8_t>{'r', 'u', 'n', ' ', 'l', 'o', 'o', 'p', '\n'});
        Con c(v);
        c.run("loop.con");  // self-recursion stops instead of overflowing the stack
        assert(!c.unknown.empty());
        Skeleton one{{"Root", -1, Mat4::identity()}};
        Animation a1;
        a1.bones = {"Root"};
        a1.frames = 1;
        a1.channels.assign(7, std::vector<float>{0});
        a1.channels[3][0] = 1;
        auto w = pose(one, {&a1}, std::nanf(""));  // NaN frame (speed "nan" in a script) is clamped
        assert(w.size() == 1 && w[0].m[15] == 1);
        {  // the animation's bones in another order than the skeleton's, one unknown to it, one left as it is
            const Skeleton four{{"A", -1, Mat4::identity()}, {"B", -1, Mat4::identity()}, {"C", -1, Mat4::identity()}, {"D", -1, Mat4::identity()}};
            Animation mixed;
            mixed.bones = {"C", "nobody", "D", "A"}, mixed.frames = 1, mixed.channels.assign(28, {0});
            for (size_t b = 0; b < 4; ++b) mixed.channels[b * 7 + 3][0] = 1, mixed.channels[b * 7 + 4][0] = static_cast<float>(b + 1);
            const auto at = pose(four, {&mixed}, 0);
            assert(at[0].m[12] == 4 && at[1].m[12] == 0 && at[2].m[12] == 1 && at[3].m[12] == 3);
        }
        {  // backwards (negative speed): frame -0.5 of a 4-frame move is frame 3.5, between the last and the first
            Animation mv;
            mv.bones = {"Root"};
            mv.frames = 4;
            mv.channels.assign(7, std::vector<float>(4, 0));
            for (int f = 0; f < 4; ++f) mv.channels[3][static_cast<size_t>(f)] = 1, mv.channels[4][static_cast<size_t>(f)] = static_cast<float>(f);
            assert(std::fabs(pose(one, {&mv}, -0.5f)[0].m[12] - 1.5f) < 1e-4f);  // x: 3 and 0 halved
            assert(std::fabs(pose(one, {&mv}, -1.0f)[0].m[12] - 3.0f) < 1e-4f && std::fabs(pose(one, {&mv}, 2.0f)[0].m[12] - 2.0f) < 1e-4f);
        }
        {  // a turn stored with its sign flipped halfway: halfway between the two is still that turn, not none
            Animation fl;
            fl.bones = {"Root"}, fl.frames = 2;
            fl.channels.assign(7, std::vector<float>(2, 0));
            fl.channels[1] = {0.6f, -0.6f}, fl.channels[3] = {0.8f, -0.8f};
            const Mat4 a = pose(one, {&fl}, 0.0f)[0], b = pose(one, {&fl}, 0.5f)[0];
            for (int k = 0; k < 16; ++k) assert(std::fabs(a.m[k] - b.m[k]) < 1e-4f);
        }
        {  // from one state to the next: a quarter of the way, then a half of what is left
            Animation from = a1, to = a1;
            to.channels[4][0] = 8;
            PoseBlend bl;
            assert(pose(one, {&to}, {0.0f}, false, &bl)[0].m[12] == 8);  // the first pose at once
            bl.weights = {0.25f};
            assert(std::fabs(pose(one, {&from}, {0.0f}, false, &bl)[0].m[12] - 6) < 1e-5f);
            bl.weights = {0.5f};
            assert(std::fabs(pose(one, {&from}, {0.0f}, false, &bl)[0].m[12] - 3) < 1e-5f);
        }
        assert(parse_terrain_con("GeometryTemplate.worldSize 1\nGeometryTemplate.yScale 1\nGeometryTemplate.file h\nGeometryTemplate.texBaseName \"a\\Tx\"\n").tex_base == "a\\Tx");
        {  // the terrain's shadow: one patch of 4 x 2, row 0 dark in its right half, row 1 all in the sun
            const auto patches = lsb_parse({4, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0x20, 4, 0});
            assert(patches.size() == 1 && patches[0].w == 4 && patches[0].h == 2 && lsb_parse({0, 0, 0, 0})[0].w == 0);
            TerrainShadow sh;
            sh.n = 1, sh.patches = patches, sh.blocks = 2, sh.luma = {10, 20, 30, 40};
            assert(sh.at(0.8f, 0.2f, 0) == 20 && sh.at(0.2f, 0.2f, 0) == 255 && sh.at(0.8f, 0.8f, 0) == 255);
            assert(sh.at(0.8f, 0.2f, 16) == 255 && sh.at(1, 0.2f, 0) == 255 && sh.at(std::nanf(""), 0.2f, 0) == 255);
            assert(throws([] { lsb_parse({4, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 5, 0}); }) && throws([] { lsb_parse({4, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 3, 0}); }));
            assert(throws([] { lsb_parse({4, 0, 0, 0, 1, 0, 0, 0}); }));
        }
        {  // water: the shore's own opacity on dry ground, then clear to opaque and shallow to deep colour with the depth
            WaterLook w;
            w.shore_alpha = 0.8f, w.alpha_depth = 2, w.colour_depth = 4;
            assert(w.at(-1)[3] == 0.8f && w.at(-1)[0] == 1 && w.at(0)[3] == 0 && w.at(1)[3] == 0.5f && w.at(9)[3] == 1);
            assert(std::fabs(w.at(2)[0] - 0.65f) < 1e-5f && std::fabs(w.at(9)[2] - 0.3f) < 1e-5f);
            w.alpha_depth = 0;  // Berlin, Bocage: opaque at once
            assert(w.at(0)[3] == 1);
        }
        {  // R5G6B5, as the water's normal maps: straight up is green
            std::vector<uint8_t> d(130, 0);
            const uint32_t pf[6] = {0x40, 0, 16, 0xF800, 0x7E0, 0x1F}, one = 1;
            std::memcpy(d.data(), "DDS ", 4), std::memcpy(&d[12], &one, 4), std::memcpy(&d[16], &one, 4), std::memcpy(&d[80], pf, sizeof pf);
            d[128] = 0xE0, d[129] = 0x07;
            assert((dds_decode(d).rgba == std::vector<uint8_t>{0, 255, 0, 255}));
            d.pop_back();
            assert(throws([&] { dds_decode(d); }));
        }
        assert(throws([] { parse_terrain_con("GeometryTemplate.worldSize nan\nGeometryTemplate.yScale 1\nGeometryTemplate.file h\n"); }));
    }

    // TGA type 1: 2x1 image, 8-bit indices into a 2-entry BGR palette, bottom-up rows.
    {
        std::vector<uint8_t> tga = {0, 1, 1, 0, 0, 2, 0, 24, 0, 0, 0, 0, 2, 0, 1, 0, 8, 0,
                                    255, 0, 0,  0, 0, 255,  1, 0};  // palette: blue, red; pixels: red, blue
        Image img = tga_decode(tga);
        assert(img.w == 2 && img.h == 1 && img.rgba[0] == 255 && img.rgba[2] == 0 && img.rgba[6] == 255);
        tga[24] = 9;  // index outside the palette -> black, no read past the palette
        assert(tga_decode(tga).rgba[0] == 0);
        tga.pop_back();
        assert(throws([&] { tga_decode(tga); }));
        std::vector<uint8_t> pal(24 + 1024);  // an object lightmap's gray 7 takes the palette's colour 7
        std::copy_n("RIFF", 4, pal.begin());
        pal[24 + 7 * 4] = 1, pal[24 + 7 * 4 + 1] = 2, pal[24 + 7 * 4 + 2] = 3;
        Image gray{1, 1, {7, 7, 7, 255}};
        assert(!lightmap_palette(gray, {1, 2}) && gray.rgba[0] == 7);
        assert(lightmap_palette(gray, pal) && gray.rgba == (std::vector<uint8_t>{1, 2, 3, 255}));
    }

    // Physics: a 4-wheel car settles on its springs (Willys values 25 / 5), drives forward, steers right (+x).
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128);
        VehicleDef car;
        car.mass = 1000, car.drag = 1.5f, car.torque = 10, car.differential = 7;
        for (int i = 0; i < 4; ++i) {
            WheelDef w;
            w.pos[0] = i & 1 ? 0.6f : -0.6f, w.pos[1] = -0.5f, w.pos[2] = i & 2 ? 1.0f : -1.0f;
            w.radius = 0.3f, w.driven = !(i & 2), w.steer_deg = i & 2 ? 30.0f : 0.0f, w.steer_rate = 200;
            car.wheels.push_back(w);
        }
        for (int i = 0; i < 8; ++i) car.hull.insert(car.hull.end(), {i & 1 ? 0.7f : -0.7f, i & 2 ? 0.4f : -0.3f, i & 4 ? 1.4f : -1.4f});
        int v = phys.add_vehicle(car, translate(64, 2, 30));
        for (int i = 0; i < 180; ++i) phys.step(1.0f / 60);
        Mat4 t = phys.transform(v);
        assert(std::fabs(t.m[13] - (0.8f - 14.73f / (1.5f * 25 * 4))) < 0.02f && phys.speed(v) < 0.1f);  // 0.098 m into its springs
        phys.drive(v, 1, 0);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        t = phys.transform(v);
        assert(t.m[14] > 33 && std::fabs(t.m[12] - 64) < 0.5f && phys.speed(v) > 3);
        phys.drive(v, 1, 1);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        assert(phys.transform(v).m[12] > 65);
        {  // Left standing it falls asleep: not a bit moves. A push and the throttle wake it; it does not sleep on another's back
            Physics yard(hm, 128);
            const int c = yard.add_vehicle(car, translate(64, 1, 30));
            const auto wait = [&](int steps) { for (int i = 0; i < steps; ++i) yard.step(1.0f / 60); return yard.transform(c); };
            Mat4 was = wait(300);
            assert(!std::memcmp(was.m, wait(60).m, sizeof was.m) && yard.speed(c) == 0);
            const float from[3] = {60, 1, 30}, by[3] = {4, 2, 0};
            yard.push_vehicle(c, from, by);
            assert(wait(5).m[12] > was.m[12] + 0.05f);
            was = wait(300);
            assert(!std::memcmp(was.m, wait(60).m, sizeof was.m));
            yard.drive(c, 1, 0);
            assert(wait(120).m[14] > was.m[14] + 3);
            VehicleDef deck;
            deck.mass = 50000;
            for (int i = 0; i < 8; ++i) deck.hull.insert(deck.hull.end(), {i & 1 ? 5.0f : -5.0f, i & 2 ? 1.0f : 0.0f, i & 4 ? 5.0f : -5.0f});
            const int d = yard.add_vehicle(deck, translate(64, 0.1f, 90));
            yard.reset_vehicle(c, translate(64, 2, 90)), yard.drive(c, 0, 0);
            was = wait(300);
            yard.set_velocity(d, 0, 6, 0);  // the deck rises, and the car on its springs with it
            assert(wait(15).m[13] > was.m[13] + 0.2f);
        }
        // A stationary gun (fixed) stays where it was placed, in the air too, and its turret still turns with the look input.
        {
            VehicleDef gun;
            gun.fixed = true;
            gun.hull = car.hull;
            JointDef j;
            j.input[0] = JointDef::LookX, j.mn[0] = -90, j.mx[0] = 90, j.speed[0] = 60;  // yaw
            gun.joints[{"turret", 0}] = j;
            int g = phys.add_vehicle(gun, translate(80, 5, 30));
            phys.drive(g, 1, 0);
            phys.look(g, 1, 0, 0);
            for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
            Mat4 gt = phys.transform(g), turret = phys.joint(g, "turret", 0);
            assert(gt.m[12] == 80 && gt.m[13] == 5 && gt.m[14] == 30 && std::fabs(turret.m[8]) > 0.5f);  // turned about y
        }
        // A floor wound as in the files (outward faces clockwise) holds a wheel-less hull: with the files' order Jolt saw
        // its back faces and the hull went through (Battle_of_Britain's bridge deck).
        {
            CollisionMesh floor;
            floor.vertices = {10, 3, 10, 20, 3, 10, 10, 3, 20, 20, 3, 20};
            floor.faces = {0, 1, 2, 1, 3, 2};  // (b - a) x (c - a) points down: the top seen clockwise
            floor.material = {0, 0};
            phys.add_static("test floor", floor, Mat4::identity());
            VehicleDef crate;
            crate.mass = 1000, crate.hull = car.hull;
            int c = phys.add_vehicle(crate, translate(15, 5, 15));
            for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
            assert(phys.transform(c).m[13] > 3);
        }
        // A car pushed under the terrain (one-sided) comes back on top instead of falling forever.
        int under = phys.add_vehicle(car, translate(30, -5, 100));
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        assert(phys.transform(under).m[13] > 0.3f);
        // Moving parts: a steering hub (yaw input, +-30 deg at 200 deg/s, auto reset), an unlimited mouse-look turret,
        // and wheel 0 rolling.
        VehicleDef rig = car;
        JointDef hub, turret, wheel;
        hub.input[0] = JointDef::Yaw, hub.mn[0] = -30, hub.mx[0] = 30, hub.speed[0] = 200, hub.reset = true;
        turret.input[0] = JointDef::LookX, turret.speed[0] = 35;
        wheel.wheel = 0;
        JointDef mg = turret;  // a gunner's machine gun: moves with seat 1's look only
        mg.seat = 1;
        rig.joints[{"hub", 0}] = hub, rig.joints[{"turret", 0}] = turret, rig.joints[{"wheel", 0}] = wheel, rig.joints[{"mg", 0}] = mg;
        SeatDef top;  // a seat on that gun, 1 m to the side of where it turns: it swings round with it
        top.at = translate(3, 1, 0), top.above = {{{"mg", 0}, translate(2, 1, 0)}};
        rig.seats = {SeatDef{}, top};
        int r = phys.add_vehicle(rig, translate(100, 2, 30));
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        phys.drive(r, 1, 1);
        phys.look(r, 1, 0);
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        assert(std::fabs(phys.joint(r, "hub", 0).m[8] - 0.5f) < 0.01f);            // sin 30: clamped at the limit
        assert(std::fabs(phys.joint(r, "turret", 0).m[8] - 0.5736f) < 0.02f);     // sin 35: 1 s at 35 deg/s
        assert(phys.joint(r, "wheel", 0).m[5] < 0.999f);                           // rolled
        assert(phys.joint(r, "other", 0).m[0] == 1 && phys.joint(r, "hub", 1).m[0] == 1);  // not a joint: identity
        assert(phys.joint(r, "mg", 0).m[0] == 1);                                   // the driver's look leaves seat 1 alone
        assert(std::fabs(phys.part_rates(r).at({0, "turret"})[0] - 1 / 16.0f) < 1e-3f);  // full speed of the 16 there is room for
        assert(phys.springs(r).size() == 1 && phys.springs(r).at({"wheel", 0})[3] > 0.02f);
        phys.look(r, 0, 0), phys.look(r, -1, 0, 1);
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        assert(std::fabs(phys.joint(r, "mg", 0).m[8] + 0.5736f) < 0.02f && std::fabs(phys.joint(r, "turret", 0).m[8] - 0.5736f) < 0.02f);
        const Mat4 on = phys.seat_at(r, 1), gun = phys.joint(r, "mg", 0);
        assert(std::fabs(on.m[12] - (2 + gun.m[0])) < 1e-4f && std::fabs(on.m[14] - gun.m[2]) < 1e-4f && on.m[13] == 1 && std::fabs(on.m[8] - gun.m[8]) < 1e-4f);
        // A quick mouse turns a turret faster than setMaxSpeed, as far as its acceleration lets it (a T34's on an original server:
        // 20 deg/s, 1000 deg/s2, 263 deg/s at 13 times full input)
        {
            VehicleDef tank = car;
            turret.speed[0] = 20, turret.accel[0] = 1000;
            tank.joints[{"turret", 0}] = turret;
            const int q = phys.add_vehicle(tank, translate(140, 2, 30));
            const auto rate = [&] { return phys.part_rates(q).at({0, "turret"})[0] * 16; };
            phys.look(q, 13, 0), phys.step(1.0f / 60), phys.step(1.0f / 60);
            assert(std::fabs(rate() - 1000.0f / 30 / 20) < 0.01f);
            for (int i = 0; i < 20; ++i) phys.step(1.0f / 60);
            assert(std::fabs(rate() - 13) < 0.01f);
            phys.look(q, 0, 0);
            for (int i = 0; i < 20; ++i) phys.step(1.0f / 60);
            assert(rate() == 0);
            // A bot's heavy gun (Defgun: 90 deg/s, 50 deg/s2) stops at its target, 90 degrees on, without swinging past
            turret.speed[0] = 90, turret.accel[0] = 50;
            tank.joints[{"turret", 0}] = turret;
            const int d = phys.add_vehicle(tank, translate(160, 2, 30));
            float at = 0, far = 0;
            for (int i = 0; i < 600; ++i) {
                if (i % 6 == 0) at = phys.part_angles(d).count({0, "turret"}) ? phys.part_angles(d).at({0, "turret"})[0] : 0;
                phys.aim(d, 90 - at, 0, 0), phys.step(1.0f / 60);
                far = std::max(far, phys.part_angles(d).at({0, "turret"})[0]);
            }
            assert(std::fabs(at - 90) < 0.5f && far < 91);
        }
        phys.drive(r, 0, 0);
        for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
        assert(std::fabs(phys.joint(r, "hub", 0).m[8]) < 0.01f);                  // automatic reset
        // Tracked: zero-strength rollers carry nothing; full steer with no throttle turns on the spot.
        VehicleDef tank = car;
        tank.tracked = true, tank.turn_rate = 32, tank.mass = 20000;
        for (auto& w : tank.wheels) w.steer_deg = 0;
        WheelDef dummy = tank.wheels[0];
        dummy.strength = dummy.damping = 0, dummy.pos[2] = 0;
        tank.wheels.push_back(dummy);
        int k = phys.add_vehicle(tank, translate(30, 2, 90));
        for (int i = 0; i < 180; ++i) phys.step(1.0f / 60);
        assert(std::fabs(phys.transform(k).m[13] - 0.702f) < 0.02f);
        phys.drive(k, 0, 1);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        t = phys.transform(k);
        float heading = std::atan2(t.m[8], t.m[10]) * 57.29578f;  // +z forward, positive = turned right
        // Nearing 0.6 x 32 deg/s by 1.3/s: 19.2 x (2 - (1 - e^-2.6) / 1.3) = 25 degrees in 2 s
        assert(heading > 21 && heading < 28 && std::fabs(t.m[12] - 30) < 0.5f && std::fabs(t.m[14] - 90) < 0.5f);
        assert(phys.track_run(k, -1) > 0.2f && std::fabs(phys.track_run(k, -1) + phys.track_run(k, 1)) < 0.1f);  // left on, right back
        float spin[3];
        phys.drive(k, 0, 0);
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        phys.spin(k, spin);
        assert(std::fabs(spin[1]) < 0.02f);  // let go, it stops within a second
    }

    // Engine alone (a point mass) against the Berlin recording: a T34 reaches 5 and 10 m/s in 1.7 and 3.2 s, a T34-85 in 1.3
    // and 2.5 s; they end near the top gear's ratio, 3.5 x differential / 0.94 m/s. On 15 degrees a T34 holds a middle gear.
    {
        VehicleDef t34;
        t34.torque = 3.5f, t34.differential = 3.5f, t34.gears = 5, t34.gear_up = 0.95f, t34.gear_down = 0.45f, t34.throttle_rate = 10, t34.tracked = true;
        VehicleDef t85 = t34;
        t85.torque = t85.differential = 4;
        assert(std::fabs(engine_ratio(t34, 1) - 3.5f) < 1e-4f && std::fabs(engine_ratio(t34, 5) - 13.032f) < 1e-2f);
        struct Run { float t5 = -1, t10 = -1, v = 0; int gear = 1; };
        auto run = [&](const VehicleDef& d, float slope_deg) {
            EngineState e;
            Run r;
            const float g = 14.73f * std::sin(slope_deg * 3.14159265f / 180);
            for (int i = 0; i < 1200; ++i) {
                r.v += (engine_pull(e, d, 1, r.v, 1.0f / 60) - g) / 60;
                if (r.t5 < 0 && r.v >= 5) r.t5 = static_cast<float>(i) / 60;
                if (r.t10 < 0 && r.v >= 10) r.t10 = static_cast<float>(i) / 60;
            }
            return r.gear = e.gear, r;
        };
        const Run a = run(t34, 0), b = run(t85, 0), c = run(t34, 15);
        std::printf("engine: T34 %.2f %.2f s, %.1f m/s; T34-85 %.2f %.2f s, %.1f m/s; 15 deg %.1f m/s in gear %d\n", a.t5, a.t10, a.v, b.t5, b.t10, b.v, c.v, c.gear);
        assert(std::fabs(a.t5 - 1.7f) < 0.3f && std::fabs(a.t10 - 3.2f) < 0.4f && a.gear == 5 && std::fabs(a.v - 12.9f) < 0.5f);
        assert(std::fabs(b.t5 - 1.3f) < 0.2f && std::fabs(b.t10 - 2.5f) < 0.3f && b.gear == 5 && std::fabs(b.v - 14.7f) < 0.5f);
        assert(c.v > 3 && c.v < 9 && c.gear < 5);
        EngineState idle;
        // Full steer: the inner track runs backwards. Recorded from 11.4 m/s: 9.9 after 26 ticks, 6.6 after 36, 5.2 after 48.
        EngineState turning{0.92f, 1, 5, 0};
        float speed = 11.4f, at[3] = {};
        for (int i = 1; i <= 96; ++i) {
            speed += engine_pull(turning, t34, 1, speed, 1.0f / 60, 1) / 60;
            if (i == 52) at[0] = speed;
            if (i == 72) at[1] = speed;
        }
        at[2] = speed;
        std::printf("engine: full steer %.1f %.1f %.1f m/s, gear %d\n", at[0], at[1], at[2], turning.gear);
        assert(std::fabs(at[0] - 9.9f) < 1 && std::fabs(at[1] - 6.6f) < 1.7f && at[2] < 7.5f && turning.gear <= 3);
        assert(engine_pull(idle, VehicleDef{}, 1, 0, 1.0f / 60) == 0);  // no engine (torque 0): no pull
    }

    // Gears: a Sherman (25 t, torque 4 x 4, drag 2, 5 gears 0.95 / 0.45) climbs a 20-degree slope at ~3 m/s; in top
    // gear alone (0.8 m/s^2 against 5 m/s^2 of gravity along it) it rolled back.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.resize(32 * 32);
        for (int r = 0; r < 32; ++r)
            for (int c = 0; c < 32; ++c) hm.h[static_cast<size_t>(r * 32 + c)] = static_cast<uint16_t>(static_cast<float>(r) * 4 * 0.364f * 256);
        Physics phys(hm, 128);
        VehicleDef tank;
        tank.mass = 25000, tank.drag = 2, tank.torque = 4, tank.differential = 4, tank.tracked = true;
        tank.gears = 5, tank.gear_up = 0.95f, tank.gear_down = 0.45f, tank.throttle_rate = 10;
        for (int i = 0; i < 6; ++i) {
            WheelDef w;
            w.pos[0] = i & 1 ? 1.2f : -1.2f, w.pos[1] = -0.8f, w.pos[2] = static_cast<float>(i / 2) * 2 - 2;
            w.radius = 0.4f, w.driven = true;
            tank.wheels.push_back(w);
        }
        for (int i = 0; i < 8; ++i) tank.hull.insert(tank.hull.end(), {i & 1 ? 1.5f : -1.5f, i & 2 ? 1.0f : -0.5f, i & 4 ? 3.0f : -3.0f});
        int v = phys.add_vehicle(tank, translate(64, 40 * 0.364f + 2, 40));
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        float z0 = phys.transform(v).m[14];
        phys.drive(v, 1, 0);
        for (int i = 0; i < 300; ++i) phys.step(1.0f / 60);
        assert(phys.transform(v).m[14] > z0 + 10);  // ~3 m/s up 20 degrees with the calibrated tank power
    }
    // Aircraft (a Spitfire's figures): main wings carry it, controls move the nose the documented way, and the take-off run
    // takes about as long as on an original server (30 m/s after 10-11 s).
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        VehicleDef plane;
        plane.mass = 2500, plane.drag = 0.07f, plane.plane = true;
        plane.box[0] = 11, plane.box[1] = 3, plane.box[2] = 9;
        PropDef prop;
        prop.pos[2] = 3, prop.torque = 15, prop.differential = 5, prop.rate = 0.1f, prop.fade = 70;
        plane.props.push_back(prop);
        for (int i = 0; i < 8; ++i) plane.hull.insert(plane.hull.end(), {i & 1 ? 5.0f : -5.0f, i & 2 ? 0.6f : -0.6f, i & 4 ? 4.0f : -5.0f});
        auto wing = [&](float x, float y, float z, float nx, float lift, float flap, float reg, int input, float sign) {
            WingDef w;
            w.pos[0] = x, w.pos[1] = y, w.pos[2] = z, w.normal[0] = nx, w.normal[1] = nx != 0 ? 0.0f : 1.0f;
            w.lift = lift, w.flap = flap, w.regulate = reg, w.input = input, w.sign = sign;
            w.hi = w.range = reg > 0 ? 2.0f : 20.0f, w.lo = -w.hi, w.reset = reg == 0, w.rate = reg > 0 ? 15.0f : 4.0f, w.offset = reg > 0 ? 0.5f : 0.0f;
            plane.wings.push_back(w);
        };
        wing(0, 0, 0, 0, 0, 3, 4.91f, 0, 1), wing(0, 0, 0, 0, 0, 3, 4.91f, 0, 1);    // main wings, lift at the centre
        wing(-4, 0, 0.3f, 0, 2.5f, 2, 0, 2, -1), wing(4, 0, 0.3f, 0, 2.5f, 2, 0, 2, 1);  // ailerons
        wing(-1, 0.9f, -4, 0, 0.5f, 0.5f, 0, 1, -1), wing(1, 0.9f, -4, 0, 0.5f, 0.5f, 0, 1, -1);  // elevators
        wing(0, 1.3f, -4.7f, 1, 1.5f, 1.5f, 0, 3, 1);  // rudder (vertical: normal +x)
        auto fly = [&](float yaw, float pitch, float roll) {
            Physics phys(hm, 4096);
            int v = phys.add_vehicle(plane, translate(2048, 500, 500));
            phys.set_velocity(v, 0, 0, 60);
            phys.drive(v, 0.7f, yaw, pitch, roll);
            for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
            return phys.transform(v);
        };
        Mat4 level = fly(0, 0, 0);
        assert(std::fabs(level.m[13] - 500) < 2 && std::fabs(level.m[9]) < 0.1f);  // altitude and pitch held
        assert(fly(0, -1, 0).m[9] > 0.05f);  // pitch -1: nose (z axis) up
        assert(fly(0, 0, 1).m[1] < -0.1f);   // roll +1: right wing (x axis) down
        assert(fly(1, 0, 0).m[8] > 0.05f);   // yaw +1: nose towards +x
        // A flick of the mouse, 8 times full for one tick: an elevator that keeps the excess pulls for 8 ticks, another for one
        const auto flick = [&](bool keeps) {
            for (WingDef& w : plane.wings) w.keeps = keeps && w.input == 1;
            Physics phys(hm, 4096);
            int v = phys.add_vehicle(plane, translate(2048, 500, 500));
            phys.set_velocity(v, 0, 0, 60);
            for (int i = 0; i < 30; ++i) phys.drive(v, 0.7f, 0, i < 2 ? -8.0f : 0.0f), phys.step(1.0f / 60);
            return phys.transform(v).m[9] - level.m[9];
        };
        assert(flick(false) > 0 && flick(true) > 3 * flick(false));
        plane.wings[4].keeps = plane.wings[5].keeps = false;
        for (int i = 0; i < 3; ++i) {
            WheelDef w;
            w.pos[0] = i == 2 ? 0.0f : i ? 1.5f : -1.5f, w.pos[1] = -1.4f, w.pos[2] = i == 2 ? -4.0f : 1.0f, w.radius = 0.4f, w.strength = 10;
            plane.wheels.push_back(w);
        }
        Physics phys(hm, 4096);
        int v = phys.add_vehicle(plane, translate(2048, 2, 500));
        phys.drive(v, 1, 0);
        float at30 = 0;
        for (int i = 0; i < 1200 && at30 == 0; ++i)
            if (phys.step(1.0f / 60); phys.speed(v) > 30) at30 = static_cast<float>(i) / 60;
        assert(at30 > 7 && at30 < 14);
    }
    // Boat (LCVP floats): 4 x lift 6 (x g / 9.82) hold g with 9.82 / 24 of each 2.8 m column under water, so the origin rests
    // 0.3 + 0.409 x 2.8 = 1.444 m below the surface (retail spawns LCVPs 1.44 m below waterLevel).
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 4096, 30);
        VehicleDef boat;
        boat.mass = 30000, boat.drag = 0.488f, boat.ship = true;
        boat.box[0] = 3.4f, boat.box[1] = 3, boat.box[2] = 11.06f, boat.keel = {0, 0.44f, 0};  // the LCVP's
        PropDef screw;
        screw.torque = 5, screw.differential = 2.2f, screw.fade = 120, screw.low = -0.8f, screw.ship = true;
        screw.pos[1] = -1.25f, screw.pos[2] = -3.5f;
        boat.props.push_back(screw);
        for (int i = 0; i < 8; ++i) boat.hull.insert(boat.hull.end(), {i & 1 ? 1.8f : -1.8f, i & 2 ? 3.0f : -0.2f, i & 4 ? 5.0f : -5.0f});
        for (int i = 0; i < 4; ++i) {
            FloatDef f;
            f.pos[0] = i & 1 ? 1.7f : -1.7f, f.pos[1] = 3.1f, f.pos[2] = i & 2 ? 4.5f : -4.5f, f.height = 2.8f, f.lift = 6;
            boat.floats.push_back(f);
        }
        for (float z : {4.5f, -4.5f}) {  // water rudders, as the LCVP's
            WingDef w;
            w.pos[2] = z, w.normal[0] = 1, w.normal[1] = 0, w.flap = 2, w.input = 3, w.sign = z > 0 ? -1.0f : 1.0f;
            w.range = 9, w.lo = -9, w.hi = 9, w.rate = 2;
            boat.wings.push_back(w);
        }
        int b = phys.add_vehicle(boat, translate(2048, 31, 2048));
        for (int i = 0; i < 600; ++i) phys.step(1.0f / 60);
        Mat4 t = phys.transform(b);
        assert(std::fabs(t.m[13] - 30 + 1.444f) < 0.05f && t.m[5] > 0.99f && phys.speed(b) < 0.1f);
        phys.drive(b, 1, 0);
        for (int i = 0; i < 300; ++i) phys.step(1.0f / 60);
        assert(phys.transform(b).m[14] > 2048 + 15);
        phys.drive(b, 1, 1);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        assert(phys.transform(b).m[8] > 0.05f);  // yaw +1: bow towards +x
        phys.drive(b, 1, 0);
        for (int i = 0; i < 1200; ++i) phys.step(1.0f / 60);
        assert(phys.speed(b) > 15 && phys.speed(b) < 17.5f);  // an LCVP on an original server: 16.3 m/s
        phys.drive(b, -1, 0);
        for (int i = 0; i < 1200; ++i) phys.step(1.0f / 60);
        phys.drive(b, -1, 1);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        float w[3];
        phys.spin(b, w);
        assert(w[1] < -0.1f);  // astern the rudder works the other way
    }

    // Postures: a shot at chest height passes over a prone soldier and hits a standing one.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        int ch = phys.add_character(64, 0.1f, 64);
        for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
        assert(phys.set_posture(ch, 1) && phys.set_posture(ch, 2));
        for (int i = 0; i < 10; ++i) phys.step(1.0f / 60);
        float from[3] = {64, 1.0f, 54}, at[3] = {0, 0.2f, 300};  // nearly flat, through the chest of a standing man
        phys.fire(from, at, 220, -1, 1);
        for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
        auto hits = phys.take_hits();
        assert(std::none_of(hits.begin(), hits.end(), [&](const Physics::Hit& h) { return h.character == ch; }));
        assert(phys.set_posture(ch, 0));
        for (int i = 0; i < 10; ++i) phys.step(1.0f / 60);
        phys.fire(from, at, 220, -1, 1);
        for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
        hits = phys.take_hits();
        // (the first shot, over the prone soldier, lands in the water 200 m on meanwhile)
        assert(std::count_if(hits.begin(), hits.end(), [&](const Physics::Hit& h) { return h.character == ch; }) == 1);
    }

    // Where a soldier can set foot: open ground, a step, not through a wall or between others 0.5 m apart, through a door,
    // down 1.5 m but not 3 m; and out of a fixed object that is hollow, whose hull would be solid
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -10);
        CollisionMesh m;
        const auto box = [](CollisionMesh& to, float x0, float y0, float z0, float x1, float y1, float z1) {
            const uint32_t at = static_cast<uint32_t>(to.vertices.size() / 3);
            for (int c = 0; c < 8; ++c) to.vertices.insert(to.vertices.end(), {c & 1 ? x1 : x0, c & 2 ? y1 : y0, c & 4 ? z1 : z0});
            for (uint32_t i : {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3}) to.faces.push_back(static_cast<decltype(to.faces)::value_type>(at + i));
            to.material.resize(to.faces.size() / 3);
        };
        box(m, 20, 0, 20, 24, 0.35f, 24), box(m, 20, 0, 30, 24, 1.5f, 34), box(m, 20, 0, 40, 24, 3, 44);  // a step, a block, a tower
        box(m, 40, 0, 20, 40.2f, 3, 29.5f), box(m, 40, 0, 30.5f, 40.2f, 3, 34.5f), box(m, 40, 0, 35, 40.2f, 3, 50);  // a door 1 m wide, a gap of 0.5 m
        phys.add_static("test steps", m, Mat4::identity());
        phys.step(1.0f / 60);
        float to[3];
        const auto at = [&](float x, float y, float z, float dx) { const float p[3] = {x, y, z}; return phys.foothold(p, dx, 0, to); };
        assert(at(10, 0, 10, 0.5f) && std::fabs(to[0] - 10.5f) < 0.01f && std::fabs(to[1]) < 0.1f);
        assert(at(19.7f, 0, 22, 0.5f) && std::fabs(to[1] - 0.35f) < 0.1f && !at(19.7f, 0, 32, 0.5f));
        assert(at(23.9f, 1.5f, 32, 0.5f) && std::fabs(to[1]) < 0.1f && !at(23.9f, 3, 42, 0.5f));
        assert(at(39.8f, 0, 30, 0.5f) && !at(39.6f, 0, 25, 0.5f) && !at(39.6f, 0, 34.75f, 0.5f));
        VehicleDef hut;  // four walls with a door on one side
        hut.fixed = true, hut.mass = 1000;
        CollisionMesh h;
        box(h, -3, 0, -3, -2.8f, 3, 3), box(h, -3, 0, -3, 3, 3, -2.8f), box(h, -3, 0, 2.8f, 3, 3, 3), box(h, 2.8f, 0, -3, 3, 3, -0.5f), box(h, 2.8f, 0, 0.5f, 3, 3, 3);
        for (auto i : h.faces) hut.armor.insert(hut.armor.end(), h.vertices.begin() + static_cast<long>(i) * 3, h.vertices.begin() + static_cast<long>(i) * 3 + 3);
        hut.hull = h.vertices;
        phys.add_vehicle(hut, translate(80, 0, 80));
        phys.step(1.0f / 60);
        assert(at(80, 0, 80, 0.5f) && at(82.6f, 0, 80, 0.5f) && !at(82.4f, 0, 82, 0.5f));
    }

    // Soldiers who appear on one point stand beside each other, not in each other, and not behind the wall 1 m from it
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        CollisionMesh wall;
        wall.vertices = {65, 0, 54, 65, 3, 54, 65, 3, 74, 65, 0, 74}, wall.faces = {0, 1, 2, 0, 2, 3}, wall.material = {0, 0};
        phys.add_static("test wall", wall, Mat4::identity());
        const float p[3] = {64, 0.2f, 64};
        std::vector<std::array<float, 3>> at;
        for (int i = 0; i < 20; ++i) {
            float q[3];
            phys.free_place(p, false, q);
            assert(i || std::equal(p, p + 3, q));  // nobody there: the point itself
            assert(std::hypot(q[0] - p[0], q[2] - p[2]) < 2.9f && q[0] < 65 && std::fabs(q[1] - 0.2f) < 0.01f);
            for (const auto& o : at) assert(std::hypot(q[0] - o[0], q[2] - o[2]) > 0.59f);
            at.push_back({q[0], q[1], q[2]}), phys.add_character(q[0], q[1], q[2]);
        }
        VehicleDef ship;  // a hull 3 m high around the point: up on its deck, all of them
        ship.mass = 100000, ship.fixed = true;
        for (int i = 0; i < 8; ++i) ship.hull.insert(ship.hull.end(), {i & 1 ? 10.f : -10.f, i & 2 ? 3.f : 0.f, i & 4 ? 10.f : -10.f});
        phys.add_vehicle(ship, translate(30, 0, 30));
        for (int i = 0; i < 20; ++i) {
            const float in[3] = {30, 1.5f, 30};
            float q[3];
            phys.free_place(in, true, q);
            assert(q[1] > 2.95f && q[1] < 3.3f && (!i || std::hypot(q[0] - 30, q[2] - 30) > 0.6f));
            phys.add_character(q[0], q[1], q[2]);
        }
        VehicleDef tower;  // no deck near enough: up on top, and not in each other
        tower.mass = 100000, tower.fixed = true;
        for (int i = 0; i < 8; ++i) tower.hull.insert(tower.hull.end(), {i & 1 ? 7.f : -7.f, i & 2 ? 9.f : 0.f, i & 4 ? 7.f : -7.f});
        phys.add_vehicle(tower, translate(96, 0, 96));
        const float beside[3] = {103.5f, 8.5f, 96};  // in the air next to it: on it, not down there
        float on[3];
        phys.free_place(beside, true, on);
        assert(on[0] < 103.1f && on[1] > 8.95f && on[1] < 9.3f);
        at.clear();
        for (int i = 0; i < 20; ++i) {
            const float in[3] = {96, 1.5f, 96};
            float q[3];
            phys.free_place(in, true, q);
            assert(q[1] > 8.95f && q[1] < 10.1f);
            for (const auto& o : at) assert(std::hypot(q[0] - o[0], q[2] - o[2]) > 0.59f);
            at.push_back({q[0], q[1], q[2]}), phys.add_character(q[0], q[1], q[2]);
        }
    }

    // A deck under way: who appears on it or jumps on it goes with it; who stands in its way does not.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 512, -1);
        VehicleDef raft;
        raft.mass = 100000;
        for (int i = 0; i < 8; ++i) raft.hull.insert(raft.hull.end(), {i & 1 ? 10.f : -10.f, i & 2 ? 3.f : 0.f, i & 4 ? 10.f : -10.f});
        const int ch = phys.add_character(20, 0, 20), other = phys.add_character(200, 0, 100);
        for (int i = 0; i < 10; ++i) phys.step(1.0f / 60);  // on the ground, which must not hold him later
        assert(phys.character_on_ground(ch));
        const int id = phys.add_vehicle(raft, translate(100, 5, 100));
        phys.set_velocity(id, 15, 0, 0);
        phys.place_character(ch, 100, 8.2f, 100, id);
        assert(phys.rides(ch, id) && !phys.rides(other, id));
        for (int i = 0; i < 90; ++i) {
            phys.set_velocity(id, 15, 0, 0);
            if (i == 30) assert(phys.character_on_ground(ch)), phys.walk(ch, 0, 0, true);
            phys.step(1.0f / 60);
            if (i == 45) assert(!phys.character_on_ground(ch));
            assert(phys.rides(ch, id));
        }
        float p[3];
        phys.character_position(ch, p);
        assert(std::fabs(p[0] - phys.transform(id).m[12]) < 0.5f && p[0] > 115);
    }

    // Parachute: falls freely, then settles near sqrt(g / k) = 7.83 m/s for k = 24 / 100; its landing is no fall.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        int ch = phys.add_character(64, 300, 64);
        float p0[3], p1[3];
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        phys.open_parachute(ch, 0.24f);
        assert(phys.parachute_open(ch));
        for (int i = 0; i < 600; ++i) phys.step(1.0f / 60);
        phys.character_position(ch, p0);
        phys.step(1.0f / 60);
        phys.character_position(ch, p1);
        assert(std::fabs((p0[1] - p1[1]) * 60 - 7.7f) < 0.3f);  // 7.6 measured: the explicit drag step
        for (int i = 0; i < 60 * 40 && !phys.character_on_ground(ch); ++i) phys.step(1.0f / 60);
        phys.step(1.0f / 60);
        assert(phys.character_on_ground(ch) && !phys.parachute_open(ch) && phys.take_landing(ch) == 0);
    }

    // A fall: how fast, how square and from how high he lands; pushed under a parachute he drifts that way and sinks slower.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        const int ch = phys.add_character(64, 8, 64);
        float cos = 0, drop = 0, speed = 0;
        for (int i = 0; i < 180 && speed == 0; ++i) phys.step(1.0f / 60), speed = phys.take_landing(ch, &cos, &drop);
        assert(std::fabs(speed - std::sqrt(2 * 14.73f * 8)) < 0.5f && cos > 0.99f && std::fabs(drop - 8) < 0.2f);
        phys.place_character(ch, 20, 300, 64);
        phys.open_parachute(ch, 0.24f);
        float p0[3], p1[3];
        for (int i = 0; i < 361; ++i) {
            if (i == 360) phys.character_position(ch, p0);
            phys.steer(ch, 30, 0, false, 1.0f / 60), phys.step(1.0f / 60);
        }
        phys.character_position(ch, p1);
        assert(std::fabs((p1[0] - p0[0]) * 60 - 10.6f) < 0.5f && std::fabs((p0[1] - p1[1]) * 60 - 5.2f) < 0.4f);
        // pushed on he comes down at 11.8 m/s from 300 m, unhurt; the next fall counts again
        for (int i = 0; i < 60 * 80 && !phys.character_on_ground(ch); ++i) phys.steer(ch, 0, i / 60 % 2 ? 30.0f : -30.0f, false, 1.0f / 60), phys.step(1.0f / 60);
        phys.step(1.0f / 60);
        assert(phys.character_on_ground(ch) && phys.take_landing(ch) == 0);
        phys.place_character(ch, 64, 8, 64);
        for (int i = 0; i < 180; ++i) phys.step(1.0f / 60);
        assert(phys.take_landing(ch) > 10 && phys.take_landing(ch) == 0);
        // GameServer::handleCollisionLandOrWater: nothing under 8 m/s, then with the square of what is over it and of the height
        assert(fall_share(7.9f, 1, 20) == 0 && std::fabs(fall_share(10, 1, 1.5f) - 4) < 1e-3f && std::fabs(fall_share(10, 0.5f, 1.5f) - 0.5f) < 1e-3f);
        assert(std::fabs(fall_share(18, 0.5f, 6) - 100 * 25) < 0.1f && std::fabs(fall_share(38, 0.5f, 0) - 900) < 0.1f);
    }

    // A machine gun's heat: 0.04 a shot less a step's cooling, about 40 shots of the 55 there is time for, then 2 s of rest; and a pause between bursts saves it.
    {
        WeaponDef mg;
        mg.heat = 0.04f, mg.cool = 0.4f, mg.heat_delay = 2, mg.interval = 0.1f;
        Ammo a = Ammo::full(mg);
        int shots = 0;
        float t = 0, last = 0;
        for (; t < 5.5f; t += 1 / 60.0f) {
            a.tick(t, mg, 1 / 60.0f);
            if (t >= last && a.take(t, mg)) ++shots, last = t + mg.interval;
        }
        assert(shots >= 36 && shots <= 43 && a.heat > 0.9f);
        Ammo b = Ammo::full(mg);
        assert(b.take(0, mg)), b.tick(0.05f, mg, 0.05f), assert(b.heat > 0.039f);
        b.tick(0.2f, mg, 0.1f), assert(b.heat == 0);
    }

    // Soldier: lands on the ground, walks 5 m in 1 s, jumps, and swims with the head above water.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        int ch = phys.add_character(64, 2, 64);
        float p[3];
        for (int i = 0; i < 90; ++i) phys.step(1.0f / 60);
        phys.character_position(ch, p);
        assert(std::fabs(p[1]) < 0.05f && phys.character_on_ground(ch));
        phys.walk(ch, 0, 5, false);
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        phys.character_position(ch, p);
        assert(std::fabs(p[2] - 69) < 0.3f && std::fabs(p[0] - 64) < 0.05f);
        phys.walk(ch, 0, 0, true);
        float top = 0;
        for (int i = 0; i < 22; ++i) phys.step(1.0f / 60), phys.character_position(ch, p), top = std::max(top, p[1]);
        assert(std::fabs(top - 0.93f) < 0.04f && !phys.character_on_ground(ch));  // the original's jump, as recorded
        // Sound counts: the 2 m drop at the start and the jump's touch-down are landings, the jump is one jump.
        unsigned jumps, landings;
        phys.character_steps(ch, jumps, landings);
        assert(jumps == 1 && landings == 1);
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        phys.character_steps(ch, jumps, landings);
        assert(phys.character_on_ground(ch) && jumps == 1 && landings == 2);
        // A person's: 6 m/s within 0.12 s, three quarters of it in a jump, which the keys hardly turn in the air
        phys.walk(ch, 0, 0, false), phys.step(1.0f / 60);
        float v[3];
        for (int i = 0; i < 4; ++i) phys.steer(ch, 0, 6, false, 1.0f / 60), phys.step(1.0f / 60);
        phys.character_velocity(ch, v);
        assert(v[2] > 3 && v[2] < 4);
        for (int i = 0; i < 10; ++i) phys.steer(ch, 0, 6, false, 1.0f / 60), phys.step(1.0f / 60);
        phys.steer(ch, 0, 6, true, 1.0f / 60), phys.step(1.0f / 60);
        phys.character_velocity(ch, v);
        assert(std::fabs(v[2] - 4.5f) < 0.1f && v[1] > 4);
        for (int i = 0; i < 15; ++i) phys.steer(ch, 0, -6, false, 1.0f / 60), phys.step(1.0f / 60);
        phys.character_velocity(ch, v);
        assert(v[2] > 3 && v[2] < 3.6f && !phys.character_on_ground(ch));
        {  // Ladder: a 5 m box 1 m ahead; walking into it climbs (4.3 m/s), stopping holds on, backing off climbs down
            Physics lad(hm, 128, -1);
            float lo[3] = {63.5f, 0, 66}, hi[3] = {64.5f, 5, 66.1f};
            lad.add_ladder(lo, hi);
            int cl = lad.add_character(64, 0.1f, 65.2f);
            for (int i = 0; i < 30; ++i) lad.step(1.0f / 60);
            lad.walk(cl, 0, 1, false);
            for (int i = 0; i < 35; ++i) lad.step(1.0f / 60);
            lad.character_position(cl, p);
            assert(lad.character_climbing(cl) && p[1] > 1.5f && p[1] < 3);
            float held = p[1];
            lad.walk(cl, 0, 0, false);
            for (int i = 0; i < 30; ++i) lad.step(1.0f / 60);
            lad.character_position(cl, p);
            assert(std::fabs(p[1] - held) < 0.05f && !lad.character_climbing(cl));
            lad.walk(cl, 0, -1, false);
            for (int i = 0; i < 90; ++i) lad.step(1.0f / 60);
            lad.character_position(cl, p);
            assert(p[1] < 0.1f && lad.ladders() == 1);
        }
        {  // Swimming: dropped into 5 m of water, the soldier floats with its feet about 1.4 m under the surface
            Physics wet(hm, 128, 5);
            int sw = wet.add_character(64, 6, 64);
            for (int i = 0; i < 300; ++i) wet.step(1.0f / 60);
            wet.character_position(sw, p);
            assert(wet.character_swimming(sw) && p[1] > 3.3f && p[1] < 3.9f);
            assert(!phys.character_swimming(ch));
        }
        // Hull parts: a 20 x 20 m deck 1 m high with a 10 m tower is a compound; a soldier lands on the deck, not on the
        // single convex hull's slope up to the tower top.
        VehicleDef ship;
        ship.mass = 100000;
        auto box = [&](float x0, float y0, float z0, float x1, float y1, float z1) {
            for (int i = 0; i < 8; ++i) ship.hull.insert(ship.hull.end(), {i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0});
            ship.hull_split.push_back(ship.hull.size());
        };
        box(-10, 0, -10, 10, 1, 10), box(5, 1, -1, 7, 10, 1);
        phys.add_vehicle(ship, translate(30, 0.1f, 30));
        int on_deck = phys.add_character(25, 3, 30);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        phys.character_position(on_deck, p);
        assert(std::fabs(p[1] - 1.1f) < 0.15f);
        // Shots hit a soldier's body at the right height, not the one firing, and pass a dead one.
        int target = phys.add_character(80, 0.1f, 80);
        for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
        phys.take_hits();
        float from[3] = {80, 1.2f, 60}, at[3] = {0, 0, 400}, own[3] = {80, 1.2f, 80.5f};
        phys.fire(from, at, 220, -1, 2);
        phys.fire(own, at, 220, -1, 2, -1, target);  // its own shot, from inside its capsule
        for (int i = 0; i < 20; ++i) phys.step(1.0f / 60);
        auto hits = phys.take_hits();
        int on_target = 0;
        for (auto& h : hits)
            if (h.character == target) ++on_target, assert(std::fabs(h.height - 1.2f) < 0.3f && h.vehicle < 0);
        assert(on_target == 1);
        float far_eye[3] = {80, 1.5f, 40}, chest[3] = {80, 1.2f, 80};
        assert(phys.line_of_sight(far_eye, chest, -1, target, -1));
        int wall = phys.add_character(80, 0.1f, 60);  // another soldier between them blocks the view
        for (int i = 0; i < 10; ++i) phys.step(1.0f / 60);
        assert(!phys.line_of_sight(far_eye, chest, -1, target, -1) && phys.line_of_sight(far_eye, chest, wall, target, -1));
        phys.kill_character(wall);
        phys.kill_character(target);
        phys.fire(from, at, 220, -1, 2);
        for (int i = 0; i < 20; ++i) phys.step(1.0f / 60);
        for (auto& h : phys.take_hits()) assert(h.character < 0);
        {  // killed in the air and thrown: the body flies on, lands and stays, and stops no shot nor who comes back there
            const int man = phys.add_character(80, 6, 90);
            const float push[3] = {4, 5, 0};
            phys.push_character(man, push), phys.drop_body(man);
            float body[3], v[3], top = 0;
            for (int i = 0; i < 240; ++i) phys.step(1.0f / 60), phys.character_position(man, body), top = std::max(top, body[1]);
            phys.character_velocity(man, v);
            assert(top > 6.6f && top < 7 && std::fabs(body[1]) < 0.1f && body[0] > 84 && body[0] < 90 && std::hypot(v[0], v[1], v[2]) == 0);
            const float gun[3] = {body[0] - 5, 1, 90}, go[3] = {200, 0, 0}, there[3] = {body[0], body[1], body[2]};
            float free[3];
            phys.take_hits(), phys.fire(gun, go, 220, -1, 0.2f);
            for (int i = 0; i < 20; ++i) phys.step(1.0f / 60);
            for (const auto& h : phys.take_hits()) assert(h.character != man);
            phys.free_place(there, false, free);
            assert(free[0] == there[0] && free[2] == there[2]);
            phys.place_character(man, 100, 3, 90), phys.set_character_active(man, true);
            assert(phys.take_landing(man) == 0);
            for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
            phys.character_position(man, body);
            assert(std::fabs(body[1]) < 0.1f);
            phys.kill_character(man);
        }
        Physics sea(hm, 128, 10);  // ground 10 m under the surface
        int sw = sea.add_character(64, 12, 64);
        for (int i = 0; i < 300; ++i) sea.step(1.0f / 60);
        sea.character_position(sw, p);
        assert(std::fabs(p[1] - 8.6f) < 0.3f);
    }

    // Crashes: a wheel-less box dropped 20 m hits the terrain head-on at ~24.3 m/s (sqrt(2 g h)); one dropped into water reports a
    // splash once; resting on the ground reports nothing more.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        VehicleDef box;
        box.mass = 1000;
        for (int i = 0; i < 8; ++i) box.hull.insert(box.hull.end(), {i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : 0.0f, i & 4 ? 1.5f : -1.5f});
        int v = phys.add_vehicle(box, translate(64, 20, 64));
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        assert(!phys.touching(v));  // falling
        for (int i = 0; i < 90; ++i) phys.step(1.0f / 60);
        assert(phys.touching(v));
        auto crashes = phys.take_crashes();
        assert(!crashes.empty() && crashes[0].vehicle == v && !crashes[0].water && crashes[0].material == -1);
        assert(std::fabs(crashes[0].speed - 24.3f) < 0.7f && crashes[0].cos > 0.98f);
        for (int i = 0; i < 120; ++i) phys.step(1.0f / 60);
        assert(phys.take_crashes().empty() && phys.touching(v));  // asleep by now, or still in contact
        phys.reset_vehicle(v, translate(70, 30, 64));  // back on its spawner, at rest
        assert(phys.transform(v).m[12] == 70 && phys.transform(v).m[13] == 30 && phys.speed(v) == 0);
        phys.add_vehicle(box, translate(70, 0.1f, 64));  // it falls on another: each is told once, at their speed apart
        for (int i = 0; i < 145; ++i) phys.step(1.0f / 60);
        crashes = phys.take_crashes();
        crashes.erase(std::remove_if(crashes.begin(), crashes.end(), [](const auto& c) { return c.other < 0; }), crashes.end());
        assert(crashes.size() >= 2 && crashes[0].vehicle == crashes[1].other && crashes[0].other == crashes[1].vehicle);
        assert(crashes[0].speed == crashes[1].speed && std::fabs(crashes[0].speed - 29) < 1.5f && crashes[0].cos > 0.98f);
        {  // one with wheels falls on one without: 24 m/s counts (an aircraft into a ship), 10 (a landing on its deck) does not
            VehicleDef wheeled = box;
            WheelDef w;
            w.radius = 0.3f, wheeled.wheels.push_back(w);
            for (const float high : {21.0f, 6.0f}) {
                const float x = high > 10 ? 30.0f : 40.0f;
                phys.add_vehicle(box, translate(x, 0.1f, 30));
                const int plane = phys.add_vehicle(wheeled, translate(x, high, 30));
                bool told = false;
                for (int i = 0; i < 150; ++i) {
                    phys.step(1.0f / 60);
                    for (const Physics::Crash& c : phys.take_crashes()) told |= c.vehicle == plane && c.other >= 0;
                }
                assert(told == (high > 10));
            }
        }
        phys.reset_vehicle(v, translate(90, 60, 90));  // pushed: a change of speed, whatever its mass, and it turns
        const float from[3] = {80, 60, 91}, by[3] = {6, 0, 0};
        phys.push_vehicle(v, from, by);
        float moved[3], turned[3];
        phys.velocity(v, moved), phys.spin(v, turned);
        assert(std::fabs(moved[0] - 6) < 1e-3f && std::fabs(moved[2]) < 1e-3f && turned[1] != 0);
        const int man = phys.add_character(20, 0.1f, 20);
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        const float hop[3] = {2, 4, 0};
        phys.push_character(man, hop);
        float top = 0, at[3];
        for (int i = 0; i < 90; ++i) phys.step(1.0f / 60), phys.character_position(man, at), top = std::max(top, at[1]);
        assert(top > 0.35f && at[0] > 20.5f && at[0] < 22 && at[1] < 0.1f);  // up, over and down again
        Physics sea(hm, 128, 30);
        int w = sea.add_vehicle(box, translate(64, 40, 64));
        for (int i = 0; i < 120; ++i) sea.step(1.0f / 60);
        auto splash = sea.take_crashes();
        assert(splash.size() == 1 && splash[0].vehicle == w && splash[0].water && splash[0].cos > 0.98f && splash[0].speed > 10);
    }

    // Projectiles: hit the armour face they meet (front 52, rear 50), the ground, never the vehicle that fired.
    {
        Heightmap hm;
        hm.n = 32, hm.y_scale = 1, hm.h.assign(32 * 32, 0);
        Physics phys(hm, 128, -1);
        VehicleDef box;
        box.mass = 1000, box.material = 45;
        for (int i = 0; i < 8; ++i) box.hull.insert(box.hull.end(), {i & 1 ? 1.0f : -1.0f, i & 2 ? 2.0f : 0.0f, i & 4 ? 1.5f : -1.5f});
        for (float z : {1.4f, -1.4f}) {  // a quad across each end, just inside the hull
            box.armor.insert(box.armor.end(), {-1, 0, z, 1, 0, z, 1, 2, z, -1, 0, z, 1, 2, z, -1, 2, z});
            box.armor_material.insert(box.armor_material.end(), 2, z > 0 ? 52 : 50);
        }
        int v = phys.add_vehicle(box, translate(64, 0.1f, 64));
        for (int i = 0; i < 30; ++i) phys.step(1.0f / 60);
        float front[3] = {64, 1, 84}, back[3] = {64, 1, 44}, south[3] = {0, 0, -100}, north[3] = {0, 0, 100}, down[3] = {0, -100, 0};
        phys.fire(front, south, 236, 206, 5);
        phys.fire(back, north, 236, 206, 5);
        float above[3] = {80, 5, 80};
        phys.fire(above, down, 220, -1, 5);
        float inside[3] = {64, 1, 64}, up[3] = {0, 50, -20};
        phys.fire(inside, up, 236, -1, 5, v);  // fired from the vehicle itself: passes out of it, still rising after 1 s
        for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
        auto hits = phys.take_hits();
        assert(hits.size() == 3 && phys.take_hits().empty());
        int seen = 0;
        for (auto& h : hits) {
            if (h.vehicle == v && h.armor == 52 && h.pos[2] > 65 && h.cos > 0.99f && h.normal[2] > 0.99f) seen |= 1;
            if (h.vehicle == v && h.armor == 50 && h.pos[2] < 63) seen |= 2;
            if (h.vehicle == -1 && h.material == 220 && std::fabs(h.pos[1]) < 0.2f && h.normal[1] > 0.99f) seen |= 4;
        }
        assert(seen == 7);
        std::vector<float> live;
        phys.projectiles(live);
        assert(live.size() == 6);  // the shot from inside is still flying
        {  // someone seated in it: hit through the open side and over the hull, safe behind its front plate, and from its own guns
            phys.take_hits();
            phys.set_seated({{7, v, translate(0, 0.5f, 0), true}});  // head 2.3 m up, the hull 2
            float side[3] = {74, 1.7f, 64}, west[3] = {-1000, 0, 0}, over[3] = {64, 2.2f, 74};
            const float ahead[3] = {64, 1.7f, 84}, chest[3] = {64, 1.7f, 64};
            assert(phys.shielded(v, ahead, chest) && !phys.shielded(v, side, chest));
            const auto shot = [&](const float* from, const float* go, int by) {
                phys.fire(from, go, 220, -1, 0.5f, by);
                for (int i = 0; i < 20; ++i) phys.step(1.0f / 60);
                return phys.take_hits();
            };
            auto one = shot(side, west, -1);
            assert(one.size() == 1 && one[0].character == 7 && one[0].vehicle == -1 && std::fabs(one[0].height - 1.2f) < 0.15f && one[0].pos[0] > 64.1f);
            one = shot(over, south, -1);
            assert(one.size() == 1 && one[0].character == 7 && one[0].height > 1.45f);
            one = shot(front, south, -1);
            assert(one.size() == 1 && one[0].vehicle == v && one[0].armor == 52);
            one = shot(side, west, v);
            assert(one.empty() || one[0].character == -1);
            phys.set_seated({});
        }
        {  // a tank's shell and a rocket against the original's own steps (PointPhysicsNode::updatePhysics, 30 a second)
            WeaponDef shell, rocket;
            rocket.gravity = 0.2f, rocket.root_speed = false;
            for (const WeaponDef* w : {&shell, &rocket}) {
                float at[3] = {0, 300, 0}, go[3] = {100, shot_lift(*w, w == &shell), 0}, now_at[3];
                const int id = phys.fire(at, go, 0, -1, 5, -1, -1, 0, 0, false, w->gravity);
                float y = 300, vy = w == &shell ? 2 * kGravity / 30 : 0, a = 0;
                for (int i = 1; i <= 60; ++i) {
                    for (int q = 0; q < 4; ++q) vy += a / 120, y += vy / 120;
                    a = -w->gravity * kGravity;
                    phys.step(1.0f / 30);
                    assert(phys.shot_position(id, now_at) && std::fabs(now_at[1] - y) < 0.01f);
                }
                assert(std::fabs(now_at[0] - 200) < 0.1f && (w == &shell ? y < 274 && y > 273 : y < 295 && y > 294));
                phys.explode(id), phys.step(1.0f / 60), phys.take_hits();
            }
            // The spread by the action's number: seeds 41 and 18467 of the table, the second axis half a table on
            float across, up, again, up2, sum = 0, most = 0;
            shot_spread(0, across, up), shot_spread(1024, again, up2);
            assert(across == again && up == up2);
            assert(std::fabs(up - (static_cast<float>((41ull * 630360016 % 0x7fffffff >> 7 | 1) + 1) / 8388608 - 1)) < 1e-6f);
            for (int i = 0; i < 1024; ++i) shot_spread(i, across, up), sum += across + up, most = std::max({most, std::fabs(across), std::fabs(up)});
            assert(std::fabs(sum / 2048) < 0.05f && most > 0.98f && most <= 1);
        }
        float high[3] = {20, 40, 20}, still[3] = {0, 0, 0};
        {  // flak: bursts within 10 m of a vehicle that moves, not of a standing one nor of the one that fired it
            VehicleDef plane;
            plane.hull = {-1, -1, -1, 1, -1, -1, -1, 1, -1, 1, 1, -1, -1, -1, 1, 1, -1, 1, -1, 1, 1, 1, 1, 1};
            const int car_id = phys.add_vehicle(plane, translate(high[0] + 8, high[1], high[2]));
            const auto bursts = [&](float speed, int by) {
                phys.set_motion(car_id, translate(high[0] + 8, high[1], high[2]), std::array<float, 3>{0, 0, speed}.data(), std::array<float, 3>{}.data());
                const int id = phys.fire(high, still, 228, 199, 5, by, -1, 1, 15);
                phys.fuse(id, 10, 0), phys.step(1.0f / 60);
                const bool gone = phys.take_hits().size() == 1;
                phys.explode(id, false), phys.step(1.0f / 60), phys.take_hits();
                return gone;
            };
            assert(bursts(20, -1) && !bursts(0, -1) && !bursts(20, car_id));
            phys.set_motion(car_id, translate(-500, 50, -500), still, still);
        }
        phys.fire(high, still, 70, 205, 0.5f, -1, -1, 2, 15);  // a grenade: its fuse runs out in the air
        phys.fire(high, still, 220, -1, 0.5f);                  // a bullet without radius: just gone
        for (int i = 0; i < 40; ++i) phys.step(1.0f / 60);
        hits = phys.take_hits();
        assert(hits.size() == 1 && hits[0].radius == 15 && hits[0].material2 == 205 && hits[0].tag == 2 && hits[0].pos[1] > 35);
        {  // another's grenade goes where the server says, through its fuse, and ends at its word
            const int led = phys.fire(high, still, 70, 205, 0.5f, -1, -1, 2, 15, true);
            const float to[3] = {21, 40, 20};
            float at[3];
            phys.lead(led, to, 0.05f);
            for (int i = 0; i < 60; ++i) phys.step(1.0f / 60);
            assert(phys.shot_position(led, at) && std::fabs(at[0] - 21) < 0.01f && std::fabs(at[1] - 40) < 0.01f && phys.take_hits().empty());
            phys.explode(led), phys.step(1.0f / 60);
            hits = phys.take_hits();
            assert(hits.size() == 1 && hits[0].shot == led && !phys.shot_position(led, at));
        }
        float toss[3] = {30, 3, 30}, fwd[3] = {4, 2, 0};
        int g = phys.fire(toss, fwd, 70, 205, 300, -1, -1, 2, 15, true);  // bounces, comes to rest, waits
        for (int i = 0; i < 300; ++i) phys.step(1.0f / 60);
        float rest[3];
        assert(phys.take_hits().empty() && phys.shot_position(g, rest) && rest[1] < 0.3f && rest[1] > -0.1f && rest[0] > 31);
        phys.explode(g);
        phys.step(1.0f / 60);
        hits = phys.take_hits();
        assert(hits.size() == 1 && hits[0].radius == 15 && !phys.shot_position(g, rest));
    }

    // Navigation: level-0 map tiles (free, blocked, bits), coarse grid, A* around a wall with string pulling.
    {
        std::vector<uint8_t> d(32, 0);
        uint32_t hdr[8] = {1, 1, 5, 0, 0, 2, 0, 0xFFFFFFFFu};
        std::memcpy(d.data(), hdr, 32);
        auto put = [&](uint32_t w) { d.insert(d.end(), reinterpret_cast<uint8_t*>(&w), reinterpret_cast<uint8_t*>(&w) + 4); };
        put(0), put(1), put(0xFFFFFFFFu);  // tiles: free, blocked, bits
        for (int r = 0; r < 32; ++r) put(r == 5 ? 1u : 0u);  // row 5, cell 0
        put(0);
        NavGrid g = nav_parse(d, 128);
        assert(g.n == 64 && g.cell == 2 && !g.at(0, 0) && g.at(32, 0) && g.at(0, 37) && !g.at(1, 37) && g.at(-1, 0));
        assert(throws([&] { auto e = d; e.push_back(0); nav_parse(e, 128); }));
        assert(throws([&] { auto e = d; e[36] = 7; nav_parse(e, 128); }));
        NavGrid c = nav_coarse(g, 2);
        assert(c.n == 32 && c.cell == 4 && c.at(16, 0) && !c.at(0, 0));
        NavGrid wall;  // a one-cell wall survives at half resolution, one blocked cell of four does not
        wall.n = 4, wall.blocked = {0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        NavGrid wc = nav_coarse(wall, 2);
        assert(wc.at(0, 0) && !wc.at(1, 0) && !wc.at(0, 1) && !wc.at(1, 1));
        assert(!nav_coarse(wall, 2, false).at(0, 0));  // the majority rule opens it
        NavGrid split;  // a wall right across: two areas, a path within each, none through it
        split.n = 8, split.blocked.assign(64, 0);
        for (int z = 0; z < 8; ++z) split.blocked[static_cast<size_t>(z) * 8 + 4] = 1;
        NavGrid sc = nav_coarse(split, 1);
        assert(sc.area[0] == sc.area[59] && sc.area[0] != sc.area[7] && sc.area[4] == -1);
        const std::vector<float> to_wall = nav_path(sc, 0.5f, 0.5f, 7.5f, 7.5f);  // as near as it gets: this side of it
        assert(!to_wall.empty() && to_wall[to_wall.size() - 2] < 4 && !nav_path(sc, 0.5f, 0.5f, 2.5f, 7.5f).empty());
        assert(nav_area(sc, 0.5f, 0.5f) == sc.area[0] && nav_area(sc, 4.5f, 0.5f) >= 0 && nav_area(sc, 7.5f, 7.5f) == sc.area[7]);
        NavGrid far;  // the only free cells 10 off: found by a grid that looks that far
        far.n = 16, far.blocked.assign(256, 1), far.blocked[10] = 0;
        NavGrid fc = nav_coarse(far, 1);
        assert(nav_area(fc, 0.5f, 0.5f) == -1 && (fc.reach = 16, nav_area(fc, 0.5f, 0.5f)) == 0);
        // A wall across x = 20 from z = 0 to z = 50 on an open 64 x 64 grid: the way round passes its end.
        NavGrid open;
        open.n = 64, open.cell = 1, open.blocked.assign(64 * 64, 0);
        for (int z = 0; z <= 50; ++z) open.blocked[static_cast<size_t>(z) * 64 + 20] = 1;
        std::vector<float> p = nav_path(open, 10.5f, 10.5f, 30.5f, 10.5f);
        assert(p.size() >= 4 && p.size() <= 8);  // two or three straight legs
        bool round = false;
        for (size_t i = 0; i + 1 < p.size(); i += 2) round |= p[i + 1] > 50;
        assert(round && std::fabs(p[p.size() - 2] - 30.5f) < 0.01f && std::fabs(p.back() - 10.5f) < 0.01f);
        {  // the same ways from other threads: in order, each on its step and not before, one unanswered at the end
            PathFinder f;
            const NavGrid nothing;
            const int one = f.ask({&nothing, &open}, 10.5f, 10.5f, 30.5f, 10.5f, {1, 2}), none = f.ask({}, 0, 0, 0, 0);
            std::vector<PathFinder::Way> got;
            int steps = 0;
            while (got.empty() && steps < 100) got = f.step(), ++steps;
            std::vector<float> with = p;
            with.insert(with.begin(), {1, 2});
            assert(steps == 8 && got.size() == 2 && got[0].id == one && got[0].path == with && got[1].id == none && got[1].path.empty());
            for (int i = 0; i < 4; ++i) assert(f.room()), f.ask({&open}, 10.5f, 10.5f, 30.5f, 10.5f);
            assert(!f.room());
        }
        for (int z = 0; z < 64; ++z) open.blocked[static_cast<size_t>(z) * 64 + 20] = 1;  // wall closed: no path
        assert(nav_path(open, 10.5f, 10.5f, 30.5f, 10.5f).empty());

        // Generated grid on flat 64 m ground: a 3 m high wall (a box, x 30-31, z 0-50) blocks, a deck 6 m up
        // (z 55-58) and a 1 m rail on it (z 57.5-58) do not; over 5 m of water the deck is the floor, so the rail
        // blocks, and the open water does not (soldiers swim).
        Heightmap flat;
        flat.n = 17, flat.y_scale = 1, flat.h.assign(17 * 17, 0);
        CollisionMesh wall_box, deck;
        for (int c = 0; c < 8; ++c) wall_box.vertices.insert(wall_box.vertices.end(), {c & 1 ? 31.0f : 30.0f, c & 2 ? 3.0f : 0.0f, c & 4 ? 50.0f : 0.0f});
        wall_box.faces = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
        deck.vertices = {0, 6, 55, 64, 6, 55, 64, 6, 58, 0, 6, 58};
        deck.faces = {0, 2, 1, 0, 3, 2};
        const Mat4 id = Mat4::identity();
        NavGrid gen = nav_build(flat, 64, -100, {{&wall_box, id.m}, {&deck, id.m}});
        assert(gen.n == 64 && gen.cell == 1);
        assert(gen.at(30, 25) && gen.at(29, 25) && gen.at(32, 25) && !gen.at(27, 25) && !gen.at(34, 25));  // wall, grown by a cell
        assert(!gen.at(10, 56) && !gen.at(40, 57) && !gen.at(10, 10));                                   // under the deck, open ground
        NavGrid gc = nav_coarse(gen, 2);
        std::vector<float> round_wall = nav_path(gc, 20, 20, 40, 20);
        assert(!round_wall.empty());
        for (size_t i = 0; i + 1 < round_wall.size(); i += 2) assert(round_wall[i + 1] > 50 || round_wall[i] < 28 || round_wall[i] > 33);
        CollisionMesh rail = wall_box;
        for (size_t i = 0; i < rail.vertices.size(); i += 3)
            rail.vertices[i] = (rail.vertices[i] - 30) * 64, rail.vertices[i + 1] = 6 + rail.vertices[i + 1] / 3, rail.vertices[i + 2] = 57.5f + rail.vertices[i + 2] / 100;
        NavGrid dry = nav_build(flat, 64, -100, {{&deck, id.m}, {&rail, id.m}}), wet = nav_build(flat, 64, 5, {{&deck, id.m}, {&rail, id.m}});
        assert(!dry.at(10, 57) && !dry.at(10, 30));
        assert(!wet.at(10, 30) && !wet.at(10, 55) && wet.at(10, 57) && wet.at(10, 56));  // water; the deck; the rail, grown
        Heightmap hill = flat;  // rises 4 m every 4 m, 45 degrees: closed unless told that it can be climbed
        for (int z = 0; z < 17; ++z)
            for (int x = 0; x < 17; ++x) hill.h[static_cast<size_t>(z * 17 + x)] = static_cast<uint16_t>(x * 4 * 256);
        assert(nav_build(hill, 64, -100, {}).at(30, 30) && !nav_build(hill, 64, -100, {}, 50).at(30, 30));

        // A goal in a closed pocket: the way ends beside it. Nothing that connects within 8 cells: none.
        NavGrid pocket;
        pocket.n = 40, pocket.blocked.assign(1600, 0);
        const auto box = [&](int x0, int z0, int x1, int z1) {
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    if (x == x0 || x == x1 || z == z0 || z == z1) pocket.blocked[static_cast<size_t>(z * 40 + x)] = 1;
        };
        box(28, 28, 32, 32), box(2, 2, 22, 22);
        const NavGrid pc = nav_coarse(pocket, 1);
        assert(nav_leads(pc, 35.5f, 5.5f, 30.5f, 30.5f) && !nav_leads(pc, 35.5f, 5.5f, 12.5f, 12.5f));
        const std::vector<float> beside = nav_path(pc, 35.5f, 5.5f, 30.5f, 30.5f);
        assert(!beside.empty() && std::hypot(beside[beside.size() - 2] - 30.5f, beside.back() - 30.5f) < 5);
        assert(nav_path(pc, 35.5f, 5.5f, 12.5f, 12.5f).empty());

        // Felt out: from a room of 4 x 4 m whose only door is behind, to 8 m ahead
        const Feeler::Step room = [](const float* p, float dx, float dz, float* to) {
            to[0] = p[0] + dx, to[1] = p[1], to[2] = p[2] + dz;
            const auto in = [](const float* q) { return std::fabs(q[0]) < 2.1f && std::fabs(q[2]) < 2.1f; };
            return std::hypot(to[0], to[2]) < 15 && (in(p) == in(to) || (std::fabs(p[0]) < 0.6f && std::fabs(to[0]) < 0.6f && p[2] < 0 && to[2] < 0));
        };
        const float middle[3] = {}, aim[2] = {0, 8};
        Feeler f;
        std::vector<float> way;
        f.start(middle, aim, room, [](const float* p) { return p[2] > 7.9f ? 2 : 0; });
        int looks = 0;
        while (!f.look(40, way)) ++looks;
        assert(looks > 0 && !f.busy() && way.size() >= 6 && way.back() > 7.9f);
        bool door = false;
        for (size_t i = 1; i < way.size(); i += 2) door = door || way[i] < -2;
        assert(door);
        f.start(middle, aim, room, [](const float* p) { return p[2] > 20 ? 2 : p[2] < -7.9f ? 1 : 0; });  // only second best
        while (!f.look(1000, way)) {}
        assert(!way.empty() && way.back() < -7.9f);
        f.start(middle, aim, room, [](const float*) { return 0; }, 200);  // nowhere, and no more than it may look at
        while (!f.look(1000, way)) {}
        assert(way.empty());
        // Up to a floor 4 m over his head: the stairs are behind him, and he comes back over where he stood
        const Feeler::Step stairs = [](const float* p, float dx, float dz, float* to) {
            to[0] = p[0] + dx, to[2] = p[2] + dz;
            to[1] = p[0] > 1 ? std::clamp(to[2] + 8, 0.0f, 4.0f) : p[1];  // x > 1: a flight that goes up from z -8 to -4
            return std::fabs(to[0]) < 2.1f && std::fabs(to[2]) < 9 && ((p[0] > 1) == (to[0] > 1) || std::fabs(p[1] - std::clamp(to[2] + 8, 0.0f, 4.0f)) < 0.3f);
        };
        f.start(middle, middle, stairs, [](const float* p) { return std::hypot(p[0], p[1] - 4, p[2]) < 1 ? 2 : 0; });
        while (!f.look(1000, way)) {}
        assert(way.size() >= 6 && std::hypot(way[way.size() - 2], way.back()) < 1);
    }

    // CON: a bare run keeps the caller's arguments (control points are guarded by "if v_arg1 == host" twice).
    {
        Vfs vfs;
        std::string cp = "if v_arg1 == host\nObject.create CP\nendIf\n", mode = "run cp\nrun cp client\n";
        vfs.add("cp.con", std::vector<uint8_t>(cp.begin(), cp.end()));
        vfs.add("mode.con", std::vector<uint8_t>(mode.begin(), mode.end()));
        Con con(vfs);
        con.run("mode.con", {"host"});
        assert(con.instances.size() == 1 && con.instances[0].name == "CP");
        std::string jeep = "ObjectTemplate.create Bundle Jeep\n";
        vfs.add("objects/jeep/objects.con", std::vector<uint8_t>(jeep.begin(), jeep.end()));
        con.run("objects/jeep/objects.con");
        assert(con.templates["objecttemplate"]["jeep"].dir == "objects/jeep");  // relative paths (sound scripts) start here
    }

    // Cockpits: a LodObject whose second child's geometry is 1P_... keeps both children, tagged outside (1) and
    // inside (2); the tree's nodes come back in pre-order with their depth, the Camera among them.
    {
        Vfs vfs;
        std::string c = "GeometryTemplate.create StandardMesh Out_M1\nGeometryTemplate.file Out_M1\nGeometryTemplate.textureFadeMaxDist 70\n"
                        "GeometryTemplate.create StandardMesh 1P_In_M1\nGeometryTemplate.file 1P_In_M1\n"
                        "ObjectTemplate.create SimpleObject Ext\nObjectTemplate.geometry Out_M1\nObjectTemplate.setAnimatedTextureSpeed -0.006/0\n"
                        "ObjectTemplate.create SimpleObject Int\nObjectTemplate.geometry 1P_In_M1\n"
                        "ObjectTemplate.create LodObject Pit\nObjectTemplate.addTemplate Ext\nObjectTemplate.addTemplate Int\n"
                        "ObjectTemplate.create Camera Cam\n"
                        "ObjectTemplate.create Bundle Gun\nObjectTemplate.addTemplate Int\n"
                        "ObjectTemplate.create SimpleObject None\nObjectTemplate.create LodObject Turret\nObjectTemplate.addTemplate Int\nObjectTemplate.addTemplate None\n"
                        "ObjectTemplate.create LodObject Wheel\nObjectTemplate.addTemplate Int\nObjectTemplate.addTemplate Ext\n"
                        "ObjectTemplate.create PlayerControlObject Tank\nObjectTemplate.hasDynamicShadow 1\nObjectTemplate.addTemplate Pit\n"
                        "ObjectTemplate.addTemplate Cam\nObjectTemplate.setPosition 0/1/0\n";
        vfs.add("c.con", std::vector<uint8_t>(c.begin(), c.end()));
        std::vector<uint8_t> lit(33, 0);
        lit[0] = 10, lit[32] = 1;
        vfs.add("standardmesh/out_m1.sm", lit);
        vfs.add("texture/objectlightmaps/out_m1.tga", {0});
        vfs.add("texture/objectlightmaps/1p_in_m1.tga", {0});
        vfs.add("standardmesh/1p_in_m1.sm", {0});
        Con con(vfs);
        con.run("c.con");
        std::map<std::string, int> skipped;
        std::vector<Node> nodes;
        std::vector<DrawItem> items = build_object(con, vfs, "Tank", Mat4::identity(), skipped, nullptr, nullptr, false, &nodes);
        assert(items.size() == 2 && items[0].cockpit == 1 && items[1].cockpit == 2);
        // a cockpit inside on its own, or with nothing outside; not the finer of two steering wheels
        for (const auto& [name, tag] : {std::pair<const char*, int>{"Gun", 2}, {"Turret", 2}, {"Wheel", 0}}) {
            const std::vector<DrawItem> one = build_object(con, vfs, name, Mat4::identity(), skipped);
            assert(one.size() == 1 && one[0].cockpit == tag);
        }
        {  // the kept tree moves as a new one would
            const JointFn joint = [](const std::string& n, int o) { return n == "pit" ? rotation_ypr(30, 5, 0) * translate(0, static_cast<float>(o), 2) : Mat4::identity(); };
            const Mat4 at = translate(5, 6, 7) * rotation_ypr(40, 10, 3);
            std::vector<Node> now;
            const std::vector<DrawItem> want = build_object(con, vfs, "Tank", at, skipped, joint, nullptr, false, &now);
            ObjectPlan plan = plan_object(con, vfs, "Tank", skipped);
            plan.place(translate(1, 1, 1)), plan.place(at, joint);
            assert(plan.items.size() == want.size() && plan.nodes.size() == now.size());
            for (size_t i = 0; i < want.size(); ++i) assert(std::equal(want[i].world.m, want[i].world.m + 16, plan.items[i].world.m));
            for (size_t i = 0; i < now.size(); ++i) assert(std::equal(now[i].world.m, now[i].world.m + 16, plan.nodes[i].world.m));
        }
        assert(items[0].lightmap == "texture/objectlightmaps/out_m1.tga" && items[1].lightmap.empty());  // only where the mesh says so
        assert(items[0].fade == 70 && items[1].fade == 200);
        assert(items[0].casts && items[1].casts);  // the vehicle says it for its parts
        assert(!build_object(con, vfs, "Pit", Mat4::identity(), skipped)[0].casts);
        assert(items[0].uv_speed[0] == -0.006f && items[1].uv_speed[0] == 0);  // a track's texture, its own geometry's only
        assert(nodes.size() == 5 && nodes[4].type == "camera" && nodes[4].depth == 1 && std::fabs(nodes[4].world.m[13] - 1) < 1e-6f);
    }

    // Weapons: a bomb rack (setInputFire c_PIAltFire, velocity 0) is a weapon of its own; a velocity-0 gun is none.
    // dieAfterColl 0 bounces only without a collision effect: grenades rest until their fuse, bombs burst on contact.
    {
        Vfs vfs;
        std::string w = "ObjectTemplate.create EffectBundle e_Trail\nObjectTemplate.create Projectile Bomb\nObjectTemplate.addTemplate e_Trail\nObjectTemplate.material 230\nObjectTemplate.dieAfterColl 0\n"
                        "ObjectTemplate.hasCollisionEffect 1\n"
                        "ObjectTemplate.create Projectile Nade\nObjectTemplate.dieAfterColl 0\nObjectTemplate.hasCollisionEffect 0\n"
                        "ObjectTemplate.create FireArms Thrower\nObjectTemplate.projectileTemplate Nade\nObjectTemplate.velocity 10\n"
                        "ObjectTemplate.setTracerTemplate Tracer_Projectile CRD_NONE/2/0/0\n"
                        "ObjectTemplate.create FireArms Rack\nObjectTemplate.projectileTemplate Bomb\nObjectTemplate.velocity 0\n"
                        "ObjectTemplate.setInputFire c_PIAltFire\nObjectTemplate.magSize 2\n"
                        "ObjectTemplate.create FireArms Dud\nObjectTemplate.projectileTemplate Bomb\nObjectTemplate.velocity 0\n";
        vfs.add("w.con", std::vector<uint8_t>(w.begin(), w.end()));
        Con con(vfs);
        con.run("w.con");
        WeaponDef rack = weapon_def(con, "Rack");
        assert(rack.name == "rack" && rack.alt && rack.velocity == 0 && rack.mag_size == 2 && rack.material == 230 && !rack.bounce);
        assert(weapon_def(con, "Thrower").bounce && weapon_def(con, "Thrower").tracer_every == 2 && rack.tracer_every == 0);
        assert(weapon_def(con, "Dud").name.empty());
        assert(rack.trail == "e_trail" && weapon_def(con, "Thrower").trail.empty());
        assert(rack.barrels.empty() && rack.rounds_a_shot() == 1);
        // Numbered barrels (addFireArmsPosition), all at once or in turn; two turrets of one kind on a trigger and the
        // same kind in the next seat: each its own visit of the template.
        std::string g = "GeometryTemplate.create StandardMesh Hull_M1\nGeometryTemplate.file Hull_M1\n"
                        "ObjectTemplate.create SimpleObject Hull\nObjectTemplate.geometry Hull_M1\n"
                        "ObjectTemplate.create FireArms Wing\nObjectTemplate.projectileTemplate Bomb\nObjectTemplate.velocity 400\n"
                        "ObjectTemplate.addFireArmsPosition 2.4/0.25/1 -1.1/4/0\nObjectTemplate.addFireArmsPosition -2.4/0.25/1 1.1/4/0\n"
                        "ObjectTemplate.create FireArms Tubes\nObjectTemplate.projectileTemplate Bomb\nObjectTemplate.velocity 30\n"
                        "ObjectTemplate.setAsynchronyFire 1\nObjectTemplate.addFireArmsPosition 1/0/0\nObjectTemplate.addFireArmsPosition -1/0/0\n"
                        "ObjectTemplate.create PlayerControlObject Rear\nObjectTemplate.addTemplate Thrower\n"
                        "ObjectTemplate.create PlayerControlObject Ship\nObjectTemplate.addTemplate Thrower\nObjectTemplate.addTemplate Rack\n"
                        "ObjectTemplate.addTemplate Thrower\nObjectTemplate.addTemplate Rear\n"
                        "ObjectTemplate.addTemplate Hull\nObjectTemplate.addTemplate Hull\nObjectTemplate.setPosition 0/1/1\n";
        vfs.add("standardmesh/hull_m1.sm", small_mesh);
        vfs.add("g.con", std::vector<uint8_t>(g.begin(), g.end()));
        con.run("g.con");
        const WeaponDef wing = weapon_def(con, "Wing"), tubes = weapon_def(con, "Tubes");
        assert(wing.barrels.size() == 2 && wing.rounds_a_shot() == 2 && wing.barrels[1].pos[0] == -2.4f && wing.barrels[1].rot[1] == 4);
        assert(tubes.barrels.size() == 2 && tubes.rounds_a_shot() == 1 && tubes.barrels[0].rot[0] == 0);
        const VehicleDef ship = vehicle_def(con, vfs, "Ship");
        assert(ship.seats.size() == 2 && ship.seats[0].guns.size() == 3 && ship.seats[1].guns.size() == 1);
        assert(ship.seats[0].guns[1].alt && ship.seats[0].guns[2].nth == 1 && ship.seats[1].guns[0].nth == 2);
        // Landing gear turns to its limit that is not 0 and back, each axis at its own speed, whatever that speed's sign
        const std::string lg = "ObjectTemplate.create LandingGear Left\nObjectTemplate.setMinRotation -20/0/-80\nObjectTemplate.setMaxSpeed 10/0/40\n"
                               "ObjectTemplate.create LandingGear Right\nObjectTemplate.setMinRotation 0/0/-90\nObjectTemplate.setMaxSpeed 0/0/-30\nObjectTemplate.setAcceleration 0/0/75\n"
                               "ObjectTemplate.create PlayerControlObject Plane\nObjectTemplate.addTemplate Left\nObjectTemplate.addTemplate Right\n"
                               "ObjectTemplate.addTemplate Hull\nObjectTemplate.addTemplate Hull\nObjectTemplate.setPosition 0/1/1\n";
        vfs.add("lg.con", std::vector<uint8_t>(lg.begin(), lg.end()));
        con.run("lg.con");
        Heightmap flat;
        flat.n = 17, flat.h.assign(17 * 17, 0);
        Physics air(flat, 64);
        const int plane = air.add_vehicle(vehicle_def(con, vfs, "Plane"), translate(30, 5, 30));
        const auto run = [&](float s) { for (int i = 0; i < static_cast<int>(s * 60); ++i) air.step(1 / 60.0f); };
        const auto leg = [&](const char* n) { return air.part_angles(plane).at({0, n}); };
        run(1), air.set_gear(plane, true), run(1);
        assert(std::fabs(leg("left")[0] + 10) < 1 && std::fabs(leg("left")[2] + 40) < 1.5f && std::fabs(leg("right")[2] + 30) < 1);
        run(3);
        assert(leg("left")[0] == -20 && leg("left")[2] == -80 && leg("right")[2] == -90 && leg("right")[0] == 0);
        air.set_gear(plane, false), run(4);
        assert(leg("left")[2] == 0 && leg("right")[2] == 0);
    }

    // Strategic AI: areas (corner and centre), side, a control point linked by the ControlPoint type, a strategy
    // chosen by its prerequisite, attackers sent to the area next to their own, defenders to their own.
    {
        Vfs vfs;
        std::string w = "aiStrategicArea.create Home 0/0 50/50 10\naiStrategicArea.create Mid 100/0 150/50 20\n"
                        "aiStrategicArea.create Far 300/0 350/50 30\n"
                        "aiStrategicArea.setActive Home\nAIStrategicArea.addNeighbour Mid\naiStrategicArea.addObjectTypeFlag Base\naiStrategicArea.setSide 1\n"
                        "aiStrategicArea.setActive Mid\nAIStrategicArea.addNeighbour Home\nAIStrategicArea.addNeighbour Far\n"
                        "aiStrategicArea.addObjectTypeFlag ControlPoint\nAIStrategicArea.setOrderPosition Infantry 160/60\n"
                        "aiStrategicArea.setActive Far\nAIStrategicArea.addNeighbour Mid\naiStrategicArea.setSide 2\n"
                        "aiStrategy.createConstantCondition never Crisp EqualGreater Friendly ControlPoint 5\naiStrategy.setConditionStrength Required\n"
                        "aiStrategy.createConstantCondition oneBase Crisp Equal Friendly Base 1\naiStrategy.setConditionStrength Required\n"
                        "aiStrategy.createPrerequisite noPre\naiStrategy.addCondition never 5\n"
                        "aiStrategy.createPrerequisite goPre\naiStrategy.addCondition oneBase 5\n"
                        "aiStrategy.createStrategy hold\naiStrategy.setPrerequisite noPre\n"
                        "aiStrategy.createStrategy go\naiStrategy.Aggression 0.5\naiStrategy.NumberOfAttacks 1\naiStrategy.NumberOfDefences 1\n"
                        "aiStrategy.setPrerequisite goPre\naiStrategy.setStrategicObjectsModifier Base 2.0 Owned\n"
                        "ai.addSAIStrategy 1 hold\nai.addSAIStrategy 1 go\n";
        vfs.add("w.con", std::vector<uint8_t>(w.begin(), w.end()));
        Con con(vfs);
        con.run("w.con");
        Sai sai;
        assert(sai.load(con) && sai.areas.size() == 3 && sai.side[1].list.size() == 2);
        const Sai::Area& mid = sai.areas[1];
        assert(mid.centre[0] == 150 && mid.half[0] == 50 && mid.inside(105, 5) && !mid.inside(95, 5) && mid.neighbours.size() == 2);
        assert(sai.areas[0].status[1] == Sai::Owned && sai.areas[0].status[2] == Sai::Hostile && mid.status[1] == Sai::Neutral);
        float p[2];
        sai.order_position(1, "infantry", p);
        assert(p[0] == 160 && p[1] == 60);
        sai.order_position(0, "infantry", p);
        assert(p[0] == 50 && p[1] == 50);  // no order position: the centre
        std::mt19937 rng(1);
        float tickets[3] = {0, 100, 100};
        std::vector<Sai::Unit> units = {{0, 1, 40, 40}, {1, 1, 45, 40}, {2, 1, 30, 30}, {3, 2, 320, 20}};
        std::vector<Sai::ControlPoint> cps = {{150, 50, 0}};  // neutral, inside Mid
        sai.update(0, units, cps, tickets, rng);
        assert(sai.strategy(1) == "go" && sai.strategy(2).empty());  // "hold" scores 0
        assert(sai.areas[1].cp == 0 && sai.side[1].attack_areas == std::vector<int>{1} && sai.side[1].defence_areas == std::vector<int>{0});
        int att = 0, def = 0;
        for (int id = 0; id < 3; ++id) (sai.order(id) == 1 ? att : def) += 1, assert(sai.order(id) >= 0);
        assert(att == 2 && def == 1 && sai.order(3) == -1);  // attackers while their share <= 0.5: two of three
        cps[0].team = 1;  // taken: Mid is team 1's, Far is next to attack
        {  // where a bot comes back: half the time the group of the highest number, else any, by what is near it
            std::map<int, int> got;
            for (int i = 0; i < 2000; ++i) ++got[sai.spawn_group(1, {{3, {0, 0, 1}}, {7, {0, 0, 1}}}, rng)];
            assert(got.size() == 2 && got[7] > 1400 && got[7] < 1600);  // a half and a quarter of 2000
            assert(sai.spawn_group(1, {}, rng) == 0);
        }
        sai.update(1, units, cps, tickets, rng);  // under the 2 s period: nothing yet
        assert(sai.areas[1].status[1] == Sai::Neutral);
        sai.update(2, units, cps, tickets, rng);
        assert(sai.areas[1].status[1] == Sai::Owned && sai.areas[1].status[2] == Sai::Hostile && sai.side[1].attack_areas == std::vector<int>{2});
    }

    // Controls: ControlMap scripts bind keys to axes and triggers per map; Settings/Controls.con runs the profile's
    // files, taken from Profiles/Default when the named profile lacks one.
    {
        Controls c;
        std::map<std::string, bool> keys;
        Controls::Down down = [&](const std::string& k) { return keys[k]; };
        keys["w"] = true;
        assert(c.axis("defaultplayerinputcontrolmap", "c_pithrottle", down) == 1 && !c.held("airplayerinputcontrolmap", "c_pifire", down));
        // The mouse: 5 x sensitivity + 0.1; in the air it pitches (y inverted) and rolls, the further of two bindings wins.
        const float motion[2] = {0.4f, 0.3f};
        assert(c.axis("airplayerinputcontrolmap", "c_piroll", down, motion) == 0.4f && c.axis("airplayerinputcontrolmap", "c_pipitch", down, motion) == -0.3f);
        assert(c.axis("airplayerinputcontrolmap", "c_pipitch", down) == 0 && c.axis("defaultplayerinputcontrolmap", "c_pimouselooky", down, motion) == 0.3f);
        assert(std::fabs(c.scale("airplayerinputcontrolmap") - 3.85f) < 1e-5f && std::fabs(c.scale("defaultplayerinputcontrolmap") - 1.35f) < 1e-5f);
        keys["c"] = true;  // the camera key, on foot and driving
        assert(c.held("defaultplayerinputcontrolmap", "c_pitogglecameramode", down) && c.held("landseaplayerinputcontrolmap", "c_pitogglecameramode", down));
        const auto m_or_enter = [](const std::string& key) { return key == "m" || key == "enter"; };
        assert(c.held("airplayerinputcontrolmap", "c_pimap", m_or_enter) && c.held("defaultgamecontrolmap", "c_giingamemenu", m_or_enter));
        keys["c"] = false;
        keys["axis_2+"] = true;  // the wheel up
        assert(c.held("defaultplayerinputcontrolmap", "c_pinextitem", down) && !c.held("defaultplayerinputcontrolmap", "c_piprevitem", down));
        keys["axis_2+"] = false;
        keys["arrowup"] = true;
        assert(c.axis("airplayerinputcontrolmap", "c_pipitch", down, motion) == 1);
        keys["arrowup"] = false;
        Controls inv;
        inv.parse("ControlMap.create defaultPlayerInputControlMap\ngame.setInfMouseInvert 1\ngame.setInfMouseSensitivity nan\ngame.setInfMouseSensitivity 0.5\n");
        assert(inv.axis("defaultplayerinputcontrolmap", "c_pimouselooky", down, motion) == -0.3f && inv.axis("defaultplayerinputcontrolmap", "c_pimouselookx", down, motion) == 0.4f);
        assert(std::fabs(inv.scale("defaultplayerinputcontrolmap") - 2.6f) < 1e-5f && !inv.held("defaultplayerinputcontrolmap", "c_pimouselookx", down));
        namespace fs = std::filesystem;
        fs::path root = fs::temp_directory_path() / "obf_controls_test", st = root / "Mods" / "m" / "Settings";
        fs::remove_all(root);
        fs::create_directories(st / "Profiles" / "Default" / "Controls");
        std::ofstream(st / "Controls.con") << "run Profiles/Custom/Controls/Infantry.con\n";
        std::ofstream(st / "Profiles" / "Default" / "Controls" / "Infantry.con")
            << "ControlMap.create defaultPlayerInputControlMap\n"
               "ControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_ArrowUp IDKey_ArrowDown\n"
               "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_1 c_CMPushAndHold\n"
               "ControlMap.addKeyToTriggerMapping c_PIFire IDFKeyboard IDKey_Numpad0 c_CMPushAndHold 1\n";
        assert(c.load(root.string(), "m") && !c.load(root.string(), "none"));
        assert(c.axis("defaultplayerinputcontrolmap", "c_pithrottle", down) == 0);
        keys["arrowdown"] = true;
        assert(c.axis("defaultplayerinputcontrolmap", "c_pithrottle", down) == -1);
        keys["numpad0"] = true;
        assert(c.held("defaultplayerinputcontrolmap", "c_pifire", down) && c.maps.size() == 1);
        assert(Controls::player_name(root.string(), "m").empty());  // no Profile.con
        fs::create_directories(st / "Profiles" / "Mine");
        std::ofstream(st / "Profile.con") << "rem ** Mine **\r\ngame.setProfile \"Mine\"\r\n";
        std::ofstream(st / "Profiles" / "Mine" / "GeneralOptions.con") << "game.setPlayerName \"Some One\"\r\n";
        assert(Controls::player_name(root.string(), "m") == "Some One");
        fs::remove_all(root);
    }

    // Outside the world: past the combat area or on material 7
    {
        const float area[4] = {100, 100, 200, 200}, whole[4] = {};
        std::vector<uint8_t> mat(4, 0);
        mat[1] = 7;  // row 0 (z < 200), column 1 (x >= 200) of a 400 m world
        assert(!outside_world(150, 150, 400, area, mat, 2) && outside_world(50, 150, 400, area, mat, 2) && outside_world(150, 350, 400, area, mat, 2));
        assert(outside_world(250, 150, 400, area, mat, 2) && !outside_world(250, 250, 400, area, mat, 2) && !outside_world(50, 50, 400, whole, {}, 0));
    }

    // Network transport (the original's UDP packets, network.md): header bits, each type's layout, bit stream, acks
    {  // the bit stream at every offset and width, streams joined, and numbers that are none
        using namespace obf::net;
        for (int at = 0; at < 9; ++at)
            for (int n = 0; n <= 32; ++n) {
                BitWriter w, tail, all;
                w.u(0x155, at), w.u(0xdeadbeef, n), w.u(1, 1);  // bits over the width are left out
                assert(w.bits() == static_cast<size_t>(at + n + 1) && w.bytes().size() == (w.bits() + 7) / 8);
                tail.u(0x2a5, 10), tail.u(0xffffffff, 32), all.append(w), all.append(tail);
                BitReader r(all.bytes());
                assert(r.u(at) == (0x155u & ((1u << at) - 1)));
                assert(r.u(n) == (n == 32 ? 0xdeadbeef : 0xdeadbeef & ((1u << n) - 1)) && r.u(1) == 1);
                assert(r.u(10) == 0x2a5 && r.u(32) == 0xffffffff && r.left() < 8);
            }
        for (float bad : {std::nanf(""), HUGE_VALF, -HUGE_VALF}) {
            BitWriter w;
            w.f32(1.5f), w.f32(bad);
            BitReader r(w.bytes());
            assert(r.f32() == 1.5f);
            bool threw = false;
            try {
                r.f32();
            } catch (const std::runtime_error&) {
                threw = true;
            }
            assert(threw);
        }
    }
    {
        using namespace obf::net;
        Packet d;
        d.seq = 5, d.ack = 9, d.type = Data, d.ack_bits = 0x7, d.payload = {0xaa, 0xbb};
        std::vector<uint8_t> b = encode(d);  // u16 5 | 9 << 6 | 15 << 12 = 0xf245, then the bitmask, the length, the payload
        assert((b == std::vector<uint8_t>{0, 0x45, 0xf2, 7, 0, 0, 0, 2, 0, 0xaa, 0xbb}));
        Packet r = parse(b);
        assert(!r.request && r.seq == 5 && r.ack == 9 && r.type == Data && r.ack_bits == 7 && r.payload == d.payload);
        Packet ping;
        ping.type = Ping, ping.time = 12650, ping.flag = 1;
        Packet pong;
        pong.type = Pong, pong.pad = 5, pong.echo = 12650, pong.time = 99, pong.flag = 1;
        Packet acc;
        acc.type = Accepted, acc.given_id = 3, acc.time = 12650;
        Packet bye;
        bye.type = Disconnect, bye.reason = 13, bye.message = "quit";
        Packet req;
        req.request = true, req.password = "pw", req.reconnect = "abcd";
        assert(encode(ping).size() == 13 && encode(pong).size() == 17 && encode(acc).size() == 13 && encode(bye).size() == 524 && encode(req).size() == 84);
        Packet ping2 = parse(encode(ping)), pong2 = parse(encode(pong)), acc2 = parse(encode(acc)), bye2 = parse(encode(bye)), req2 = parse(encode(req));
        assert(ping2.time == 12650 && ping2.flag == 1 && pong2.pad == 5 && pong2.echo == 12650 && pong2.time == 99 && acc2.given_id == 3 && acc2.time == 12650);
        assert(bye2.reason == 13 && bye2.message == "quit" && req2.request && req2.version == 0x1002 && req2.password == "pw" && req2.reconnect == "abcd");
        Packet ask;
        ask.type = InfoRequest;
        Server there;
        there.receive(parse(encode(ask)), Address{1, 2}, 0);  // a stranger asking whether it is there
        assert(there.out.size() == 1 && parse(there.out[0].data).type == Info && there.links().empty());
        bool threw = false;
        try {
            std::vector<uint8_t> cut = b;
            cut.pop_back();  // the length no longer matches
            parse(cut);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);
        // Bits least-significant first: 0xb1 = 1011 0001 reads 1, then 000, then 1011 -> 11
        std::vector<uint8_t> one{0xb1};
        BitReader br(one);
        assert(br.u(1) == 1 && br.u(3) == 0 && br.u(4) == 11 && br.left() == 0);
        BitWriter w;
        w.u(1, 1), w.s(-5, 6), w.f32(1.5f), w.sfloat(-0.5f, 10), w.string("Berlin"), w.u(0xdeadbeef, 32);
        BitReader rr(w.bytes());
        assert(rr.u(1) == 1 && rr.s(6) == -5 && rr.f32() == 1.5f && std::fabs(rr.sfloat(10) + 0.5f) < 2e-3f && rr.string() == "Berlin" && rr.u(32) == 0xdeadbeef);
        Acks acks;
        for (int q : {1, 2, 3}) acks.received(q);  // the first packet carries 1
        assert(acks.bits == 7 && acks.last == 3);
        acks.received(5), acks.received(5), acks.received(4);  // a gap of one, a repeat, a late one (not marked)
        acks.received(6, false);  // a ping says 6 was sent: it never came
        assert(acks.bits == ((7u << 3) | 2) && acks.last == 6);
        acks.received(1);  // 59 ahead mod 64: old, ignored
        for (int q = 7; q < 64 + 6; ++q) acks.received(q);  // wraps at 64
        assert(acks.bits == 0xffffffffu && acks.last == 5);
    }

    {  // spawn groups go by number, each once, whatever the scripts' order
        Vfs v;
        v.add("bf1942/levels/lvl/conquest.con", bytes("spawnPointManager.group 64\nspawnPointManager.group 2\nspawnPointManager.group 1\nspawnPointManager.group 2\n"));
        Con c(v);
        c.load_level("Lvl");
        assert(net::spawn_group_numbers(c) == (std::set<int>{1, 2, 64}));
    }

    {  // an animation state copied for a weapon without its animations takes no number
        Vfs v;
        for (const char* f : {"a/3pThompson.baf", "a/1pThompson.baf", "a/1pBar.baf", "a/3pColt.baf", "b/1pThompson.baf", "b/1pColt.baf"}) v.add(f, bytes("x"));
        v.add("bf1942/levels/lvl/conquest.con", bytes(
            "AnimationStateMachine.createState Lb_Stand\n"
            "AnimationStateMachine.createState Ub_AimThompson\nAnimationStateMachine.addAnimation a/3pThompson.baf 1 1\n"
            "AnimationStateMachine.addAnimation a/1pThompson.baf 1 1\n"
            "AnimationStateMachine.copyState2 Bar Thompson\nAnimationStateMachine.copyState2 Mp40 Thompson\n"
            "AnimationStateMachine.copyState2 Bar Thompson\nAnimationStateMachine.copyState Walter Thompson Colt 1 Walter 1\n"
            "AnimationStateMachine.createState Ub_IdleThompson\nAnimationStateMachine.addAnimation b/1pThompson.baf 1 1\n"
            "AnimationStateMachine.copyState Walter Thompson Colt 1 Walter 1\nAnimationStateMachine.createState Ub_Die\n"));
        Con c(v);
        c.load_level("Lvl");
        assert(net::animation_states(c) == (std::vector<std::string>{"lb_stand", "ub_aimthompson", "ub_aimbar", "ub_aimwalter", "ub_idlethompson", "ub_die"}));
    }

    // Networked play (netgame.h): input as actions and back, rotations, seats. The whole of it: obf_sim --net, on game data
    {
        using namespace obf;
        using namespace obf::net;
        GameInput in;
        in.forward = 1, in.right = -1, in.fire = in.crouch = in.use = true, in.select = 2;
        float turn = 0, up = 0;
        GameInput out = from_action(to_action(in, 10, -4, true), Action{}, true, turn, up);
        assert(std::fabs(out.forward - 1) < 0.01f && std::fabs(out.right + 1) < 0.01f && out.fire && out.crouch && out.use && !out.jump && out.select == 2);
        assert(std::fabs(turn - 10) < 0.1f && std::fabs(up + 4) < 0.1f);
        Action still = to_action(in, 10, 0, true);
        still.axis(kThrottle, 0), still.axis(kYaw, 0);
        from_action(still, {}, true, turn, up);
        assert(std::fabs(turn - 5) < 0.1f);  // the same mouse turns someone standing half as far
        out = from_action(to_action(in, 0, 0, true), to_action(in, 0, 0, true), true, turn, up);
        assert(out.fire && !out.use && out.select == -1 && turn == 0 && up == 0);  // held keys: "use" counts once
        in = {}, in.throttle = -1, in.look_x = 0.5f, in.seat = 1;
        in.pitch = -5;  // a quick pull of the mouse: beyond full, and the elevator has use for all of it
        out = from_action(to_action(in, 0, 0, false), Action{}, false, turn, up);
        assert(std::fabs(out.pitch + 5) < 0.02f);
        assert(std::fabs(out.throttle + 1) < 0.01f && std::fabs(out.look_x - 0.5f) < 0.01f && out.seat == 1 && out.forward == 0);
        {  // how far an object reaches: a gun's barrel, 2 m long, 3 m up on a turret 4 m off the middle of a base of 5 m
            std::vector<Node> n(3);
            n[1].parent = 0, n[1].move = translate(0, 0, 4), n[2].parent = 1, n[2].move = translate(0, 3, 0);
            assert(reach(n, {5, 1, 2}) == 9 && reach(n, {10, 1, 2}) == 10 && reach({}, {}) == 0);
        }
        {  // the death camera: up over the body looking down, then round to the killer, level
            Camera c;
            const float body[3] = {10, 5, 20}, killer[3] = {110, 5, 20};
            death_camera(c, body, 0, killer);
            assert(c.y == 6 && c.pitch < -1.56f);
            death_camera(c, body, 3, nullptr);
            const float yaw = c.yaw;
            assert(std::fabs(c.y - 35) < 0.01f && c.pitch < -1.56f && std::fabs(c.roll) < 0.01f);
            death_camera(c, body, 60, nullptr);
            assert(c.yaw == yaw && c.pitch < -1.56f);
            death_camera(c, body, 5, killer);
            assert(c.x == 10 && std::fabs(c.yaw - 1.5708f) < 0.01f && std::fabs(c.pitch + std::atan(0.3f)) < 0.01f && std::fabs(c.roll) < 0.01f);
        }
        // Recoil: the draws of four actions of the 2026-11-13 recording (original server, a weapon of 0.4 to 0.6), and what stays
        {
            WeaponDef w;
            w.recoils = w.recoil_back = true, w.recoil_up[0] = 0.4f, w.recoil_up[1] = 0.6f, w.recoil_side[0] = -0.3f, w.recoil_side[1] = -0.1f;
            Recoil r;
            for (auto [number, force] : {std::pair<int, float>{2625, 0.494f}, {2634, 0.595f}, {2644, 0.439f}, {2654, 0.480f}})
                r.shot(w, number), assert(std::fabs(r.up - force) < 0.005f && r.side >= -0.3f && r.side <= -0.1f);
            const auto climb = [&] {
                float sum = 0, side, lift;
                for (r.shot(w, 2625); r.left;) r.kick(w, 0, kTurnAxis, side, lift), sum += lift;
                return sum;
            };
            assert(std::fabs(climb()) < 1e-4f);  // down again
            w.recoil_back = false;
            assert(std::fabs(climb() - 0.75f * 0.494f * kUpAxis) < 0.02f);
        }
        for (float yaw : {-170.0f, -90.0f, 0.0f, 45.0f, 180.0f}) {
            const Mat4 m = rotation_ypr(yaw, 20, -30), n = from_quat(to_quat(m));
            for (int i = 0; i < 12; ++i) assert(std::fabs(m.m[i] - n.m[i]) < 1e-4f);
        }
        const std::vector<std::string> game{"ship", "mg", "gun", "mg"}, wire{"ship", "gun", "mg", "mg"};
        assert(same_seat(game, 0, wire) == 0 && same_seat(game, 1, wire) == 2 && same_seat(game, 2, wire) == 1 && same_seat(game, 3, wire) == 3);
        assert(same_seat(game, 4, wire) == -1 && same_seat(game, 1, {"ship"}) == -1);
    }

    {  // a newer release (update.h)
        const auto to = [](const std::string& v) { return "HTTP/2 302\r\nlocation: https://github.com/o/r/releases/tag/" + v + "\r\n\r\n"; };
        assert(newer_release(to("v0.6.2"), "v0.6.1") == "v0.6.2" && newer_release(to("v0.10.0"), "v0.9.9") == "v0.10.0" && newer_release(to("v1.0.0"), "v0.6.1") == "v1.0.0");
        assert(newer_release(to("v0.6.1"), "v0.6.1").empty() && newer_release(to("v0.6.0"), "v0.6.1").empty());
        assert(newer_release("", "v0.6.1").empty() && newer_release(to("nightly"), "v0.6.1").empty() && newer_release(to("vx"), "v0.6.1").empty() && newer_release(to("v0.6.2"), "").empty());
    }

    // UDP sockets (udp.h): a packet from one loopback socket to another, an empty socket, address parsing
    {
        using namespace obf::net;
        Address lo = Address::parse("127.0.0.1");
        assert(lo.ip == 0x7f000001 && lo.port == 0);
        Socket a(lo), b(lo);
        Address pa = a.local(), pb = b.local();
        assert(pa.ip == lo.ip && pa.port != 0 && pb.port != 0 && pa != pb);
        std::vector<uint8_t> got;
        Address from;
        assert(!b.receive(got, from) && got.empty());  // nothing waiting: false at once
        Packet d;
        d.seq = 7, d.ack = 3, d.type = Data, d.ack_bits = 0x5, d.payload = {1, 2, 3};
        a.send(pb, encode(d));
        bool in = false;
        for (int i = 0; i < 1000 && !in; ++i) {  // loopback delivery is near-instant but not promised synchronous
            in = b.receive(got, from);
            if (!in) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(in && from == pa);
        Packet r = parse(got);
        assert(r.seq == 7 && r.ack == 3 && r.type == Data && r.ack_bits == 5 && r.payload == d.payload);
        assert(!b.receive(got, from));
        // Someone gone: Windows reports it on the next receive, and the datagram behind the report must still come whole
        Address gone;
        {
            Socket g(lo);
            gone = g.local();
        }
        b.send(gone, {1});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        a.send(pb, encode(d));
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        assert(b.receive(got, from) && from == pa && got == encode(d));
        Address full = Address::parse("127.10.200.3:14567");
        assert(full.ip == 0x7f0ac803 && full.port == 14567 && full.str() == "127.10.200.3:14567" && Address::parse(full.str()) == full);
        assert(Address::resolve("127.0.0.1", 5) == (Address{0x7f000001, 5}));
        for (const char* bad : {"1.2.3", "a.b.c.d", "127.0.0.1:65536", "127.0.0.256", "127.127.127.127.5", "1..2.3", "127.0.0.1:", "127.0.0.1:x", "127.0.0.1:-1", ""}) {
            bool threw = false;
            try {
                Address::parse(bad);
            } catch (const std::runtime_error&) {
                threw = true;
            }
            assert(threw);
        }
    }

    // Transport connections (netconn.h): server and clients exchange packets in memory with a fake clock
    {
        using namespace obf::net;
        const Address S{0x7f000001, 14567}, A{0x7f000002, 1000}, B{0x7f000003, 1000}, C{0x7f000004, 1000};
        Server srv;
        srv.password = "pw";
        Client a(S, "pw", 100);
        assert(a.out.size() == 1 && parse(a.out[0].data).request && parse(a.out[0].data).version == 0x1002);
        deliver(a.out, S, srv, A, 100);
        auto req = take(srv.events, Event::Request);
        assert(req.size() == 1 && req[0].packet.password == "pw" && srv.links().size() == 1 && !srv.links()[0].open);
        Packet acc = parse(srv.out[0].data);
        assert(acc.type == Accepted && acc.given_id == 0 && acc.time == 100 && srv.out[0].to == A);
        deliver(srv.out, A, a, S, 140);
        auto con = take(a.events, Event::Connected);
        assert(con.size() == 1 && a.state() == Client::Connected && a.link().id == 0);
        Packet ackn = parse(a.out[0].data);
        assert(ackn.type == Acknowledge && ackn.connection == 0);
        deliver(a.out, S, srv, A, 180);
        assert(take(srv.events, Event::Connected).size() == 1 && srv.links()[0].open);

        {   // The Acknowledge is lost: the client's next packet opens the connection as well
            Server one;
            Client c(S, "", 0);
            deliver(c.out, S, one, C, 0);
            deliver(one.out, C, c, S, 0);
            c.out.clear();
            assert(c.state() == Client::Connected && !one.links()[0].open);
            c.update(1);  // its first ping
            deliver(c.out, S, one, C, 1);
            assert(one.links()[0].open && take(one.events, Event::Connected).size() == 1);
        }

        Client b(S, "pw", 200);  // a second client gets the next id, carried in byte 0 of its packets
        deliver(b.out, S, srv, B, 200);
        deliver(srv.out, B, b, S, 200);
        assert(b.link().id == 1 && parse(b.out[0].data).connection == 1);
        deliver(b.out, S, srv, B, 200);
        srv.events.clear(), b.events.clear();

        // Denied: wrong password 17, transport version too old 23 / too new 24; the server keeps no link
        uint32_t versions[] = {0x1002, 0x1001, 0x1003}, reasons[] = {17, 23, 24};
        for (int i = 0; i < 3; ++i) {
            Client c(S, i ? "pw" : "nope", 0, versions[i]);
            deliver(c.out, S, srv, C, 0);
            deliver(srv.out, C, c, S, 0);
            auto den = take(c.events, Event::Denied);
            assert(den.size() == 1 && den[0].packet.reason == reasons[i] && c.state() == Client::Closed);
            assert(srv.links().size() == 2 && take(srv.events, Event::Denied).size() == 1);
        }
        // The request is resent every second until answered; silence for the timeout gives up
        Client lost(S, "pw", 0);
        lost.out.clear();
        lost.update(999);
        assert(lost.out.empty());
        lost.update(1000);
        assert(lost.out.size() == 1 && parse(lost.out[0].data).request);
        lost.update(kTimeout);
        assert(lost.state() == Client::Closed && take(lost.events, Event::TimedOut).size() == 1);

        // Keep-alive: both sides ping at once after the handshake, then every 3 s; pongs echo the clock -> RTT
        srv.update(1000), a.update(1000);
        assert(parse(a.out[0].data).type == Ping && parse(a.out[0].data).time == 1000 && parse(a.out[0].data).flag == 0);
        deliver(srv.out, A, a, S, 1040);  // the server's ping reaches a, which answers
        Packet pong = parse(a.out.back().data);
        assert(pong.type == Pong && pong.echo == 1000 && pong.time == 1040 && pong.pad == 0);
        deliver(a.out, S, srv, A, 1080);  // a's ping and pong reach the server
        auto pongs = take(srv.events, Event::Pong);
        assert(pongs.size() == 1 && pongs[0].rtt == 80 && srv.links()[0].rtt == 80);
        Packet spong = parse(srv.out.back().data);
        assert(spong.type == Pong && spong.echo == 1000 && spong.pad == 5);
        deliver(srv.out, A, a, S, 1100);
        assert(take(a.events, Event::Pong)[0].rtt == 100);
        srv.out.clear();  // b's pings
        a.update(3999);
        assert(a.out.empty());
        a.update(4000);
        assert(a.out.size() == 1);
        a.out.clear();

        // Data: 6-bit sequence from 1, wrapping at 64; acknowledgements on every packet; in order, repeats dropped
        std::vector<Datagram> again;
        for (int i = 0; i < 70; ++i) {
            assert(a.send({static_cast<uint8_t>(i)}));
            assert(parse(a.out.back().data).seq == (i + 1) % 64);
            again = {a.out.back()};
            deliver(a.out, S, srv, A, 4100);
            if (i % 20 == 19) srv.send(0, {0}), deliver(srv.out, A, a, S, 4100);  // reports, or the window fills
        }
        auto got = take(srv.events, Event::Data);
        assert(got.size() == 70 && got[0].packet.seq == 1 && got[69].packet.payload[0] == 69);
        deliver(again, S, srv, A, 4100);
        assert(srv.events.empty());  // a repeat is not delivered twice
        assert(srv.send(0, {1, 2}));
        Packet sd = parse(srv.out[0].data);
        assert(sd.type == Data && sd.seq == 4 && sd.ack == 6 && sd.ack_bits == 0xffffffffu && sd.connection == 0);
        srv.out.clear();
        a.send({1}), a.send({2}), a.send({3});
        a.out.erase(a.out.begin() + 1);  // the middle one is lost: no resend at this layer
        deliver(a.out, S, srv, A, 4200);
        assert(take(srv.events, Event::Data).size() == 2);
        srv.update(4200);  // pings carry the acknowledgements too
        Packet sp = parse(srv.out[0].data);
        assert(sp.type == Ping && sp.flag == 1 && sp.seq == 4 && sp.ack == 9 && (sp.ack_bits & 7) == 5);
        srv.out.clear();

        // Disconnect from the client: three copies of reason 13, the server answers three and forgets the link
        a.disconnect();
        assert(a.out.size() == 3 && parse(a.out[0].data).type == Disconnect && parse(a.out[2].data).reason == 13);
        assert(a.state() == Client::Closed && take(a.events, Event::Disconnected)[0].local);
        deliver(a.out, S, srv, A, 4300);
        auto bye = take(srv.events, Event::Disconnected);
        assert(bye.size() == 1 && !bye[0].local && bye[0].packet.reason == 13);
        assert(srv.links().size() == 1 && deliver(srv.out, A, a, S, 4300) == 3 && a.events.empty());
        // ... and from the server
        srv.disconnect(1);
        assert(srv.links().empty() && srv.out.size() == 3);
        deliver(srv.out, B, b, S, 4400);
        assert(b.state() == Client::Closed && take(b.events, Event::Disconnected).size() == 1 && b.out.size() == 3);
        deliver(b.out, S, srv, B, 4400);
        assert(srv.events.size() == 1 && srv.out.empty());  // the late copies only: ignored
        srv.events.clear();

        // Timeout: a client that falls silent is dropped by the server, and a silent server by the client
        Client t(S, "pw", 5000);
        deliver(t.out, S, srv, A, 5000), deliver(srv.out, A, t, S, 5000), deliver(t.out, S, srv, A, 5000);
        srv.update(5000 + kTimeout - 1), t.update(5000 + kTimeout - 1);
        assert(srv.links().size() == 1 && t.state() == Client::Connected);
        srv.update(5000 + kTimeout), t.update(5000 + kTimeout);
        assert(srv.links().empty() && t.state() == Client::Closed);
        assert(take(srv.events, Event::TimedOut).size() == 1 && take(t.events, Event::TimedOut).size() == 1);
        // One that asks and never takes its place up loses it much sooner
        Client half(S, "pw", 50000);
        deliver(half.out, S, srv, A, 50000);
        srv.update(50000 + kHalfOpen - 1);
        assert(srv.links().size() == 1);
        srv.update(50000 + kHalfOpen);
        assert(srv.links().empty());
    }

    // The same over real sockets on loopback, through pump
    {
        using namespace obf::net;
        const uint32_t lo = 0x7f000001;
        Socket ss({lo, 0}), cs({lo, 0});
        Server srv;
        Client c(ss.local(), "", 0);
        bool data = false;
        for (uint32_t t = 0; t < 2000 && !data; ++t) {
            if (c.state() == Client::Connected && t % 10 == 0) c.send({0x2a});
            pump(cs, c, t), pump(ss, srv, t);
            for (const Event& e : srv.events) data |= e.kind == Event::Data && e.packet.payload == std::vector<uint8_t>{0x2a};
            srv.events.clear();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(data && srv.links().size() == 1 && srv.links()[0].peer == cs.local());
        ss.send({lo, 0}, {1});  // the system refuses port 0: lost like any datagram, the server goes on
    }

    {  // an answer to a server list: numbered parts, and no value that reads as a key
        using namespace obf::net;
        assert((query_packets({{"hostname", "a\\b"}, {"final", ""}}, 3) == std::vector<std::string>{"\\hostname\\a/b\\final\\\\queryid\\3.1"}));
        const auto two = query_packets({{"a", std::string(1000, 'x')}, {"b", std::string(1000, 'y')}}, 1);
        auto read = query_values(query_packets({{"HostName", "a\tb"}, {"password", ""}, {"mapname", "el alamein"}}, 7)[0]);
        assert(read["hostname"] == "a b" && read["password"].empty() && read["mapname"] == "el alamein" && read["queryid"] == "7.1");
        assert(query_values("junk").empty() && query_values("\\a").empty() && query_values("\\a\\").size() == 1);
        assert(two.size() == 2 && two[1].rfind("\\b\\y", 0) == 0 && two[1].substr(two[1].size() - 4) == "\\1.2");
        assert(number_fits("", 5) && number_fits("5", 5) && number_fits("< 6", 5) && number_fits(">=5", 5) && !number_fits(">5", 5) && !number_fits("=6", 5) && number_fits("<", 5));
        // a master's list, made up and encrypted apart: 14 servers, one twice, one of a home network
        std::string list;
        const std::string hex = "e43b15321c55136e670f7002927cf64498879bcab092722a5c0175f3c08bc121713ea58d6d60d7a2fbf9910453172c93af812dd60a598be116a24338ee02bbf500600055903bf6721602f773a7d42f70d29162b8cddb19df89019cb6e7bf4b5708989d32b29c729e73a8f71c44f808c9";
        for (size_t i = 0; i < hex.size(); i += 2) list += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
        const auto servers = master_entries(list);
        assert(servers.size() == 14 && servers[0].ip == 0xcb007105 && servers[0].port == 23000 && servers[1].ip == 0xc6336407 && servers[1].port == 23001 && servers[13].ip == 0xc633641f);
        for (std::string bad : {std::string(), std::string("\xec"), std::string("\x13"), list.substr(0, 9), list.substr(0, list.size() - 1)}) {
            bool thrown = false;
            try {
                master_entries(bad);
            } catch (const std::runtime_error&) {
                thrown = true;
            }
            assert(thrown);
        }
    }

    // The proof of a CD key (made up), against values worked out apart; one, two and three blocks of MD5
    assert(obf::md5("") == "d41d8cd98f00b204e9800998ecf8427e" && obf::md5(std::string(56, 'a')) == "3b0c8ac703f828b04c6c197006d17218" && obf::md5(std::string(130, 'b')) == "eb64f3330e54855f8b3125a56f366cfd");
    assert(obf::cd_key_proof("0000-1111111-2222222-3333", "ABCDEFGHI", 0x89abcdef) == "15df6f86568da6085b221c5595b2a10489abcdefe7b3c5794c5f46f843f3397791c2c116" && obf::cd_key_proof("", "ABCDEFGHI", 1).empty());

    // A client thrown out for a payload that makes no sense: the server is told as of any other that leaves
    for (int queued = 1; queued <= 8; ++queued) {  // whatever room the event list has left
        using namespace obf::net;
        const Address S{0x7f000001, 14567}, A{0x7f000002, 1000};
        Server srv;
        GameServer host;
        Client bad(S, "", 1);
        auto talk = [&] {
            for (int i = 0; i < 4; ++i) deliver(bad.out, S, srv, A, 1), deliver(srv.out, A, bad, S, 1);
            return host.receive(srv);
        };
        std::vector<Event> told = talk();
        assert(told.back().kind == Event::Connected && bad.state() == Client::Connected);
        for (int i = 0; i < queued; ++i) bad.send({0x02});
        told = talk();
        assert(told.size() == static_cast<size_t>(queued) + 1 && srv.events.empty() && srv.links().empty());
        assert(told.back().kind == Event::Disconnected && told.back().local);
    }

    // Zoom: zoomFov, and a scope only with useScope 1 (K98Sniper values)
    {
        Vfs vfs;
        std::string w = "ObjectTemplate.create Projectile B\nObjectTemplate.create HandFireArms Sniper\nObjectTemplate.projectileTemplate B\nObjectTemplate.velocity 800\nObjectTemplate.zoomFov 0.1\nObjectTemplate.unZoomBetweenFireTime 3.0\n"
                        "ObjectTemplate.useScope 1\nObjectTemplate.setScopeIcon \"Sniper.tga\"\n"
                        "ObjectTemplate.create HandFireArms Rifle\nObjectTemplate.projectileTemplate B\nObjectTemplate.velocity 800\nObjectTemplate.zoomFov 0.4\nObjectTemplate.soldierCameraPosition -0.02/-0.03/0.01\nObjectTemplate.setScopeIcon \"sniper.tga\"\n";
        vfs.add("z.con", std::vector<uint8_t>(w.begin(), w.end()));
        Con con(vfs);
        con.run("z.con");
        WeaponDef s = weapon_def(con, "Sniper"), r = weapon_def(con, "Rifle");
        assert(s.zoom_fov == 0.1f && s.unzoom == 3.0f && s.scope == "menu/texture/sniper" && r.zoom_fov == 0.4f && r.scope.empty());
        assert(r.cam_pos[0] == -0.02f && r.cam_pos[1] == -0.03f && r.cam_pos[2] == 0.01f && s.cam_pos[2] == 0);
        HudInfo h;
        h.on = true, h.scope = s.scope;
        Font f;
        f.height = 8, f.tex_w = f.tex_h = 64;
        std::vector<HudQuad> q = hud_layout(f, h, 1280, 720);
        assert(!q.empty() && q[0].tex == s.scope && q[0].x == 0 && q[0].w == 1280 && q[0].h == 720);  // first: under the rest
    }

    // Deviation (HandFireArms::updateDeviation), BAR values: shots build to setFireDev's max and decay per tick;
    // moving grows to setSpeedDev's max x the pose's setDevMod; the air adds setMiscDev at once; setMinDev always.
    {
        Vfs vfs;
        std::string w = "ObjectTemplate.create Projectile B\nObjectTemplate.create HandFireArms Gun\nObjectTemplate.projectileTemplate B\n"
                        "ObjectTemplate.velocity 1000\nObjectTemplate.setFireDev 3.5 0.25 0.03\nObjectTemplate.setDevMod 1.0 0.85 0.5\n"
                        "ObjectTemplate.setMinDev 0.75\nObjectTemplate.setSpeedDev 2.25 0.2 0.2 0.1\nObjectTemplate.setMiscDev 2.5 2.5 0.1\n";
        vfs.add("w.con", std::vector<uint8_t>(w.begin(), w.end()));
        Con con(vfs);
        con.run("w.con");
        WeaponDef g = weapon_def(con, "Gun");
        assert(g.fire_dev[0] == 3.5f && g.dev_mod[1] == 0.85f && g.min_dev == 0.75f && g.speed_dev[3] == 0.1f && g.misc_dev[1] == 2.5f);
        auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
        Deviation d;
        assert(near(d.update(g, 0, false, false, false, 1), 0.75f));
        for (int i = 0; i < 20; ++i) d.shot(g);
        assert(near(d.fire, 3.5f));
        for (int i = 0; i < 10; ++i) d.update(g, 0, false, false, false, 1);
        assert(near(d.total, 3.2f + 0.75f));
        d.update(g, 1, true, false, false, 1);  // crouched: + 0.2 x 0.85^2 - 0.1 / 0.85
        assert(near(d.speed, 0.2f * 0.85f * 0.85f - 0.1f / 0.85f));
        for (int i = 0; i < 300; ++i) d.update(g, 1, true, true, false, 1);
        assert(near(d.speed, 2.25f * 0.85f));
        d.update(g, 0, false, false, true, 1);
        assert(near(d.misc, 2.4f));
        g = WeaponDef{};  // a vehicle's FireArms (Coaxial_browning): shots and the base only
        g.fire_dev[0] = 1.9f, g.fire_dev[1] = 0.26f, g.fire_dev[2] = 0.05f, g.min_dev = 0.75f;
        Deviation v;
        for (int i = 0; i < 4; ++i) v.shot(g);
        assert(near(v.update(g, 0, false, false, false, 2), 0.75f + 4 * 0.26f - 0.1f));
    }

    // Bots join the team under its share; the coin decides a tie.
    assert(team_to_add(0, 0, 1, 1, true) == 1 && team_to_add(1, 0, 1, 1, false) == 2 && team_to_add(3, 4, 1, 1, false) == 1);
    assert(team_to_add(4, 4, 1, 1, false) == 1 && team_to_add(4, 4, 1, 1, true) == 2 && team_to_add(4, 3, 2, 1, false) == 1 && team_to_add(5, 2, 2, 1, false) == 2);

    // Conquest: neutralise then capture when alone; contested freezes; bases stay; flags worth 100 areaValue bleed the
    // enemy, a whole ticket at a time.
    {
        Conquest q;
        ConquestFlag base, mid;
        base.team = 1, base.locked = true, mid.team = 1, mid.to_lose = 5, mid.to_get = 10, mid.name = "Mid";
        q.flags = {base, mid};
        q.tickets = {0, 10, 10};
        std::vector<std::array<int, 3>> attack = {{0, 0, 3}, {0, 0, 1}}, both = {{0, 0, 0}, {0, 1, 1}};
        std::vector<std::string> ev;
        for (int i = 0; i < 51; ++i) ev = q.update(0.1f, attack);  // 5 s
        assert(q.flags[1].team == 0 && q.flags[0].team == 1 && q.tickets[1] == 10);
        for (int i = 0; i < 95; ++i) q.update(0.1f, attack);
        assert(q.flags[1].team == 0);
        for (int i = 0; i < 20; ++i) q.update(0.1f, both);  // contested: frozen
        assert(q.flags[1].progress > 0.9f);
        for (int i = 0; i < 6; ++i) q.update(0.1f, attack);
        assert(q.flags[1].team == 2 && q.owned(2) == 1 && q.owned(1) == 1);
        std::vector<std::array<int, 3>> retake = {{0, 0, 0}, {0, 2, 0}}, none = {{0, 0, 0}, {0, 0, 0}};
        for (int i = 0; i < 30; ++i) q.update(0.1f, retake);  // team 1 3 s of 5 on it, then leaves: starts over
        q.update(0.1f, none);
        assert(q.flags[1].team == 2 && q.flags[1].progress == 0);
        q.bleed = {0, 60, 60};  // team 2 holds Mid, worth 100: team 1 loses a ticket a second
        q.flags[1].area_value = 100, q.flags[0].area_value = 50;  // team 1's base alone, 50: no bleed of team 2
        for (int i = 0; i < 51; ++i) q.update(0.1f, both);  // 5.1 s
        assert(q.tickets[1] == 5 && q.tickets[2] == 10 && !q.winner);
        q.flags[1].area_value = 99;  // under 100: none, and the countdown starts over
        for (int i = 0; i < 50; ++i) q.update(0.1f, both);
        assert(q.tickets[1] == 5);
        for (int i = 0; i < 5; ++i) q.death(1);
        ev = q.update(0.1f, both);
        assert(q.winner == 2 && !ev.empty() && ev.back() == "team 2 wins");
    }

    // Tickets and bleed scale with the player limit / 16 (Berlin's 80 / 100 and 5 a minute with 32 players); flags worth
    // more than 100 bleed no faster; a single player script sets its own limit, times the bot percentage; a human's
    // death may cost more
    {
        Vfs v;
        Con c(v);
        c.mode = "conquest";
        c.settings["game"].push_back({"setnumberoftickets", {"1", "80"}}), c.settings["game"].push_back({"setnumberoftickets", {"2", "100"}}), c.settings["game"].push_back({"setticketlostpermin", {"2", "5"}});
        c.settings["game"].push_back({"maxnrofplayers", {"18"}});  // single player only
        Conquest q = conquest_from(c, 32);
        assert(q.players == 32 && q.tickets[1] == 160 && q.start_tickets[2] == 200 && q.bleed[2] == 10);
        ConquestFlag f;
        f.team = 1, f.area_value = 110, q.flags = {f};
        const std::vector<std::array<int, 3>> none = {{0, 0, 0}};
        for (int i = 0; i < 610; ++i) q.update(0.1f, none);  // 61 s
        assert(q.tickets[2] == 190 && q.tickets[1] == 160);
        q.death(1, 2, 20);
        assert(q.tickets[1] == 140);
        c.mode = "singleplayeraxis";
        q = conquest_from(c, 32, 1.5f);
        assert(q.players == 27 && q.tickets[1] == 135 && q.bleed[2] == 7.5f);  // bleed: set before the limit, 16 x 1.5
        c.mode = "objectivemode";
        assert(conquest_from(c, 32).tickets[1] == 80);
        // the scores of ScoreManagerSettings.con; an event it leaves out keeps the executable's
        c.settings["scoremanager"] = {{"kill", {"1"}}, {"death", {"0"}}, {"tk", {"-2"}}, {"attack", {"2"}}};
        q = conquest_from(c, 32);
        q.death(1, 2), q.death(1, 1);
        assert(q.score[2] == 1 && q.score[1] == -2 && q.worth.attack == 2 && q.worth.capture == 20);
        c.settings["game"].push_back({"setviewdistance", {"225"}});
        assert(bot_sight(c) == 112.5f);  // no aiSettings: half the players'
        c.settings["aisettings"] = {{"setworldmapsize", {"1024", "1024"}}, {"viewdistance", {"55"}}};
        assert(bot_sight(c) == 55);
        assert(respawn_wave(0, 20) == 25 && respawn_wave(19.9f, 20) == 25 && respawn_wave(20.1f, 20) == 50 && respawn_wave(7, 0) == 10);
        {  // cover: behind the one worth most for its distance, off the danger's way, where the map is free
            NavGrid open;
            open.n = 100, open.cell = 1, open.blocked.assign(10000, 0), open.area.assign(10000, 0);
            for (int i = 0; i < 9; ++i) open.blocked[static_cast<size_t>((49 + i / 3) * 100 + 39 + i % 3)] = 1;  // what stands at 40.5, 50.5
            const Cover low{{60, 50}, 2, 5}, wall{{40.5f, 50.5f}, 2, 20}, ahead{{50, 60}, 2, 100};
            float p[2];
            assert(take_cover({low, wall, ahead}, open, 50, 50, 50, 90, {}, p));  // the danger is at 50, 90
            assert(p[0] < 40.5f && p[1] < 49 && std::hypot(p[0] - 40.5f, p[1] - 50.5f) < 5);
            assert(!take_cover({wall}, open, 50, 50, 50, 90, {{p[0] + 1, p[1]}}, p));
            assert(!take_cover({ahead}, open, 50, 50, 50, 90, {}, p) && !take_cover({}, open, 50, 50, 50, 90, {}, p));
            assert(!take_cover({Cover{{50, -10}, 2, 1000}}, open, 50, 50, 50, 90, {}, p));  // over 50 m
            assert(cover_urge(5) < 0.2f && cover_urge(30) > 0.74f && cover_urge(30) < 0.76f && cover_urge(500) == 1);
        }
        UnderFire u;
        u.shot(0, 5), u.shot(1, 50);
        assert(u.at(1) == 52.5f && u.at(5.5f) == 50 / 5.5f && u.shots.size() == 1 && u.at(7) == 0);  // it fades, and is forgotten after 5 s
        for (int i = 0; i < 60; ++i) u.shot(7, 5);
        assert(u.at(7) == 300 && u.at(8.1f) == 0);  // sooner under heavy fire
        assert(in_view(-49, 0.4f) && !in_view(51, 0.4f) && in_view(29, 0.6f) && !in_view(-31, 0.6f) && in_view(14, 1) && !in_view(16, 0.8f));
        GameOptions o;
        o.skirmish(1, 1, 2, 4, 150);
        assert(o.ai_skill == 0.25f && o.team_ratio[0] == 3 && o.team_ratio[1] == 4 && o.death_cost == 20 && o.bot_share == 1.5f);
        assert(std::fabs(o.look_every - GameOptions().look_every) < 1e-6f);
        o.skirmish(2, 4, 4, 1, 1000, 40);
        assert(std::fabs(o.look_every - 0.15f) < 1e-6f);
        assert(o.ai_skill == 1 && o.team_ratio[0] == 3 && o.team_ratio[1] == 1 && o.death_cost == 1 && o.bot_share == 4);
        assert(aim_error(1, 0) == 0 && aim_error(1, 0, 5, 10) == 2.5f && std::fabs(aim_error(0.5f, 0) - 3.125f) < 1e-5f && std::fabs(aim_error(0.5f, 9, 2) - 0.25f) < 1e-5f);
    }

    // TDM: no tickets lost (deaths or fewer flags); kill +3 to the killer's team, death -1; first at the score limit wins.
    {
        Conquest q;
        ConquestFlag f;
        f.team = 1;
        q.flags = {f}, q.tickets = {0, 10, 10}, q.bleed = {0, 60, 60}, q.mode = 3, q.score_limit = 5;
        std::vector<std::array<int, 3>> none = {{0, 0, 0}};
        q.death(1, 2), q.death(2, 0);
        for (int i = 0; i < 50; ++i) q.update(0.1f, none);
        assert(q.tickets[1] == 10 && q.tickets[2] == 10 && q.score[1] == -1 && q.score[2] == 2 && !q.winner);
        q.death(1, 2);
        std::vector<std::string> ev = q.update(0.1f, none);
        assert(q.score[2] == 5 && q.winner == 2 && ev.back() == "team 2 wins");
    }

    // Team kill: the victim's team loses a ticket and 1 (the death), the killer's (the same) 3 more.
    {
        Conquest q;
        q.flags = {ConquestFlag{}}, q.tickets = {0, 10, 10};
        q.death(1, 1);
        assert(q.tickets[1] == 9 && q.score[1] == -4 && q.score[2] == 0);
    }

    // Time limit: tickets compare as a share of the start (conquest), scores elsewhere; equal is a draw.
    {
        Conquest q;
        q.flags = {ConquestFlag{}}, q.tickets = {0, 40, 90}, q.start_tickets = {0, 50, 100}, q.time_limit = 1;
        std::vector<std::array<int, 3>> none = {{0, 0, 0}};
        q.update(0.5f, none);
        assert(!q.winner);
        std::vector<std::string> ev = q.update(0.5f, none);
        assert(q.winner == 2 && ev.back() == "time up: team 2 wins");  // 0.8 against 0.9
        Conquest t;
        t.mode = 3, t.time_limit = 1, t.flags = q.flags;
        t.update(1, none);
        assert(t.winner == -1);
    }

    // Objective mode: a destroy objective holds once its target is gone, a composite once all its children are done,
    // each after its delay; tickets are the start x (1 - the enemy root's progress); a done root wins.
    {
        Conquest q;
        q.mode = 5, q.start_tickets = {0, 100, 100};
        Objective d1, d2, all, timer;
        d1.spawner = "o1", d1.target = "t1", d1.delay = 1;
        d2.spawner = "o2", d2.target = "t2", d2.delay = 1;
        all.spawner = "allied", all.kind = 1, all.children = {"o1", "o2"}, all.delay = 3;
        timer.spawner = "axis", timer.kind = 2, timer.time_limit = 100, timer.delay = 3;
        q.objectives = {d1, d2, all, timer}, q.root = {"", "axis", "allied"};
        q.update_objectives(10, {{"t1", 0.5f}, {"t2", 1.0f}});
        assert(q.tickets[1] == 75 && q.tickets[2] == 90 && !q.winner);  // allied half of one target; axis 10 of 100 s
        q.update_objectives(0.5f, {{"t1", 0.0f}, {"t2", 1.0f}}), q.update_objectives(1, {{"t1", 0.0f}, {"t2", 1.0f}});
        assert(q.objectives[0].done && !q.objectives[1].done && q.tickets[1] == 50);
        for (int i = 0; i < 5; ++i) q.update_objectives(1, {{"t1", 0.0f}});  // t2 gone: destroyed
        assert(q.objectives[1].done && q.objectives[2].done && q.winner == 2);
    }

    // CTF: an enemy on foot takes the flag at its base; dropped, it goes home on its team's touch (+5) or the timer;
    // a carrier at its own base with its own flag home captures (+20); the score limit counts captures.
    {
        Conquest q;
        q.mode = 1, q.score_limit = 1;
        CtfFlag a1, a2;
        a1.team = 1, a2.team = 2, a2.base[0] = 100, a1.respawn = a2.respawn = 10, a1.offset[1] = a2.offset[1] = 7.6f;
        q.ctf = {a1, a2};
        auto at = [](int id, int team, float x, bool foot = true) { return CtfSoldier{id, team, {x, 0, 0}, foot}; };
        q.update_ctf(0.1f, {at(7, 1, 100, false)});  // in a vehicle: no
        assert(q.ctf[1].home && q.carrying(7) < 0);
        q.update_ctf(0.1f, {at(7, 1, 98)});
        assert(!q.ctf[1].home && q.carrying(7) == 1);
        q.update_ctf(0.1f, {at(7, 1, 50)});
        assert(q.ctf[1].pos[0] == 50);
        q.update_ctf(0.1f, {});  // carrier died: dropped at x 50
        assert(q.carrying(7) < 0 && !q.ctf[1].home && q.ctf[1].pos[0] == 50);
        q.update_ctf(0.1f, {at(3, 2, 52)});  // its own team returns it
        assert(q.ctf[1].home && q.score[2] == 5 && q.awards.size() == 1 && q.awards[0].first == 3 && q.awards[0].second == 5 && q.ctf[1].pos[1] == 7.6f);
        q.update_ctf(0.1f, {at(7, 1, 100)}), q.update_ctf(0.1f, {at(7, 1, 30)}), q.update_ctf(0.1f, {});
        for (int i = 0; i < 101; ++i) q.update_ctf(0.1f, {});  // nobody: home after TimeToReSpawn
        assert(q.ctf[1].home);
        q.update_ctf(0.1f, {at(7, 1, 100)});
        std::vector<std::string> ev = q.update_ctf(0.1f, {at(7, 1, 2)});
        assert(q.ctf[1].home && q.captures[1] == 1 && q.score[1] == 20 && q.winner == 1 && ev.back() == "team 1 wins");
    }

    // Damage: materialDamage x damageMod(attGroup, defGroup), material groups default to the material number.
    {
        Vfs vfs;
        std::string mm = "MaterialManager.material 236\nMaterialManager.materialDamage 10\n"
                               "MaterialManager.material 52\nMaterialManager.materialDefGroup 52\nMaterialManager.materialDamage 1\n"
                               "MaterialManager.material 7\nMaterialManager.materialAttGroup 236\nMaterialManager.materialDamage 0.1.0\n"
                               "MaterialManager.attGroup 236\nMaterialManager.defGroup 52\nMaterialManager.damageMod 4\n"
                               "MaterialManager.setEffectTemplate e_ExplSmall2\n";
        vfs.add("game/mm.con", std::vector<uint8_t>(mm.begin(), mm.end()));
        Con con(vfs);
        con.run("game/mm.con");
        DamageTable t = damage_table(con.settings["materialmanager"]);
        assert(t.damage(236, 52) == 40 && t.damage(52, 236) == 0 && t.damage(999, 52) == 0);
        assert(std::fabs(t.damage(7, 52) - 0.4f) < 1e-6f);  // shared attGroup; "0.1.0" reads as 0.1
        assert(t.effect(236, 52) == "e_explsmall2" && t.effect(7, 52) == "e_explsmall2" && t.effect(52, 236).empty());
        // Hits at an angle, far away and by an explosion
        assert(angle_share(1, 0) == 1 && angle_share(0, 1) == 1 && angle_share(0, 0) == 0 && std::fabs(angle_share(-0.5f, 0) - 0.70710678f) < 1e-5f);
        assert(range_share(0.5f, 20, 40, 20) == 1 && range_share(0.5f, 20, 40, 30) == 0.75f && range_share(0.5f, 20, 40, 90) == 0.5f && range_share(1, 0, 0, 90) == 1);
        const float off[3] = {3, 2, 0};
        assert(std::fabs(blast_share(off, 10, 2) - 0.5f) < 1e-6f && blast_share(off, 3, 1) == 0 && blast_share(off, 0, 1) == 0);
        // Thrown half away from the blast, half along the nearest axis; a soldier mostly up
        const float aside[3] = {4, 0, 3}, below[3] = {0, 2, 0}, none[3] = {};
        float way[3];
        blast_way(aside, translate(0, 0, 0), -1, way);
        assert(std::fabs(way[0] / way[2] - 3) < 1e-4f && way[1] == 0 && std::fabs(std::hypot(way[0], way[2]) - 1) < 1e-5f);
        blast_way(aside, translate(0, 0, 0), 4, way);
        assert(way[1] > 0.89f && way[0] > way[2] && way[2] > 0);
        blast_way(below, translate(0, 0, 0), -1, way);
        assert(way[1] == 1 && way[0] == 0);
        blast_way(none, translate(0, 0, 0), -1, way);
        assert(way[1] == 1);
        for (int pose = 0; pose < 3; ++pose) assert(std::fabs(exposure(pose).each * static_cast<float>(exposure(pose).count) - (pose ? 1 : 0.5f)) < 1e-6f);
        // A vehicle left alone lives timeToLive, then loses damageWhenLost a second; outside the world it goes at once
        Abandoned left{3, 40, 10, 3};
        for (int i = 0; i < 3; ++i) assert(left.second(false, false, false) == 0);
        assert(left.second(false, false, false) == 10 && left.second(false, true, false) == 0 && left.left == 3);
        assert(left.second(true, false, true) == 0 && left.second(false, false, true) > 1e5f);
        int gone = 0;
        for (int i = 0; i < 10; ++i) assert(outside_second(true, gone) == 0);
        assert(outside_second(true, gone) == 5 && outside_second(false, gone) == 0 && outside_second(true, gone) == 0);
        ArmorLoss tank{12, 1.5f, 10, true, 10};  // what a vehicle loses by itself in a second
        assert(tank.second(12.1f, 1, true, false) == 0 && tank.second(12, 1, true, false) == 1.5f);
        assert(tank.second(100, -1, true, false) == 10 && tank.second(100, -1, false, false) == 0 && tank.second(100, 0.3f, true, false) == 0);
        assert(tank.second(5, -1, true, true) == 21.5f && ArmorLoss{}.second(5, 1, true, true) == 0);
    }

    {  // effects: CRD values, curves, a bundle's emitter spawning sprite particles that rise, grow and fade
        std::mt19937 rng(1);
        Crd c = crd_parse("CRD_UNIFORM/2/0.8/0");
        for (int i = 0; i < 50; ++i) {
            float v = c.sample(rng);
            assert(v >= 0.8f && v <= 2);
        }
        assert(crd_parse("CRD_NONE/1.5/9/0").sample(rng) == 1.5f);
        Curve k = curve_parse("0/1|50/3|100/2");
        assert(k.at(0) == 1 && std::fabs(k.at(0.25f) - 2) < 1e-5f && k.at(1) == 2 && Curve{}.at(0.3f) == 1);
        Vfs vfs;
        std::string fx = "ObjectTemplate.create EffectBundle e_T\nObjectTemplate.addTemplate em_T\nObjectTemplate.setPosition 0/1/0\n"
                         "ObjectTemplate.timeToLive CRD_NONE/1/0/0\n"
                         "ObjectTemplate.create Emitter em_T\nObjectTemplate.template fx_T\nObjectTemplate.timeToLive CRD_NONE/0.1/0/0\n"
                         "ObjectTemplate.intensity CRD_NONE/20/0/0\n"
                         "ObjectTemplate.create SpriteParticle fx_T\nObjectTemplate.timeToLive CRD_NONE/0.5/0/0\n"
                         "ObjectTemplate.size CRD_NONE/2/0/0\nObjectTemplate.sizeOverTime 0/1|100/3\nObjectTemplate.gravityModifier CRD_NONE/-1/0/0\n"
                         "ObjectTemplate.texture e_Smoke5\nObjectTemplate.destBlendMode BMOne\n"
                         "ObjectTemplate.colorRGBAOverTime 0/255/255/255/255|100/255/255/255/0\n"
                         "ObjectTemplate.create Emitter em_Mesh\nObjectTemplate.template fx_Mesh\n"
                         "ObjectTemplate.create Particle fx_Mesh\nObjectTemplate.geometry m\n"
                         "GeometryTemplate.create StandardMesh g_M\nGeometryTemplate.file M_m1\n"
                         "ObjectTemplate.create EffectBundle e_P\nObjectTemplate.addTemplate em_P1\n"
                         "ObjectTemplate.create Emitter em_P1\nObjectTemplate.template fx_P\nObjectTemplate.timeToLive CRD_NONE/0.1/0/0\n"
                         "ObjectTemplate.intensity CRD_NONE/10/0/0\nObjectTemplate.showInFirstPerson 1\n"
                         "ObjectTemplate.create Particle fx_P\nObjectTemplate.geometry g_M\nObjectTemplate.size CRD_NONE/0.2/0/0\n";
        vfs.add("objects/effects/t/effects.con", std::vector<uint8_t>(fx.begin(), fx.end()));
        Con con(vfs);
        con.run("objects/effects/t/effects.con");
        Effects e(con);
        assert(e.spawn("em_Mesh", Mat4::identity()) < 0 && e.spawn("nothing", Mat4::identity()) < 0);  // mesh particles: none
        int id = e.spawn("e_T", translate(10, 0, 0));
        assert(id >= 0);
        for (int i = 0; i < 6; ++i) e.step(1 / 60.0f);
        std::vector<Sprite> sp = e.sprites();
        assert(e.particles() >= 2 && e.particles() <= 3 && sp.size() == e.particles());  // one at once, then 0.1 s x 20 per s
        assert(std::fabs(sp[0].pos[0] - 10) < 1e-4f && sp[0].pos[1] > 1 && sp[0].additive && *sp[0].texture == "texture/e_smoke5");
        float y0 = sp[0].pos[1], s0 = sp[0].size, a0 = sp[0].rgba[3];
        for (int i = 0; i < 12; ++i) e.step(1 / 60.0f);
        sp = e.sprites();
        assert(!sp.empty() && sp[0].pos[1] > y0 && sp[0].size > s0 && sp[0].rgba[3] < a0);  // rises, grows, fades
        for (int i = 0; i < 120; ++i) e.step(1 / 60.0f);
        assert(e.particles() == 0 && e.running() == 0);  // the bundle's 1 s and the particles' 0.5 s are over
        // a first-person-only emitter of mesh particles: none in the world's view; in the 1p view, its geometry's file
        assert(e.spawn("e_P", Mat4::identity()) < 0 && e.spawn("e_P", translate(0, 2, 0), nullptr, 1) >= 0);
        e.step(1 / 60.0f);  // the first particle leaves at once
        std::vector<MeshParticle> mp = e.meshes();
        assert(mp.size() == 1 && e.sprites().empty() && *mp[0].mesh == "standardmesh/m_m1.sm");
        assert(std::fabs(mp[0].world.m[13] - 2) < 1e-4f && std::fabs(std::sqrt(mp[0].world.m[8] * mp[0].world.m[8] + mp[0].world.m[9] * mp[0].world.m[9] + mp[0].world.m[10] * mp[0].world.m[10]) - 0.2f) < 1e-4f);
    }

    {  // audio: wav, sound script, mixer
        std::vector<uint8_t> w = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                                  0x44, 0xAC, 0, 0, 0x88, 0x58, 1, 0, 2, 0, 16, 0, 'L', 'I', 'S', 'T', 2, 0, 0, 0, 0, 0,
                                  'd', 'a', 't', 'a', 4, 0, 0, 0, 0, 0x40, 0, 0xC0};
        Wav wav = wav_parse(w);  // skips the LIST chunk
        assert(wav.rate == 44100 && wav.channels == 1 && wav.frames() == 2 && wav.samples[0] == 16384 && wav.samples[1] == -16384);
        bool threw = false;
        try {
            w[40] = 200;  // LIST chunk runs past the end
            wav_parse(w);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);

        std::map<std::string, std::string> files = {
            {"objects/gun/sounds/gun.ssc", "#templateLevel HIGH\r\n\t#include High/Gun.ssc\r\n#templateLevel LOW\r\n\t#include Low/Gun.ssc\r\n"},
            {"objects/gun/sounds/high/gun.ssc",
             "newPatch\nload @ROOT/Sound/@RTD/Shot.wav\nminDistance 4\nvolume .5\n*** Distance Volume ***\nbeginEffect\n"
             "controlDestination Volume\ncontrolSource Distance\nenvelope Ramp\nparam 100\nparam 200\nparam 1\nparam -1\nendEffect\n"
             "/*\nload @ROOT/Sound/@RTD/Unused.wav\n*/\nload @ROOT/Sound/@RTD/Loop.wav\nloop\nstereo\n"},
            {"objects/gun/sounds/low/gun.ssc", "load @ROOT/Sound/@RTD/Low.wav\n"}};
        auto read = [&](const std::string& f) { return files.count(f) ? files[f] : std::string(); };
        SoundPatch sp = ssc_parse("Objects/Gun/Sounds/../Sounds/Gun.ssc", read);
        assert(sp.layers.size() == 2 && sp.layers[0].wav == "sound/44khz/shot.wav" && sp.layers[0].min_distance == 4);
        assert(sp.layers[0].volume == 0.5f && sp.layers[0].effects.size() == 1 && sp.layers[1].loop && sp.layers[1].stereo);
        const SoundEffect& fx = sp.layers[0].effects[0];
        assert(fx.source == SoundEffect::Distance && fx.eval(50) == 1 && fx.eval(150) == 0.5f && fx.eval(300) == 0);
        assert(ssc_parse("objects/gun/sounds/gun.ssc", read, "LOW").layers.size() == 1);
        // six params: a quick or slow way up by a power; an engine's values by name, others not fed
        SoundEffect ramp;
        ramp.params = {0, 10, 1, 2, 2, 2};
        assert(ramp.eval(-1) == 1 && ramp.eval(5) == 1.5f && ramp.eval(10) == 3);
        ramp.params[4] = 1;
        assert(ramp.eval(0) == 1 && ramp.eval(5) == 2.5f && ramp.eval(11) == 3);
        ramp.params[4] = 0;
        assert(ramp.eval(5) == 2);
        files["e.ssc"] = "load a.wav\nbeginEffect\ncontrolSource Extern #map<Engine::RPM>\nendEffect\nbeginEffect\ncontrolSource Extern #map<Engine::DiveAngle> \n"
                         "endEffect\nbeginEffect\ncontrolSource Extern #map<Effect::Speed>\nendEffect\n";
        const auto named = ssc_parse("e.ssc", read).layers[0].effects;
        assert(named[0].source == SoundEffect::Control && named[1].source == SoundEffect::Dive && named[2].source == SoundEffect::Unknown);
        files["objects/mg/mg.ssc"] = "newPatch\nload @ROOT/Sound/@RTD/Single.wav\nnewPatch\nload @ROOT/Sound/@RTD/Reload.wav\n"
                                     "newPatch\nnewPatch\nnewPatch\nnewPatch\nload @ROOT/Sound/@RTD/Burst.wav\nloop\nstop FinishSample\n";
        auto ps = ssc_patches("objects/mg/mg.ssc", read);
        assert(ps.size() == 6 && ps[1].layers[0].wav == "sound/44khz/reload.wav" && ps[3].layers.empty());
        assert(ps[5].layers[0].loop && ps[5].layers[0].finish && ssc_parse("objects/mg/mg.ssc", read).layers.size() == 3);

        auto tone = std::make_shared<Wav>();  // 0.1 s at 44.1 kHz, constant
        tone->rate = 44100, tone->samples.assign(4410, 16384);
        SoundPatch one;
        one.layers.push_back(sp.layers[0]);
        {  // full: the least audible one-shot goes, not the oldest, and loops take no place
            auto tone = std::make_shared<Wav>();
            tone->rate = 44100, tone->samples.assign(44100, 16384);
            SoundPatch once, engine;
            once.layers.push_back({"x", false, false, false, false, false, 1, 1, {}});
            engine.layers.push_back({"x", true, false, false, false, false, 1, 1, {}});
            Mixer full(44100);
            const float here[3] = {0, 0, 1}, away[3] = {0, 0, 5000};
            full.play(once, {tone}, here);
            for (int i = 0; i < 300; ++i) full.play(engine, {tone}, away);
            for (int i = 0; i < 300; ++i) full.play(once, {tone}, away);
            assert(full.voices() == 300 + 256);
            float o[2] = {};
            full.mix(o, 1);
            assert(o[0] > 0.4f);  // the near one, the oldest of all, still plays
        }
        Mixer mixer(44100);
        float right_of_listener[3] = {8, 0, 0};  // 8 m: half the level of minDistance 4
        mixer.play(one, {tone}, right_of_listener);
        std::vector<float> out(2 * 2048, 0.0f);
        mixer.mix(out.data(), 2048, Listener{});
        assert(out[1] > 0.17f && out[1] < 0.18f && std::fabs(out[0]) < 1e-6f);  // 0.5 sample * 0.5 volume * 0.5 distance * sqrt(2) pan, all right
        mixer.mix(out.data(), 4096 - 2048, Listener{});
        mixer.mix(out.data(), 2048, Listener{});
        assert(mixer.voices() == 0);  // the one-shot ended
        {  // trigger Volume: silent and unread until its time step (0.05 s), then from its first sample
            files["objects/knife/knife.ssc"] = "newPatch\nload @ROOT/Sound/@RTD/knf1.wav\ntrigger Volume\nbeginEffect\n"
                                               "controlDestination Volume\ncontrolSource Time\nenvelope Ramp\nparam 0.05\nparam 0.05\n"
                                               "param 0\nparam 1\nendEffect\n";
            SoundPatch knife = ssc_parse("objects/knife/knife.ssc", read);
            assert(knife.layers.size() == 1 && knife.layers[0].trigger);
            auto ramp = std::make_shared<Wav>();  // rising samples: shows where reading started
            ramp->rate = 44100;
            for (int i = 0; i < 4410; ++i) ramp->samples.push_back(static_cast<int16_t>(i + 1));
            Mixer m2(44100);
            float here[3] = {0, 0, 0};
            m2.play(knife, {ramp}, here);
            std::vector<float> o(2 * 2048, 0.0f);
            m2.mix(o.data(), 1024, Listener{});  // 0-23 ms: before its step
            assert(std::fabs(o[0]) < 1e-9f && std::fabs(o[2 * 1023]) < 1e-9f);
            m2.mix(o.data(), 1024, Listener{}), m2.mix(o.data(), 1024, Listener{});  // up to 70 ms: started at the block after 50 ms
            std::fill(o.begin(), o.end(), 0.0f);
            m2.mix(o.data(), 1, Listener{});
            assert(o[0] > 0 && o[0] < 1024.0f / 32768.0f);  // early in the sample, not 3 blocks in
        }
        {  // trigger Release: silent until the patch is released (landing gear's stop clunk), then plays once
            files["objects/gear/gear.ssc"] = "newPatch\nload @ROOT/Sound/@RTD/stop.wav\ntrigger Release\n";
            SoundPatch gear = ssc_parse("objects/gear/gear.ssc", read);
            assert(gear.layers.size() == 1 && gear.layers[0].on_release && !gear.layers[0].trigger);
            Mixer m4(44100);
            float here[3] = {0, 0, 0};
            int h4 = m4.play(gear, {tone}, here);
            std::vector<float> o(2 * 64, 0.0f);
            m4.mix(o.data(), 64, Listener{});
            assert(std::fabs(o[0]) < 1e-9f && m4.voices() == 1);
            m4.release(h4);
            m4.mix(o.data(), 64, Listener{});
            assert(std::fabs(o[2 * 63]) > 1e-6f);
        }
        {  // Speed curve: a track loop is silent at rest and full at 10 m/s
            files["objects/track/track.ssc"] = "newPatch\nload @ROOT/Sound/@RTD/track.wav\nloop\nbeginEffect\ncontrolDestination Volume\n"
                                               "controlSource Speed\nenvelope Ramp\nparam 0\nparam 10\nparam 0\nparam 1\nendEffect\n";
            SoundPatch track = ssc_parse("objects/track/track.ssc", read);
            assert(track.layers[0].effects[0].source == SoundEffect::Speed);
            Mixer m3(44100);
            float here[3] = {0, 0, 0};
            int h3 = m3.play(track, {tone}, here);
            std::vector<float> o(2 * 64, 0.0f);
            m3.mix(o.data(), 64, Listener{});
            assert(std::fabs(o[0]) < 1e-9f);
            m3.update(h3, here, 0, 10, 0);
            m3.mix(o.data(), 64, Listener{});
            assert(o[0] > 0.4f);
        }
        {  // randomPlay: one of the patch's layers, each in its turn; randomStartPitch and dopplerOff read
            files["objects/step/step.ssc"] = "newPatch\nload @ROOT/Sound/@RTD/a.wav\nrandomStartPitch 0.1 / 0.2\ndopplerOff\nload @ROOT/Sound/@RTD/b.wav\n"
                                             "randomPlay 1\nrandomStartPitch .05/.0\nload @ROOT/Sound/@RTD/c.wav\nnewPatch\nload @ROOT/Sound/@RTD/d.wav\nload @ROOT/Sound/@RTD/e.wav\n";
            const SoundPatch all = ssc_parse("objects/step/step.ssc", read);
            assert(all.layers.size() == 5 && all.layers[0].pitch_below == 0.1f && all.layers[0].pitch_above == 0.2f && all.layers[1].pitch_below == 0.05f);
            assert(!all.layers[0].doppler && all.layers[1].doppler);
            std::minstd_rand rng;
            std::set<std::string> heard;
            for (int i = 0; i < 100; ++i) {
                const SoundPatch p = one_variant(all, rng);
                assert(p.layers.size() == 3 && p.layers[1].wav == "sound/44khz/d.wav");
                heard.insert(p.layers[0].wav);
            }
            assert(heard.size() == 3);
        }
        {  // Doppler: a loop coming at a tenth of the speed of sound is read 1 / 0.9 times as fast; pitch added at the start
            auto ramp = std::make_shared<Wav>();
            ramp->rate = 44100;
            for (int i = 0; i < 30000; ++i) ramp->samples.push_back(static_cast<int16_t>(i));
            const auto read_after = [&](bool doppler, float detune) {  // samples read in 1,000 frames
                SoundPatch engine;
                engine.layers.push_back({"x", true, false, false, false, false, 1, 100, {}});
                engine.layers[0].doppler = doppler, engine.layers[0].pitch_below = -detune, engine.layers[0].pitch_above = detune;
                Mixer m(44100);
                const float ahead[3] = {0, 0, 50}, vel[3] = {0, 0, -34.3f};
                m.update(m.play(engine, {ramp}, ahead), ahead, 0, 0, 0, vel);
                std::vector<float> o(2 * 1000, 0.0f), last(2, 0.0f);
                m.mix(o.data(), 1000, Listener{}), m.mix(last.data(), 1, Listener{});
                return last[0] * 32768;
            };
            assert(std::fabs(read_after(false, 0) - 1000) < 1 && std::fabs(read_after(true, 0) - 1111) < 1 && std::fabs(read_after(false, 0.5f) - 1500) < 1);
        }
        SoundPatch loop;
        loop.layers.push_back(sp.layers[1]);
        int h = mixer.play(loop, {tone}, right_of_listener);
        for (int i = 0; i < 10; ++i) mixer.mix(out.data(), 2048, Listener{});
        assert(mixer.voices() == 1);
        mixer.release(h);  // no TimeRelease effect: stops at once
        mixer.mix(out.data(), 2048, Listener{});
        assert(mixer.voices() == 0);
        loop.layers[0].finish = true;  // stop FinishSample: the pass under way plays to its end (0.1 s), then stops
        h = mixer.play(loop, {tone}, right_of_listener);
        for (int i = 0; i < 3; ++i) mixer.mix(out.data(), 2048, Listener{});
        mixer.release(h);
        mixer.mix(out.data(), 1000, Listener{});
        assert(mixer.voices() == 1);
        mixer.mix(out.data(), 4410, Listener{});
        assert(mixer.voices() == 0);
    }
    {  // Lexicon: records of a key and one text per language, UTF-16LE; Latin-1 kept, others become '?'
        std::vector<uint8_t> lex = {2, 0, 0, 0, 3, 0, 0, 0};
        auto put = [&](const std::u16string& s) {
            for (char16_t c : s) lex.push_back(static_cast<uint8_t>(c & 0xff)), lex.push_back(static_cast<uint8_t>(c >> 8));
            lex.push_back(0), lex.push_back(0);
        };
        for (auto s : {u"LANGUAGE", u"English", u"Spanish", u"RADIO_HEADING_ROGER", u"ROGER", u"RECIBIDO \u00c9\u4e86"}) put(s);
        auto en = lexicon_parse(lex), es = lexicon_parse(lex, 1);
        assert(en.size() == 1 && en["RADIO_HEADING_ROGER"] == "ROGER" && es["RADIO_HEADING_ROGER"] == "RECIBIDO \xc9?");
        lex.resize(lex.size() - 3);  // cut short: the last record is dropped, no overrun
        assert(lexicon_parse(lex).empty() && lexicon_parse({1, 2}).empty());
    }
    {  // HUD: .font, layout, gray TGA
        Font f = font_parse("Texture = font/BF1942.tga\r\nTextureWidth = 128\r\nTextureHeight = 128\r\nBetweenWidth = 1\r\nSpaceWidth = 1\r\n"
                            "Height = 11\r\n-------\r\n  0 0 0\r\n! 0 0 1\r\nA 31 12 36\r\nZ 120 125 127\r\n");
        assert(f.texture == "font/bf1942.tga" && f.height == 11 && f.glyphs['A'].x0 == 31 && f.glyphs['A'].y == 12);
        assert(f.glyphs['Z'].x1 < f.glyphs['Z'].x0);  // runs off the texture: dropped
        assert(text_width(f, "A!", 1) == 6 + 1 + 2 + 1);  // glyph widths (x1 inclusive) plus BetweenWidth each
        std::vector<HudQuad> q;
        const float white[4] = {1, 1, 1, 1};
        hud_text(f, "A A", 10, 20, 2, white, q);
        assert(q.size() == 2 && q[0].w == 12 && q[0].h == 22 && q[0].u0 == 31.0f / 128 && q[1].x == 10 + 2 * (7 + 4.0f));
        bool threw = false;
        try {
            font_parse("Height = 11\n");
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);
        HudInfo info;
        assert(hud_layout(f, info, 640, 480).empty());  // no player, no HUD
        info.on = true, info.hp = 50, info.feed = {{"A", "", 0}};
        assert(hud_layout(f, info, 640, 480).size() == 12);  // crosshair 4 + dot, ticket boxes 3, health panel and bar, feed bar and "A" (no digit glyphs)
        for (const int high : {720, 1080, 1440}) {  // the feed's letters: never at the font's own size, nor one line into the next
            HudInfo d = info;
            d.feed = {{"A", "", 0}, {"A", "", 0}};
            const std::vector<HudQuad> dq = hud_layout(f, d, high * 16 / 9, high);
            const HudQuad &a = dq[dq.size() - 2], &b = dq.back();
            assert(a.h >= 2 * static_cast<float>(f.height) && b.y >= a.y + a.h);
        }
        {  // dead: the respawn panel (two boxes at x 305) with the seconds right-aligned at 554
            HudInfo d = info;
            d.spawn_in = 6;
            std::vector<HudQuad> dq = hud_layout(f, d, 800, 600);
            assert(std::count_if(dq.begin(), dq.end(), [](const HudQuad& q) { return q.x == 305 && q.w == 256; }) == 2);
            d.spawn_text = std::string(100, 'A') + " A";  // in two lines: the lower box reaches below the last letter, the last quad
            dq = hud_layout(f, d, 1280, 720);
            assert(std::any_of(dq.begin(), dq.end(), [&](const HudQuad& q) { return q.u0 < 0 && q.w == 256 * 1.6f && q.y + q.h > dq.back().y + dq.back().h; }));
        }
        {  // the spawn screen: the large map (512 units at 280, 30) with the side's points; a click takes the nearest within 0.15 of the map
            HudInfo d = info;
            d.spawn_in = 6, d.world = 1000, d.map_alpha = 0.5f, d.big_map = d.spawn_open = true;
            d.spawns = {{3, 250, 750, false}, {4, 300, 750, true}};
            std::vector<HudQuad> dq = hud_layout(f, d, 800, 600);
            auto ring = std::find_if(dq.begin(), dq.end(), [](const HudQuad& q) { return q.tex == "menu/texture/minimap/map_circle"; });
            auto map = std::find_if(dq.begin(), dq.end(), [](const HudQuad& q) { return q.tex == "@minimap"; });
            assert(map != dq.end() && map->x == 280 && map->w == 512 && map->u0 == 0 && map->u1 == 1 && map->v0 == 1 && map->v1 == 0 && map->rgba[3] == 0.4f);
            d.spawn_open = false;
            const size_t inside = hud_layout(f, d, 800, 600).size();
            d.outside = true;
            assert(hud_layout(f, d, 800, 600).size() == inside - 5);  // the crosshair's four ticks and its dot
            d.outside = false, d.spawn_open = true;
            assert(ring != dq.end() && ring->x + ring->w / 2 == 280 + 128 && ring->y + ring->h / 2 == 30 + 128);  // north up
            assert(std::count_if(dq.begin(), dq.end(), [](const HudQuad& q) { return q.tex == "menu/texture/minimap/map_dot"; }) == 1);
            assert(spawn_at(d, 405, 160)->group == 3 && spawn_at(d, 450, 158)->group == 4);
            assert(!spawn_at(d, 408, 158 + 80) && !spawn_at(d, 270, 158));  // too far; off the map
            d.map_area[0] = 200, d.map_area[1] = 700, d.map_area[2] = d.map_area[3] = 100;  // only the combat area shown
            assert(spawn_at(d, 280 + 256, 30 + 256)->group == 3);
            d.spawn_open = false;
            assert(!spawn_at(d, 405, 160));
        }
        {  // a tank: the turret dial's three icons, the gun turned by turret_yaw
            HudInfo t = info;
            t.turret_yaw = 0.5f;
            std::vector<HudQuad> tq = hud_layout(f, t, 800, 600);
            auto pipe = std::find_if(tq.begin(), tq.end(), [](const HudQuad& q) { return q.tex == "menu/texture/ingame/icon_tank_turn_pipe_16x32"; });
            assert(pipe != tq.end() && pipe->angle == 0.5f && tq.size() == hud_layout(f, info, 800, 600).size() + 3);
        }
        {  // a teammate's name tag: centred on its projected point, blue for the allies; one behind a nearer one is left out
            HudInfo t = info;
            t.team = 2, t.tags = {{0, 0, "A"}};
            std::vector<HudQuad> tq = hud_layout(f, t, 800, 600);
            assert(tq.size() > hud_layout(f, info, 800, 600).size());  // the test font's glyphs of "[A]"
            assert(std::any_of(tq.begin(), tq.end(), [](const HudQuad& q) { return q.y == 300 && q.rgba[2] == 1 && q.rgba[0] < 0.5f; }));
            t.tags.push_back({0.01f, 0, "A", 50});
            assert(hud_layout(f, t, 800, 600).size() == tq.size());
            t.tags.back().x = 0.9f;
            assert(hud_layout(f, t, 800, 600).size() > tq.size());
        }
        {  // the soldier's figure right of the health bar, 64 x 64 at (89, 522.5)
            HudInfo t = info;
            t.health_empty = "h_e", t.health_full = "h_f", t.soldier_icon = "menu/texture/soldier/icon_us_soldier_standing";
            std::vector<HudQuad> tq = hud_layout(f, t, 800, 600);
            assert(std::any_of(tq.begin(), tq.end(), [&](const HudQuad& q) { return q.tex == t.soldier_icon && q.x == 89 && q.y == 522.5f && q.w == 64; }));
        }
        {  // the weapon bar: the wheel goes round and stays 3 s, a key 1.5 s; whatever comes to hand meanwhile closes it
            WeaponBar b;
            b.turn(1, 5, 3, 10);
            assert(b.open(12.9f) && !b.open(13.1f) && b.chosen == 4 && !b.by_key);
            b.turn(1, 5, 3, 11), b.turn(1, 5, 3, 11);
            assert(b.chosen == 1 && b.open(13.9f));
            b.turn(-1, 5, 3, 11);
            assert(b.chosen == 5);
            b.took(5, 12);
            assert(!b.open(12));
            b.took(2, 20);
            assert(b.open(21.4f) && !b.open(21.6f) && b.by_key && b.chosen == 2);
            b.turn(-1, 0, 3, 30);
            assert(!b.open(30));  // a kit without pictures
            HudInfo k = info;
            k.weapon_icons = {"i1", "i2"}, k.weapon_chosen = 2;
            std::vector<HudQuad> kq = hud_layout(f, k, 800, 600);
            auto icon = std::find_if(kq.begin(), kq.end(), [](const HudQuad& q) { return q.tex == "i2"; });
            assert(icon != kq.end() && icon->x == 274 && icon->y == 525 && icon->w == 64);
            assert((icon - 1)->x == 275 && (icon - 1)->w == 61 && (icon - 1)->u0 < 0);  // lit from behind
            assert(kq.size() == hud_layout(f, info, 800, 600).size() + 4);
        }
        {  // a kill line: the killer's flag at x 10, level with the text, and the text in its team colour (allies blue)
            HudInfo k = info;
            k.feed = {{"A", "menu/texture/flag_us", 2}};
            std::vector<HudQuad> kq = hud_layout(f, k, 800, 600);
            auto flag = std::find_if(kq.begin(), kq.end(), [](const HudQuad& q) { return q.tex == "menu/texture/flag_us"; });
            auto glyph = std::find_if(kq.begin(), kq.end(), [](const HudQuad& q) { return q.tex.empty() && q.u0 >= 0 && q.x == 40; });
            assert(flag != kq.end() && glyph != kq.end() && flag->x == 10 && flag->w == 24 && std::abs(flag->y + flag->h / 2 - (glyph->y + glyph->h / 2)) < 1 && glyph->rgba[2] == 1 && glyph->rgba[0] < 0.5f);
        }
        {  // crosshair at 1920 x 1080 as the original's: yellow, left tick 24 px long ending 10 px left of the centre; opens with spread
            std::vector<HudQuad> c = hud_layout(f, info, 1920, 1080);
            assert(c[0].rgba[2] == 0 && c[0].rgba[0] > 0.99f && c[0].w == 24 && c[0].x + c[0].w == 950 && c[0].h == 2);
            assert(c[2].h == 18 && c[2].y + c[2].h == 533);  // upper tick: 18 px, ending 7 px above
            HudInfo open = info;
            open.spread = 0.05f;  // 15 units
            assert(hud_layout(f, open, 1920, 1080)[0].x + 24 == 960 - 36);
        }
        {  // a hit: four strokes round the centre, turned, fading with the time left
            HudInfo t = info;
            t.hit = 0.25f;
            std::vector<HudQuad> tq = hud_layout(f, t, 800, 600);
            assert(tq.size() == hud_layout(f, info, 800, 600).size() + 4);
            assert(tq[5].x == 387 && tq[5].y == 288 && tq[5].h == 3 && tq[5].angle == -0.8f && tq[5].rgba[3] == 0.25f && tq[8].x == 409);
        }
        {  // radio: seven messages, then none until 4 s without trying
            RadioLimit r;
            for (int i = 0; i < 7; ++i) assert(r.pass(0));
            assert(!r.pass(1) && !r.pass(4.5f) && r.pass(8.5f));
        }
        {  // original textures: the health bar filled from the bottom, the magazine by rounds / magSize over setAmmoBarSize rows
            HudInfo t = info;
            t.hp = 50, t.health_empty = "he", t.health_full = "hf", t.weapon = "w", t.rounds = 5, t.spare = 2, t.mag = 10;
            t.ammo_empty = "ae", t.ammo_full = "af", t.ammo_rows = 40;
            std::vector<HudQuad> tq = hud_layout(f, t, 640, 480);
            auto find = [&](const char* n) { return *std::find_if(tq.begin(), tq.end(), [&](const HudQuad& q) { return q.tex == n; }); };
            HudQuad hf = find("hf"), af = find("af");
            // laid out in 800 x 600 units, stretched: at 640 x 480 a unit is 0.8 px on each axis
            assert(std::fabs(hf.v0 - (2 + 0.5f * 59) / 64) < 1e-5f && hf.v1 == 1 && std::fabs(hf.h - (64 - 31.5f) * 0.8f) < 1e-4f);
            assert(std::fabs(hf.x - 47.5f * 0.8f) < 1e-4f);
            assert(std::fabs(af.h - 20 * 0.8f) < 1e-4f && std::fabs(af.v0 - 44.0f / 64) < 1e-5f);  // half of 40 rows
            assert(std::fabs(af.x - (691 + 5) * 0.8f) < 1e-4f && std::fabs(af.y + af.h - (600 - 11) * 0.8f) < 1e-3f);  // setAmomBarPosX / Y
        }
        {  // a weapon with an icon in place of a magazine: panel, icon, bar and its fill; no numbers for the wrench
            HudInfo t = info;
            t.ammo_icon = "icon", t.ammo_bar = 1, t.ammo_number = t.ammo_mags = false, t.rounds = 1500, t.mag = 3000;
            const std::vector<HudQuad> iq = hud_layout(f, t, 800, 600);
            const auto full = std::find_if(iq.begin(), iq.end(), [](const HudQuad& b) { return b.tex == "menu/texture/ingame/reloadtimebar_full_32x64"; });
            assert(full != iq.end() && full->x == 736 && full->y == 548 && full->h == 21);
            assert(std::count_if(iq.begin(), iq.end(), [](const HudQuad& b) { return b.tex == "icon" && b.x == 694 && b.y == 552; }) == 1);
        }
        {  // the wrench at work: the vehicle's bar left of the ammunition; a depot's pictures down the right side
            HudInfo t = info;
            const size_t before = hud_layout(f, t, 800, 600).size();
            t.recover = 2, t.recovered = 0.25f, t.depot_repairs = t.depot_ammo = true;
            const std::vector<HudQuad> rq = hud_layout(f, t, 800, 600);
            assert(rq.size() == before + 4);
            const auto full = std::find_if(rq.begin(), rq.end(), [](const HudQuad& b) { return b.tex == "menu/texture/ingame/vehicle_healthbar_full_32x64"; });
            assert(full != rq.end() && full->x == 668 && full->h == 16 && full->y == 575 && full->v0 == 0.75f);
        }
        {  // vehicle: health bar filled by hit points, the picture with the seat dot, one weapon icon in the right slot
            HudInfo v = info;
            v.vehicle_icon = "vi", v.seat_x = 54, v.seat_y = 103, v.vehicle_frac = 0.5f, v.vehicle_weapons = {{"wi", 1, 15, 0.25f}};
            std::vector<HudQuad> vq = hud_layout(f, v, 800, 600);
            auto find = [&](const std::string& n) { return *std::find_if(vq.begin(), vq.end(), [&](const HudQuad& q) { return q.tex == n; }); };
            assert(find("vi").x == 199 && find("vi").w == 128);
            assert(find("menu/texture/minimap/map_dot").x == 199 + 54 - 3);
            assert(find("menu/texture/ingame/vehicle_healthbar_full_32x64").h == 32);  // half of 64 rows (the first: health)
            assert(find("wi").x == 710);
            assert(find("menu/texture/ingame/ammobar_full_32x64").h == 16);  // a quarter of the magazine
        }
        {  // a machine gun's heat, half way up its bar
            HudInfo v = info;
            v.vehicle_icon = "vi", v.vehicle_weapons = {{"wi", 2, -1, 1, 0.5f}};
            const std::vector<HudQuad> vq = hud_layout(f, v, 800, 600);
            const auto full = std::find_if(vq.begin(), vq.end(), [](const HudQuad& q) { return q.tex == "menu/texture/ingame/heatbar_full_32x64"; });
            assert(full != vq.end() && full->h == 21 && full->y == 566);
        }
        {  // radio bar: closed, a button per key in its slot; open, the category above and the row below (empty keys skipped)
            HudInfo r = info;
            r.radio_bar = true;
            for (int k = 0; k < 8; ++k) r.radio_row.push_back({"menu/texture/radio/icon_f" + std::to_string(k + 1), ""});
            auto buttons = [](const std::vector<HudQuad>& qs) {
                std::vector<HudQuad> b;
                for (const HudQuad& q : qs) if (q.tex.rfind("menu/texture/radio/", 0) == 0) b.push_back(q);
                return b;
            };
            std::vector<HudQuad> closed = buttons(hud_layout(f, r, 800, 600));
            assert(closed.size() == 8 && closed[0].x == 31 && closed[4].x == 331 && std::fabs(closed[0].y - 4.4f) < 1e-4f);
            r.radio_open = 5, r.radio_row[2].icon.clear();
            std::vector<HudQuad> open = buttons(hud_layout(f, r, 800, 600));
            assert(open.size() == 8 && open[0].x == 396 && open[0].tex == "menu/texture/radio/icon_f6" && open[1].y == 29);
        }
        // minimap: frame, map (centred on the player, north up), grid lines every world / 8, markers inside its 2 x 200 m only
        info.world = 1000, info.map_x = 500, info.map_z = 400;
        MapIcon near, far;
        near.x = 625, near.z = 400, near.tex = "menu/texture/minimap/map_dot", far.x = 900, far.z = 400;
        info.icons = {near, far};
        std::vector<HudQuad> mq = hud_layout(f, info, 640, 480);
        assert(mq.size() == 24);  // 12 + frame (4 sides) + map + 3 + 3 grid lines + the near marker
        info.map_drawn = true;
        assert(hud_layout(f, info, 640, 480).size() == 18);  // the level's own picture has the grid in it
        info.map_area[0] = 300, info.map_area[1] = 200, info.map_area[2] = info.map_area[3] = 400;  // and covers the combat area only
        std::vector<HudQuad> aq = hud_layout(f, info, 640, 480);
        auto own = std::find_if(aq.begin(), aq.end(), [](const HudQuad& q) { return q.tex == "@minimap"; });
        assert(std::fabs(own->u0) < 1e-6f && std::fabs(own->u1 - 1) < 1e-6f && std::fabs(own->v0 - 1) < 1e-6f && std::fabs(own->v1) < 1e-6f);
        std::fill(info.map_area, info.map_area + 4, 0.0f), info.map_drawn = false;
        auto map = std::find_if(mq.begin(), mq.end(), [](const HudQuad& q) { return q.tex == "@minimap"; });
        assert(map != mq.end() && std::fabs(map->u0 - 0.3f) < 1e-6f && std::fabs(map->u1 - 0.7f) < 1e-6f && map->v0 > map->v1);
        const HudQuad& dot = *std::find_if(mq.begin(), mq.end(), [&](const HudQuad& q) { return q.tex == near.tex; });  // 125 m east of 200
        assert(dot.tex == near.tex && std::fabs(dot.x + dot.w / 2 - (map->x + map->w * 0.8125f)) < 1e-3f);
        assert(dot.w == dot.h);  // square, so a turned marker is not squashed
        info.map_turn = 3.14159265f / 2;  // not static, looking east: what is to the east is ahead, up
        std::vector<HudQuad> tq = hud_layout(f, info, 640, 480);
        info.map_turn = 0;
        const HudQuad& ahead = *std::find_if(tq.begin(), tq.end(), [&](const HudQuad& q) { return q.tex == near.tex; });
        assert(std::fabs(ahead.x + ahead.w / 2 - (map->x + map->w / 2)) < 1e-2f && std::fabs(ahead.y + ahead.h / 2 - (map->y + map->h * 0.1875f)) < 1e-2f);
        {  // the control point strip under the minimap: one bar per point in its owner's colour, every 22.5 units
            HudInfo fl = info;
            fl.flag_teams = {2, 1, 0};
            std::vector<HudQuad> fq = hud_layout(f, fl, 800, 600);
            std::vector<const HudQuad*> bars;
            for (const HudQuad& b : fq)
                if (b.y == 211 && b.w == 12) bars.push_back(&b);
            assert(bars.size() == 3 && bars[0]->x == 634 && bars[1]->x == 656.5f && bars[0]->rgba[2] > 0.8f && bars[1]->rgba[0] > 0.6f && bars[2]->rgba[0] == 0.5f);
        }
        std::vector<uint8_t> gray(18 + 4, 0);
        gray[2] = 3, gray[12] = 2, gray[14] = 2, gray[16] = 8, gray[17] = 0x20, gray[18] = 200;
        assert(tga_decode(gray).rgba[3] == 200 && tga_decode(gray).rgba[0] == 200);
    }
    {  // number keys take the weapon with that itemIndex (an engineer's kit), and the side a hit comes from
        std::vector<std::pair<WeaponDef, Ammo>> kit(6);
        const int items[] = {3, 2, 1, 6, 5, 4};  // rifle, pistol, knife, wrench, mine, explosives
        for (size_t i = 0; i < 6; ++i) kit[i].first.item = items[i];
        assert(Game::slot_of(kit, 3) == 5 && Game::slot_of(kit, 5) == 3 && Game::slot_of(kit, 0) == 2 && Game::slot_of(kit, 6) == 6);
        // explosives and their detonator: alternate trigger, the pack's own key, or no pack left
        kit[5].first.bounce = true, kit[5].first.ttl = 240, kit[5].second.rounds = 1;
        kit.push_back({}), kit[6].first.item = 11, kit[6].first.detonates = true;
        kit[5].second.unlimited = false;
        const Ammo one = kit[5].second;
        Ammo none = one;
        none.rounds = 0;
        assert(Game::charge_slot(kit, 5, one, false, -1) == 5 && Game::charge_slot(kit, 5, one, true, -1) == 6 && Game::charge_slot(kit, 5, one, false, 3) == 6);
        assert(Game::charge_slot(kit, 5, none, false, -1) == 6 && Game::charge_slot(kit, 6, {}, true, -1) == 5 && Game::charge_slot(kit, 0, one, true, -1) == 0);
        kit[5].second = none;
        assert(Game::charge_slot(kit, 6, {}, true, -1) == 6);
        kit[4].first.spent = true, kit[4].second = none, kit[0].second = none;  // the last mine laid, the rifle empty: the pistol
        assert(Game::charge_slot(kit, 4, none, false, -1) == 1 && Game::charge_slot(kit, 4, one, false, -1) == 4 && Game::slot_of(kit, 4) == 7);
        Mat4 at = rotation_ypr(90, 0, 0);
        at.m[12] = 10;
        const auto side = [&](float ahead, float right) {
            const float from[3] = {10 + ahead * at.m[8] + right * at.m[0], 1, ahead * at.m[10] + right * at.m[2]};
            return hit_side(at, from);
        };
        assert(side(5, 0) == 0 && side(5, 5) == 1 && side(0, 5) == 2 && side(-5, 0) == 4 && side(-5, -5) == 5 && side(0, -5) == 6 && side(5, -5) == 7);
    }
    // Inputs by name, or by number as a stationary machine gun gives them
    assert(player_input("c_PIMouseLookX") == JointDef::LookX && player_input("4") == JointDef::LookX && player_input("5") == JointDef::LookY);
    assert(player_input("0") == JointDef::Yaw && player_input("c_PINone") == JointDef::None && player_input("6") == JointDef::None);
    {  // magazines and reload
        WeaponDef w;
        w.mag_size = 2, w.mags = 2, w.reload = 3;
        Ammo a = Ammo::full(w);
        assert(!a.unlimited && a.rounds == 2 && a.spare == 1);
        assert(a.take(0) && a.take(0) && !a.take(0));  // empty
        a.tick(0, w);                                  // starts the reload
        assert(a.reloading(1) && !a.take(1));
        a.tick(3, w);
        assert(a.rounds == 2 && a.spare == 0 && a.take(3) && a.take(3));
        a.tick(3, w);
        assert(!a.reloading(3) && !a.take(4));  // no spare left
        assert(Ammo::full(WeaponDef{}).take(0));  // magSize 0: unlimited
        assert(!a.supply(1.5f, w));  // numOfMag 2: one spare at most; true only when a magazine is added
        assert(a.spare == 0 && a.refill == 1.5f);
        assert(a.supply(0.5f, w));
        assert(a.spare == 1 && a.refill == 0);
        assert(!a.supply(5, w));
        assert(a.spare == 1);
        a.rounds = 1, w.clip_only = true, a.reload(10, w);  // the M1 Garand's clip: only once it is empty
        assert(!a.reloading(10));
        a.rounds = 0, a.reload(10, w);
        assert(a.reloading(10));
        WeaponDef wrench;  // a healing pack: its charge comes back by floor(reloadTime) 30 times a second, up to magSize
        wrench.heals = true, wrench.mag_size = 3000, wrench.mags = 1, wrench.reload = 1.1f;
        Ammo charge = Ammo::full(wrench);
        charge.rounds = 100;
        for (int i = 0; i < 60; ++i) charge.tick(0, wrench, 1 / 60.0f);
        assert(charge.rounds >= 129 && charge.rounds <= 130 && !charge.reloading(0));
        charge.tick(0, wrench, 1000);
        assert(charge.rounds == 3000);
        WeaponDef gun;  // a vehicle gun: one magazine, no reload; a depot puts rounds back one by one
        gun.mag_size = 30, gun.mags = 1;
        Ammo g = Ammo::full(gun);
        g.rounds = 0;
        g.tick(0, gun);
        assert(!g.reloading(0) && !g.take(0));
        g.supply(2.5f, gun);
        assert(g.rounds == 2 && g.take(0));
        g.supply(100, gun);
        assert(g.rounds == 30);
    }
    {  // MemeFile reader (tools/test_meme.py test_tree, test_rejects) and the menu layout on top of it
        // table: 1 NameNode, 2 TransformNode, 3 StringData, 4 "Hud/Icon", 5 PictureNode, 6 "Sub", 7 CullNode,
        // 8 BoolData, 9 "Flag", 10 BfButtonNode, 11 SetPathAction, 12 PathNode, 13 "Layer"
        const std::string head = meme_str("MemeFile 2.0") + meme_str("dice::meme::NameNode") + meme_str("dice::meme::TransformNode") +
                                 meme_str("dice::meme::StringData") + meme_str("Hud/Icon") + meme_str("dice::meme::PictureNode") +
                                 meme_str("Sub") + meme_str("dice::meme::CullNode") + meme_str("dice::meme::BoolData") + meme_str("Flag") +
                                 meme_str("dice::meme::BfButtonNode") + meme_str("dice::meme::SetPathAction") +
                                 meme_str("dice::meme::PathNode") + meme_str("Layer") + meme_str("");
        const std::string null = meme_rec(0, 0, "");
        auto ref = [](int name) { return meme_rec(name, 0, ""); };
        auto tf = [&](float x, float y, float w, float h, const std::string& inner, const std::string& next) {
            return meme_rec(0, 2, next + meme_f(x) + meme_f(y) + meme_f(w) + meme_f(h) + inner);
        };
        auto files = [](std::map<std::string, std::string> f) {
            return [f](const std::string& n) -> std::vector<uint8_t> {
                if (!f.count(n)) throw std::runtime_error("no " + n);
                return meme_bytes(f.at(n));
            };
        };
        const std::string file = head + std::string{char(0x01), 0} + tf(90, 525, 64, 64, tf(-43, 0, 64, 64, meme_rec(4, 3, meme_u32(4) + "a.tg"), null), null);
        Meme m(files({{"Main", file}}));
        MemeObject* root = m.file("Main");
        assert(root->cls == "NameNode" && m.file("Main") == root);  // loaded once
        const MemeObject* o = root->obj("next_node");
        assert(o->cls == "TransformNode" && o->num("x") == 90 && o->num("y") == 525 && o->num("width") == 64 && !o->obj("next_node"));
        const MemeObject* i = o->obj("transformed_node");
        assert(i->num("x") == -43 && i->obj("transformed_node")->str("value") == "a.tg" && i->obj("transformed_node")->name == "Hud/Icon");
        assert(m.named("hud/icon") == i->obj("transformed_node") && m.records["TransformNode"] == 2 && m.records[""] == 2);
        assert(throws([&] { Meme(files({{"Main", meme_str("MemeFile 1.0") + meme_str("")}})).file("Main"); }));
        assert(throws([&] { Meme(files({{"Main", head + std::string{char(0x04), 0}}})).file("Main"); }));  // root class index names no class
        assert(throws([&] { Meme(files({{"Main", file.substr(0, file.size() - 3)}})).file("Main"); }));  // truncated
        assert(throws([&] { Meme(files({{"Main", head + std::string{char(0x01), 0} + meme_rec(0, 2, null + meme_f(1))}})).file("Main"); }));  // short
        assert(throws([&] { Meme(files({{"Main", head + std::string{char(0x01), 0} + tf(1, 2, 3, 4, null, null) + "xxxx"}})).file("Main"); }));  // too long
        assert(throws([&] { Meme(files({})).file("Main"); }));  // no file

        // Main: TransformNode(10, 20, 64, 32) [CullNode on 'Flag' -> picture], then TransformNode(100, 0, 64, 32) [a button
        // whose action shows Sub in Layer], then Layer. 'Flag' is used before Sub defines it (true), which loads with the
        // action's reference to Sub.
        const std::string pic = meme_rec(0, 5, null + meme_str("Menu/x_64.tga"));
        const std::string cull = meme_rec(0, 7, pic + ref(9) + meme_f(0) + meme_f(0));
        const std::string go = meme_rec(0, 11, ref(13) + ref(6) + meme_f(0) + meme_f(0) + meme_f(0) + meme_f(0) + std::string(1, '\0'));
        const std::string button = meme_rec(0, 10, null + meme_str("b.tga") + meme_str("bo.tga") + go + meme_f(50) + meme_f(20));
        const std::string main = head + std::string{char(0x01), 0} + tf(10, 20, 64, 32, cull, tf(100, 0, 64, 32, button, ref(13)));
        Meme ml(files({{"Main", main}, {"Sub", head + std::string{char(0x01), 0} + meme_rec(9, 8, "\x01")}, {"Layer", head + std::string{char(0x0c), 0} + null}}));
        MemeObject* menu = ml.file("Main");
        assert(ml.unresolved == 0 && ml.named("Flag")->cls == "BoolData" && ml.named("Flag")->num("value") == 1);
        assert(ml.file("Sub")->obj("next_node") == ml.named("Flag") && !ml.file("Layer")->obj("next_node"));
        MenuInput in;
        MenuFrame f = menu_layout(menu, in, 1600, 600);  // twice as wide: x stretched
        assert(f.quads.size() == 2 && f.quads[0].tex == "menu/texture/menu/x_64" && f.quads[1].tex == "menu/texture/b");
        assert(f.quads[0].x == 20 && f.quads[0].y == 20 && f.quads[0].w == 128 && f.quads[0].h == 32 && f.quads[1].x == 200);
        MemeObject part, variable;  // a picture named by the game's variables
        part.cls = "StringData", part.fields["value"].str = "Kits/a.tga";
        variable.cls = "VariablePictureNode", variable.fields["first_part"].obj = &part;
        assert(menu_layout(&variable, in, 800, 600).quads.at(0).tex == "menu/texture/kits/a");
        MemeObject bar, done, most;  // the loading bar, a quarter full
        done.cls = "FloatData", done.fields["value"].num = 25, most.cls = "IntData", most.fields["value"].num = 100;
        bar.cls = "BfVariablePictureFillNode", bar.fields["picture"].str = "e.tga", bar.fields["fill_picture"].str = "f.tga";
        bar.fields["data"].obj = &done, bar.fields["maximum_value"].obj = &most, bar.fields["horizontal_align"].num = 1;
        const std::vector<HudQuad> filled = menu_layout(&bar, in, 800, 600).quads;
        assert(filled.size() == 2 && filled[0].tex == "menu/texture/e" && filled[1].tex == "menu/texture/f" && filled[1].u1 == 0.25f && filled[1].w == filled[0].w / 4);
        ml.named("Flag")->fields["value"].num = 0;
        in.mouse_x = 140, in.mouse_y = 10, in.click = true;  // inside the button's 50 x 20
        f = menu_layout(menu, in, 800, 600);
        assert(f.quads.size() == 1 && f.quads[0].tex == "menu/texture/bo");  // culled picture; the mouse-over one
        assert(ml.file("Layer")->obj("next_node") == ml.file("Sub"));        // SetPathAction ran
    }
    {  // menu events and animations: a layer switched to Screen sends it PostShow (TypeEvent 14), whose action sets
       // 'Go'; that starts an animation of 'V' from 0 to 10 over 2 s; then the screen fades out over 2 s
        // table: 1 PathNode, 2 NameNode, 3 CullEventActionNode, 4 TypeEvent, 5 SetVariableAction, 6 FloatData, 7 "V",
        // 8 BfAddSubEffectNode, 9 BoolData, 10 "Go", 11 PictureNode
        const std::string head = meme_str("MemeFile 2.0") + meme_str("dice::meme::PathNode") + meme_str("dice::meme::NameNode") + meme_str("dice::meme::CullEventActionNode") +
               meme_str("dice::meme::TypeEvent") + meme_str("dice::meme::SetVariableAction") + meme_str("dice::meme::FloatData") + meme_str("V") +
               meme_str("dice::meme::BfAddSubEffectNode") + meme_str("dice::meme::BoolData") + meme_str("Go") + meme_str("dice::meme::PictureNode") +
               meme_str("");
        const std::string null = meme_rec(0, 0, "");
        auto fl = [](float v) { return meme_rec(0, 6, meme_f(v)); };
        const std::string pic = meme_rec(0, 11, null + meme_str("Menu/x_64.tga"));
        const std::string anim = meme_rec(0, 8, pic + meme_rec(7, 6, meme_f(0)) + fl(10) + fl(0) + fl(0) + fl(2) + fl(0) + meme_rec(0, 9, "\x01") +
                                                    meme_rec(10, 9, std::string(1, '\0')));
        const std::string set = meme_rec(0, 5, meme_rec(10, 0, "") + meme_rec(0, 9, "\x01"));
        const std::string on_show = meme_rec(0, 3, anim + set + meme_rec(0, 4, std::string(1, '\0') + meme_u32(14)));
        std::map<std::string, std::string> f = {{"Main", head + std::string{char(0x01), 0} + null}, {"Screen", head + std::string{char(0x02), 0} + on_show}};
        Meme m([f](const std::string& n) -> std::vector<uint8_t> {
            if (!f.count(n)) throw std::runtime_error("no " + n);
            return meme_bytes(f.at(n));
        });
        MemeObject *main = m.file("Main"), *screen = m.file("Screen");
        assert(m.unresolved == 0 && m.named("V") && m.named("Go")->num("value") == 0);
        MenuInput in;
        assert(menu_layout(main, in, 800, 600).quads.empty());  // nothing shown yet
        main->fields["next_node"].obj = screen;  // as a SetPathAction without times does
        in.now = 1;
        MenuFrame fr = menu_layout(main, in, 800, 600);  // the switch: PreWaitShow, PreShow, PostShow at once
        assert(fr.quads.size() == 1 && fr.quads[0].rgba[3] == 1 && m.named("Go")->num("value") == 1 && m.named("V")->num("value") == 0);
        in.now = 2;
        menu_layout(main, in, 800, 600);  // half its 2 s
        assert(m.named("V")->num("value") == 5 && m.named("Go")->num("value") == 1);
        in.now = 3;
        menu_layout(main, in, 800, 600);  // done: the end value, go false
        assert(m.named("V")->num("value") == 10 && m.named("Go")->num("value") == 0);
        MemeObject act;  // a SetPathAction to nothing with a 2 s out time
        act.cls = "SetPathAction", act.fields["out_time"].num = 2;
        main->fields["next_node"].obj = nullptr, main->fields["set_by"].obj = &act;
        in.now = 4;
        fr = menu_layout(main, in, 800, 600);
        assert(fr.quads.size() == 1 && fr.quads[0].rgba[3] == 0.5f);  // half faded out
        in.now = 6;
        assert(menu_layout(main, in, 800, 600).quads.empty() && in.paths[main].old == nullptr);
        assert(menu_sound_patch("Sound/PlayMenuOk") == 5 && menu_sound_patch("Sound/PlayMenuHighLight") == 8 && menu_sound_patch("Exit/Exit") == -1);
    }
    {

        // .dif: header lines padded with tabs, then code, left, width, right, top, x0 y0 x1 y1
        DifFont d = dif_parse("header\t\t\n2\nface name\n256\n64\n8\nglyphs\n2\n32\t0\t1\t2\t0\t0\t0\t1\t1\n65\t0\t5\t1\t7\t10\t0\t15\t7\r\n",
                              "font/x");
        assert(d.tex_h == 64 && d.line == 8 && d.ascent == 7 && d.glyphs['A'].width == 5 && d.glyphs['A'].x1 == 15 && d.glyphs[' '].right == 2);
        assert(throws([] { dif_parse("nothing\n", "font/x"); }));

        // a list box the game fills (TransformNode(100, 100, 200, 100) [list 'L', rows 10 high], then a button at the
        // top left calling L/Start): a click on a row selects it and calls the focus action, the button its function
        std::vector<std::unique_ptr<MemeObject>> objs;
        auto obj = [&](const std::string& cls, const std::string& name, std::map<std::string, double> nums) {
            objs.push_back(std::make_unique<MemeObject>());
            MemeObject* o = objs.back().get();
            o->cls = cls, o->name = name;
            for (auto& [k, v] : nums) o->fields[k].num = v;
            return o;
        };
        auto call = [&](const std::string& fn) {
            MemeObject* a = obj("CallFunctionAction", "", {});
            a->fields["function"].obj = obj("Function", fn, {});
            return a;
        };
        MemeObject* box = obj("BfNewListBoxNode", "", {{"row_height", 10}, {"scrollbar_width", 6}, {"scrollbar_offset_from_border", 4}, {"isselectable", 1},
                                                      {"select_color_red", 0}, {"select_color_green", 0.5}, {"select_color_blue", 1}, {"select_color_alpha", 1}});
        box->fields["listbox_data"].obj = obj("BfListBoxData", "L", {});
        box->fields["focus_action"].obj = call("L/Select");
        MemeObject* frame = obj("TransformNode", "", {{"x", 100}, {"y", 100}, {"width", 200}, {"height", 100}});
        frame->fields["transformed_node"].obj = box;
        MemeObject* start = obj("BfButtonNode", "", {{"width", 50}, {"height", 20}});
        start->fields["action"].obj = call("L/Start");
        frame->fields["next_node"].obj = start;
        MenuInput li;
        li.lists["L"].rows = {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j"};
        li.mouse_x = 150, li.mouse_y = 125, li.click = true;  // the second row: a row's height is left free above
        auto f = menu_layout(frame, li, 800, 600);
        const MenuInput::List& l = li.lists["L"];
        assert(l.visible == 8 && l.selected == 1 && f.calls == std::vector<std::string>{"L/Select"});
        assert(std::any_of(f.quads.begin(), f.quads.end(), [](const HudQuad& q) { return q.u0 < 0 && q.x == 102 && q.y == 122 && q.w == 180 && q.rgba[1] == 0.5f; }));
        // the scroll bar: 8 of 10 rows shown, 25 down, white
        assert(std::any_of(f.quads.begin(), f.quads.end(), [](const HudQuad& q) { return q.u0 < 0 && q.x == 290 && q.y == 125 && q.w == 6 && std::fabs(q.h - 44) < 0.01f; }));
        // the same row again within half a second: the select action; later, or a third time, the focus action
        box->fields["select_action"].obj = call("L/Take");
        for (const auto& [at, called] : {std::pair{0.3f, "L/Take"}, {0.4f, "L/Select"}, {2.0f, "L/Select"}}) li.now = at, assert(menu_layout(frame, li, 800, 600).calls == std::vector<std::string>{called});
        {  // keys: down moves the list; Enter goes to the screen, but not while a question drawn over it takes any key
            MenuInput ki;
            ki.lists["L"].rows = {"a", "b", "c"}, ki.lists["L"].selected = 0;
            MemeObject* enter = obj("CullEventActionNode", "", {});
            enter->fields["event"].obj = obj("ExtendedButtonEvent", "", {{"event_type", 1}, {"button_type", 18}});
            enter->fields["action"].obj = call("L/Enter");
            MemeObject* any = obj("CullVariableAndEventActionNode", "", {});
            any->fields["event"].obj = obj("AnyKeyEvent", "", {{"event_type", 1}});
            any->fields["variable"].obj = obj("BoolData", "Asks", {{"value", 1}});
            any->fields["action"].obj = obj("RemoveEventAction", "", {});
            MemeObject* over = obj("SplitNode", "", {});
            over->fields["split_node"].obj = enter, over->fields["next_node"].obj = any;
            enter->fields["next_node"].obj = frame;
            const auto key = [&](int k) { return ki.keys = {k}, menu_layout(over, ki, 800, 600).calls; };
            assert(key(18).empty() && key(8).empty() && ki.lists["L"].selected == 0);
            any->fields["variable"].obj->fields["value"].num = 0;
            assert(key(18) == std::vector<std::string>{"L/Enter"});
            assert(key(8) == std::vector<std::string>{"L/Select"} && ki.lists["L"].selected == 1);
            key(12), assert(ki.lists["L"].selected == 2), assert(key(8).empty()), key(6), assert(ki.lists["L"].selected == 1);
            enter->fields["next_node"].obj = nullptr;
        }
        {  // a text broken to its rectangle's width and height; a line end counts, the blank it breaks at goes
            MenuInput ti;
            ti.fonts["x.dif"] = d;  // A and the blank are 6 and 3 wide, 7 high
            MemeObject* words = obj("TextNode", "", {});
            words->fields["string"].obj = obj("StringData", "", {});
            words->fields["string"].obj->fields["value"].str = "AA AA A\nA A A A A A A A A";
            words->fields["style"].obj = obj("BfStyle", "", {});
            words->fields["style"].obj->fields["font_handle"].str = "x.dif";
            MemeObject* room = obj("TransformNode", "", {{"x", 0}, {"y", 0}, {"width", 30}, {"height", 40}});
            room->fields["transformed_node"].obj = words;
            std::map<float, int> rows;
            for (const HudQuad& q : menu_layout(room, ti, 800, 600).quads) ++rows[q.y];
            assert(rows.size() == 4 && rows.begin()->second == 4);  // "AA AA", "A", then two lines of the last; no room for a fifth
        }
        li.lists["L"].first = 0, li.click = false, li.wheel = -1;  // the wheel over it: a row on
        menu_layout(frame, li, 800, 600);
        assert(l.first == 1 && l.selected == 1);
        li.wheel = 0, li.click = true;
        li.lists["L"].first = 5;  // scrolled past the end: clamped to the last full page
        li.mouse_x = 10, li.mouse_y = 10;
        f = menu_layout(frame, li, 800, 600);
        assert(l.first == 2 && l.selected == 1 && f.calls == std::vector<std::string>{"L/Start"});

        // a row with its own columns, colour, ground and picture (the scoreboard's)
        li.lists["L"].rows = {"\tq\t7"}, li.lists["L"].columns = {25, 150}, li.lists["L"].looks = {{"i.tga", {1, 0, 0}, 0.5f}};
        f = menu_layout(frame, li, 800, 600);
        assert(std::any_of(f.quads.begin(), f.quads.end(), [](const HudQuad& q) { return q.tex == "menu/texture/i" && q.x == 110 && q.y == 109 && q.w == 16 && q.rgba[1] == 1; }));
        assert(std::any_of(f.quads.begin(), f.quads.end(), [](const HudQuad& q) { return q.u0 < 0 && q.x == 110 && q.w == 180 && q.rgba[0] == 0 && q.rgba[3] == 0.5f; }));

        // an edit box (TransformNode(10, 10, 100, 20) [BfEditNode on 'E/Name', at most 5 characters]): typing reaches it
        // only after a click in it; Left, Backspace and Enter (which runs select_action and ends the typing), Esc ends
        // it, a click outside too
        MemeObject* name = obj("StringData", "E/Name", {});
        name->fields["value"].str = "ab";
        MemeObject* edit = obj("BfEditNode", "", {{"max_characters", 5}});
        edit->fields["string"].obj = name;
        edit->fields["select_action"].obj = call("E/Done");
        MemeObject* field = obj("TransformNode", "", {{"x", 10}, {"y", 10}, {"width", 100}, {"height", 20}});
        field->fields["transformed_node"].obj = edit;
        MenuInput ei;
        ei.typed = "xy";
        menu_layout(field, ei, 800, 600);
        assert(name->str("value") == "ab" && !ei.focus);
        ei.typed.clear(), ei.mouse_x = 20, ei.mouse_y = 15, ei.click = true;
        menu_layout(field, ei, 800, 600);
        assert(ei.focus == edit && ei.caret == 2);
        ei.click = false, ei.typed = "cdefg";
        menu_layout(field, ei, 800, 600);
        assert(name->str("value") == "abcde" && ei.caret == 5);  // max_characters
        ei.typed.clear(), ei.keys = {5, 15};
        menu_layout(field, ei, 800, 600);
        assert(name->str("value") == "abce" && ei.caret == 3);
        ei.keys = {18};
        f = menu_layout(field, ei, 800, 600);
        assert(f.calls == std::vector<std::string>{"E/Done"} && !ei.focus);
        ei.keys = {15};  // no longer focused
        menu_layout(field, ei, 800, 600);
        assert(name->str("value") == "abce");
        ei.keys.clear(), ei.click = true;
        menu_layout(field, ei, 800, 600);
        ei.click = false, ei.keys = {2};
        f = menu_layout(field, ei, 800, 600);
        assert(!ei.focus && f.calls.empty());
        ei.keys.clear(), ei.click = true;
        menu_layout(field, ei, 800, 600);
        ei.mouse_x = 500;
        menu_layout(field, ei, 800, 600);
        assert(!ei.focus);

        // a number box takes digits only and keeps its number within its limits, whatever is on screen meanwhile
        MemeObject* port = obj("IntData", "E/Port", {{"value", 14567}});
        MemeObject* digits = obj("BfEditNodeInt", "", {{"min_value", 0}, {"max_value", 65535}});
        digits->fields["int"].obj = port;
        field->fields["transformed_node"].obj = digits;
        ei = {}, ei.mouse_x = 20, ei.mouse_y = 15, ei.click = true;
        menu_layout(field, ei, 800, 600);
        ei.click = false, ei.keys = {15}, ei.typed.clear();
        menu_layout(field, ei, 800, 600);
        assert(port->num("value") == 1456 && ei.number == "1456");
        ei.keys.clear(), ei.typed = "x89";
        menu_layout(field, ei, 800, 600);
        assert(ei.number == "14568" && port->num("value") == 14568);
        ei.typed.clear(), ei.keys = {15, 15, 15, 15, 15};
        menu_layout(field, ei, 800, 600);
        assert(ei.number.empty() && port->num("value") == 0);

        // sliders (TransformNode(100, 10, 46, 7) [BfSliderNode 1-4 on 'S/Skill', half a unit wide]): the cursor, a press
        // beside it, the drag with rounding, the release; the fixed one rounds up to its interval
        MemeObject* skill = obj("IntData", "S/Skill", {{"value", 2}});
        MemeObject* slide = obj("BfSliderNode", "", {{"minimum_value", 1}, {"maximum_value", 4}, {"number_visible", 0.5}});
        slide->fields["data"].obj = skill;
        slide->fields["cursor_node"].obj = obj("PictureNode", "", {});
        MemeObject* track = obj("TransformNode", "", {{"x", 100}, {"y", 10}, {"width", 46}, {"height", 7}});
        track->fields["transformed_node"].obj = slide;
        MenuInput si;
        f = menu_layout(track, si, 800, 600);
        const float cw = 0.5f * 46 / 3, room = 46 - cw;
        assert(f.quads.size() == 1 && std::fabs(f.quads[0].x - 100 - room / 3) < 0.01f && std::fabs(f.quads[0].w - cw) < 0.01f);
        si.mouse_x = 145, si.mouse_y = 12, si.click = si.down = true;  // the right end: there by widths
        menu_layout(track, si, 800, 600);
        assert(skill->num("value") == 4 && si.drag == slide);
        si.click = false, si.mouse_x = 145 - room / 3 * 2 - 2, si.mouse_y = 300;  // held, off the track: 2 units and a bit back
        menu_layout(track, si, 800, 600);
        assert(skill->num("value") == 2);
        si.down = false, si.mouse_x = 100;
        menu_layout(track, si, 800, 600);
        assert(skill->num("value") == 2 && !si.drag);
        slide->cls = "BfFixedSliderNode";
        slide->fields["minimum_value"].num = 50, slide->fields["maximum_value"].num = 400, slide->fields["number_visible"].num = 1, slide->fields["interval"].num = 5;
        skill->fields["value"].num = 1000;  // out of range: clamped
        menu_layout(track, si, 800, 600);
        assert(skill->num("value") == 400);
        si.mouse_x = 120.3f, si.mouse_y = 12, si.click = true;
        menu_layout(track, si, 800, 600);
        assert(std::fmod(skill->num("value"), 5) == 0 && skill->num("value") > 190 && skill->num("value") < 210);
    }
    {  // a thrown weapon: full strength on the trigger, by the time held on the alternate one, out of the hand after its delay
        WeaponDef w;
        w.fire_delay = 1, w.charge = 0.03f, w.hide = 0.4f;
        Ammo a;
        a.unlimited = false, a.rounds = 3;
        Windup u;
        bool began;
        float t = 0;
        const float dt = 1.0f / 60;
        const auto run = [&](bool pull, bool hold) { return t += dt, u.step(w, a, pull, hold, t, dt, 0, began); };
        assert(!run(true, false) && began && u.power == 1);
        int n = 0;
        while (!run(true, false)) assert(!began && ++n < 100);
        assert(n >= 58 && n <= 61 && u.power == 1 && u.empty_hand(w, t + 0.3f) && !u.empty_hand(w, t + 0.5f));
        u = {};
        for (int i = 0; i < 30; ++i) assert(!run(false, true) && !began);  // half a second: 15 of the original's steps
        assert(std::fabs(u.power - 0.45f) < 1e-3f && !run(false, false) && began);
        for (n = 0; !run(false, true);) assert(++n < 100);
        assert(std::fabs(u.power - 0.45f) < 1e-3f);
        u = {};
        for (int i = 0; i < 200; ++i) run(false, true);
        assert(u.power == 1);
        a.rounds = 0;
        assert(!run(true, false) && !began && u.power == 0);
        w.fire_delay = w.charge = 0;
        assert(u.step(w, a, true, false, t, dt, 0, began) && u.power == 1 && !u.step(w, a, false, true, t, dt, 0, began));
    }
    {  // camera shake: read from the states' calls, played by one state machine
        const auto st = shake_states({{"createstate", {"HitShake"}}, {"setcamerashakeroll", {"0", "4.0", "50"}}, {"setcamerashakefadeout", {"0", "5"}},
                                      {"createstate", {"Gun"}}, {"setcamerashaketimetoshake", {"0", "0.1"}}, {"setcamerashakepitch", {"0", "2", "900"}},
                                      {"setactivestate", {"Walk"}}, {"setcamerashakeupdown", {"0", "0.08", "15"}}, {"setcamerashakefadein", {"0", "0.5"}},
                                      {"setcamerashakeyaw", {"7", "1", "1"}}, {"setcamerashakeyaw", {"0"}}});
        assert(st.size() == 3 && st.at("hitshake").slot[0].turn[2][0] == 4 && !st.at("hitshake").slot[1].on && st.at("walk").slot[0].fade_in == 0.5f);
        Shaker s;
        ViewShake v;
        assert(!s.add(st, 0.02f, v));
        s.set("hitshake");
        assert(s.add(st, 0.01f, v) && std::fabs(v.turn[2] - 4 * std::sin(0.5f)) < 1e-4f && v.turn[0] == 0 && v.shift[1] == 0);
        int n = 1;
        for (; n < 100; ++n, v = {})
            if (!s.add(st, 0.01f, v)) break;
        assert(n >= 20 && n <= 23);  // 5 shares a second: gone after 0.2 s
        s.set("hitshake");
        assert(!s.add(st, 0.01f, v));  // over: only another state starts it again
        s = {}, s.set("gun");
        for (n = 0; n < 50; ++n) {  // each shot gives it its 0.1 s again
            if (n < 30) s.set("gun");
            if (!s.add(st, 0.01f, v)) break;
        }
        assert(n >= 37 && n <= 41);
        s = {}, s.set("walk"), v = {};
        assert(s.add(st, 0.1f, v) && std::fabs(v.shift[1] - 0.05f * 0.08f * std::sin(1.5f)) < 1e-5f);  // half a share a second
        for (n = 0; n < 1000; ++n) assert(s.add(st, 0.1f, v));  // no fade out: as long as the state lasts
        const Mat4 level = view(1, 2, 3, 0.5f, 0.2f), lean = view(1, 2, 3, 0.5f, 0.2f, 0.3f);
        const float top[3] = {1 + std::sin(0.5f), 3, 3 + std::cos(0.5f)};  // something above the middle goes left when the view leans right
        const auto across = [&](const Mat4& m) { return m.m[0] * top[0] + m.m[4] * top[1] + m.m[8] * top[2] + m.m[12]; };
        assert(std::fabs(across(level)) < 1e-5f && across(lean) < -0.1f);
        // A seat's view leans with its vehicle: the frame's own axes are the screen's.
        const Mat4 tilted = rotation_ypr(30, -10, 25);
        const Mat4 seat = view(0, 0, 0, std::atan2(tilted.m[8], tilted.m[10]), std::asin(tilted.m[9]), lean_of(tilted)) * tilted;
        assert(std::fabs(seat.m[0] - 1) < 1e-5f && std::fabs(seat.m[5] - 1) < 1e-5f && std::fabs(seat.m[1]) < 1e-5f);
    }
    {  // Bink sound: one picture of one 44.1 kHz stereo track (cosine), whose first coefficient is 1 on the left
        std::vector<uint8_t> f = {'B', 'I', 'K', 'i'};
        const auto put = [&](uint32_t v) { for (int i = 0; i < 4; ++i) f.push_back(static_cast<uint8_t>(v >> 8 * i)); };
        for (uint32_t v : {0u, 1u, 0u, 1u, 4u, 4u, 15u, 1u, 0u, 1u, 0u, 0x70000000u | 44100u, 0u, 60u}) put(v);
        assert(f.size() == 60);
        put(4 + 4 * 100), put(7680);
        // two bits left out, then 5 bits of power (1), 23 of value (1 << 22) and the sign
        put(1u << 2 | 1u << (2 + 5 + 22)), f.resize(60 + 8 + 4 * 100);
        BinkAudio song(f);
        std::vector<float> wave;
        assert(song.rate == 44100 && song.channels == 2 && song.next(wave) && !song.next(wave) && wave.size() >= 3840 && wave.size() % 3840 == 0);
        const float one = 2 / (std::sqrt(2048.0f) * 32768);
        assert(std::fabs(wave[0] - one) < 1e-9f && std::fabs(wave[3838] - one) < 1e-9f && wave[1] == 0);
        song.rewind(), wave.clear();
        assert(song.next(wave) && std::fabs(wave[0] - one) < 1e-9f);
        std::minstd_rand rng(1);
        for (int k = 0; k < 200; ++k) {  // damaged files: an error or noise, never a read outside
            std::vector<uint8_t> bad = f;
            for (int i = 0; i < 40; ++i) bad[(i < 4 ? 4 : 60) + rng() % (i < 4 ? 56 : bad.size() - 60)] = static_cast<uint8_t>(rng());
            if (k % 4 == 0) bad.resize(rng() % bad.size());
            try {
                BinkAudio b(bad);
                for (int i = 0; i < 4 && b.next(wave); ++i) wave.clear();
            } catch (const std::runtime_error&) {
            }
        }
    }
    {  // profiles (profiles.md): Settings/Profile.con names the current one; the menu's Profile/... calls list, use,
       // create and delete them; the profile panel (Profile/ShowMainProfile) is shown until one is used
        namespace fs = std::filesystem;
        const fs::path st = fs::temp_directory_path() / "obf_profiles_test" / "Settings", pr = st / "Profiles";
        fs::remove_all(st.parent_path());
        fs::create_directories(pr / "Default" / "Controls");
        fs::create_directories(pr / "Some_Body" / "Controls");
        fs::create_directories(pr / "Custom");
        {  // the music a mod names, whatever the case on disk, and how loud
            const fs::path game = st.parent_path() / "game", mod = game / "Mods" / "m";
            fs::create_directories(mod / "Music");
            std::ofstream(mod / "Init.con") << "Game.setMenuMusicFilename \"music/song.bik\"\nGame.setLoadMusicFilename \"../m/music/song.bik\"\n";
            std::ofstream(mod / "Music" / "Song.bik") << "x";
            assert(music_file(game.string(), "m", "game.setMenuMusicFilename") == mod / "Music" / "Song.bik");
            assert(fs::equivalent(folder_in(game.string(), "mods/M/"), mod) && folder_in(game.string(), "Mods/none") == game / "Mods" / "none");
            assert(music_file(game.string(), "m", "game.setLoadMusicFilename").empty() && music_file(game.string(), "none", "game.setMenuMusicFilename").empty());
            Profiles p;
            p.settings = st, p.load(), p.current = "Custom";
            std::ofstream(pr / "Custom" / "Sound.con") << "game.setMasterVolume 50\ngame.setMenuMusicVolume 50\ngame.setMusicOnOff 1\n";
            assert(music_volume(p) == 0.25f);
            std::ofstream(pr / "Custom" / "Sound.con") << "game.setMusicOnOff 0\n";
            assert(music_volume(p) == 0);
            fs::remove(pr / "Custom" / "Sound.con");
        }
        std::ofstream(st / "Profile.con", std::ios::binary) << "rem ** Some_Body **\ngame.setProfile \"Some_Body\"";
        std::ofstream(pr / "Default" / "GeneralOptions.con", std::ios::binary) << "PlayerName=\ngame.setConnection 2\n";
        std::ofstream(pr / "Some_Body" / "GeneralOptions.con", std::ios::binary) << "rem *** Generated ***\r\n\r\ngame.setPlayerName \"Ann Example\"\r\ngame.setConnection 4\r\n";
        std::ofstream(pr / "Some_Body" / "Controls" / "Air.con", std::ios::binary) << "rem air\n";
        std::ofstream(pr / "Custom" / "GeneralOptions.con", std::ios::binary) << "game.setPlayerNameColor 1\ngame.setPlayerName Bob\n";
        {  // CREATE GAME: levels by game type, the two lists, and the server asked for
            Vfs v;
            for (const char* f : {"alpha/conquest.con", "alpha/coop.con", "beta/conquest.con", "gamma/tdm.con", "gamma/other.con", "delta/menu/conquest.con"}) v.add(std::string("bf1942/levels/") + f, bytes("rem\n"));
            v.add("bf1942/levels/beta/menu/init.con", bytes("game.setServerInfoIcon b.tga\n"));
            const std::map<std::string, std::string> words = {{"ALPHA", "Zeta"}, {"BETA", ""}};
            HostGame h;
            h.find(v, words, "BF1942");
            assert(h.levels.size() == 3 && h.levels[0].folder == "alpha" && h.levels[1].name == "beta" && h.modes == (std::vector<std::string>{"conquest", "coop", "tdm"}));
            const std::vector<std::pair<const char*, int>> vars = {{"Host/Create/MaxPlayers", 4}, {"Host/Create/NrOfRounds", 4}, {"Host/Create/Dedicated", 3}, {"Host/Create/ServerName", 2}, {"Host/Create/Password", 2}, {"Host/Create/GameType", 4}};
            std::string file = meme_str("MemeFile 2.0") + meme_str("dice::meme::DataListData") + meme_str("dice::meme::StringData") + meme_str("dice::meme::BoolData") + meme_str("dice::meme::IntData");
            for (const auto& [name, cls] : vars) file += meme_str(name);
            file += meme_str("") + std::string{char(0x01), 0};
            for (size_t i = 0; i < vars.size(); ++i) file += meme_rec(static_cast<int>(5 + i), vars[i].second, vars[i].second == 3 ? std::string("\x01") : meme_u32(0));
            file += meme_rec(0, 0, "");
            Meme m([file](const std::string&) { return meme_bytes(file); });
            m.file("Data");
            Profiles p;
            p.settings = st;
            std::ofstream(st / "ServerSettings.con") << "game.serverName \"Old one\"\ngame.serverDedicated 1\ngame.serverNumberOfRounds -1\ngame.serverPunkBuster 0\n";
            std::map<std::string, MenuInput::List> lists;
            const auto call = [&](const char* c) { return host_call(std::string("Host/") + c, h, p, m, lists, words); };
            assert(call("Create/InitCreateGame") && !call("Create/Other") && !host_call("Join/X", h, p, m, lists, words));
            MenuInput::List &open = lists["Host/Create/LevelsList"], &chosen = lists["Host/Create/SelectedLevelsList"];
            assert(open.rows == (std::vector<std::string>{"\tZeta", "\tbeta"}) && open.looks[1].icon == "b.tga" && lists["Host/Create/GameTypeList"].selected == 0);
            assert(m.named("Host/Create/ServerName")->str("value") == "Old one" && m.named("Host/Create/Dedicated")->num("value") == 0 && m.named("Host/Create/MaxPlayers")->num("value") == 32);
            assert(call("Lan/HostLanGame") && h.error == "ERROR_SERVER_LIST" && h.args.empty());
            call("Create/AddLevel"), call("Create/AddLevel"), call("Create/AddLevel");  // the third has nothing to take
            assert(open.rows.empty() && chosen.rows == (std::vector<std::string>{"\tZeta", "\tbeta"}) && chosen.selected == 1);
            call("Create/MoveUpLevelsList"), call("Create/MoveUpLevelsList");
            m.named("Host/Create/ServerName")->fields["value"].str = "My \"game\"\n";
            assert(call("Lan/HostLanGame") && h.error.empty() && h.args[0] == "beta" && h.args.back() == "--no-bots");
            const auto after = [&](const char* o) { return *(std::find(h.args.begin(), h.args.end(), o) + 1); };
            assert(after("--mode") == "conquest" && after("--name") == "My game" && after("--rounds") == "-1" && after("--max-players") == "32");
            const auto maps = read_maplist(after("--maplist"));
            assert(maps.size() == 2 && maps[0] == (std::array<std::string, 3>{"beta", "conquest", "bf1942"}) && maps[1][0] == "alpha");
            const std::string kept = p.setting("ServerSettings.con");
            assert(con_arg(kept, "game.serverName") == "My game" && con_arg(kept, "game.serverPunkBuster") == "0" && con_arg(kept, "game.serverNumberOfRounds") == "-1");
            m.named("Host/Create/Password")->fields["value"].str = "a b";
            assert(call("Lan/HostLanGame") && h.error == "ERROR_PASSWORD" && h.args.empty());
            lists["Host/Create/GameTypeList"].selected = 2, call("Create/SelectGameType");
            assert(open.rows == std::vector<std::string>{"\tgamma"} && chosen.rows.empty() && m.named("Host/Create/GameType")->num("value") == 3);
            fs::remove(st / "ServerSettings.con"), fs::remove(st / "maplist.con");
        }
        assert(con_arg("  GAME.setprofile  \"X Y\"\r\n", "game.setProfile") == "X Y" && con_arg("game.setProfileZ 1", "game.setProfile").empty());

        // the menu's data: Profile/ProfileName, Options/General/PlayerName, Profile/ShowMainProfile, ShowProfileError
        // table: 1 DataListData, 2 StringData, 3 BoolData, 4 IntData, 5-8 their names
        const std::string head = meme_str("MemeFile 2.0") + meme_str("dice::meme::DataListData") + meme_str("dice::meme::StringData") +
                                 meme_str("dice::meme::BoolData") + meme_str("dice::meme::IntData") + meme_str("Profile/ProfileName") +
                                 meme_str("Options/General/PlayerName") + meme_str("Profile/ShowMainProfile") + meme_str("Profile/ShowProfileError") + meme_str("");
        const std::string data = head + std::string{char(0x01), 0} + meme_rec(5, 2, meme_u32(4) + "ABCD") + meme_rec(6, 2, meme_u32(1) + "P") +
                                 meme_rec(7, 3, "\x01") + meme_rec(8, 4, meme_u32(0)) + meme_rec(0, 0, "");
        Meme m([data](const std::string&) { return meme_bytes(data); });
        m.file("Data");
        auto str = [&](const char* v) { return m.named(v)->str("value"); };
        Profiles p;
        p.settings = st;
        MenuInput::List list;
        assert(profile_call("Profile/InitProfile", p, m, list) && !profile_call("Profile/Other", p, m, list));
        assert(p.current == "Some_Body" && p.list.size() == 2 && p.list[0].folder == "Custom" && p.list[0].player == "Bob");  // Default not listed
        assert(list.rows == (std::vector<std::string>{"Bob\tCustom", "Ann Example\tSome Body"}) && list.selected == 1);
        assert(str("Profile/ProfileName") == "Some Body" && str("Options/General/PlayerName") == "Ann Example");
        assert(m.named("Profile/ShowMainProfile")->num("value") == 1);  // the start: the profile panel
        list.selected = 0;
        profile_call("Profile/SelectProfile", p, m, list);
        assert(str("Profile/ProfileName") == "Custom" && str("Options/General/PlayerName") == "Bob");

        // a new profile: invalid names refused; a valid one copies the current profile and points Settings at it
        profile_call("Profile/NewProfile", p, m, list);
        assert(str("Profile/ProfileName").empty() && str("Options/General/PlayerName").empty());
        m.named("Profile/ProfileName")->fields["value"].str = "../x";
        profile_call("Profile/UseProfile", p, m, list);
        assert(m.named("Profile/ShowProfileError")->num("value") == 1 && m.named("Profile/ShowMainProfile")->num("value") == 1);
        assert(!fs::exists(st.parent_path() / "x") && p.current == "Some_Body");
        m.named("Profile/ProfileName")->fields["value"].str = "New One";
        m.named("Options/General/PlayerName")->fields["value"].str = "Carl \"Q\"";
        profile_call("Profile/UseProfile", p, m, list);
        assert(m.named("Profile/ShowMainProfile")->num("value") == 0 && p.current == "New_One" && list.rows.size() == 3 && list.selected == 1);
        auto slurp = [&](const fs::path& f) {
            std::ifstream in(f, std::ios::binary);
            return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        assert(slurp(pr / "New_One" / "Controls" / "Air.con") == "rem air\n");  // copied from Some_Body
        assert(slurp(pr / "New_One" / "GeneralOptions.con") == "rem *** Generated ***\n\ngame.setPlayerName \"Carl Q\"\ngame.setConnection 4\n");
        assert(slurp(st / "Profile.con") == "rem ** New_One **\ngame.setProfile \"New_One\"");
        assert(slurp(st / "Sound.con") == "rem ** New_One **\nrun Profiles/New_One/Sound.con\n" && !fs::exists(st / "Sound.con.obf-tmp"));

        // options: lines replaced (any case, line ends kept) or added; only in the current, listed profile
        std::ofstream(pr / "New_One" / "SinglePlayerSettings.con", std::ios::binary) << "rem x\r\ngame.setskirmishaiskill 2\r\nGame.setCampaignAiSkill 3\r\n";
        assert(p.set_options("SinglePlayerSettings.con", {{"Game.setSkirmishAiSkill", "4"}, {"Game.setSavedSkirmishMap", "Wake"}}));
        assert(slurp(pr / "New_One" / "SinglePlayerSettings.con") == "rem x\r\nGame.setSkirmishAiSkill 4\r\nGame.setCampaignAiSkill 3\r\nGame.setSavedSkirmishMap Wake\n");
        std::string map;
        skirmish_load(p, m, map);
        assert(map == "Wake");
        p.current = "../Profiles/New_One";
        assert(p.options("SinglePlayerSettings.con").empty() && !p.set_options("SinglePlayerSettings.con", {}));
        p.current = "New_One";

        // a file that is there and cannot be read is left alone: written, it would lose every other line
        const fs::path locked = pr / "New_One" / "GeneralOptions.con";
        const std::string before = slurp(locked);
        fs::permissions(locked, fs::perms::none);
        if (!std::ifstream(locked)) {  // root and Windows read it all the same
            assert(!p.set_options("GeneralOptions.con", {{"game.setConnection", "1"}}) && !p.use("New One", "Dan").empty());
            fs::permissions(locked, fs::perms::owner_all);
            assert(slurp(locked) == before);
        }
        fs::permissions(locked, fs::perms::owner_all);
        assert(p.set_options("Fresh.con", {{"a", "1"}}) && slurp(pr / "New_One" / "Fresh.con") == "a 1\n");  // a missing one is made

        {  // the keys: read, changed as the menu does, and written among the lines that stay
            const std::string air = "rem x\nControlMap.create AirPlayerInputControlMap\nControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_W IDKey_S\n"
                                    "ControlMap.addAxisToAxisMapping c_PIPitch IDFMouse IDAxis_1 1\nControlMap.addKeysToAxisMapping c_PIPitch IDFKeyboard IDKey_ArrowUp IDKey_ArrowDown 1\n"
                                    "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_0 c_CMPushAndHold\nControlMap.addKeysToAxisMapping c_PICameraX IDFKeyboard IDKey_Numpad6 IDKey_Numpad4\n"
                                    "game.setAirMouseInvert 1\n";
            const std::string common = "ControlMap.create defaultGameControlMap\nControlMap.addKeyToTriggerMapping c_GIInGameMenu IDFKeyboard IDKey_Enter c_CMNonRepetive\nControlMap.addKeyToTriggerMapping c_GISayAll IDFKeyboard IDKey_K c_CMNonRepetive\n"
                                       "ControlMap.create defaultPlayerInputControlMap\nControlMap.addKeyToTriggerMapping c_PISayAll IDFKeyboard IDKey_K c_CMNonRepetive\n";
            const std::string infantry = "ControlMap.create defaultPlayerInputControlMap\nControlMap.addAxisToTriggerMapping c_PINextItem c_PIPrevItem IDFMouse IDAxis_2\n";
            const std::string files[4] = {common, infantry, "", air};
            KeyMap k;
            k.load(files);
            assert(k.keys[0][43] == "IDKey_W" && k.keys[0][44] == "IDKey_S" && k.keys[0][47] == "Mouse_IDAxis_1" && k.keys[1][48] == "IDKey_ArrowDown" && k.keys[0][63] == "Mouse_IDButton_0");
            assert(k.keys[0][2] == "IDKey_K" && k.keys[0][60] == "IDKey_Enter" && k.keys[0][16] == "MWheelUp" && k.keys[0][17] == "MWheelDown");
            bool clash[2][KeyMap::kActions];
            k.conflicts(4, clash);
            assert(std::none_of(&clash[0][0], &clash[0][0] + 2 * KeyMap::kActions, [](bool b) { return b; }));
            k.set(2, false, "IDKey_W");
            k.conflicts(4, clash);
            assert(clash[0][2] && clash[0][43] && !clash[0][44]);
            k.conflicts(2, clash);
            assert(!clash[0][2]);  // the infantry has no W here
            KeyMap again;
            const std::string kept[4] = {k.saved(0, common), k.saved(1, infantry), k.saved(2, ""), k.saved(3, air)};
            again.load(kept);
            for (int alt : {0, 1})
                for (int i = 0; i < KeyMap::kActions; ++i) assert(again.keys[alt][i] == k.keys[alt][i]);
            assert(kept[0].find("c_GISayAll IDFKeyboard IDKey_W") != std::string::npos && kept[2].find("ControlMap.create LandSea") != std::string::npos);
            assert(kept[3].find("c_PICameraX IDFKeyboard IDKey_Numpad6 IDKey_Numpad4\ngame.setAirMouseInvert 1\n") != std::string::npos && kept[3].find("c_PIPitch IDFMouse IDAxis_1 1\n") != std::string::npos);
            Controls c;
            c.parse(kept[3]);
            assert(c.held("airplayerinputcontrolmap", "c_pisayall", [](const std::string& key) { return key == "w"; }));
            k.set(47, false, "IDKey_I");  // off the axis: its other way is empty until it has a key
            assert(k.keys[0][48].empty());
            k.set(48, false, "Mouse_IDAxis_0");
            assert(k.keys[0][47] == "Mouse_IDAxis_0" && k.keys[0][48] == "Mouse_IDAxis_0");
            k.set(63, true, "Mouse_IDButton_0");  // the same twice stays once
            assert(k.keys[0][63] == "Mouse_IDButton_0" && k.keys[1][63].empty());
            k.set(63, false, ""), k.set(63, true, "Mouse_IDButton_3");  // no primary: it becomes that
            assert(k.keys[0][63] == "Mouse_IDButton_3" && k.keys[1][63].empty());
            k.set(43, false, "Mouse_IDButton_4");
            assert(k.saved(3, air).find("addButtonAndKeyToAxisMapping c_PIThrottle IDFMouse IDButton_4 IDFKeyboard IDKey_S\n") != std::string::npos);
        }
        {  // the video options: what the game takes of them; the presets and the defaults
            const std::string own = "game.setGameDisplayMode 1280 720 32 60\ngame.setShadows 1\ngame.setMenuViewdistance 80\ngame.setEffectsQuality 2\ngame.setPerformance 0\n";
            std::ofstream(pr / "New_One" / "Video.con") << own;
            fs::create_directories(st / "Default");
            std::ofstream(st / "Default" / "VideoLow.con") << "game.setGameDisplayMode 800 600 16 0\ngame.setShadows 0\ngame.setPerformance 1\n";
            std::ofstream(pr / "Default" / "Video.con") << "game.setShadows 1\ngame.setPerformance 3\n";
            const std::string names = meme_str("MemeFile 2.0") + meme_str("dice::meme::DataListData") + meme_str("dice::meme::BoolData") + meme_str("dice::meme::IntData") +
                                      meme_str("Options/Video/Shadows") + meme_str("Options/Video/Performance") + meme_str("");
            const std::string vars = names + std::string{char(0x01), 0} + meme_rec(4, 2, "\x01") + meme_rec(5, 3, meme_u32(3)) + meme_rec(0, 0, "");
            Meme v([vars](const std::string&) { return meme_bytes(vars); });
            v.file("Data");
            double &shadows = v.named("Options/Video/Shadows")->fields["value"].num, &performance = v.named("Options/Video/Performance")->fields["value"].num;
            MenuInput::List modes;
            modes.rows = {"800x600x32", "1280x720x32"};
            assert(options_call("Options/Video/LoadVideoOptions", p, v, modes) && modes.selected == 1 && shadows == 1 && performance == 0);
            performance = 1;
            assert(options_call("Options/Video/ChangeVideoPerformance", p, v, modes) && shadows == 0 && modes.selected == 1);
            performance = 0;
            assert(options_call("Options/Video/ChangeVideoPerformance", p, v, modes) && shadows == 1 && performance == 0);  // custom's own came back
            shadows = 0, modes.selected = 0;
            assert(options_call("Options/Video/SaveVideoOptions", p, v, modes));
            const Look l = look_of(p);
            assert(l.width == 800 && l.height == 600 && !l.shadows && l.mirrors && l.view == 0.8f && l.effects == 0.5f);
            assert(options_call("Options/Video/DefaultVideoOptions", p, v, modes) && performance == 3 && look_of(p).shadows && look_of(p).width == 800);
            assert(p.current == "New_One" && p.list.size() == 3 && !options_call("Options/Video/Other", p, v, modes));
        }

        // delete: Custom, Default and the current profile are kept; another listed one goes
        list.selected = 0;  // Custom
        profile_call("Profile/DeleteProfile", p, m, list);
        assert(fs::exists(pr / "Custom") && !p.remove("Default") && !p.remove("New_One") && !p.remove("../Settings"));
        list.selected = 2;  // Some Body
        profile_call("Profile/DeleteProfile", p, m, list);
        assert(!fs::exists(pr / "Some_Body") && fs::exists(pr / "New_One") && p.list.size() == 2 && list.rows.size() == 2);
        fs::remove_all(st.parent_path());
    }
    // A Bink picture of 8 x 8: each plane one block of one colour. A cut file, or one of another kind, is refused.
    {
        std::vector<uint8_t> f(44 + 8, 0);
        const auto word = [&](size_t at, uint32_t v) {
            for (int i = 0; i < 4; ++i) f[at + static_cast<size_t>(i)] = static_cast<uint8_t>(v >> (8 * i));
        };
        std::memcpy(f.data(), "BIKi", 4), word(8, 1), word(20, 8), word(24, 8), word(28, 30), word(32, 1), word(44, 53);
        f[48] = 0, f.resize(52), word(44, 52);
        std::vector<bool> bits(32, false);
        const auto put = [&](uint32_t v, int n) {
            for (int i = 0; i < n; ++i) bits.push_back(v >> i & 1);
        };
        for (uint32_t colour : {200u, 90u, 160u}) {  // Y, V, U
            put(0, 4), put(0, 4);                     // trees: types, those of big blocks
            for (int i = 0; i < 17; ++i) put(0, 4);   // colours
            for (int i = 0; i < 4; ++i) put(0, 4);    // patterns, moves, runs
            put(1, 10), put(1, 1), put(6, 4);         // one block, filled
            put(0, 9), put(1, 10), put(1, 1), put(colour >> 4, 4), put(colour & 15, 4);
            for (int n : {10, 10, 10, 10, 10, 10}) put(0, n);
            while (bits.size() % 32 != 0) bits.push_back(false);
        }
        for (size_t i = 0; i < bits.size(); i += 8) {
            uint8_t b = 0;
            for (size_t k = 0; k < 8; ++k) b = static_cast<uint8_t>(b | bits[i + k] << k);
            f.push_back(b);
        }
        BinkVideo v(f);
        assert(v.width == 8 && v.height == 8 && v.fps == 30 && v.pictures() == 1 && v.next() && !v.next());
        assert(v.plane(0).now[63] == 200 && v.plane(1).now[0] == 160 && v.plane(2).now[0] == 90);
        const std::vector<uint8_t> px = v.rgba();
        assert(px.size() == 256 && px[2] > px[1] && px[1] > px[0] && px[3] == 255);  // blue most, red least
        const auto refused = [](std::vector<uint8_t> file) {
            try {
                BinkVideo bad(std::move(file));
                while (bad.next()) {}
            } catch (const std::runtime_error&) { return true; }
            return false;
        };
        std::vector<uint8_t> other = f, cut(f.begin(), f.begin() + 46), junk = f;
        other[3] = 'b';
        for (size_t i = 56; i < junk.size(); ++i) junk[i] = 0xff;
        assert(refused(other) && refused(cut) && refused(junk));
    }
    std::puts("engine tests ok");
    return 0;
}
