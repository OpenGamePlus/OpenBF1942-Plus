#include "netgame.h"

#include "cdkey.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <stdexcept>
#include <utility>

namespace obf::net {

namespace {

constexpr float kDeg = 57.29578f;
constexpr uint16_t kSpawnsId = 513, kScoreId = 514, kFirstObject = 515;  // as in the recording
constexpr size_t kPacketBits = 1000 * 8;  // the original client reads a payload into a fixed buffer of 1,024 bytes
constexpr float kAboveFeet = 1;             // a soldier's place on the network over its feet, whatever its posture; the game's is at the feet
constexpr uint32_t kAnyGroup = 127;       // a SpawnRequest of our client: wherever its side can (the original names a group)
constexpr size_t kEventBits = 250 * 8;    // of them for events, as the original
// Degrees of the two look fields of a soldier's state at full. Up / down: one unit of the axis moves it by 1 / 38 (on the
// recording); grenades thrown on a retail server at 0.24 of it leave at 21 degrees, so 85 fits; larger angles unverified.
// Sideways, counted to the left: standing still it turns its spine first, three links of 20 degrees (setTurnLeftRightAngle).
constexpr float kUpRange = 85.0f, kSpineRange = 60, kUp = kUpAxis;
const char* const kGameVersion = "v1.61";  // the original's lists leave out servers of another
const char* const kCamera = "multiplayerfreecamera";

// CreatePlayer's integers, in order
enum { kTeam, kGroup, kRemote, kNumber, kNet, kVehicle, kCameraId, kKitId, kIsBot };

uint16_t player_net(int who) { return static_cast<uint16_t>(1 + 2 * who); }
uint16_t player_camera(int who) { return static_cast<uint16_t>(2 + 2 * who); }

// Fields of each component we fill, as mask bits
uint32_t used(const Component& c) {
    switch (c.kind) {
        case Component::Body: return 0x3u | (c.a ? 0xcu : 0u) | (c.b ? 0x10u : 0u);
        case Component::Soldier: return 0x1 | 0x2 | 0x4 | 0x10 | 0x20 | 0x40 | 0x80 | 0x100 | 0x800;
        case Component::Bundle: return 0x7;
        case Component::Engine: return 0x3ff;
        case Component::Firearm: return 0x3;
        case Component::Kit: return 0xe;
        case Component::ControlPoint: return 0x3;
        case Component::Player: return 1u << 1 | 1u << 3 | 1u << 4 | 1u << 11 | 1u << 13 | 1u << 14 | 1u << 15 | 1u << 16 | 1u << 23;
        case Component::Score: return 0x3 | 1u << 8 | 1u << 9 | 1u << 10 | 0x3u << 11 | 1u << 19 | 1u << 20 | 1u << 21;
        case Component::Spawns: return c.a >= 32 ? 0xffffffffu : (1u << std::max(c.a, 0)) - 1;
        case Component::Camera: return 0x3;
        case Component::Projectile: return 0xff;
        default: return 0;
    }
}

// Those of what the player controls: whole, as recorded, for its program goes on from them. What is left out it takes
// from its own past: a turret stops with every packet, a body misses a step of its forces.
uint32_t whole(const Component& c, const State& s) {
    switch (c.kind) {
        case Component::Body: return s.flag ? 0x7ff : used(c);
        case Component::Soldier: return 0x3fff;
        case Component::Bundle: return 0x3f;
        case Component::Spring: return s.flag ? 1 : 0;
        default: return used(c);
    }
}

template <class A>
bool apart(const A& a, const A& b, float by) {
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs(a[i] - b[i]) > by) return true;
    return false;
}

// Which of the used fields differ enough to be worth sending
uint32_t changed(const Component& c, const State& a, const State& b) {
    uint32_t m = 0;
    for (size_t i = 0; i < a.n.size(); ++i)
        if (a.n[i] != b.n[i]) m |= 1u << i;
    for (size_t i = 0; i < a.f.size(); ++i)
        if (std::fabs(a.f[i] - b.f[i]) > 0.0005f) m |= 1u << i;
    const auto bit = [&](int i, bool on) { if (on) m |= 1u << i; };
    if (c.kind == Component::Body) {
        bit(0, apart(a.rotation, b.rotation, 0.0005f)), bit(1, apart(a.position, b.position, 0.005f));
        bit(2, apart(a.velocity, b.velocity, 0.02f)), bit(3, apart(a.spin, b.spin, 0.01f));
    } else if (c.kind == Component::Soldier) {
        bit(0, apart(a.position, b.position, 0.005f)), bit(1, apart(a.velocity, b.velocity, 0.02f)), bit(2, apart(a.rotation, b.rotation, 0.0005f));
    } else if (c.kind == Component::Projectile) {
        bit(0, apart(a.rotation, b.rotation, 0.001f)), bit(1, apart(a.position, b.position, 0.01f));
    } else if (c.kind == Component::Spawns) {
        for (const auto& [i, g] : a.groups) {
            auto o = b.groups.find(i);
            bit(i, o == b.groups.end() || o->second.team != g.team || o->second.active != g.active || o->second.x != g.x || o->second.z != g.z);
        }
    }
    return m & used(c);
}

// The fields of `mask` as sent; the rest stay as they last were, so that slow changes add up until they are worth it
void keep(const Component& c, State& sent, const State& now, uint32_t mask) {
    const State old = sent;
    sent = now;
    const auto bit = [&](int i) { return (mask >> i & 1) != 0; };
    for (size_t i = 0; i < sent.f.size(); ++i)
        if (!bit(static_cast<int>(i))) sent.f[i] = old.f[i];
    const bool body = c.kind == Component::Body || c.kind == Component::Projectile;
    if (!body && c.kind != Component::Soldier) return;
    if (!bit(body ? 1 : 0)) sent.position = old.position;
    if (!bit(body ? 0 : 2)) sent.rotation = old.rotation;
    if (!bit(body ? 2 : 1)) sent.velocity = old.velocity;
    if (!bit(3)) sent.spin = old.spin;
}

GameEvent make(uint8_t id, std::vector<uint32_t> n = {}, std::vector<float> f = {}, std::vector<std::string> s = {}) {
    return {id, std::move(n), std::move(f), std::move(s)};
}

// The state bits of BFSoldier, checked against the keys and the animations of the recording. 0x1f00: the recoil's steps
// left. Left out: 0x4000, seen in jumps and falls.
int32_t soldier_bits(const SoldierState& b) {
    int32_t m = std::clamp(b.recoil, 0, 31) << 8;
    const std::pair<bool, int32_t> bits[] = {{b.forward > 0, 0x1}, {b.forward < 0, 0x2}, {b.right < 0, 0x4}, {b.right > 0, 0x8},
                                             {b.parachute, 0x10}, {b.zoomed, 0x20}, {b.on_ground, 0x40}, {b.alt_held, 0x80}};
    for (auto [on, bit] : bits)
        if (on) m |= bit;
    return m;
}

int spawn_group_count(const Con& con) { return static_cast<int>(std::min<size_t>(32, spawn_group_numbers(con).size())); }

const ConObject* find_template(const Con& con, const std::string& name) {
    auto ts = con.templates.find("objecttemplate");
    if (ts == con.templates.end()) return nullptr;
    auto t = ts->second.find(lower(name));
    return t == ts->second.end() ? nullptr : &t->second;
}

// Where a player's camera waits before the first spawn
Vec waiting_place(const Con& con, int team) {
    float at[3] = {};
    if (auto s = con.settings.find("game"); s != con.settings.end())
        for (const auto& [m, a] : s->second)
            if (m == "setbeforespawncameraposition" && a.size() >= 2 && std::atoi(a[0].c_str()) == team) parse_vec3(a[1], at);
    return {at[0], at[1], at[2]};
}

int item_index(const Con& con, const std::string& weapon) {
    if (const ConObject* t = find_template(con, weapon))
        for (const auto& [k, a] : t->props)
            if (k == "itemindex" && !a.empty()) return std::clamp(std::atoi(a[0].c_str()), 0, 255);
    return 0;
}

const std::vector<Components>& lists(const Con& con, std::map<std::string, std::vector<Components>>& cache, const std::string& tmpl) {
    auto it = cache.find(tmpl);
    if (it == cache.end()) it = cache.emplace(tmpl, components(con, tmpl)).first;
    return it->second;
}

void euler(const Mat4& m, float out[3]) {  // rotation_ypr's angles
    out[0] = std::atan2(m.m[8], m.m[10]) * kDeg, out[1] = std::asin(std::clamp(-m.m[9], -1.0f, 1.0f)) * kDeg, out[2] = std::atan2(m.m[1], m.m[5]) * kDeg;
}

std::string folder(const std::string& path) {  // "bf1942/levels/berlin/" and padding -> "berlin"
    std::string s = path.substr(0, path.find('\0'));
    while (!s.empty() && s.back() == '/') s.pop_back();
    return lower(s.substr(s.rfind('/') == std::string::npos ? 0 : s.rfind('/') + 1));
}

std::string plain(const std::string& s) { return s.substr(0, s.find('\0')); }

// A player's name as others may show it: printable, at most 31 bytes
std::string clean_name(const std::string& s) {
    std::string out;
    for (char c : plain(s))
        if (static_cast<unsigned char>(c) >= 32 && c != 127 && out.size() < 31) out += c;
    return out.empty() ? "Player" : out;
}

}  // namespace

std::set<int> spawn_group_numbers(const Con& con) {
    std::set<int> all;
    if (auto s = con.settings.find("spawnpointmanager"); s != con.settings.end())
        for (const auto& [m, a] : s->second)
            if (m == "group" && !a.empty()) all.insert(std::atoi(a[0].c_str()));
    return all;
}

std::array<float, 4> to_quat(const Mat4& w) {
    const auto m = [&](int r, int c) { return w.m[c * 4 + r]; };
    float x, y, z, s;
    if (const float t = m(0, 0) + m(1, 1) + m(2, 2); t > 0) {
        const float k = std::sqrt(t + 1) * 2;
        s = k / 4, x = (m(2, 1) - m(1, 2)) / k, y = (m(0, 2) - m(2, 0)) / k, z = (m(1, 0) - m(0, 1)) / k;
    } else if (m(0, 0) > m(1, 1) && m(0, 0) > m(2, 2)) {
        const float k = std::sqrt(1 + m(0, 0) - m(1, 1) - m(2, 2)) * 2;
        s = (m(2, 1) - m(1, 2)) / k, x = k / 4, y = (m(0, 1) + m(1, 0)) / k, z = (m(0, 2) + m(2, 0)) / k;
    } else if (m(1, 1) > m(2, 2)) {
        const float k = std::sqrt(1 + m(1, 1) - m(0, 0) - m(2, 2)) * 2;
        s = (m(0, 2) - m(2, 0)) / k, x = (m(0, 1) + m(1, 0)) / k, y = k / 4, z = (m(1, 2) + m(2, 1)) / k;
    } else {
        const float k = std::sqrt(1 + m(2, 2) - m(0, 0) - m(1, 1)) * 2;
        s = (m(1, 0) - m(0, 1)) / k, x = (m(0, 2) + m(2, 0)) / k, y = (m(1, 2) + m(2, 1)) / k, z = k / 4;
    }
    return {-x, -y, -z, s};
}

Mat4 from_quat(const std::array<float, 4>& q) {
    const float x = -q[0], y = -q[1], z = -q[2], w = q[3];
    Mat4 r = Mat4::identity();
    r.m[0] = 1 - 2 * (y * y + z * z), r.m[1] = 2 * (x * y + w * z), r.m[2] = 2 * (x * z - w * y);
    r.m[4] = 2 * (x * y - w * z), r.m[5] = 1 - 2 * (x * x + z * z), r.m[6] = 2 * (y * z + w * x);
    r.m[8] = 2 * (x * z + w * y), r.m[9] = 2 * (y * z - w * x), r.m[10] = 1 - 2 * (x * x + y * y);
    return r;
}

std::vector<std::string> animation_states(const Con& con) {
    std::vector<std::string> out;
    std::set<std::string> have;
    std::string cur;
    std::vector<std::string> anims;  // of the state just made: third person ("" when missing), first person
    const auto add = [&](std::vector<std::string>& to, const std::string& path) {
        if (to.size() >= 2 || !con.vfs().has(path)) return;
        if (to.empty() && path.find("1p") != std::string::npos) to.emplace_back();
        to.push_back(path);
    };
    const auto swap = [](std::string s, const std::string& from, const std::string& to) {
        for (size_t i = 0; !from.empty() && (i = s.find(from, i)) != std::string::npos; i += to.size()) s.replace(i, from.size(), to);
        return s;
    };
    auto s = con.settings.find("animationstatemachine");
    if (s == con.settings.end()) return out;
    for (const auto& [m, a] : s->second) {
        if (m == "createstate" && !a.empty()) {
            cur = a[0], anims.clear();
            out.push_back(lower(cur)), have.insert(out.back());
        } else if (m == "addanimation" && !a.empty()) {
            add(anims, a[0]);
        } else if ((m == "copystate" && a.size() >= 5) || (m == "copystate2" && a.size() >= 2)) {
            const std::string name = lower(swap(cur, a[1], a[0]));
            if (have.count(name)) continue;
            const std::string &third = m == "copystate" ? a[2] : a[0], &first = m == "copystate" ? a[4] : a[0];
            const bool upper = lower(cur).rfind("ub_", 0) == 0;
            std::vector<std::string> own;
            for (size_t i = 0; i < anims.size(); ++i)
                if (!anims[i].empty()) add(own, swap(anims[i], a[1], i == 1 || (anims.size() == 1 && !upper) ? first : third));
            if (!anims.empty() && own.empty()) continue;
            out.push_back(name), have.insert(name);
        }
    }
    return out;
}

Action to_action(const GameInput& in, float turn, float up, bool on_foot) {
    Action a;
    a.axis(kThrottle, on_foot ? in.forward : in.throttle), a.axis(kYaw, on_foot ? in.right : in.yaw);
    a.axis(kPitch, in.pitch), a.axis(kRoll, in.roll);
    a.axis(kLookX, on_foot ? turn / turn_axis(in.forward, in.right) : in.look_x), a.axis(kLookY, on_foot ? -up / kUp : in.look_y);
    const std::pair<bool, int> keys[] = {{in.fire, kFire}, {in.jump, kJump}, {in.use, kUse}, {in.slow, kWalk}, {in.alt_fire, kAltFire},
                                         {in.reload, kReload}, {in.prone, kLie}, {in.crouch, kCrouch}};
    for (auto [on, key] : keys)
        if (on) a.press(key);
    const int slot = on_foot ? in.select : in.seat;
    if (slot >= 0 && slot < 9) a.press(kSelect1 + slot);
    return a;
}

GameInput from_action(const Action& a, const Action& prev, bool on_foot, float& turn, float& up) {
    // The rest position is 2047 of 4095, a hair under the middle
    const auto axis = [&](int i) { return a.axes[static_cast<size_t>(i)] == 2047 ? 0.0f : a.axis(i); };
    const auto stick = [&](int i, float most = 1) { const float v = axis(i); return std::fabs(v) < 0.02f ? 0.0f : std::clamp(v, -most, most); };
    const auto pressed = [&](int key) { return a.button(key) && !prev.button(key); };
    GameInput in;
    (on_foot ? in.forward : in.throttle) = stick(kThrottle), (on_foot ? in.right : in.yaw) = stick(kYaw);
    in.pitch = stick(kPitch, 16), in.roll = stick(kRoll);
    if (!on_foot) in.look_x = stick(kLookX, 16), in.look_y = stick(kLookY, 16);
    turn = on_foot ? axis(kLookX) * turn_axis(in.forward, in.right) : 0, up = on_foot ? -axis(kLookY) * kUp : 0;
    in.fire = a.button(kFire), in.jump = a.button(kJump), in.slow = a.button(kWalk), in.alt_fire = a.button(kAltFire), in.crouch = a.button(kCrouch);
    in.use = pressed(kUse), in.reload = pressed(kReload), in.prone = pressed(kLie);
    for (int i = 0; i < 9; ++i)
        if (pressed(kSelect1 + i)) in.select = in.seat = i;
    return in;
}

// ---- server ----

int GameServer::number(const std::string& tmpl) const {
    const ConObject* t = find_template(*con_, tmpl);
    return t ? t->id : 0;
}

uint16_t GameServer::create(const std::string& tmpl, const float pos[3], const float rot[3]) {
    const std::string key = lower(tmpl);
    const std::vector<Components>& ls = lists(*con_, parts_, key);
    if (ls.empty()) return 0;  // not networked: a mod's template without an info
    const uint16_t count = static_cast<uint16_t>(ls.size());
    const auto taken = [&](uint32_t id) {
        for (uint32_t i = 0; i < count; ++i)
            if (id + i > 0xffff || things_.count(static_cast<uint16_t>(id + i))) return true;
        return false;
    };
    uint32_t id = next_;
    for (int tries = 0; taken(id); ++tries) {  // ids run on; past the end they start again where free
        if (tries > 0x20000) throw std::runtime_error("network: no free object ids");
        id = id + count > 0xffff ? kFirstObject : id + 1;
    }
    for (uint16_t i = 0; i < count; ++i) things_[static_cast<uint16_t>(id + i)] = {{ls[i], fresh(ls[i])}, lower(tmpl), static_cast<uint16_t>(id)};
    next_ = id + count > 0xffff ? kFirstObject : static_cast<uint16_t>(id + count);
    Root r;
    r.tmpl = lower(tmpl), r.count = count;
    std::copy(pos, pos + 3, r.pos), std::copy(rot, rot + 3, r.rot);
    roots_[static_cast<uint16_t>(id)] = r;
    broadcast(created(static_cast<uint16_t>(id)));
    return static_cast<uint16_t>(id);
}

void GameServer::destroy(uint16_t root) {
    auto r = roots_.find(root);
    if (r == roots_.end()) return;
    // Who died aboard still hangs on the vehicle in the original client, which removes it with it and crashes when told to
    // destroy it afterwards: the body goes first
    for (Place& s : places_)
        if (s.dead && s.aboard == root) s.aboard = 0, destroy(std::exchange(s.soldier, uint16_t{0}));
    broadcast(make(kDestroyObject, {root}));
    for (int i = 0; i < r->second.count; ++i) {
        const uint16_t id = static_cast<uint16_t>(root + i);
        things_.erase(id);
        for (Peer& p : peers_) p.seen.erase(id);
    }
    roots_.erase(r);
}

GameEvent GameServer::created(uint16_t root) const {
    const Root& r = roots_.at(root);
    return make(kCreateObject, {static_cast<uint32_t>(number(r.tmpl)), root, 1}, {r.pos[0], r.pos[1], r.pos[2], r.rot[0], r.rot[1], r.rot[2]});
}

// remote: for everyone but the player itself, whose client takes the one with 0 for its own
GameEvent GameServer::player_event(size_t i, bool remote) const {
    const Place& s = places_[i];
    const int who = static_cast<int>(i);
    const bool alive = !s.dead && s.soldier;
    return make(kCreatePlayer, {static_cast<uint32_t>(s.team), 0, remote, static_cast<uint32_t>(who), player_net(who), alive ? s.soldier : player_camera(who), player_camera(who),
                                alive ? s.kit : uint16_t{0}, !s.human},
                {}, {s.name});
}

GameEvent GameServer::camera_event(size_t i) const {
    const uint16_t id = player_camera(static_cast<int>(i));
    const Vec& at = things_.at(id).o.states[0].position;
    return make(kCreateObject, {static_cast<uint32_t>(number(kCamera)), id, 1}, {at[0], at[1], at[2], 0, 0, 0});
}

void GameServer::put(Peer& p, GameEvent e) { p.events.push(std::move(e)); }

void GameServer::broadcast(const GameEvent& e) {
    for (Peer& p : peers_)
        if (p.who >= 0) put(p, e);
}

size_t GameServer::people() const {
    return static_cast<size_t>(std::count_if(peers_.begin(), peers_.end(), [](const Peer& p) { return p.who >= 0; }));
}

std::vector<std::string> GameServer::seats(uint16_t root) const {
    std::vector<std::string> out;
    for (int i = 0; i < roots_.at(root).count; ++i) {
        const Components& l = things_.at(static_cast<uint16_t>(root + i)).o.parts;
        out.push_back(l.empty() || l[0].parts.empty() ? "" : l[0].parts[0]);
    }
    return out;
}

// The round over, as the original leaves it: everyone goes down, and all objects but the flags go
void GameServer::clear_round() {
    for (size_t i = 0; i < places_.size(); ++i) {
        Place& s = places_[i];
        const uint32_t n = static_cast<uint32_t>(i);
        const uint16_t camera = player_camera(static_cast<int>(i));
        if (!s.dead) broadcast(make(kScoreMsg, {4, n})), broadcast(make(kExitVehicle, {1, n})), broadcast(make(kSetDefaultVehicle, {n, camera}));
        s.dead = true, s.veh = s.seat = -1, s.item = 0;
        things_.at(camera).o.states[0].position = waiting_place(*con_, s.team);
    }
    while (!roots_.empty() && roots_.rbegin()->first >= kept_) destroy(roots_.rbegin()->first);
    for (Place& s : places_) s.soldier = s.kit = s.aboard = 0;
    vehicles_.clear(), cameras_.clear(), thrown_.clear();
}

// Every round is on the level of the first: another level takes a new GameServer, and the clients joining it anew (leave())
void GameServer::start(const Con& con, Game& game) {
    const float none[3] = {};
    if (con_) {  // players, cameras and flags stay, and so do the clients' numbers for them
        clear_round();
        for (size_t i = 0; i < places_.size(); ++i) game.take_side(static_cast<int>(i), places_[i].team);  // as people chose them
        for (Peer& p : peers_) {
            if (p.who >= 0) game.add_human(places_[static_cast<size_t>(p.who)].name, 0, p.who);
            p.seen.erase(p.seen.lower_bound(kept_), p.seen.end()), p.flying.clear(), p.control = 0;
            for (auto& [id, seen] : p.seen) seen.states.clear();  // it has the flags, and gets their state anew
            for (auto& [block, ids] : p.creating) ids.erase(std::remove_if(ids.begin(), ids.end(), [&](uint16_t id) { return id >= kept_; }), ids.end());
        }
    }
    const bool first = !con_;
    con_ = &con, game_ = &game;
    winner_ = 0, tick_ = 0;
    const std::vector<SoldierState> soldiers = game.soldier_states();
    if (first) {
        const std::vector<std::string> names = animation_states(con);
        for (size_t i = 0; i < names.size() && i < 2046; ++i) states_.emplace(names[i], static_cast<int>(i));
        things_[kSpawnsId] = {{{{Component::Spawns, spawn_group_count(con), 0, {}}}, std::vector<State>(1)}, "", kSpawnsId};
        things_[kScoreId] = {{{{Component::Score, 0, 0, {}}}, std::vector<State>(1)}, "", kScoreId};
        next_ = kFirstObject;
        for (size_t i = 0; i < game.rules().flags.size(); ++i) flags_[static_cast<int>(i)] = create(game.rules().flags[i].tmpl, game.rules().flags[i].pos, none);
        kept_ = next_;
        places_.resize(soldiers.size());
        for (size_t i = 0; i < soldiers.size(); ++i) {
            const int who = static_cast<int>(i);
            things_[player_net(who)] = {{{{Component::Player, 0, 0, {}}}, std::vector<State>(1)}, "", player_net(who)};
            things_[player_camera(who)] = {{{{Component::Camera, 0, 0, {}}}, std::vector<State>(1)}, kCamera, player_camera(who)};
            things_[player_camera(who)].o.states[0].position = waiting_place(con, soldiers[i].team);
            places_[i].name = soldiers[i].name, places_[i].human = soldiers[i].human, places_[i].team = soldiers[i].team;
        }
    }
    broadcast(make(kGameStatus, {3}));
    broadcast(rules_event());
    broadcast(make(kResetMap, {static_cast<uint32_t>(kept_ - 1)}));  // the clients number new objects from the next on
    for (Peer& p : peers_)
        if (p.who >= 0) ++p.resets;
    next_ = kept_;
    for (const VehicleState& v : game.vehicle_states()) {
        float rot[3];
        euler(v.at, rot);
        vehicles_.push_back({create(v.name, v.at.m + 12, rot), v.life});
    }
    update();
    broadcast(make(kGameStatus, {1}));
    broadcast(make(kTimerSync, {static_cast<uint32_t>(game.rules().time_limit), 0}));
}

void GameServer::leave(const std::string& reconnect, const std::string& next_mod) {
    broadcast(make(kGameStatus, {5}, {}, {reconnect + '\0', next_mod}));
}

std::vector<std::string> GameServer::answer(const std::string& query, const Server& link, uint16_t port) {
    if (!game_) return {};
    const auto asked = [&](const char* key) { return query.find(std::string("\\") + key + "\\") != std::string::npos; };
    const bool all = asked("status");
    std::vector<std::pair<std::string, std::string>> out;
    const auto add = [&](const std::string& key, const std::string& value) { out.emplace_back(key, value); };
    const auto whole = [&](const std::string& key, float v) { add(key, std::to_string(static_cast<int>(v))); };
    const Conquest& q = game_->rules();
    const std::vector<SoldierState> soldiers = game_->soldier_states();
    bool known = false;
    if (all || asked("basic")) add("gamename", "bfield1942"), add("gamever", kGameVersion), known = true;
    if (all || asked("info")) {
        const auto here = static_cast<int>(people());
        const bool higher = !q.tickets_count();  // flags or kills: the score
        known = true;
        add("hostname", name), whole("hostport", port);
        std::string map = level;
        std::replace(map.begin(), map.end(), '_', ' ');
        add("mapname", map), add("gametype", mode);
        add("numplayers", std::to_string(here)), add("maxplayers", std::to_string(link.max_clients));
        add("gamemode", q.winner ? "end" : here >= link.max_clients ? "closedplaying" : "openplaying");
        add("password", link.password.empty() ? "0" : "1");
#ifdef __linux__
        add("dedicated", "2");  // a penguin beside its name
#else
        add("dedicated", "1");
#endif
        add("status", "4"), add("version", kGameVersion);  // status: how fast it runs, 1 to 4
        add("gameId", mod), add("mapId", mod);
        whole("tickets1", higher ? static_cast<float>(q.score[1]) : q.tickets[1]), whole("tickets2", higher ? static_cast<float>(q.score[2]) : q.tickets[2]);
        whole("roundTime", q.time_limit > 0 ? q.time_limit : -1), whole("roundTimeRemain", q.time_limit > 0 ? std::max(q.time_limit - q.elapsed, 0.0f) : -1);
        add("reservedslots", "0"), add("active_mods", mod), add("content_check", "0"), add("sv_punkbuster", "0");
    }
    if (asked("rules")) known = true;  // shortcut: no server options: most of the original's are not ours to set
    if (all || asked("players")) {
        known = true;
        int n = 0;
        for (const Peer& p : peers_) {  // people only, as the original
            if (p.who < 0 || p.who >= static_cast<int>(soldiers.size())) continue;
            const SoldierState& s = soldiers[static_cast<size_t>(p.who)];
            const std::string k = "_" + std::to_string(n++);
            add("playername" + k, p.name), add("kills" + k, std::to_string(s.tally.kills)), add("deaths" + k, std::to_string(s.tally.deaths));
            add("score" + k, std::to_string(s.tally.score)), add("team" + k, std::to_string(s.team));
            const auto l = std::find_if(link.links().begin(), link.links().end(), [&](const Link& o) { return o.id == p.link; });
            add("ping" + k, std::to_string(l == link.links().end() ? 0 : std::max(l->rtt, 0)));
        }
        add("teamname_0", "axis"), add("teamname_1", "allied");
    }
    if (!known) return {};
    add("final", "");
    return query_packets(out, ++queries_);
}

GameEvent GameServer::rules_event() const {
    return make(kGameRules, {1, 1, static_cast<uint32_t>(game_->rules().time_limit), tick_ / 30, 1}, {1.0f, 1.0f});
}

// What a client needs to know on joining, in the order of the original's sendDatabase. shortcut: SetLevel's constants whose
// meaning is open go as they were recorded; the client's checks (Ack, ChallengeResponse) are not looked at.
void GameServer::welcome(Peer& p) {
    const Conquest& q = game_->rules();
    const uint32_t play = static_cast<uint32_t>(q.mode), seconds = static_cast<uint32_t>(q.time_limit);
    uint32_t base[3] = {};  // tickets as the level's scripts say, before the player limit scales them
    if (auto s = con_->settings.find("game"); s != con_->settings.end())
        for (const auto& [m, a] : s->second)
            if (m == "setnumberoftickets" && a.size() >= 2 && (a[0] == "1" || a[0] == "2")) base[a[0][0] - '0'] = static_cast<uint32_t>(std::clamp(std::atoi(a[1].c_str()), 0, 0xffff));
    std::string path = "bf1942/levels/" + level + "/";
    path += '\0';
    put(p, make(kSetLevel, {10, 50, 300, 211, base[1], base[2], 2, 300, play}, {}, {path, mode + ".con"}));
    put(p, make(kSessionId, {}, {}, {"_ClientID_" + std::to_string(p.link)}));
    static const std::map<std::string, uint32_t> modes = {{"ctf", 1}, {"conquest", 2}, {"tdm", 3}, {"coop", 4}, {"objectivemode", 5}};
    if (maps.empty()) put(p, make(kMap, {1, play}, {}, {level, mod}));
    for (const auto& m : maps) put(p, make(kMap, {1, modes.count(m[1]) ? modes.at(m[1]) : play}, {}, {lower(m[0]), lower(m[2])}));
    for (size_t i = 0; i < places_.size(); ++i) put(p, camera_event(i));
    for (const auto& [id, r] : roots_) put(p, created(id));
    for (size_t i = 0; i < places_.size(); ++i) {
        const Place& s = places_[i];
        const uint32_t n = static_cast<uint32_t>(i);
        put(p, player_event(i, static_cast<int>(i) != p.who));
        if (static_cast<int>(i) == p.who) continue;
        if (!s.dead) put(p, make(kScoreMsg, {7, n}));
        put(p, make(kSetTeam, {static_cast<uint32_t>(s.team), n}));
        if (s.item) put(p, make(kSetVehicle, {n, s.item}));
    }
    put(p, make(kDataBaseComplete, {kSpawnsId, kScoreId}));
    if (!tick_) put(p, make(kGameStatus, {3}));
    put(p, make(kWelcomeMsg, {0}, {}, {name}));
    put(p, rules_event());
    put(p, make(kGameStatus, {q.winner ? 2u : 1u}));
    put(p, make(kTimerSync, {seconds, tick_ / 30}));
}

std::vector<Event> GameServer::receive(Server& link) {
    std::vector<Event> done;
    while (!link.events.empty()) {
        const std::vector<Event> now = std::exchange(link.events, {});
        for (const Event& e : now) receive(link, e);
        done.insert(done.end(), now.begin(), now.end());
    }
    return done;
}

void GameServer::receive(Server& link, const Event& e) {
    auto at = std::find_if(peers_.begin(), peers_.end(), [&](const Peer& p) { return p.link == e.id; });
    if (e.kind == Event::Connected && at == peers_.end()) {
        Peer p;
        p.link = e.id;
        const std::string game = mod == "bf1942" ? "BF1942" : mod;  // an expansion's: unverified
        put(p, make(kServerInfo, {}, {}, {game, mod, game}));
        put(p, make(kServerInfo2, {}, {}, {name}));
        // The expansion whose key the client has to prove as well: -1 none, and it leaves when it has none to prove
        const uint32_t product = mod == "xpack1" ? 713 : mod == "xpack2" ? 783 : 0xffffffffu;
        put(p, make(kChallenge, {product}, {}, {"openbf194", mod, ""}));
        peers_.push_back(std::move(p));
        return;
    }
    if (at == peers_.end()) return;
    Peer& p = *at;
    if (e.kind == Event::Disconnected || e.kind == Event::TimedOut) {
        if (p.who >= 0 && game_) game_->remove_human(p.who);
        peers_.erase(at);
        return;
    }
    if (e.kind == Event::Delivered || e.kind == Event::Lost) {
        const int seq = e.packet.seq;
        p.events.report(seq, e.kind == Event::Delivered);
        while (!p.creating.empty() && p.events.settled(p.creating.front().first)) {
            for (uint16_t id : p.creating.front().second) {
                if (!id) --p.resets;
                if (auto r = roots_.find(id); r != roots_.end())
                    for (int i = 0; i < r->second.count; ++i) p.seen[static_cast<uint16_t>(id + i)].ready = true;
            }
            p.creating.pop_front();
        }
        auto f = p.flying.find(seq);
        if (f == p.flying.end()) return;
        if (e.kind == Event::Lost)
            for (const auto& [id, masks] : f->second)
                if (auto s = p.seen.find(id); s != p.seen.end() && s->second.lost.size() == masks.size())
                    for (size_t i = 0; i < masks.size(); ++i) s->second.lost[i] |= masks[i];
        p.flying.erase(f);
        return;
    }
    if (e.kind != Event::Data) return;
    std::vector<GameEvent> list;
    try {
        const Payload d = read_payload(e.packet.payload, [](uint16_t) { return nullptr; }, [&](const Events& ev) { list = p.order.receive(ev); });
        for (size_t i = 0; i < d.actions.list.size(); ++i) {
            const int32_t n = static_cast<int32_t>(static_cast<uint32_t>(d.actions.first) + i);
            const int32_t newest = p.actions.empty() ? p.last : p.actions.back().first;
            if (n > newest && n - newest <= 1000) p.actions.push_back({n, d.actions.list[i]});
        }
        while (p.actions.size() > 60) p.actions.pop_front();
    } catch (const std::runtime_error&) {
        return link.disconnect(p.link);  // nothing it says can be trusted any more
    }
    for (const GameEvent& g : list) {
        if (g.id == kCreatePlayer && p.who < 0) p.name = clean_name(g.s[0]), p.team = static_cast<int>(g.n[0]);
        else if (g.id == kChallengeResponse && p.who < 0 && game_) {
            const int who = game_->add_human(p.name.empty() ? "Player" : p.name, p.team);
            if (who < 0) return link.disconnect(p.link, kFull);
            update();  // the others hear of the change before it gets everything
            p.who = who;
            welcome(p);
        } else if (g.id == kDatabaseCompleteAck && p.who >= 0) {
            p.playing = true;
            put(p, make(kSimulation, {1}, {0.2f}));
        } else if (g.id == kSpawnRequest && p.who >= 0) {
            game_->human_spawn(p.who, static_cast<int>(g.n[0]), static_cast<int>(g.n[1]));
        } else if (g.id == kSetTeam && p.who >= 0) {  // whose it says is not looked at, as in the original
            if (p.sides.pass(static_cast<float>(tick_) / kTickRate)) game_->change_side(p.who, static_cast<int>(g.n[0]));
        } else if (g.id == kRadioMessage && p.who >= 0) {
            radio(p, g);
        }
    }
}

// Passed on as the original's GameServer::radioMessage: to the team, or to everyone within 70 m. Only messages that
// exist: the original's client looks a control point up by the number unchecked.
void GameServer::radio(Peer& from, const GameEvent& e) {
    const std::vector<SoldierState> all = game_->soldier_states();
    const SoldierState& s = all[static_cast<size_t>(from.who)];
    const Game::RadioLine m = game_->radio_line(static_cast<int>(e.n[0]), s.team);
    if (s.dead || m.text.empty() || (m.radio >= 0) != (e.n[1] != 0) || !from.radio.pass(static_cast<float>(tick_) / kTickRate)) return;
    for (Peer& p : peers_) {
        if (&p == &from || !p.playing || p.who < 0) continue;
        const SoldierState& o = all[static_cast<size_t>(p.who)];
        if (e.n[1] ? o.team == s.team : std::hypot(o.pos[0] - s.pos[0], o.pos[1] - s.pos[1], o.pos[2] - s.pos[2]) <= 70)
            put(p, make(kRadioMessage, {e.n[0], e.n[1], static_cast<uint32_t>(from.who)}));
    }
}

void GameServer::actions() {
    if (!game_) return;
    for (Peer& p : peers_) {
        if (p.who < 0) continue;
        // One a tick; a queue longer than 4 is worked off two at a time so that a late burst does not stay as delay
        const bool on_foot = places_[static_cast<size_t>(p.who)].veh < 0;
        for (int n = p.actions.size() > 4 ? 2 : 1; n > 0 && !p.actions.empty(); --n) {
            float turn, up;
            GameInput in = from_action(p.actions.front().second, p.prev, on_foot, turn, up);
            in.number = p.actions.front().first;
            game_->human_input(p.who, in, turn, up);
            p.last = p.actions.front().first, p.prev = p.actions.front().second;
            p.actions.pop_front();
        }
    }
}

// The game's state into the objects, and the events for what came, went or changed hands
void GameServer::update() {
    for (const Peer& p : peers_)
        if (p.who >= 0) game_->recoil(p.who);  // after the steps of the action, whichever of them fired
    const auto set = [](Thing& t, Component::Kind k, const auto& fill) {
        for (size_t i = 0; i < t.o.parts.size(); ++i)
            if (t.o.parts[i].kind == k) fill(t.o.parts[i], t.o.states[i]);
    };
    const std::vector<VehicleState> vehicles = game_->vehicle_states();
    std::vector<SoldierState> soldiers = game_->soldier_states();
    for (int who : game_->take_marks())
        for (Peer& p : peers_) p.hit |= p.who == who;
    for (const Game::Struck& h : game_->take_struck())
        for (Peer& p : peers_)
            if (p.who == h.who) put(p, make(kHitFromPos, {static_cast<uint32_t>(h.side), static_cast<uint32_t>(std::lround(h.share * 255))}));
    std::set<int> driven;
    for (const SoldierState& b : soldiers)
        if (!b.dead && b.seat == 0) driven.insert(b.veh);
    for (size_t i = 0; i < vehicles.size() && i < vehicles_.size(); ++i) {
        const VehicleState& v = vehicles[i];
        auto& [root, life] = vehicles_[i];
        if (life != v.life) {  // back at its spawner: a new object
            float rot[3];
            euler(v.at, rot);
            destroy(root);
            root = create(v.name, v.at.m + 12, rot), life = v.life;
        }
        if (!root) continue;
        const std::vector<std::string> own = seats(root);
        std::map<std::string, int> spring;  // met so far, by template
        for (int k = 0; k < roots_.at(root).count; ++k) {
            Thing& t = things_.at(static_cast<uint16_t>(root + k));
            const int seat = same_seat(own, k, v.seats);
            if (k == 0)
                set(t, Component::Body, [&](const Component& c, State& s) {
                    if (&s != &t.o.states[0]) return;  // other bodies of the vehicle stay where they were made
                    s.position = {v.at.m[12], v.at.m[13], v.at.m[14]}, s.rotation = to_quat(v.at);
                    // The original's body holds, for its next step, gravity and drag (0.08 of the velocity on the recorded
                    // tanks) as acceleration and what the wheels do as friction; the springs' push comes in the step itself.
                    // Wings, floats and propellers push in the step too: without wheels on springs there is no friction.
                    // shortcut: friction is what the last step did to the velocities, not each wheel's own.
                    const bool wheels = std::any_of(t.o.parts.begin(), t.o.parts.end(), [](const Component& p) { return p.kind == Component::Spring; });
                    for (size_t x = 0; x < 3; ++x) {
                        const float drag = 0.08f * v.vel[x];
                        s.friction[x] = x == 1 || !wheels ? 0 : std::clamp((v.vel[x] - s.velocity[x]) * 30 + drag, -30.0f, 30.0f);
                        s.acceleration[x] = -drag - (x == 1 ? kGravity : 0);
                    }
                    // About the axes: the mean of place x friction where the wheels touch, before the inertia divides it.
                    const float *up = v.at.m + 4, *f = s.friction.data(), low = -v.footing[0];
                    float turn = 0;
                    for (size_t x = 0; x < 3; ++x) turn += up[x] * (v.spin[x] - s.spin[x]) * 30 * v.footing[1];
                    turn = wheels ? std::clamp(turn, -40.0f, 40.0f) : 0;
                    s.spin_friction = {low * (up[1] * f[2] - up[2] * f[1]) + turn * up[0], low * (up[2] * f[0] - up[0] * f[2]) + turn * up[1],
                                          low * (up[0] * f[1] - up[1] * f[0]) + turn * up[2]};
                    s.flag = true;
                    std::copy(v.vel, v.vel + 3, s.velocity.begin()), std::copy(v.spin, v.spin + 3, s.spin.begin());
                    s.n[4] = v.wrecked ? 0 : std::clamp(static_cast<int>(std::ceil(v.hp)), 0, std::max(c.b, 0));
                });
            set(t, Component::Bundle, [&](const Component& c, State& s) {
                for (const std::string& part : c.parts)
                    if (auto a = v.angles.find({seat, part}); a != v.angles.end()) {
                        for (size_t x = 0; x < 3; ++x) s.f[x] = std::remainder(a->second[x], 360.0f) / 180;
                        if (auto r = v.rates.find({seat, part}); r != v.rates.end())
                            for (size_t x = 0; x < 3; ++x) s.f[3 + x] = std::clamp(r->second[x], -1.0f, 1.0f);
                        break;
                    }
            });
            set(t, Component::Engine, [&](const Component& c, State& s) {
                s.n[0] = driven.count(static_cast<int>(i)) != 0, s.n[3] = std::min(v.engine.gear, c.a), s.n[24] = static_cast<int32_t>(tick_);
                const auto part = [](float x) { return std::clamp(x, -1.25f, 1.25f) * 0.8f; };
                s.f[4] = part(v.engine.input), s.f[5] = s.f[8] = part(v.steer), s.f[7] = part(v.engine.state), s.f[9] = part(v.engine.load);
            });
            set(t, Component::Spring, [&](const Component& c, State& s) {
                auto w = v.springs.find({c.parts.at(0), spring[c.parts.at(0)]++});
                s.flag = w != v.springs.end();
                if (!s.flag) return;
                const auto& [x, y, z, up] = w->second;
                s.position = {x, y + up, z}, s.target = {-up * v.at.m[4], -up * v.at.m[5], -up * v.at.m[6]};
            });
            set(t, Component::Firearm, [&](const Component& c, State& s) {
                for (const std::string& part : c.parts)
                    if (auto a = v.ammo.find({seat, part}); a != v.ammo.end() && a->second[0] >= 0) s.n[0] = std::min(a->second[0], c.a), s.n[1] = std::min(a->second[1], c.b);
            });
        }
    }
    if (winner_)
        for (SoldierState& b : soldiers) b.dead = true;  // until the next round: clear_round()
    for (size_t i = 0; i < soldiers.size() && i < places_.size(); ++i) {
        const SoldierState& b = soldiers[i];
        Place& s = places_[i];
        const int who = static_cast<int>(i);
        const uint32_t n = static_cast<uint32_t>(i);
        if (s.team != b.team) {
            s.team = b.team;
            things_.at(player_camera(who)).o.states[0].position = waiting_place(*con_, s.team);
            if (s.name == b.name && s.human == b.human) broadcast(make(kSetTeam, {static_cast<uint32_t>(s.team), n}));
        }
        if (s.name != b.name || s.human != b.human) {  // the place changed hands
            s.name = b.name, s.human = b.human;
            broadcast(make(kDestroyPlayer, {n}));
            broadcast(player_event(i, true));
        }
        if (!s.dead && (b.dead || b.life != s.life)) {
            const bool killed = b.killer >= 0 && b.killer != who;
            const bool enemy = killed && soldiers[static_cast<size_t>(b.killer)].team != b.team;
            const ConObject* with = find_template(*con_, b.killed_with);
            // A last field of the first event, not read by the client, is left 0 (what was hit, by the server's code)
            if (killed) broadcast(make(kScoreMsg, {enemy ? 3u : 6u, static_cast<uint32_t>(b.killer), n, with ? static_cast<uint32_t>(with->id) : 0u, 0}));
            broadcast(make(kScoreMsg, {enemy ? 5u : 4u, n}));  // 5: without its own message
            broadcast(make(kExitVehicle, {1, n}));
            broadcast(make(kSetDefaultVehicle, {n, player_camera(who)}));
            s.dead = true, s.veh = s.seat = -1, s.item = 0;
        }
        if (!b.dead && (s.dead || b.life != s.life)) {
            const float rot[3] = {b.yaw, 0, 0}, at[3] = {b.pos[0], b.pos[1] + kAboveFeet, b.pos[2]};
            if (s.soldier) destroy(s.soldier);  // the body lies until its player is back
            if (s.kit) destroy(s.kit);
            s.soldier = create(b.tmpl, at, rot), s.life = b.life, s.dead = false, s.aboard = 0;
            if (s.soldier) broadcast(make(kSetDefaultVehicle, {n, s.soldier}));
            broadcast(make(kScoreMsg, {7, n}));
            const std::string kit = game_->kit_template(b.team, b.kit);
            s.kit = kit.empty() ? uint16_t{0} : create(kit, at, rot);
            if (s.kit) broadcast(make(kHandlePickup, {n, s.kit}));
        }
        if (!b.dead && (b.veh != s.veh || b.seat != s.seat)) {
            if (s.item) broadcast(make(kExitVehicle, {0, n}));
            s.veh = b.veh, s.seat = b.seat;
            s.item = s.aboard = b.veh < 0 ? uint16_t{0} : vehicles_[static_cast<size_t>(b.veh)].first;
            if (s.item) s.item = static_cast<uint16_t>(s.item + std::max(0, same_seat(vehicles[static_cast<size_t>(b.veh)].seats, b.seat, seats(s.item))));
            if (s.item) broadcast(make(kSetVehicle, {n, s.item}));
        }
        State& p = things_.at(player_net(who)).o.states[0];
        p.flag = true, p.n[1] = b.spawn_group, p.n[3] = std::min(b.tally.deaths, 255), p.n[4] = std::min(b.tally.kills, 255), p.n[11] = std::clamp(b.tally.score, -32768, 32767), p.n[13] = static_cast<int>(std::ceil(b.spawn_in)), p.n[23] = b.kit;
        State& cam = things_.at(player_camera(who)).o.states[0];
        p.n[14] = b.fire, p.n[15] = b.alt_fire;
        if (s.soldier) cam.position = {b.pos[0], b.pos[1] + 2, b.pos[2]}, cam.rotation = to_quat(rotation_ypr(b.yaw, 0, 0));  // else where it waits
        if (!s.soldier) continue;
        set(things_.at(s.soldier), Component::Soldier, [&](const Component& c, State& t) {
            t.n[7] = b.dead ? 0 : std::clamp(static_cast<int>(std::ceil(b.hp)), 0, std::max(c.a, 0));
            for (auto [bit, name] : {std::pair<size_t, const std::string&>{5, b.lower}, {6, b.upper}})
                if (auto a = states_.find(name); a != states_.end()) t.n[bit] = a->second;
            t.position = {b.pos[0], b.pos[1] + kAboveFeet, b.pos[2]}, std::copy(b.vel, b.vel + 3, t.velocity.begin());
            if (b.dead) return;
            t.rotation = to_quat(rotation_ypr(b.yaw, 0, 0)), t.f[4] = b.pitch / kUpRange;
            t.n[8] = item_index(*con_, b.weapon), t.n[11] = soldier_bits(b);
            t.n[12] = static_cast<int32_t>((std::lround(b.right * 127) & 0xff) | (std::lround(b.forward * 127) & 0xff) << 8);
        });
        if (!s.kit) continue;
        for (int k = 0; k < roots_.at(s.kit).count; ++k) {
            Thing& t = things_.at(static_cast<uint16_t>(s.kit + k));
            set(t, Component::Kit, [&](const Component&, State& x) { x.n[1] = who, x.n[2] = 1, x.n[3] = b.team; });
            set(t, Component::Firearm, [&](const Component& c, State& x) {
                if (b.rounds >= 0 && !c.parts.empty() && c.parts[0] == lower(b.weapon)) x.n[0] = std::min(b.rounds, c.a), x.n[1] = std::min(b.mags, c.b);
            });
        }
    }
    const auto& scouts = game_->scout_cameras();
    for (auto c = cameras_.begin(); c != cameras_.end();) {
        const auto now = scouts.find(c->first);
        if (now != scouts.end() && now->second.number == c->second.first) { ++c; continue; }
        destroy(c->second.second), c = cameras_.erase(c);
    }
    for (const auto& [who, c] : scouts) {
        if (cameras_.count(who)) continue;
        float rot[3];
        euler(c.at, rot);
        const uint16_t id = create(c.tmpl, c.at.m + 12, rot);
        cameras_[who] = {c.number, id};
        // Never changed afterwards: the original client announces the camera with every update of it
        if (id) set(things_.at(id), Component::Projectile, [&, w = who, &c = c](const Component&, State& s) {
            s.position = {c.at.m[12], c.at.m[13], c.at.m[14]}, s.rotation = to_quat(c.at), s.target = {c.target[0], c.target[1], c.target[2]};
            s.n[6] = w, s.n[7] = c.team;
        });
    }
    // One object a throw. The original keeps a few ready for each soldier instead; its client only sees them move
    const auto& throws = game_->thrown();
    for (auto i = thrown_.begin(); i != thrown_.end();)
        if (throws.count(i->first)) ++i;
        else destroy(i->second), i = thrown_.erase(i);
    for (const auto& [shot, th] : throws) {
        auto i = thrown_.find(shot);
        if (i == thrown_.end()) {
            if (th.over) continue;
            const float level[3] = {};
            i = thrown_.emplace(shot, create(th.tmpl, th.at.m + 12, level)).first;
        }
        if (i->second) set(things_.at(i->second), Component::Projectile, [&, &th = th](const Component&, State& s) {
            s.position = {th.at.m[12], th.at.m[13], th.at.m[14]}, s.rotation = to_quat(th.at);
            s.n[2] = th.over, s.n[3] = th.exploded, s.n[5] = 1, s.n[7] = th.team;
        });
    }
    const Conquest& q = game_->rules();
    for (const auto& [i, id] : flags_)
        if (id) set(things_.at(id), Component::ControlPoint, [&](const Component&, State& s) { s.n[0] = q.flags[static_cast<size_t>(i)].team, s.n[1] = 1; });
    State& score = things_.at(kScoreId).o.states[0];
    for (size_t i : {0, 1, 11, 12}) score.n[i] = 0;
    for (const SoldierState& b : soldiers)
        if (b.team == 1 || b.team == 2) score.n[b.team == 1 ? 0 : 11] += b.tally.deaths, score.n[b.team == 1 ? 1 : 12] += b.tally.kills;
    for (size_t t = 1; t <= 2; ++t) score.n[8 + 11 * (t - 1)] = q.score[t], score.n[9 + 11 * (t - 1)] = static_cast<int>(std::ceil(q.tickets[t])), score.n[10 + 11 * (t - 1)] = won_[t];
    const auto at = game_->spawn_groups();
    int bit = 0;
    for (int g : spawn_group_numbers(*con_)) {
        if (bit >= 32) break;
        State::Group& out = things_.at(kSpawnsId).o.states[0].groups[bit++];
        const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v * 255, 0.0f, 255.0f)); };
        if (auto p = at.find(g); p != at.end()) out = {static_cast<uint8_t>(p->second.team), byte(p->second.x), byte(p->second.z), p->second.active};
    }
    if (q.winner && !winner_) {
        winner_ = q.winner;
        if (winner_ == 1 || winner_ == 2) ++won_[static_cast<size_t>(winner_)];
        broadcast(make(kGameStatus, {2}));
        clear_round();
    }
}

void GameServer::send(Server& link) {
    if (!game_) return;
    ++tick_;
    update();
    if (tick_ % 300 == 0) broadcast(make(kTimerSync, {static_cast<uint32_t>(game_->rules().time_limit), tick_ / 30}));
    for (const Link& l : link.links())
        for (const Peer& p : peers_)
            if (p.link == l.id && p.who >= 0) things_.at(player_net(p.who)).o.states[0].n[16] = std::clamp(l.rtt, 0, 1023);
    const std::vector<SoldierState> soldiers = game_->soldier_states();
    for (Peer& p : peers_) send(link, p, soldiers);
}

void GameServer::send(Server& link, Peer& p, const std::vector<SoldierState>& soldiers) {
    int seq = -1;
    for (const Link& l : link.links())
        if (l.id == p.link) seq = l.next_seq();
    if (seq < 0) return;  // the client reports late: nothing until it does
    Events ev;
    const bool events = p.events.take(seq, kEventBits, ev);
    BitWriter body;
    if (events) {
        write(body, ev);
        std::vector<uint16_t> ids;
        // What was still waiting to be sent when the round changed creates the old round's objects, under numbers now others'
        int ahead = p.resets;  // ResetMaps not sent yet
        for (const auto& [block, sent] : p.creating) ahead -= static_cast<int>(std::count(sent.begin(), sent.end(), 0));
        for (const GameEvent& e : ev.list)
            if (e.id == kResetMap) ids.push_back(0), --ahead;
            else if (e.id == kCreateObject && (ahead <= 0 || e.n[1] < kept_)) ids.push_back(static_cast<uint16_t>(e.n[1]));
        if (!ev.resent) p.creating.push_back({ev.block, ids});
    }
    std::vector<std::pair<uint16_t, std::vector<uint32_t>>> carried;
    Ghosts g;
    g.tick = tick_;
    const bool shows = p.playing && p.who >= 0 && !p.resets;  // after a new round only once the client is known to be on it
    if (shows) {
        const Lookup lookup = [&](uint16_t id) -> const Object* {
            auto t = things_.find(id);
            return t == things_.end() ? nullptr : &t->second.o;
        };
        const Place& me = places_[static_cast<size_t>(p.who)];
        const uint16_t control = !me.dead && me.item ? me.item : !me.dead && me.soldier ? me.soldier : player_camera(p.who);
        const SoldierState& s = soldiers[static_cast<size_t>(p.who)];
        if (control != p.control) {  // what it no longer controls comes as an update again
            if (auto o = p.seen.find(p.control); o != p.seen.end()) o->second.states.clear();
            p.control = control;
        }
        const auto here = p.seen.find(control);
        // None before the first action, as the original
        if (p.last >= 0 && (control == player_camera(p.who) || (here != p.seen.end() && here->second.ready))) {
            Control& c = g.control;
            g.has_control = true;
            c.input = p.last, c.flag = std::exchange(p.hit, false), c.id = control, c.position = {s.pos[0], s.pos[1] + kAboveFeet, s.pos[2]};
            c.states = things_.at(control).o.states;
            if (control == player_camera(p.who)) c.position = c.states[0].position;
            for (size_t i = 0; i < c.states.size(); ++i) {
                const Component& part = things_.at(control).o.parts[i];
                State& own = c.states[i];
                own.mask = whole(part, own);
                if (part.kind != Component::Soldier) continue;
                // Whole, for the client to predict from: without the acceleration it takes the arms' animation from us
                // too, starting it over with every packet. On foot the original's friction is 0.663 of the velocity,
                // and gravity's last step stays in the velocity.
                if (!s.on_ground) continue;
                own.velocity[1] -= 0.98f;
                for (size_t k = 0; k < 3; k += 2) own.friction[k] = -0.663f * own.velocity[k];
            }
        }
        BitWriter empty;
        write(empty, g, lookup);
        size_t bits = body.bits() + empty.bits();
        struct Due { float weight; uint16_t id; std::vector<uint32_t> masks; };
        std::vector<Due> due;
        for (const auto& [id, t] : things_) {
            if (id == control || t.o.parts.empty()) continue;
            if (id < kSpawnsId && id % 2 == 0) continue;  // cameras: only their own player's matters
            Seen& seen = p.seen[id];
            if (!seen.ready && id >= kFirstObject) continue;
            const bool first = seen.states.empty();
            if (first) seen.lost.assign(t.o.parts.size(), 0);
            Due d{0, id, {}};
            uint32_t any = 0;
            for (size_t i = 0; i < t.o.parts.size(); ++i) {
                d.masks.push_back(first ? used(t.o.parts[i]) : changed(t.o.parts[i], t.o.states[i], seen.states[i]) | seen.lost[i]);
                any |= d.masks.back();
            }
            if (!any) continue;
            float far = 0;
            if (const Component::Kind k = t.o.parts[0].kind; k == Component::Body || k == Component::Soldier || k == Component::Projectile) {
                const Vec& at = t.o.states[0].position;
                far = std::hypot(at[0] - s.pos[0], at[2] - s.pos[2]);
            }
            d.weight = static_cast<float>(tick_ - seen.at) / (1 + far / 50);
            due.push_back(std::move(d));
        }
        std::sort(due.begin(), due.end(), [](const Due& a, const Due& b) { return a.weight != b.weight ? a.weight > b.weight : a.id < b.id; });
        for (Due& d : due) {
            if (g.list.size() >= 255) break;
            const Thing& t = things_.at(d.id);
            Seen& seen = p.seen[d.id];
            Ghosts one;
            one.has_control = false;
            Ghost u;
            u.id = d.id, u.initial = seen.states.empty(), u.states = t.o.states;
            for (size_t i = 0; i < u.states.size(); ++i) u.states[i].mask = d.masks[i];
            // Its size: written alone against the packet's reference position
            one.has_control = g.has_control, one.control = g.control;
            one.list.push_back(u);
            BitWriter w;
            write(w, one, lookup);
            const size_t size = w.bits() - empty.bits();
            if (bits + size > kPacketBits) continue;  // a smaller one may still fit
            bits += size;
            if (seen.states.empty()) seen.states = t.o.states;
            for (size_t i = 0; i < seen.states.size(); ++i) keep(t.o.parts[i], seen.states[i], t.o.states[i], d.masks[i]);
            seen.at = tick_;
            std::fill(seen.lost.begin(), seen.lost.end(), 0);
            carried.push_back({d.id, std::move(d.masks)});
            g.list.push_back(std::move(u));
        }
        write(body, g, lookup);
    } else if (!events) {
        return;
    }
    BitWriter w;
    w.u((events ? 2u : 0u) | (shows ? 4u : 0u), 6), w.append(body);
    p.flying[seq] = std::move(carried);
    link.send(p.link, w.bytes());
}

// ---- client ----

// What the original server asks of a 1.61 client: the CRC-32 (high bit first) its BF1942.exe had when released, by the
// challenge's first four bytes
static uint32_t client_check(const std::string& challenge) {
    uint32_t first = 0;
    for (size_t i = 0; i < 4 && i < challenge.size(); ++i) first |= static_cast<uint32_t>(static_cast<uint8_t>(challenge[i])) << (8 * i);
    return first ^ 0xa14aac64;
}

const State* GameClient::state(uint16_t id, Component::Kind k) const {
    auto t = things_.find(id);
    if (t == things_.end()) return nullptr;
    for (size_t i = 0; i < t->second.o.parts.size() && i < t->second.o.states.size(); ++i)
        if (t->second.o.parts[i].kind == k) return &t->second.o.states[i];
    return nullptr;
}

void GameClient::handle(const GameEvent& e) {
    const auto id = [&](size_t i) { return static_cast<uint16_t>(e.n[i]); };
    switch (e.id) {
        case kServerInfo2: server_name = e.s[0]; break;
        case kChallenge:
            events_.push(make(kConnectionType, {0}));
            events_.push(make(kCreatePlayer, {static_cast<uint32_t>(team_ & 7), 0, 0, 0, 0, 0, 0, 0, 0}, {}, {name_}));
            // shortcut: one answer, for the game's own key; add the second when someone joins an expansion's server, which asks for that one's too
            events_.push(make(kChallengeResponse, {client_check(e.s[0]), 0, 0, 0xffffffffu, 0}, {}, {cd_key_proof(player_cd_key(), e.s[0].c_str(), std::random_device{}()), ""}));
            break;
        case kSetLevel: {
            things_.clear(), players_.clear(), flags_.clear(), parts_.clear(), templates_.clear(), states_.clear();
            playing_ = false, me_ = -1, winner = 0, tick = 0;
            level_ = folder(e.s[0]), mode_ = lower(plain(e.s[1]));
            if (size_t dot = mode_.rfind('.'); dot != std::string::npos) mode_.erase(dot);
            con_ = on_level_(level_, mode_);
            if (!con_) throw std::runtime_error("network: the level " + level_ + " cannot be loaded");
            states_ = animation_states(*con_);
            if (auto ts = con_->templates.find("objecttemplate"); ts != con_->templates.end())
                for (const auto& [name, t] : ts->second) templates_[t.id] = name;
            break;
        }
        case kResetMap:  // a new round; players, flags and the count of our actions go on
            if (!con_) break;
            things_.erase(things_.upper_bound(static_cast<uint16_t>(std::max<uint32_t>(e.n[0], kScoreId))), things_.end());
            for (auto& [n, p] : players_) p.soldier = p.kit = p.aboard = 0, p.controls = p.camera;
            tick = 0;
            con_ = on_level_(level_, mode_);  // shortcut: the level loads anew, as the window's game has no way back to the start
            if (!con_) throw std::runtime_error("network: the level " + level_ + " cannot be loaded");
            break;
        case kCreateMultipleObjects:  // shots under way, one id each
            for (uint32_t i = 0; i < e.n[2]; ++i) handle(make(kCreateObject, {e.n[0], (e.n[1] + i) & 0xffff, 0}));
            break;
        case kCreateObject: {
            auto t = templates_.find(static_cast<int>(e.n[0]));
            if (!con_ || t == templates_.end()) break;
            const std::vector<Components>& ls = lists(*con_, parts_, t->second);
            for (size_t i = 0; i < ls.size() && id(1) + i <= 0xffff; ++i)
                things_[static_cast<uint16_t>(id(1) + i)] = {{ls[i], fresh(ls[i])}, t->second, id(1)};
            if (!ls.empty() && !ls[0].empty() && ls[0][0].kind == Component::ControlPoint) flags_.push_back(id(1));
            if (!ls.empty() && !ls[0].empty() && e.f.size() >= 6) {
                State& s = things_[id(1)].o.states[0];
                s.position = {e.f[0], e.f[1], e.f[2]}, s.rotation = to_quat(rotation_ypr(e.f[3], e.f[4], e.f[5]));
            }
            break;
        }
        case kDestroyObject: {
            auto t = things_.find(id(0));
            if (t == things_.end()) ++unknown;  // the original client crashes here
            const uint16_t root = t == things_.end() ? id(0) : t->second.root;
            for (auto& [n, p] : players_)  // who died aboard goes with the vehicle, as in the original client
                if (p.aboard == root) p.aboard = 0, things_.erase(p.soldier);
            for (auto i = things_.lower_bound(root); i != things_.end() && i->second.root == root;) i = things_.erase(i);
            flags_.erase(std::remove(flags_.begin(), flags_.end(), root), flags_.end());
            break;
        }
        case kCreatePlayer: {
            Player& p = players_[static_cast<int>(e.n[kNumber])];
            p = {};
            p.name = clean_name(e.s[0]), p.team = static_cast<int>(e.n[kTeam]), p.net = id(kNet), p.camera = id(kCameraId), p.kit = id(kKitId), p.human = !e.n[kIsBot];
            p.controls = id(kVehicle);
            if (state(p.controls, Component::Soldier)) p.soldier = p.controls;
            things_[p.net] = {{{{Component::Player, 0, 0, {}}}, std::vector<State>(1)}, "", p.net};
            if (!e.n[kRemote]) me_ = static_cast<int>(e.n[kNumber]);
            break;
        }
        case kDestroyPlayer: players_.erase(static_cast<int>(e.n[0])); break;
        case kSetDefaultVehicle: {
            auto p = players_.find(static_cast<int>(e.n[0]));
            if (p == players_.end()) break;
            p->second.controls = id(1);
            if (state(id(1), Component::Soldier)) p->second.soldier = id(1), p->second.aboard = 0;
            break;
        }
        case kSetTeam:
            if (auto p = players_.find(static_cast<int>(e.n[1])); p != players_.end()) p->second.team = static_cast<int>(e.n[0]);
            break;
        case kSetVehicle:
            if (auto p = players_.find(static_cast<int>(e.n[0])); p != players_.end()) p->second.controls = id(1);
            break;
        case kExitVehicle:
            if (auto p = players_.find(static_cast<int>(e.n[1])); p != players_.end()) {
                auto in = things_.find(p->second.controls);
                p->second.aboard = e.n[0] && in != things_.end() && p->second.controls != p->second.soldier ? in->second.root : uint16_t{0};
                p->second.controls = p->second.soldier;
            }
            break;
        case kHandlePickup:
            if (auto p = players_.find(static_cast<int>(e.n[0])); p != players_.end()) p->second.kit = id(1);
            break;
        case kDataBaseComplete:
            spawns_ = id(0), score_ = id(1);
            things_[spawns_] = {{{{Component::Spawns, con_ ? spawn_group_count(*con_) : 0, 0, {}}}, std::vector<State>(1)}, "", spawns_};
            things_[score_] = {{{{Component::Score, 0, 0, {}}}, std::vector<State>(1)}, "", score_};
            // shortcut: no checksum of the scripts and textures loaded, so servers that compare it (game.serverContentCheck
            // 1 or 2) turn us away; reckon it to join those (network.md)
            events_.push(make(kAck, {0}));
            events_.push(make(kCreatePlayerAck, {static_cast<uint32_t>(std::max(me_, 0))}));
            events_.push(make(kDatabaseCompleteAck));
            events_.push(make(kConnectionType, {5}));
            playing_ = true;
            break;
        case kGameStatus:
            if (e.n[0] == 5) {
                reconnect = plain(e.s[0]), next_mod = lower(plain(e.s[1]));
                if (next_mod.find_first_of("/\\") != std::string::npos || next_mod == "..") next_mod.clear();  // it names a folder
            }
            else winner = e.n[0] == 2;
            break;
        case kScoreMsg: {
            const auto name = [&](size_t i) { auto p = players_.find(static_cast<int>(e.n[i])); return p == players_.end() ? std::string() : p->second.name; };
            if (const uint32_t kind = e.n[0]; kind == 3 || kind == 6) {
                const auto who = players_.find(static_cast<int>(e.n[1]));
                const auto with = templates_.find(static_cast<int>(e.n[3]));
                if (who != players_.end()) deaths.push_back({static_cast<int>(kind), name(1), who->second.team, with == templates_.end() ? "" : with->second, name(2)});
            } else if (kind == 4 && !name(1).empty()) {
                deaths.push_back({4, "", 0, "", name(1)});
            }
            break;
        }
        case kRadioMessage: radio.push_back({static_cast<int>(e.n[2]), static_cast<int>(e.n[0])}); break;
        default: break;
    }
}

void GameClient::receive(const Event& e) {
    if (e.kind == Event::Delivered || e.kind == Event::Lost) return events_.report(e.packet.seq, e.kind == Event::Delivered);
    if (e.kind != Event::Data) return;
    const Payload d = read_payload(e.packet.payload, [&](uint16_t id) -> const Object* {
        auto t = things_.find(id);
        return t == things_.end() ? nullptr : &t->second.o;
    }, [&](const Events& ev) {
        for (const GameEvent& g : order_.receive(ev)) handle(g);
    });
    if (!(d.mask & 4)) return;
    tick = std::max(tick, d.ghosts.tick);
    for (const Ghost& g : d.ghosts.list) {
        if (g.kind != Ghost::Update) continue;
        if (g.known) things_.at(g.id).o.states = g.states, things_.at(g.id).told |= g.states.empty() ? 0 : g.states[0].mask;
        else ++unknown;
    }
    if (!d.ghosts.has_control) return;
    const Control& c = d.ghosts.control;
    hits += c.flag;
    if (c.whole) {
        Object& o = things_.at(c.id).o;
        if (!c.delta) o.baselines[c.baseline] = c.states;
        o.states = c.states;
    }
    applied = std::max(applied, c.input);
    while (!unread_.empty() && sent_ - static_cast<int32_t>(unread_.size()) + 1 <= applied) unread_.pop_front();
}

void GameClient::change_side(int team) { events_.push(make(kSetTeam, {static_cast<uint32_t>(team), 255})); }  // as the original: no player's number in it

void GameClient::spawn(int kit, int at) {
    if (at >= 0) {
        events_.push(make(kSpawnRequest, {static_cast<uint32_t>(std::min(at, 255)), static_cast<uint32_t>(std::clamp(kit, 0, 4))}));
        return;
    }
    // nobody chooses: one of our side's active groups, by the clock; the original server takes no kAnyGroup
    std::vector<int> ours;
    const auto me = players_.find(me_);
    if (const State* s = state(spawns_, Component::Spawns); s && me != players_.end() && con_) {
        int bit = 0;
        for (int number : spawn_group_numbers(*con_)) {
            const auto g = s->groups.find(bit++);
            if (g != s->groups.end() && g->second.active && g->second.team == me->second.team && number > 0) ours.push_back(number);
        }
    }
    const uint32_t group = ours.empty() ? kAnyGroup : static_cast<uint32_t>(ours[tick % ours.size()]);
    events_.push(make(kSpawnRequest, {group, static_cast<uint32_t>(std::clamp(kit, 0, 4))}));
}

void GameClient::say(int number, bool to_team) {
    if (playing_ && me_ >= 0) events_.push(make(kRadioMessage, {static_cast<uint32_t>(number), to_team, static_cast<uint32_t>(me_)}));
}

void GameClient::send(Client& link, const Action& a) {
    if (playing_) {
        unread_.push_back(a), ++sent_;
        if (unread_.size() > 15) unread_.pop_front();
    }
    const int seq = link.link().next_seq();
    if (seq < 0) return;
    Events ev;
    const bool events = events_.take(seq, kEventBits, ev);
    if (!events && !playing_) return;
    BitWriter w;
    w.u((playing_ ? 1u : 0u) | (events ? 2u : 0u), 6);
    if (playing_) {
        Actions list;
        const size_t n = std::min(unread_.size(), kActionsSent);  // the last ones; older ones not arrived are lost for good
        list.first = sent_ - static_cast<int32_t>(n) + 1;
        list.list.assign(unread_.end() - static_cast<std::ptrdiff_t>(n), unread_.end());
        write(w, list);
    }
    if (events) write(w, ev);
    link.send(w.bytes());
}

std::map<uint16_t, VehicleState> GameClient::vehicles() const {
    std::map<uint16_t, VehicleState> out;
    for (const auto& [id, t] : things_) {
        if (t.root != id || t.o.parts.empty() || t.o.parts[0].kind != Component::Body) continue;
        if (!(t.told & 0x10)) continue;  // hit points not told yet (its first update was lost): it would pass for a wreck
        VehicleState v;
        const State& s = t.o.states[0];
        v.name = t.tmpl, v.at = from_quat(s.rotation), v.hp = static_cast<float>(s.n[4]);
        std::copy(s.position.begin(), s.position.end(), v.at.m + 12);
        std::copy(s.velocity.begin(), s.velocity.end(), v.vel), std::copy(s.spin.begin(), s.spin.end(), v.spin);
        v.wrecked = s.n[4] <= 0;
        for (auto i = things_.find(id); i != things_.end() && i->second.root == id; ++i)
            for (size_t k = 0; k < i->second.o.parts.size(); ++k) {
                const Component& c = i->second.o.parts[k];
                const State& x = i->second.o.states[k];
                if (c.kind == Component::Bundle)
                    for (const std::string& part : c.parts) v.angles[{i->first - id, part}] = {x.f[0] * 180, x.f[1] * 180, x.f[2] * 180};
                if (c.kind == Component::Engine) v.engine.input = x.f[4] / 0.8f, v.engine.state = x.f[7] / 0.8f;
                if (c.kind == Component::Firearm)
                    for (const std::string& part : c.parts) v.ammo[{i->first - id, part}] = {x.n[0], x.n[1]};
                if (k == 0) v.seats.push_back(c.parts.empty() ? "" : c.parts[0]);
            }
        out.emplace(id, std::move(v));
    }
    return out;
}

std::map<int, SoldierState> GameClient::soldiers() const {
    std::map<int, SoldierState> out;
    for (const auto& [n, p] : players_) {
        SoldierState b;
        b.name = p.name, b.team = p.team, b.human = p.human;
        if (const State* s = state(p.net, Component::Player)) b.tally = {s->n[11], s->n[4], s->n[3]}, b.ping = s->n[16], b.fire = s->n[14], b.alt_fire = s->n[15], b.spawn_in = static_cast<float>(s->n[13]), b.kit = s->n[23];
        if (const State* s = state(p.soldier, Component::Soldier)) {
            b.life = p.soldier, b.tmpl = things_.at(p.soldier).tmpl, b.dead = p.controls == p.camera || s->n[7] <= 0;
            std::copy(s->position.begin(), s->position.end(), b.pos), b.pos[1] -= kAboveFeet, std::copy(s->velocity.begin(), s->velocity.end(), b.vel);
            float rot[3];
            euler(from_quat(s->rotation), rot);
            b.yaw = std::remainder(rot[0] - s->f[3] * kSpineRange, 360.0f), b.pitch = s->f[4] * kUpRange, b.hp = static_cast<float>(s->n[7]), b.parachute = (s->n[11] & 0x10) != 0;
            const auto anim = [&](int i) { return i >= 0 && static_cast<size_t>(i) < states_.size() ? states_[static_cast<size_t>(i)] : std::string(); };
            b.lower = anim(s->n[5]), b.upper = anim(s->n[6]);
            // The kit's item with that index; its rounds, if it has any, are an object of their own
            const auto kit = things_.find(p.kit);
            const ConObject* k = kit == things_.end() ? nullptr : find_template(*con_, kit->second.tmpl);
            for (size_t c = 0; k && c < k->props.size() && b.weapon.empty(); ++c)
                if (const auto& [m, a] = k->props[c]; m == "addtemplate" && !a.empty() && item_index(*con_, a[0]) == s->n[8]) b.weapon = a[0];
            for (auto i = kit; !b.weapon.empty() && i != things_.end() && i->second.root == p.kit; ++i)
                for (size_t c = 0; c < i->second.o.parts.size(); ++c)
                    if (const Component& w = i->second.o.parts[c]; w.kind == Component::Firearm && !w.parts.empty() && w.parts[0] == lower(b.weapon))
                        b.rounds = i->second.o.states[c].n[0], b.mags = i->second.o.states[c].n[1];
        }
        if (auto t = things_.find(p.controls); t != things_.end() && p.controls != p.soldier && p.controls != p.camera)
            b.veh = t->second.root, b.seat = p.controls - t->second.root;
        out.emplace(n, std::move(b));
    }
    return out;
}

std::vector<int> GameClient::flag_teams() const {
    std::vector<int> out;
    for (uint16_t id : flags_) {
        const State* s = state(id, Component::ControlPoint);
        out.push_back(s ? s->n[0] : 0);
    }
    return out;
}

// A scout's camera among the projectiles, as the original's client tells it: by damageType
static bool scouts(const Con& con, const std::string& tmpl) {
    if (const ConObject* t = find_template(con, tmpl))
        for (const auto& [k, a] : t->props)
            if (k == "damagetype" && !a.empty()) return std::atoi(a[0].c_str()) == 3;
    return false;
}

std::map<int, State> GameClient::scout_cameras() const {
    std::map<int, State> out;
    for (const auto& [id, t] : things_)
        if (!t.o.parts.empty() && t.o.parts[0].kind == Component::Projectile && t.told && scouts(*con_, t.tmpl)) out[t.o.states[0].n[6]] = t.o.states[0];
    return out;
}

std::map<uint16_t, Thrown> GameClient::thrown() const {
    std::map<uint16_t, Thrown> out;
    for (const auto& [id, t] : things_) {
        if (t.o.parts.empty() || t.o.parts[0].kind != Component::Projectile || !(t.told & 0x2) || !(t.told & 0x4) || scouts(*con_, t.tmpl)) continue;
        const State& s = t.o.states[0];
        Thrown& th = out[id];
        th.tmpl = t.tmpl, th.team = s.n[7], th.at = from_quat(s.rotation), th.over = s.n[2], th.exploded = s.n[3];
        std::copy(s.position.begin(), s.position.end(), th.at.m + 12);
    }
    return out;
}

float GameClient::tickets(int team) const {
    const State* s = state(score_, Component::Score);
    return s && (team == 1 || team == 2) ? static_cast<float>(s->n[team == 1 ? 9 : 20]) : 0.0f;
}

Shown GameClient::shown() const {
    Shown s;
    s.me = me_, s.soldiers = soldiers(), s.vehicles = vehicles(), s.thrown = thrown(), s.flags = flag_teams(), s.over = winner != 0;
    for (int t = 1; t <= 2; ++t) s.tickets[t] = tickets(t);
    if (const State* q = state(score_, Component::Score)) s.score[1] = q->n[8], s.score[2] = q->n[19], s.rounds_won[1] = q->n[10], s.rounds_won[2] = q->n[21];
    return s;
}

// ---- a client's window ----

void Follower::step(GameClient& net, Client& link, Game& game, const GameInput& in, float t, float dt) {
    constexpr float kDegrees = 57.29578f;
    game.sounds.clear();
    if (net.tick != tick_ && net.playing() && net.me() >= 0) {
        tick_ = net.tick;
        const Shown s = net.shown();
        const bool was_dead = game.dead(), was_riding = game.riding() >= 0;
        game.show(s);
        const auto me = s.soldiers.find(s.me);
        if (me != s.soldiers.end() && !game.dead()) {
            const SoldierState& b = me->second;
            if (was_dead || was_riding || game.riding() >= 0) {
                sent_.clear(), yaw_ = b.yaw, pitch_ = b.pitch, settled_ = false;
            } else {
                while (!sent_.empty() && sent_.front().number < net.applied) sent_.pop_front();
                if (!sent_.empty() && sent_.front().number == net.applied) {
                    // Where the server has us after that action against where we were then: the rest is what it has not seen yet
                    const Sent& then = sent_.front();
                    float by[3], off = 0;
                    for (int i = 0; i < 3; ++i) by[i] = b.pos[i] - then.pos[static_cast<size_t>(i)], off = std::hypot(off, by[i]);
                    worst = std::max(worst, off), off_sum += off, ++compared;
                    const float part = off > 2 ? 1.0f : off > 0.02f ? 0.2f : 0.0f;
                    for (float& x : by) x *= part;
                    if (part > 0) game.push_player(by);
                    // The same for the view: above what the format rounds off, the next actions turn the server's to ours
                    float yaw = std::remainder(b.yaw - then.yaw, 360.0f), pitch = b.pitch - then.pitch;
                    // Out of a vehicle, what was steered and still on its way turns the soldier: put right here, once
                    if (std::exchange(settled_, true)) worst_turn = std::max(worst_turn, std::fabs(yaw));
                    if (std::fabs(yaw) < 1.5f) yaw = 0;
                    if (std::fabs(pitch) < 3) pitch = 0;
                    yaw_ += yaw, pitch_ += pitch;
                    for (Sent& s2 : sent_) {
                        for (size_t i = 0; i < 3; ++i) s2.pos[i] += by[i];
                        s2.yaw += yaw, s2.pitch += pitch;
                    }
                }
            }
        }
    }
    // What was pressed between two actions goes with the next one
    GameInput next = in;
    next.use |= held_.use, next.reload |= held_.reload, next.prone |= held_.prone;
    next.jump |= held_.jump, next.fire |= held_.fire, next.alt_fire |= held_.alt_fire;
    if (next.select < 0) next.select = held_.select;
    if (next.seat < 0) next.seat = held_.seat;
    held_ = next;
    if (const int at = game.spawn_request(), kit = game.spawn.kit;
        net.playing() && game.dead() && (at != asked_group_ || kit != asked_kit_ || (at != 0 && t - asked_ > 2)))
        net.spawn(kit, at), asked_ = t, asked_group_ = at, asked_kit_ = kit;
    if (const int side = std::exchange(game.side_wish, 0); side && net.playing()) net.change_side(side);
    game.step(t, dt, in);
    if (net.hits != hits_) hits_ = net.hits, game.mark_hit();
    for (const auto& [who, number] : std::exchange(net.radio, {})) game.hear_radio(who, number);
    for (const auto& d : std::exchange(net.deaths, {})) game.hear_death(d.kind, d.killer, d.side, d.weapon, d.victim);
    if (const int number = game.take_radio()) net.say(number, game.radio_line(number, 0).radio >= 0);
    clock_ += dt;
    if (clock_ < 1 / kTickRate - 1e-4f) return;
    clock_ = std::min(clock_ - 1 / kTickRate, 1 / kTickRate);  // a long frame sends one, not a burst
    const bool on_foot = game.riding() < 0;
    float turn = 0, up = 0;
    if (on_foot && !game.dead())
        turn = std::remainder(game.cam.yaw * kDegrees - yaw_, 360.0f), up = game.cam.pitch * kDegrees - pitch_;
    const Action a = to_action(held_, turn / zoom_, up / zoom_, on_foot);
    from_action(a, {}, on_foot, turn, up);  // as the server will read it
    const float axis = turn_axis(held_.forward, held_.right);
    yaw_ += turn * zoom_, pitch_ += up * zoom_;
    zoom_ = game.cam.fov;
    held_ = {};
    net.send(link, a);
    game.recoil(net.sent(), axis, turn, up);
    yaw_ += turn, pitch_ += up;  // the server's own recoil moves its view as well: not to be sent
    if (!on_foot || game.dead()) return;
    sent_.push_back({net.sent(), game.player_position(), yaw_, pitch_});  // an action tells of the time just gone
    if (sent_.size() > 60) sent_.pop_front();
}

}  // namespace obf::net
