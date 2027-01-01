#include "replica.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>

namespace obf::net {

namespace {

// The two directions of one layout: every layout below is written once, for a stream that reads or writes in place.
struct In {
    static constexpr bool reading = true;
    BitReader& r;
    template <class T> void u(T& v, int n) { v = static_cast<T>(r.u(n)); }
    template <class T> void s(T& v, int n) { v = static_cast<T>(r.s(n)); }
    void f32(float& v) { v = r.f32(); }
    void sf(float& v, int n) { v = r.sfloat(n); }
    void quat(std::array<float, 4>& q, int n) { q = r.quat(n); }
    void cvec(Vec& v, float scale, const Vec& base, bool narrow = false) { v = r.cvec(scale, base, narrow); }
    void raw(std::string& v, size_t n) {
        if (n * 8 > r.left()) throw std::runtime_error("bit reader: past the end");
        v.clear();
        for (size_t i = 0; i < n; ++i) v += static_cast<char>(r.u(8));
    }
};

struct Out {
    static constexpr bool reading = false;
    BitWriter& w;
    template <class T> void u(const T& v, int n) { w.u(static_cast<uint32_t>(v), n); }
    template <class T> void s(const T& v, int n) { w.s(static_cast<int32_t>(v), n); }
    void f32(const float& v) { w.f32(v); }
    void sf(const float& v, int n) { w.sfloat(v, n); }
    void quat(const std::array<float, 4>& q, int n) { w.quat(q, n); }
    void cvec(const Vec& v, float scale, const Vec& base, bool narrow = false) { w.cvec(v, scale, base, narrow); }
    void raw(const std::string& v, size_t n) {
        for (size_t i = 0; i < n; ++i) w.u(i < v.size() ? static_cast<uint8_t>(v[i]) : 0, 8);
    }
};

// Width of BitStream::readUnsigned(0, max): the smallest n with 2^n - 1 >= max + 1
constexpr int range_bits(int64_t max) {
    int n = 0;
    while ((int64_t{1} << n) - 1 < max + 1) ++n;
    return n;
}

constexpr int kAnimStateBits = 11;  // retail bf1942's state machine; shortcut: a mod with 2,047 states or more needs its own
const Vec kZero{};

// full: the control object's precision (32-bit quaternions); from: the state its position, velocity and spin are told against
template <class S, class T>
void state(S& s, const Component& c, T& e, const Vec& at, bool full, const State* from = nullptr) {
    const Vec& base = from ? from->position : at;
    const auto bit = [&](int i) { return (e.mask >> i & 1) != 0; };
    const auto number = [&](int i, int n) { if (bit(i)) s.u(e.n[static_cast<size_t>(i)], n); };
    const auto scalar = [&](int i, int n) { if (bit(i)) s.sf(e.f[static_cast<size_t>(i)], n); };
    const auto vec = [&](int i, auto& v, float scale, const Vec& zero = kZero) { if (bit(i)) s.cvec(v, scale, zero); };
    const Vec &still = from ? from->velocity : kZero, &unturned = from ? from->spin : kZero;
    const int q = full ? 32 : 16;
    switch (c.kind) {
        case Component::Body:
            s.u(e.mask, 11);
            if (bit(1)) s.cvec(e.position, 0.0005f, base);
            if (bit(0)) s.quat(e.rotation, q);
            if (c.a) {
                vec(2, e.velocity, 0.001f, still), vec(5, e.acceleration, 0.0001f), vec(3, e.spin, 0.001f, unturned);
                vec(6, e.spin_acceleration, 0.0001f), vec(8, e.friction, 0.0001f), vec(9, e.spin_friction, 0.0001f);
                number(7, 1);
            }
            if (c.b) number(4, range_bits(c.b));
            number(10, 2);
            break;
        case Component::Soldier:
            s.u(e.mask, 14), s.u(e.flag, 1);
            if (bit(0)) s.cvec(e.position, 0.001f, base);
            if (bit(2)) s.quat(e.rotation, q);
            vec(1, e.velocity, 0.001f, still), vec(9, e.acceleration, 0.0001f), vec(10, e.friction, 0.0001f);
            scalar(3, 16), scalar(4, 16);
            number(5, kAnimStateBits), number(6, kAnimStateBits), number(12, 16);
            if (c.a) number(7, range_bits(c.a));
            number(8, 32), number(11, 15), number(13, 1);
            break;
        case Component::Engine:
            s.u(e.mask, 10);
            number(0, 1), number(1, 1), number(2, 1), number(3, range_bits(c.a));
            for (int i = 4; i < 7; ++i) scalar(i, 16);
            for (int i = 7; i < 10; ++i) scalar(i, 12);
            s.u(e.n[24], 32);  // rises by one per update; the original reads and drops it
            break;
        case Component::Bundle:
            s.u(e.mask, 7);
            for (int i = 0; i < 7; ++i) scalar(i, 16);
            break;
        case Component::Firearm:
            s.u(e.mask, 2);
            for (int i = 0; i < 2; ++i) {  // sent plus one: -1 is no limit
                if (!bit(i)) continue;
                int32_t v = e.n[static_cast<size_t>(i)] + 1;
                s.u(v, range_bits((i ? c.b : c.a) + 1));
                if constexpr (S::reading) e.n[static_cast<size_t>(i)] = v - 1;
            }
            break;
        case Component::Spring:
            s.u(e.mask, 1);
            if (bit(0)) s.cvec(e.position, 0.002f, kZero, true), s.cvec(e.target, 0.002f, kZero, true);
            break;
        case Component::Projectile:
            s.u(e.mask, 8);
            if (bit(1)) s.cvec(e.position, 0.01f, base);
            if (bit(0)) s.quat(e.rotation, 12);
            number(2, 1), number(3, 1);
            if (bit(4)) s.cvec(e.target, 0.01f, base);
            number(5, 4), number(6, 8), number(7, 2);
            break;
        case Component::ControlPoint:
            s.u(e.mask, 2);
            if (bit(0)) s.s(e.n[0], 4);
            number(1, 1);
            break;
        case Component::Kit:
            s.u(e.mask, 4);
            if (bit(0)) for (auto& x : e.position) s.f32(x);
            for (int i = 1; i < 4; ++i) {
                if (!bit(i)) continue;
                int32_t v = e.n[static_cast<size_t>(i)] + (i == 2 ? 0 : 1);  // owner and team are sent plus one
                s.u(v, i == 1 ? range_bits(256) : i == 2 ? 1 : range_bits(8));
                if constexpr (S::reading) e.n[static_cast<size_t>(i)] = v - (i == 2 ? 0 : 1);
            }
            break;
        case Component::Player:
            s.u(e.mask, 24);
            number(1, range_bits(0x7f)), number(2, 1);
            for (int i = 3; i < 11; ++i) number(i, range_bits(0xff));
            if (bit(11)) s.s(e.n[11], 16);
            number(12, 1), number(14, 1), number(15, 1), number(16, range_bits(0x3ff)), number(13, range_bits(0x7f));
            if (bit(18)) s.u(e.n[18], range_bits(0x12)), s.u(e.n[17], 1);  // bit 17 is no field of its own
            for (int i = 19; i < 24; ++i) number(i, range_bits(0xff));
            s.u(e.flag, 1);
            break;
        case Component::Score:
            s.u(e.mask, 24);
            for (int i = 0; i < 24; ++i)
                if (bit(i)) s.s(e.n[static_cast<size_t>(i)], i < 22 ? 18 : 3);
            break;
        case Component::Spawns:
            s.u(e.mask, std::clamp(c.a, 0, 32));
            for (int i = 0; i < std::min(c.a, 32); ++i) {
                if (!bit(i)) continue;
                State::Group g;
                if constexpr (!S::reading) {
                    auto it = e.groups.find(i);
                    if (it != e.groups.end()) g = it->second;
                }
                s.u(g.team, 4), s.u(g.active, 1), s.u(g.x, 8), s.u(g.z, 8);
                if constexpr (S::reading) e.groups[i] = g;
            }
            break;
        case Component::Camera:
            s.u(e.mask, 4);
            if (bit(1)) s.cvec(e.position, 0.0005f, base);
            if (bit(0)) s.quat(e.rotation, 32);
            if (bit(2)) s.s(e.n[2], 8);
            number(3, 1);
            break;
        case Component::Seat: break;
        case Component::Unknown: throw std::runtime_error("object update: a component without a known layout");
    }
}

// Layout of each event: digits after u (unsigned) or s (signed) are bits, b a flag, f a float, r raw bytes, t a string
// with an 8-bit length, v a full vector. Events with branches or lengths apart from their text are in `fields`.
const char* layout(int id) {
    switch (id) {
        case kAck: case kResetMap: return "u32";
        case 3: return "s32";
        case kSimulation: return "bf";
        case kCreateMultipleObjects: return "u32u16u4";
        case kDestroyObject: case 14: return "u16";
        case kCreatePlayer: return "u3u4bu8u16u16u16u16br32";
        case kSetDefaultVehicle: case kSetVehicle: case kHandlePickup: case 38: return "u8u16";
        case kExitVehicle: case 30: return "bu8";
        case kDestroyPlayer: case 16: case kCreatePlayerAck: case 59: case 62: return "u8";
        case 13: return "tu8";
        case kConnectionType: return "u3";
        case 18: return "u8u8u8u8u8r4u3u3";
        case kChallenge: return "r10s32tr8";
        case kChallengeResponse: return "r73u32u32u32s32r32b";
        case kGameRules: return "fbbfu32u32b";
        case kWelcomeMsg: return "ts8";
        case kServerInfo: return "ttt";
        case kServerInfo2: return "t";
        case kControlPointCaptured: case kSpawnRequest: case kSetTeam: return "u8u8";
        case 39: return "u2";
        case kTimerSync: return "u32u32";
        case 48: case 49: case 50: return "u8u8u32u16u32u16u32u16u32u16u32u16u32u16u32u16u32u16u32u16u32u16";
        case 51: case kDatabaseCompleteAck: return "";
        case kDataBaseComplete: return "u16u16";
        case kSetLevel: return "r64r64u8u8u16u8u16u16u8u32u32";
        case kSessionId: return "r64";
        case kRadioMessage: return "u16bu8";
        case 60: return "u3u8";
        case 61: return "r9r64";
        default: return nullptr;
    }
}

template <class S, class T>
struct Walker {
    S& s;
    T& e;
    size_t in = 0, fn = 0, sn = 0;

    template <class V> static auto& slot(V& v, size_t i) {
        if constexpr (S::reading) {
            if (i >= v.size()) v.resize(i + 1);
        } else if (i >= v.size()) {
            throw std::runtime_error("game event: a field is missing");
        }
        return v[i];
    }
    uint32_t u(int n) { auto& v = slot(e.n, in++); s.u(v, n); return v; }
    void sign(int n) { s.s(slot(e.n, in++), n); }
    void f() { s.f32(slot(e.f, fn++)); }
    void vec() { f(), f(), f(); }
    void raw(size_t n) { s.raw(slot(e.s, sn++), n); }
    // A length field of n bits, kept only as the size of string i
    size_t length(size_t i, int n) {
        auto& t = slot(e.s, i);
        size_t len = std::min(t.size(), (size_t{1} << n) - 1);
        s.u(len, n);
        return len;
    }
    void text(int bits) { size_t n = length(sn, bits); raw(n); }

    void fields(int id) {
        switch (id) {
            case kCreateObject:
                u(32), u(16);
                if (u(1)) vec(), vec();
                return;
            case kChatFragment:
                if (u(1)) {
                    u(1);
                    uint32_t no_player = u(1);
                    u(1);
                    if (!no_player) u(8);
                    u(8);
                }
                return text(4);
            case kGameStatus:
                if (u(8) == 5) raw(5), text(8);
                return;
            case kScoreMsg: {
                uint32_t kind = u(range_bits(10));
                u(8);
                if (kind == 3 || kind == 6) u(8), u(32), u(8);
                return;
            }
            case kMap: {
                u(1);
                size_t a = length(0, 8), b = length(1, 8);
                u(8), raw(a), raw(b);
                return;
            }
            case 25:  // CheckSum: two bit lists and a sum
                for (int list = 0; list < 2; ++list)
                    for (uint32_t k = u(8); k; --k) u(1);
                u(32);
                return;
            case 43:  // PBFragment
                if (u(1)) u(32), u(16), text(16);
                return;
        }
        const char* p = layout(id);
        if (!p) throw std::runtime_error("game event: unknown id " + std::to_string(id));
        while (*p) {
            char k = *p++;
            int n = 0;
            while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0');
            if (k == 'u') u(n);
            else if (k == 's') sign(n);
            else if (k == 'b') u(1);
            else if (k == 'f') f();
            else if (k == 'r') raw(static_cast<size_t>(n));
            else text(8);
        }
    }
};

GameEvent read_event(BitReader& r) {
    GameEvent e;
    e.id = static_cast<uint8_t>(r.u(7));
    In in{r};
    Walker<In, GameEvent>{in, e}.fields(e.id);
    return e;
}

std::vector<State> read_states(BitReader& r, const Object& o, const Vec& base, bool full, const std::vector<State>* from = nullptr) {
    std::vector<State> out = o.states;
    out.resize(o.parts.size());
    In in{r};
    for (size_t i = 0; i < out.size(); ++i) state(in, o.parts[i], out[i], base, full, from && i < from->size() ? &(*from)[i] : nullptr);
    return out;
}

void write_states(BitWriter& w, const Object& o, const std::vector<State>& st, const Vec& base, bool full) {
    const Components& list = o.parts;
    if (st.size() != list.size()) throw std::runtime_error("object update: states do not match the component list");
    Out out{w};
    for (size_t i = 0; i < list.size(); ++i) state(out, list[i], st[i], base, full);
}

// The end of a length-prefixed part, checked; pos: where reading it stopped (exact) or anywhere before it.
void finish(BitReader& r, size_t end, bool exact) {
    if (r.pos() > end || (exact && r.pos() != end)) throw std::runtime_error("object update: read a wrong number of bits");
    while (r.pos() < end) r.u(static_cast<int>(std::min<size_t>(end - r.pos(), 32)));
}

Ghosts read_ghosts(BitReader& r, const Lookup& lookup) {
    Ghosts g;
    g.tick = r.u(32);
    const uint32_t count = r.u(8);
    g.has_control = r.u(1) != 0;
    Vec base{};
    if (g.has_control) {
        Control& c = g.control;
        const uint32_t size = r.u(12);
        if (size > r.left()) throw std::runtime_error("control state: past the end");
        const size_t end = r.pos() + size;
        c.input = r.s(32), c.flag = r.u(1) != 0;
        c.position = base = r.cvec(1, kZero);
        c.id = static_cast<uint16_t>(r.u(16));
        c.delta = r.u(1) != 0, c.baseline = static_cast<uint8_t>(r.u(3));
        const Object* o = lookup(c.id);
        c.known = o != nullptr;
        const auto from = o && c.delta ? o->baselines.find(c.baseline) : std::map<uint8_t, std::vector<State>>::const_iterator{};
        c.whole = o && (!c.delta || from != o->baselines.end());
        if (o) c.states = read_states(r, *o, c.delta ? kZero : base, true, c.delta && c.whole ? &from->second : nullptr);
        finish(r, end, c.known);
    }
    for (uint32_t i = 0; i < count; ++i) {
        Ghost e;
        e.kind = static_cast<Ghost::Kind>(r.u(2));
        e.id = static_cast<uint16_t>(r.u(16));
        if (e.kind == Ghost::Invalid) throw std::runtime_error("object update: kind 2");
        if (e.kind == Ghost::Update) {
            e.initial = r.u(1) != 0;
            const uint32_t size = r.u(11);
            if (size > r.left()) throw std::runtime_error("object update: past the end");
            const size_t end = r.pos() + size;
            const Object* o = lookup(e.id);
            e.known = o != nullptr;
            if (o) e.states = read_states(r, *o, base, false);
            finish(r, end, e.known);
        }
        g.list.push_back(std::move(e));
    }
    return g;
}

}  // namespace

void Action::axis(int i, float v) {
    const float k = std::isfinite(v) ? std::clamp(v / 16, -1.0f, 1.0f) : 0.0f;
    axes[static_cast<size_t>(i)] = static_cast<uint16_t>((1 + k) / 2 * 4095);  // truncated, as the original
}

Payload read_payload(const std::vector<uint8_t>& d, const Lookup& lookup, const std::function<void(const Events&)>& on_events) {
    BitReader r(d);
    Payload p;
    p.mask = static_cast<int>(r.u(6));
    if (p.mask & 1) {
        const uint32_t n = r.u(4);
        if (n) p.actions.first = r.s(32);
        for (uint32_t i = 0; i < n; ++i) {
            Action a;
            for (uint16_t& x : a.axes) x = static_cast<uint16_t>(r.u(12));
            a.buttons = r.u(32);
            p.actions.list.push_back(a);
        }
    }
    if (p.mask & 2) {
        const uint32_t n = r.u(8);
        p.events.block = static_cast<uint8_t>(r.u(5)), p.events.resent = r.u(1) != 0;
        for (uint32_t i = 0; i < n; ++i) p.events.list.push_back(read_event(r));
        if (on_events) on_events(p.events);
    }
    if (p.mask & 4) p.ghosts = read_ghosts(r, lookup);
    return p;
}

void write(BitWriter& w, const Actions& a) {
    if (a.list.size() > kActionsSent) throw std::runtime_error("actions: more in a packet than an original server takes");
    const size_t n = a.list.size();
    w.u(static_cast<uint32_t>(n), 4);
    if (n) w.s(a.first, 32);
    for (size_t i = 0; i < n; ++i) {
        for (uint16_t x : a.list[i].axes) w.u(x, 12);
        w.u(a.list[i].buttons, 32);
    }
}

void write(BitWriter& w, const GameEvent& e) {
    w.u(e.id, 7);
    Out out{w};
    Walker<Out, const GameEvent>{out, e}.fields(e.id);
}

void write(BitWriter& w, const Events& e) {
    if (e.list.size() > 255) throw std::runtime_error("game events: over 255 in a block");
    w.u(static_cast<uint32_t>(e.list.size()), 8), w.u(e.block, 5), w.u(e.resent, 1);
    for (const GameEvent& x : e.list) write(w, x);
}

void write(BitWriter& w, const Ghosts& g, const Lookup& lookup) {
    if (g.list.size() > 255) throw std::runtime_error("object updates: over 255 in a packet");
    const auto list = [&](uint16_t id) -> const Object& {
        const Object* c = lookup(id);
        if (!c) throw std::runtime_error("object update: no component list for id " + std::to_string(id));
        return *c;
    };
    w.u(g.tick, 32), w.u(static_cast<uint32_t>(g.list.size()), 8), w.u(g.has_control, 1);
    Vec base{};
    if (g.has_control) {
        const Control& c = g.control;
        BitWriter b;
        b.s(c.input, 32), b.u(c.flag, 1), b.u(0, 2);  // the reference position goes as a full vector
        for (float x : c.position) b.f32(x);
        b.u(c.id, 16), b.u(c.delta, 1), b.u(c.baseline, 3);
        base = c.position;
        write_states(b, list(c.id), c.states, c.delta ? kZero : base, true);
        if (b.bits() > 0xfff) throw std::runtime_error("control state: over 4095 bits");
        w.u(static_cast<uint32_t>(b.bits()), 12), w.append(b);
    }
    for (const Ghost& e : g.list) {
        w.u(e.kind, 2), w.u(e.id, 16);
        if (e.kind != Ghost::Update) continue;
        BitWriter b;
        write_states(b, list(e.id), e.states, base, false);
        if (b.bits() > 0x7ff) throw std::runtime_error("object update: over 2047 bits");
        w.u(e.initial, 1), w.u(static_cast<uint32_t>(b.bits()), 11), w.append(b);
    }
}

bool EventQueue::take(int seq, size_t max_bits, Events& out) {
    constexpr size_t kHeader = 14;
    if (!lost_.empty()) {  // whole or not at all
        BitWriter w;
        write(w, lost_.front());
        if (w.bits() > max_bits) return false;
        out = std::move(lost_.front());
        out.resent = true;
        lost_.pop_front();
    } else {
        if (((next_ - oldest_) & 31) >= 14) return false;
        out = {};
        size_t bits = kHeader;
        while (!waiting_.empty() && out.list.size() < 255) {
            BitWriter w;
            write(w, waiting_.front());
            if (bits + w.bits() > max_bits) break;
            bits += w.bits();
            out.list.push_back(std::move(waiting_.front()));
            waiting_.pop_front();
        }
        if (out.list.empty()) return false;
        out.block = static_cast<uint8_t>(next_);
        done_[static_cast<size_t>(next_)] = false;
        next_ = (next_ + 1) & 31;
    }
    flying_[seq] = out;
    return true;
}

void EventQueue::report(int seq, bool delivered) {
    auto it = flying_.find(seq);
    if (it == flying_.end()) return;  // that packet had no events
    if (delivered) done_[it->second.block] = true;
    else lost_.push_back(std::move(it->second));
    flying_.erase(it);
    while (oldest_ != next_ && done_[static_cast<size_t>(oldest_)]) oldest_ = (oldest_ + 1) & 31;
}

std::vector<GameEvent> EventOrder::receive(const Events& e) {
    std::vector<GameEvent> out;
    if (((e.block - next_) & 31) < 16) early_.emplace(e.block, e);  // else a repeat of one handed over
    for (auto it = early_.find(next_); it != early_.end(); it = early_.find(next_)) {
        out.insert(out.end(), it->second.list.begin(), it->second.list.end());
        early_.erase(it);
        next_ = (next_ + 1) & 31;
    }
    return out;
}

// ---- component lists ----

namespace {

using Args = std::vector<std::string>;

const Args* value(const ConObject& t, std::initializer_list<const char*> names) {  // the last one set
    for (auto it = t.props.rbegin(); it != t.props.rend(); ++it)
        for (const char* n : names)
            if (it->first == n && !it->second.empty()) return &it->second;
    return nullptr;
}

int number(const ConObject& t, const char* name, int other = 0) {
    const Args* v = value(t, {name});
    return v ? static_cast<int>(std::clamp(std::atof((*v)[0].c_str()), -1.0, 1e6)  /* -1: a magazine without limit */) : other;
}

Component component(const ConObject& t, bool root) {
    using C = Component;
    static const std::map<std::string, C::Kind> kinds = {
        {"rotationalbundle", C::Bundle}, {"wing", C::Bundle}, {"landinggear", C::Bundle}, {"floatingbundle", C::Bundle},
        {"engine", C::Engine}, {"spring", C::Spring}, {"firearms", C::Firearm}, {"handfirearms", C::Firearm}, {"kit", C::Kit},
        {"projectile", C::Projectile}, {"controlpoint", C::ControlPoint}, {"bfsoldier", C::Soldier}, {"freecamera", C::Camera},
        // known from the Mac client, in no recording yet
        {"flag", C::Unknown}, {"objective", C::Unknown}};
    const std::string type = lower(t.type);
    const int hit_points = number(t, "hasarmor") ? number(t, "maxhitpoints") : 0;
    auto it = kinds.find(type);
    const C::Kind k = it != kinds.end() ? it->second : type == "playercontrolobject" && !root ? C::Seat : C::Body;
    if (k == C::Body) return {k, number(t, "hasmobilephysics"), hit_points, {}};
    if (k == C::Soldier) return {k, hit_points, 0, {}};
    if (k == C::Engine) return {k, number(t, "setnumberofgears", 1), 0, {}};
    if (k == C::Firearm) return {k, number(t, "magsize"), number(t, "numofmag"), {}};
    return {k, 0, 0, {}};
}

struct Builder {
    const std::unordered_map<std::string, ConObject>& templates;
    std::map<std::string, std::set<std::string>> infos;  // declared networkable infos and the methods called on them
    std::vector<Components> forced;
    std::vector<const ConObject*> seats;
    int budget = 100000;  // parts walked: a template that contains itself would never end

    struct Part {
        bool unique;
        std::string name, controls;  // controls: type, inputs and limits of a turning part; empty for the others
        Component c;
    };

    const std::set<std::string>* info(const ConObject& t) const {
        const Args* v = value(t, {"setnetworkableinfo", "networkableinfo"});
        auto it = v ? infos.find((*v)[0]) : infos.end();
        return it == infos.end() ? nullptr : &it->second;
    }

    void walk(const ConObject& t, std::vector<Part>& out, bool root, int depth) {
        if (--budget < 0 || depth > 64) throw std::runtime_error("component list: " + t.name + " nests without end");
        if (const auto* inf = info(t)) {
            static const std::set<std::string> turning = {"rotationalbundle", "wing", "landinggear", "floatingbundle", "engine"};
            Part p{inf->count("setisunique") != 0, lower(t.name), "", component(t, root)};
            if (turning.count(lower(t.type))) {
                p.controls = lower(t.type);
                for (const char* m : {"setautomaticreset", "setinputtoyaw", "setinputtopitch", "setinputtoroll", "setminrotation",
                                      "setmaxrotation", "setmaxspeed", "setacceleration"}) {
                    p.controls += '|';
                    if (const Args* v = value(t, {m}))
                        for (const std::string& a : *v) p.controls += ' ' + lower(a);
                }
            }
            p.c.parts = {p.name};
            const auto same = [&](const Part& o) {
                return !o.unique && (o.name == p.name || (!p.controls.empty() && o.controls == p.controls));
            };
            auto shared = p.unique ? out.end() : std::find_if(out.begin(), out.end(), same);
            if (inf->count("setforcenetworkableid") && !root) {
                Component c = component(t, true);
                c.parts = {p.name};
                forced.push_back({std::move(c)});
            } else if (shared == out.end()) {
                out.push_back(std::move(p));
            } else if (std::vector<std::string>& names = shared->c.parts; std::find(names.begin(), names.end(), p.name) == names.end()) {
                names.push_back(p.name);
            }
        }
        for (const auto& [method, args] : t.props) {
            if (method != "addtemplate" || args.empty()) continue;
            auto it = templates.find(lower(args[0]));
            if (it == templates.end()) continue;
            if (lower(it->second.type) == "playercontrolobject") seats.push_back(&it->second);
            else walk(it->second, out, false, depth + 1);
        }
    }
};

}  // namespace

std::vector<State> fresh(const Components& parts) {
    std::vector<State> out(parts.size());
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].kind == Component::Firearm) out[i].n[0] = parts[i].a, out[i].n[1] = parts[i].b;
    return out;
}

std::vector<Components> components(const Con& con, const std::string& tmpl) {
    auto objects = con.templates.find("objecttemplate");
    if (objects == con.templates.end()) return {};
    auto top = objects->second.find(lower(tmpl));
    if (top == objects->second.end()) return {};
    Builder b{objects->second, {}, {}, {}};
    if (auto s = con.settings.find("networkableinfo"); s != con.settings.end()) {
        std::set<std::string>* active = nullptr;
        for (const auto& [method, args] : s->second) {
            if (method == "createnewinfo" && !args.empty()) {  // as object templates: the first of a name stays
                auto [it, fresh] = b.infos.emplace(args[0], std::set<std::string>{});
                active = fresh ? &it->second : nullptr;
            } else if (active) {
                active->insert(method);
            }
        }
    }
    std::vector<Components> out;
    std::vector<const ConObject*> todo{&top->second};
    for (bool root = true; !todo.empty(); root = false) {
        const ConObject* t = todo.front();
        std::vector<Builder::Part> parts;
        b.seats.clear();
        b.walk(*t, parts, root, 0);
        todo.erase(todo.begin());
        todo.insert(todo.begin(), b.seats.begin(), b.seats.end());  // a seat's own seats before its next sibling
        if (!b.info(*t)) continue;
        Components list;
        for (const Builder::Part& p : parts) list.push_back(p.c);
        out.push_back(std::move(list));
    }
    out.insert(out.end(), b.forced.begin(), b.forced.end());
    return out;
}

}  // namespace obf::net
