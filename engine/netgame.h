// A game over the original's network protocol, on top of the transport (netconn) and the payloads (replica): the
// server shows its Game to every client and takes their actions; the client keeps what the server shows.
// Spec: docs/formats/network.md "Our networked game".
#pragma once
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "game.h"
#include "netconn.h"
#include "query.h"
#include "replica.h"

namespace obf::net {

constexpr float kTickRate = 30;  // actions and object updates per second, as the original's ticks

// Player input as an action and back. turn, up: degrees the view turned since the last one, on foot; prev: the action
// before, as keys such as "use" count when they go down.
Action to_action(const GameInput& in, float turn, float up, bool on_foot);
GameInput from_action(const Action& a, const Action& prev, bool on_foot, float& turn, float& up);

// The animation states' names by number: the order the level's scripts create them in. A copy for another weapon counts
// only when its name is new and one of its animations exists.
std::vector<std::string> animation_states(const Con& con);

// Rotations travel as the conjugate of the usual (active) quaternion of the matrix, x y z w.
std::array<float, 4> to_quat(const Mat4& m);
Mat4 from_quat(const std::array<float, 4>& q);

struct Thing {  // one networked object on either side
    Object o;
    std::string tmpl;    // lower case; of the object CreateObject made
    uint16_t root = 0;   // that object's id: its seats and weapons follow it
    uint32_t told = 0;   // client: the fields of its first component that have come; the rest are only zero
};

// The level's spawn groups in the spawn manager's order, which is by number and not as the scripts make them
std::set<int> spawn_group_numbers(const Con& con);

class GameServer {
public:
    std::string name = "OpenBF1942-Plus server", level, mode = "conquest", mod = "bf1942";  // level: its folder; all but the name in lower case

    std::vector<std::array<std::string, 3>> maps;  // the server's map list, for the clients: level, mode, mod; empty: only this one

    // A round begins in `game`, just built from `con`; both must live until the next one. People keep their places.
    void start(const Con& con, Game& game);
    // Takes every event of the connections, those that handling them adds too (a client thrown out); returns them, for a log
    std::vector<Event> receive(Server& link);
    void actions();             // hands the game each person's next action; once per tick, before the game moves on
    void send(Server& link);    // once per tick, after it: what changed, to every client
    // Tells everybody to join again with that 4-character password, for another level, perhaps of another mod. They are to
    // be disconnected (kLevelReason) once it had time to arrive, and a new GameServer to take over.
    void leave(const std::string& reconnect, const std::string& next_mod);
    // The datagrams that answer a query of the server lists (GameSpy's: \\status\\ and its parts); none: not one of them
    std::vector<std::string> answer(const std::string& query, const Server& link, uint16_t port);
    size_t people() const;

private:
    struct Seen {               // an object as one client has it
        std::vector<State> states;
        std::vector<uint32_t> lost;  // fields to send again, by component
        uint32_t at = 0;        // tick of the last update sent
        bool ready = false;     // the client has its CreateObject
    };
    struct Peer {
        int link = -1, who = -1;    // who: its place in the game
        std::string name;
        bool playing = false;       // its level is loaded: object updates go out
        EventQueue events;
        EventOrder order;
        std::map<uint16_t, Seen> seen;
        std::deque<std::pair<int, std::vector<uint16_t>>> creating;  // event block -> objects it creates
        std::map<int, std::vector<std::pair<uint16_t, std::vector<uint32_t>>>> flying;  // packet -> fields it carries
        std::deque<std::pair<int32_t, Action>> actions;
        int resets = 0;             // ResetMap events it is not yet known to have
        int32_t last = -1;          // the last action applied; -1 none yet
        Action prev;
        uint16_t control = 0;
        RadioLimit radio, sides;  // sides: a change costs a bot of the other side its life, so not without end
        bool hit = false;           // a shot of its hit someone since the last packet
        int team = 0;
    };
    struct Root { std::string tmpl; int count = 0; float pos[3] = {}, rot[3] = {}; };
    struct Place { int life = 0, team = 0, veh = -1, seat = -1; bool dead = true, human = false; uint16_t soldier = 0, kit = 0, item = 0, aboard = 0; std::string name; };  // aboard: the vehicle it rides or died in

    const Con* con_ = nullptr;
    Game* game_ = nullptr;
    std::vector<Peer> peers_;
    std::map<uint16_t, Thing> things_;
    std::map<uint16_t, Root> roots_;
    std::vector<Place> places_;
    std::vector<std::pair<uint16_t, int>> vehicles_;  // its object and life
    std::map<int, uint16_t> flags_;
    std::map<int, std::pair<int, uint16_t>> cameras_;  // scouts' (Game::ScoutCamera): number and object
    std::map<int, uint16_t> thrown_;  // Game::thrown: the shot and its object
    std::map<std::string, int> states_;                              // animation state numbers by name
    std::map<std::string, std::vector<Components>> parts_;           // component lists by template
    uint16_t next_ = 0, kept_ = 0;  // the next object id; the first that is not a flag's, which outlive a round
    uint32_t tick_ = 0, queries_ = 0;
    int winner_ = 0;
    std::array<int, 3> won_{};  // rounds by side: another level takes a new GameServer

    int number(const std::string& tmpl) const;
    uint16_t create(const std::string& tmpl, const float pos[3], const float rot[3]);
    void destroy(uint16_t root);
    void broadcast(const GameEvent& e);
    void receive(Server& link, const Event& e);
    void put(Peer& p, GameEvent e);
    GameEvent created(uint16_t root) const;
    GameEvent player_event(size_t i, bool remote) const;
    GameEvent camera_event(size_t i) const;
    void welcome(Peer& p);
    void radio(Peer& from, const GameEvent& e);
    void clear_round();
    GameEvent rules_event() const;
    void update();
    void send(Server& link, Peer& p, const std::vector<SoldierState>& soldiers);
    std::vector<std::string> seats(uint16_t root) const;  // the templates of an object and those that follow it
};

class GameClient {
public:
    // on_level: loads the level (its folder's name) and mode and gives its scripts; called from receive(), so it may
    // take its time. Called again for every new round.
    using OnLevel = std::function<const Con*(const std::string& level, const std::string& mode)>;
    GameClient(std::string name, int team, OnLevel on_level) : name_(std::move(name)), team_(team), on_level_(std::move(on_level)) {}

    void receive(const Event& e);
    void spawn(int kit, int group = -1);          // asks to come back with that kit at a spawn group: -1 one of its side's, 0 takes it back
    void change_side(int team);                   // asks for that side: the server says when it is so
    void say(int number, bool to_team);           // a radio message (Game::RadioLine)
    void send(Client& link, const Action& a);     // once per tick

    bool playing() const { return playing_; }
    int me() const { return me_; }                // index in soldiers(); -1 not told yet
    std::map<int, SoldierState> soldiers() const;              // by player number
    std::map<uint16_t, VehicleState> vehicles() const;         // by object id
    // SoldierState.veh is an object id here. Flags in the order the server created them.
    std::vector<int> flag_teams() const;
    float tickets(int team) const;
    std::map<int, State> scout_cameras() const;    // by the player who placed it
    std::map<uint16_t, Thrown> thrown() const;     // by object
    Shown shown() const;                           // all of it, for Game::show
    int32_t sent() const { return sent_; }         // the number of the last action
    std::string reconnect, next_mod;               // set once the server is about to go on to another level: join again with that password
    int winner = 0;                                // GameStatus 2 seen: 1 (who won is not told)
    int32_t applied = 0;                           // the last of our actions the server had applied
    size_t waiting() const { return unread_.size(); }  // actions sent and not yet applied
    uint32_t tick = 0;
    std::vector<std::pair<int, int>> radio;        // heard and not yet taken: player, message number
    struct Death { int kind = 0; std::string killer; int side = 0; std::string weapon, victim; };  // as Game::hear_death
    std::vector<Death> deaths;                     // told and not yet taken
    size_t hits = 0;                               // times the server said a shot of ours hit someone
    size_t unknown = 0;                            // object updates about ids we were not told of, and orders to destroy what is gone
    std::string server_name;

private:
    struct Player { std::string name; int team = 0; uint16_t net = 0, camera = 0, controls = 0, soldier = 0, kit = 0, aboard = 0; bool human = false; };
    std::string name_;
    int team_, me_ = -1;
    OnLevel on_level_;
    const Con* con_ = nullptr;
    std::string level_, mode_;
    bool playing_ = false;
    EventQueue events_;
    EventOrder order_;
    std::map<uint16_t, Thing> things_;
    std::vector<uint16_t> flags_;
    std::map<int, Player> players_;
    std::vector<std::string> states_;
    std::map<int, std::string> templates_;
    std::map<std::string, std::vector<Components>> parts_;
    uint16_t spawns_ = 0, score_ = 0;
    std::deque<Action> unread_;                    // sent and not yet applied; the last is number sent_
    int32_t sent_ = 0;

    void handle(const GameEvent& e);
    const State* state(uint16_t id, Component::Kind k) const;
};

// Plays a client's game: shows it what came, sends the player's actions 30 times a second, and lets the player's own
// soldier walk at once, corrected by what the server says of each action.
class Follower {
public:
    double off_sum = 0;                            // how far our own soldier was from where the server had it
    float worst = 0, worst_turn = 0;               // m, degrees
    size_t compared = 0;
    void step(GameClient& net, Client& link, Game& game, const GameInput& in, float t, float dt);

private:
    struct Sent { int32_t number; std::array<float, 3> pos; float yaw, pitch; };  // as we were when it ended
    std::deque<Sent> sent_;
    GameInput held_;
    int asked_group_ = 0, asked_kit_ = 0;          // the last spawn request
    float clock_ = 0, asked_ = -10, yaw_ = 0, pitch_ = 0;  // yaw_, pitch_: the view as the server has it
    float zoom_ = 1;  // what the server slows the next action's turn by: our zoom as of the last one
    bool settled_ = false;  // compared since it got off a vehicle
    uint32_t tick_ = 0;
    size_t hits_ = 0;  // of net.hits, those already marked
};

}  // namespace obf::net
