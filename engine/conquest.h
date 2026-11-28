// Game rules: flags (ControlPoint) changing hands, tickets, team scores. Spec: docs/formats/weapons.md "Conquest", "Other game modes"
#pragma once
#include <array>
#include <string>
#include <vector>
#include "con.h"

namespace obf {

struct ConquestFlag {
    std::string name;      // setControlPointName
    float pos[3] = {};
    float radius = 10, to_get = 10, to_lose = 10;  // radius, timeToGetControl, timeToLoseControl (s)
    int team = 0, group = -1;                      // owner (0 nobody), spawnGroupId
    bool locked = false;                           // unableToChangeTeam (main bases)
    float progress = 0;                            // towards neutral (owned) or towards the attacker (neutral)
    int attacker = 0;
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
struct CtfSoldier {  // a living soldier
    int id, team;
    float pos[3];
    bool on_foot;
};

struct Conquest {
    std::vector<ConquestFlag> flags;
    std::array<float, 3> tickets{0, 100, 100}, bleed{0, 0, 0};  // [team]; bleed: tickets lost per minute
    int winner = 0;  // 0 playing, -1 a draw
    // GamePlayMode as the dedicated server numbers it: 1 CTF, 2 conquest, 3 TDM, 4 co-op. Tickets count in conquest and
    // co-op only; TDM ends when a team's score reaches score_limit (game.serverScoreLimit, 0: no limit).
    int mode = 2, score_limit = 0;
    // game.serverGameTime in seconds (0: none, the retail default); at it the side with the larger share of its
    // starting tickets wins (conquest, co-op), else the higher score; equal is a draw.
    float time_limit = 0, elapsed = 0;
    std::array<float, 3> start_tickets{0, 100, 100};
    std::array<int, 3> score{0, 0, 0};  // [team]: kill +3 to the killer's team, death -1 (ScoreManager defaults)
    bool tickets_count() const { return mode == 2 || mode == 4; }
    std::vector<CtfFlag> ctf;            // CTF only
    std::array<int, 3> captures{0, 0, 0};  // [team]: CTF captures, what the score limit counts there
    // The flag `id` carries (index into ctf), else -1.
    int carrying(int id) const;
    std::vector<std::string> update_ctf(float dt, const std::vector<CtfSoldier>& alive);

    // present[i][team]: living soldiers of each team inside flag i's radius. Returns what changed, for display.
    std::vector<std::string> update(float dt, const std::vector<std::array<int, 3>>& present);
    void death(int team, int killer = 0);  // a soldier of `team` died, killed by team `killer` (0: none, a fall)
    int owned(int team) const;
};

// Flags: ControlPoint instances of the level; tickets: game.setNumberOfTickets / setTicketLostPerMin.
Conquest conquest_from(const Con& con);

}  // namespace obf
