// Strategic AI ("SAI", one per team) from a level's ai/ scripts: strategic areas, strategies chosen by their
// prerequisites, bots sent to attack and defend areas. Rules as the dedicated server's dice::bf::ai::SAI.
// Spec: docs/formats/ai.md
#pragma once

#include <array>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "conscript.h"

namespace obf {

class Sai {
public:
    enum Status { Owned, Hostile, Neutral };
    struct Area {
        std::string name;
        float centre[2] = {}, half[2] = {};  // aiStrategicArea.create <name> <corner x/z> <centre x/z> <temperature>
        float temperature = 0;
        std::vector<std::string> flags;      // addObjectTypeFlag, lower case
        std::vector<int> neighbours;         // addNeighbour (one-way)
        std::map<std::string, std::array<float, 2>> orders;  // setOrderPosition <path-finding map> x/z
        bool takeable[3] = {true, true, true};
        int cp = -2;                         // ControlPoint flag: the control point inside it (-1 none, -2 not looked up)
        std::array<int, 3> status = {Neutral, Neutral, Neutral};  // per team (1, 2)
        bool has(const std::string& f) const;
        bool inside(float x, float z) const;
    };
    struct Condition {
        bool fuzzy = false, homogenous = false, abort = false;
        int compare = 0;      // 0 Equal ... 8 DifferenceSmaller
        int side = 0;         // 0 Friendly, 1 Enemy, 2 Both
        std::string what;     // the Conditional, lower case
        float constant = 0, target = 0;
        int strength = 0;     // 0 Required, 1 RequiredPositive, 2 RequiredNegative, 3 Advisory, 4 AdvisoryPositive, 5 AdvisoryNegative
    };
    struct Strategy {
        std::string name, prerequisite;
        float aggression = 0.5f, time_limit = 1e9f;
        int attacks = 0, defences = 0;
        std::map<std::string, float> mod[3];  // per status: object type or Front / Safe / Enemy / Neutral -> factor
    };
    // What the SAI sees at an update.
    struct Unit {
        int id;  // the caller's
        int team;
        float x, z;
    };
    struct ControlPoint {
        float x, z;
        int team;
    };

    std::vector<Area> areas;
    std::map<std::string, Condition> conditions;
    std::map<std::string, std::vector<std::pair<std::string, float>>> prerequisites;  // condition, weight
    std::map<std::string, Strategy> strategies;
    float period = 2;  // seconds between updates (AISettings::reset's SAIUpdateFrequency)

    // From con.settings (aiStrategicArea, aiStrategy, ai); false when the level has no areas.
    bool load(const Con& con);
    void update(float t, const std::vector<Unit>& units, const std::vector<ControlPoint>& cps, const float tickets[3], std::mt19937& rng);
    // The area a unit is sent to, -1 none.
    int order(int id) const;
    // Its position for a path-finding map (Infantry ...), else the area's centre.
    void order_position(int area, const std::string& map, float out[2]) const;
    const std::string& strategy(int team) const;  // active strategy, "" none
    // The spawn group a bot comes back at; of each, its points' x and z added up and their number.
    int spawn_group(int team, const std::map<int, std::array<float, 3>>& groups, std::mt19937& rng) const;

    struct Side {
        std::vector<std::string> list;  // ai.addSAIStrategy, in order
        int current = -1;
        float since = 0;   // when it was chosen
        int holds = 0;     // time limits run out under it
        std::vector<float> score;
        std::map<int, int> assigned;  // unit -> area
        std::map<int, bool> attacker;  // unit -> role
        std::vector<int> attack_areas, defence_areas;
    };
    Side side[3];

    float value(int team, const std::string& what, int of_team) const;  // a Conditional for a team's areas
private:
    float next = 0, now_ = 0, tickets_[3] = {};
    int units_[3] = {};
    float evaluate(int team, const Condition& c, float t) const;
    float score(int team, const Strategy& s, float t) const;
    float temperature(int team, const Area& a, const Strategy& s) const;
    void choose(int team, float t, std::mt19937& rng);
    void distribute(int team, const std::vector<Unit>& units);
};

}  // namespace obf
