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

struct Conquest {
    std::vector<ConquestFlag> flags;
    std::array<float, 3> tickets{0, 100, 100}, bleed{0, 0, 0};  // [team]; bleed: tickets lost per minute
    int winner = 0;
    // GamePlayMode as the dedicated server numbers it: 1 CTF, 2 conquest, 3 TDM, 4 co-op. Tickets count in conquest and
    // co-op only; TDM ends when a team's score reaches score_limit (game.serverScoreLimit, 0: no limit).
    int mode = 2, score_limit = 0;
    std::array<int, 3> score{0, 0, 0};  // [team]: kill +3 to the killer's team, death -1 (ScoreManager defaults)
    bool tickets_count() const { return mode == 2 || mode == 4; }

    // present[i][team]: living soldiers of each team inside flag i's radius. Returns what changed, for display.
    std::vector<std::string> update(float dt, const std::vector<std::array<int, 3>>& present);
    void death(int team, int killer = 0);  // a soldier of `team` died, killed by team `killer` (0: none, a fall)
    int owned(int team) const;
};

// Flags: ControlPoint instances of the level; tickets: game.setNumberOfTickets / setTicketLostPerMin.
Conquest conquest_from(const Con& con);

}  // namespace obf
