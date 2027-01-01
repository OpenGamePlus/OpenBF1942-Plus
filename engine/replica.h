// What a data payload carries: player actions, game events, object updates; read and written as the original lays them
// out. Component lists are built from the level's object templates. No sockets and no connection state.
// Spec: docs/formats/network.md "Payload" (reference reader: tools/bfnet.py).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "conscript.h"
#include "net.h"

namespace obf::net {

using Vec = std::array<float, 3>;

// Numbers of the player inputs (c_PI*): the first six are an action's axes, 8 and up its buttons.
enum Input : int {
    kYaw, kPitch, kRoll, kThrottle, kLookX, kLookY, kFire = 8, kJump, kUse, kWalk = 12, kRun, kSelect1 = 14,  // .. 22: kSelect9
    kAltFire = 23, kReload, kDrop, kLie = 28, kCrouch
};

struct Action {
    std::array<uint16_t, 6> axes{2047, 2047, 2047, 2047, 2047, 2047};
    uint32_t buttons = 0;
    float axis(int i) const { return (static_cast<float>(axes[static_cast<size_t>(i)]) / 4095 * 2 - 1) * 16; }
    void axis(int i, float v);  // clamped to [-16, 16]
    bool button(int input) const { return buttons >> (input - 8) & 1; }
    void press(int input) { buttons |= 1u << (input - 8); }
};

constexpr size_t kActionsSent = 3;  // in a packet, as the original sends; its server has no room for many more, so never raise it

struct Actions {
    int32_t first = 0;  // number of the first action
    std::vector<Action> list;
};

// Game events by number; the ones we do not use have a layout but no name here.
enum EventId : uint8_t {
    kAck = 2, kSimulation = 4, kCreateMultipleObjects, kDestroyObject, kCreateObject, kCreatePlayer, kSetDefaultVehicle,
    kSetVehicle, kExitVehicle, kDestroyPlayer, kConnectionType = 15, kCreatePlayerAck = 17, kMap = 19, kChallenge,
    kChallengeResponse, kGameRules, kWelcomeMsg, kResetMap, kServerInfo = 26, kServerInfo2, kHandlePickup = 35, kGameStatus,
    kControlPointCaptured, kChatFragment = 40, kTimerSync, kScoreMsg, kSpawnRequest = 47, kDataBaseComplete = 52,
    kDatabaseCompleteAck, kSetLevel, kSessionId, kSetTeam = 57, kRadioMessage, kHitFromPos = 60
};

struct GameEvent {
    uint8_t id = 0;
    std::vector<uint32_t> n;     // its integers and flags, in order (signed ones as their two's complement)
    std::vector<float> f;        // its floats, in order
    std::vector<std::string> s;  // its strings and raw bytes, in order
};

struct Events {
    uint8_t block = 0;    // 5-bit number of the block
    bool resent = false;  // a block sent again after its packet was lost
    std::vector<GameEvent> list;
};

// The original's reliable events, sending side: numbered blocks, at most 14 without a report, a lost one sent again.
class EventQueue {
public:
    void push(GameEvent e) { waiting_.push_back(std::move(e)); }
    // The block to put in the data packet of sequence `seq`, at most max_bits long; false: none to send.
    bool take(int seq, size_t max_bits, Events& out);
    void report(int seq, bool delivered);  // of a data packet, in the order sent (Event::Delivered / Lost)
    bool settled(int block) const { return ((block - oldest_) & 31) >= ((next_ - oldest_) & 31); }  // it and all before arrived
    bool idle() const { return waiting_.empty() && lost_.empty() && flying_.empty(); }

private:
    std::deque<GameEvent> waiting_;
    std::deque<Events> lost_;
    std::map<int, Events> flying_;  // by packet sequence
    std::array<bool, 32> done_{};
    int next_ = 0, oldest_ = 0;     // blocks: the next number, the oldest not yet reported delivered
};

// Receiving side: hands the blocks over in order, each once.
class EventOrder {
public:
    std::vector<GameEvent> receive(const Events& e);

private:
    std::map<int, Events> early_;
    int next_ = 0;
};

struct Component {
    enum Kind { Body, Seat, Engine, Bundle, Firearm, Spring, Soldier, Projectile, ControlPoint, Kit, Player, Score, Spawns, Camera, Unknown };
    Kind kind = Body;
    int a = 0, b = 0;  // Body: mobile physics, hit points; Soldier: hit points; Engine: gears; Firearm: magSize, numOfMag;
                       // Spawns: groups of the level
    std::vector<std::string> parts{};  // lower-case templates that share it, the first is the one read
};

// One component's state; only the fields whose mask bit is set travel. Integers and scalars are kept under the number
// of their mask bit (Body: hit points n[4]; Soldier: n[7]; Firearm: rounds n[0], magazines n[1]). Scalars are in
// [-1, 1], times a limit of the template. Which bit is which: docs/formats/network.md "Ghost updates".
struct State {
    uint32_t mask = 0;
    Vec position{}, velocity{}, acceleration{}, friction{}, spin{}, spin_acceleration{}, spin_friction{}, target{};
    std::array<float, 4> rotation{0, 0, 0, 1};
    std::array<int32_t, 25> n{};
    std::array<float, 10> f{};
    bool flag = false;  // Soldier: on a moving object; Player: the last flag
    struct Group { uint8_t team = 0, x = 0, z = 0; bool active = false; };  // x and z: of 255 across the map
    std::map<int, Group> groups;  // Spawns: by the group's bit
};

struct Ghost {
    enum Kind { None, Update, Invalid, Remove } kind = Update;
    uint16_t id = 0;
    bool initial = false;       // the first update of the object for this client: nothing to interpolate from (unverified)
    bool known = true;          // read: false when no component list was at hand (skipped)
    std::vector<State> states;  // one per component; read: the object's last states with the update's fields over them
};

struct Control {  // the state of what the player controls
    int32_t input = 0;       // the last action applied
    bool flag = false;       // a shot of the player's hit someone: the client marks its crosshair
    Vec position{};          // the reference of every position in the packet
    uint16_t id = 0;
    bool delta = false;      // sent as positions and velocities against the last whole state with this number:
    uint8_t baseline = 0;
    bool whole = true;       // read: `states` are absolute; false when that state (Object::baselines) never came
    bool known = true;
    std::vector<State> states;
};

struct Ghosts {
    uint32_t tick = 0;  // 30 per second from the start of the round
    bool has_control = false;
    Control control;
    std::vector<Ghost> list;
};

struct Payload {
    int mask = 0;  // bits 0-2: which of the three the packet has; 3: downloads (not read)
    Actions actions;
    Events events;
    Ghosts ghosts;
};

using Components = std::vector<Component>;
struct Object {
    Components parts;
    std::vector<State> states;  // as last known: an update read on top of it gives the whole state
    std::map<uint8_t, std::vector<State>> baselines{};  // its whole control states by number, kept by the reader's owner
};
// networkable id -> the object, or null. Called after `on_events` saw the packet's events.
using Lookup = std::function<const Object*(uint16_t)>;

// Throws std::runtime_error on anything malformed. on_events: called with the packet's event section, before its
// object updates are read (an event creates the object an update of the same packet is about).
Payload read_payload(const std::vector<uint8_t>& d, const Lookup& lookup, const std::function<void(const Events&)>& on_events = {});

// Writers of the sections, to go into a payload after its 6-bit mask, in this order
void write(BitWriter& w, const Actions& a);
void write(BitWriter& w, const Events& e);
void write(BitWriter& w, const GameEvent& e);
void write(BitWriter& w, const Ghosts& g, const Lookup& lookup);

// The networked objects one template makes, on consecutive ids: itself, the seats below it, then the parts whose info
// forces an id of their own (a kit's weapons). Rules: docs/formats/network.md "Descriptor contents".
std::vector<Components> components(const Con& con, const std::string& tmpl);
std::vector<State> fresh(const Components& parts);  // their states when made: weapons are full

}  // namespace obf::net
