// Game rules: flags (ControlPoint) changing hands, tickets, team scores. Spec: docs/formats/weapons.md "Conquest", "Other game modes"
#pragma once
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "conscript.h"

namespace obf {

struct ConquestFlag {
    std::string name;      // setControlPointName
    std::string tmpl;      // its ControlPoint template
    float pos[3] = {};
    float radius = 10, to_get = 5, to_lose = 5;  // radius, timeToGetControl, timeToLoseControl (s; ControlPointTemplate defaults)
    int team = 0, group = -1;                      // owner (0 nobody), spawnGroupId
    bool locked = false;                           // unableToChangeTeam (main bases)
    float progress = 0;                            // towards neutral (owned) or towards the attacker (neutral)
    int attacker = 0;
    int area_value = 0;                            // areaValue: what holding it weighs in the ticket bleed (0 default)
};

// CTF (FlagBase / Flag templates): each base keeps its team's flag at home (base + setFlagLocation).
struct CtfFlag {
    int team = 0;                                     // the base's team (owner of the flag)
    std::string tmpl;                                 // flagTemplate
    float base[3] = {}, offset[3] = {}, pos[3] = {};  // base origin, flag offset on it, flag position now
    float base_radius = 5, radius = 5, respawn = 10;  // FlagBase radius, Flag radius, Flag TimeToReSpawn (s)
    int carrier = -1;                                 // soldier id carrying it
    bool home = true;
    float timer = 0;                                  // dropped: seconds until it goes home
};
// Objective mode (ObjectiveSpawner instances placing DestroyTargetObjective / ANDCompositeObjective / TimerObjective).
struct Objective {
    std::string spawner;                // the ObjectSpawner instance's setName, as composites and the root name it
    int kind = 0;                       // 0 destroy target, 1 AND composite, 2 timer
    std::string target;                 // setTargetName (destroy): an object instance's setName
    std::vector<std::string> children;  // addObjectiveSpawnerToComposite
    float time_limit = 0, delay = 0;    // timeLimit (timer, s), setObjectiveDelay (s)
    float timer = 0, waited = -1;       // timer: seconds run; waited: seconds since its condition held (-1 not yet)
    bool done = false;
};
struct CtfSoldier {  // a living soldier
    int id, team;
    float pos[3];
    bool on_foot;
};

// What each event is worth, to the player and to their team alike: the executable's defaults, which the game's
// ScoreManagerSettings[CTF|TDM].con replace.
struct ScoreRules { int kill = 3, death = -1, team_kill = -3, capture = 20, attack = 5, defence = 5; };

struct Conquest {
    std::vector<ConquestFlag> flags;
    std::array<float, 3> tickets{0, 100, 100}, bleed{0, 0, 0};  // [team]; bleed: tickets lost per minute
    int players = 16;  // the server's player limit, which scales tickets and bleed (16: as the scripts say)
    std::array<float, 3> bleed_timer{-1, -1, -1};  // [team]: seconds to its next ticket lost (-1: not running)
    int winner = 0;  // 0 playing, -1 a draw
    // GamePlayMode as the dedicated server numbers it: 1 CTF, 2 conquest, 3 TDM, 4 co-op. Tickets count in conquest and
    // co-op only; TDM ends when a team's score reaches score_limit (game.serverScoreLimit, 0: no limit).
    int mode = 2, score_limit = 0;
    // game.serverGameTime in seconds (0: none, the retail default); at it the side with the larger share of its
    // starting tickets wins (conquest, co-op), else the higher score; equal is a draw.
    float time_limit = 0, elapsed = 0;
    std::array<float, 3> start_tickets{0, 100, 100};
    std::array<int, 3> score{0, 0, 0};  // [team]
    std::array<int, 3> rounds_won{0, 0, 0};  // on this level, as the server counts them
    ScoreRules worth;
    std::vector<std::pair<int, int>> awards;  // CTF: soldier id, points; what update_ctf gave in its last call
    bool tickets_count() const { return mode == 2 || mode == 4; }  // objective mode sets them from the objectives
    std::vector<CtfFlag> ctf;            // CTF only
    std::array<int, 3> captures{0, 0, 0};  // [team]: CTF captures, what the score limit counts there
    // The flag `id` carries (index into ctf), else -1.
    int carrying(int id) const;
    std::vector<std::string> update_ctf(float dt, const std::vector<CtfSoldier>& alive);
    std::vector<Objective> objectives;  // objective mode (5) only
    std::array<std::string, 3> root;    // [team]: objectiveManager.setRootObjectSpawner, the objective that wins it
    // health: remaining share (0 destroyed .. 1) of each destroy target by name; a name missing counts as destroyed.
    std::vector<std::string> update_objectives(float dt, const std::map<std::string, float>& health);
    float progress(const std::string& spawner, const std::map<std::string, float>& health) const;  // 0 .. 1

    // present[i][team]: living soldiers of each team inside flag i's radius. Returns what changed, for display.
    std::vector<std::string> update(float dt, const std::vector<std::array<int, 3>>& present);
    // a soldier of `team` died, killed by team `killer` (0: none, a fall), costing its team `cost` tickets
    void death(int team, int killer = 0, int cost = 1);
    int owned(int team) const;
};

// Flags: ControlPoint instances of the level; tickets: game.setNumberOfTickets / setTicketLostPerMin.
// players: the server's limit; share: the bot percentage / 100, of a single player script's own limit.
Conquest conquest_from(const Con& con, int players = 16, float share = 1);

// The team a joining player or bot goes to (the server's PlayerManager::getTeamToAddPlayer): the one under its share
// r1 : r2 of n1 + n2 players, else the one that ends nearer to it, else by the coin.
int team_to_add(int n1, int n2, float r1, float r2, bool coin);

}  // namespace obf
