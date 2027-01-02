#include "sai.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace obf {

namespace {

float fnum(const std::vector<std::string>& a, size_t i, float def = 0) {
    if (i >= a.size()) return def;
    float v = static_cast<float>(std::atof(a[i].c_str()));
    return std::isfinite(v) ? v : def;
}

bool vec2(const std::vector<std::string>& a, size_t i, float out[2]) {  // "x/z"
    if (i >= a.size()) return false;
    size_t s = a[i].find('/');
    if (s == std::string::npos) return false;
    out[0] = static_cast<float>(std::atof(a[i].substr(0, s).c_str())), out[1] = static_cast<float>(std::atof(a[i].substr(s + 1).c_str()));
    return std::isfinite(out[0]) && std::isfinite(out[1]);
}

int index_of(const char* const* names, int n, const std::string& s) {
    for (int i = 0; i < n; ++i)
        if (s == names[i]) return i;
    return -1;
}

const char* kCompare[] = {"equal", "equalgreater", "equalsmaller", "quotient", "quotientgreater", "quotientsmaller", "difference", "differencegreater", "differencesmaller"};
const char* kStrength[] = {"required", "requiredpositive", "requirednegative", "advisory", "advisorypositive", "advisorynegative"};
const char* kSide[] = {"friendly", "enemy", "both"};
const char* kStatus[] = {"owned", "hostile", "neutral"};

}  // namespace

bool Sai::Area::has(const std::string& f) const { return std::find(flags.begin(), flags.end(), f) != flags.end(); }

bool Sai::Area::inside(float x, float z) const {  // ref2::insideCentreBox: the corner mirrored about the centre
    return std::fabs(x - centre[0]) <= half[0] && std::fabs(z - centre[1]) <= half[1];
}

bool Sai::load(const Con& con) {
    auto get = [&](const char* sub) {
        auto it = con.settings.find(sub);
        static const std::vector<std::pair<std::string, std::vector<std::string>>> none;
        return it == con.settings.end() ? none : it->second;
    };
    std::vector<std::vector<std::string>> neighbour_names;
    int cur = -1;
    for (const auto& [m, a] : get("aistrategicarea")) {
        if (m == "create" && a.size() >= 3) {
            Area ar;
            float corner[2];
            if (!vec2(a, 1, corner) || !vec2(a, 2, ar.centre)) continue;
            ar.name = lower(a[0]), ar.half[0] = std::fabs(ar.centre[0] - corner[0]), ar.half[1] = std::fabs(ar.centre[1] - corner[1]);
            ar.temperature = fnum(a, 3);
            areas.push_back(ar), neighbour_names.emplace_back();
            cur = static_cast<int>(areas.size()) - 1;
        } else if (m == "setactive" && !a.empty()) {  // selects the area the next lines edit
            cur = -1;
            for (size_t i = 0; i < areas.size(); ++i)
                if (areas[i].name == lower(a[0])) cur = static_cast<int>(i);
        } else if (cur < 0 || a.empty()) {
            continue;
        } else if (Area& ar = areas[static_cast<size_t>(cur)]; m == "addneighbour") {
            neighbour_names[static_cast<size_t>(cur)].push_back(lower(a[0]));
        } else if (m == "addobjecttypeflag") {
            ar.flags.push_back(lower(a[0]));
        } else if (m == "setorderposition" && a.size() >= 2) {
            float p[2];
            if (vec2(a, 1, p)) ar.orders[lower(a[0])] = {p[0], p[1]};
        } else if (m == "setside") {  // 1: team 1's, so team 2's enemy; 2 the reverse; else neutral to both
            int s = std::atoi(a[0].c_str());
            ar.status = {Neutral, s == 1 ? Owned : s == 2 ? Hostile : Neutral, s == 2 ? Owned : s == 1 ? Hostile : Neutral};
        } else if (m == "settakeable" && a.size() >= 2) {
            int tm = std::atoi(a[0].c_str());
            if (tm >= 1 && tm <= 2) ar.takeable[tm] = std::atoi(a[1].c_str()) != 0;
        }
    }
    for (size_t i = 0; i < areas.size(); ++i)
        for (const std::string& n : neighbour_names[i])
            for (size_t j = 0; j < areas.size(); ++j)
                if (areas[j].name == n && j != i) areas[i].neighbours.push_back(static_cast<int>(j));

    Strategy* st = nullptr;
    std::vector<std::pair<std::string, float>>* pre = nullptr;
    Condition* cond = nullptr;
    for (const auto& [m, a] : get("aistrategy")) {
        if (a.empty()) continue;
        if (m == "createstrategy") st = &strategies[lower(a[0])], st->name = lower(a[0]);
        else if (m == "createprerequisite") pre = &prerequisites[lower(a[0])];
        else if ((m == "createconstantcondition" && a.size() >= 6) || (m == "createhomogenouscondition" && a.size() >= 5)) {
            cond = &conditions[lower(a[0])];
            *cond = Condition{};
            cond->homogenous = m == "createhomogenouscondition";
            cond->fuzzy = lower(a[1]) != "crisp";  // shortcut: FuzzySqr (sign x square) taken as Fuzzy; no retail level uses it
            cond->compare = std::max(0, index_of(kCompare, 9, lower(a[2])));
            cond->side = std::max(0, index_of(kSide, 3, lower(a[3])));
            cond->what = lower(a[4]);
            cond->constant = fnum(a, 5);
        } else if (m == "addcondition" && pre) pre->push_back({lower(a[0]), fnum(a, 1, 1)});
        else if (m == "setconditionstrength" && cond) cond->strength = std::max(0, index_of(kStrength, 6, lower(a[0])));
        else if (m == "setisabortcondition" && cond) cond->abort = std::atoi(a[0].c_str()) != 0;
        else if (m == "targetvalue" && cond) cond->target = fnum(a, 0);
        else if (!st) continue;
        else if (m == "aggression") st->aggression = std::clamp(fnum(a, 0, 0.5f), 0.0f, 1.0f);
        else if (m == "numberofattacks") st->attacks = std::clamp(std::atoi(a[0].c_str()), 0, 64);
        else if (m == "numberofdefences") st->defences = std::clamp(std::atoi(a[0].c_str()), 0, 64);
        else if (m == "timelimit") st->time_limit = std::max(1.0f, fnum(a, 0, 1e9f));
        else if (m == "setprerequisite") st->prerequisite = lower(a[0]);
        else if (m == "setstrategicobjectsmodifier" && a.size() >= 2) {  // no status: all three
            int s = a.size() >= 3 ? index_of(kStatus, 3, lower(a[2])) : -1;
            for (int k = 0; k < 3; ++k)
                if (s < 0 || s == k) st->mod[k][lower(a[0])] = fnum(a, 1, 1);
        }
    }
    for (const auto& [m, a] : get("ai"))
        if (m == "addsaistrategy" && a.size() >= 2) {
            int tm = std::atoi(a[0].c_str());
            if (tm >= 1 && tm <= 2 && strategies.count(lower(a[1]))) side[tm].list.push_back(lower(a[1]));
        }
    for (int tm = 1; tm <= 2; ++tm) side[tm].score.assign(side[tm].list.size(), 0.0f);
    return !areas.empty();
}

// Conditionals: an area type counts the team's own areas of it; Front its own areas next to an enemy one (Front<type>
// of that type), Safe the rest; NumberOf*Areas by status. shortcut: the mapping of names to the server's statistics
// is inferred, and unit strengths (Infantery, Air ...) other than the bot count are 0.
float Sai::value(int team, const std::string& what, int of) const {
    if (what == "unitconstant" || what == "security") return 1;
    if (what == "ticket") return tickets_[of];
    if (what == "time") return now_;
    if (what == "starttime") return now_ - side[team].since;
    if (what == "attacks") return static_cast<float>(side[of].attack_areas.size());
    if (what == "defences") return static_cast<float>(side[of].defence_areas.size());
    if (what == "infantery" || what == "infantry") return static_cast<float>(units_[of]);
    float n = 0;
    for (const Area& a : areas) {
        int s = a.status[static_cast<size_t>(of)];
        bool front = s == Owned && std::any_of(a.neighbours.begin(), a.neighbours.end(),
                                               [&](int j) { return areas[static_cast<size_t>(j)].status[static_cast<size_t>(of)] == Hostile; });
        if (what == "numberoffriendlyareas") n += s == Owned;
        else if (what == "numberofhostileareas") n += s == Hostile;
        else if (what == "numberofneutralareas") n += s == Neutral;
        else if (what == "front") n += front;
        else if (what == "safe") n += s == Owned && !front;
        else if (what.rfind("front", 0) == 0) n += front && a.has(what.substr(5));
        else n += s == Owned && a.has(what);
    }
    return n;
}

float Sai::evaluate(int team, const Condition& c, float) const {
    float own = value(team, c.what, team), enemy = value(team, c.what, 3 - team), d, ref;
    int kind = c.compare % 3;  // 0 equal, 1 greater, 2 smaller
    bool quotient = c.compare >= 3 && c.compare < 6;
    if (c.homogenous) {  // the two sides against each other: quotient or difference against targetValue
        if (quotient && enemy == 0) return kind == 1 ? (c.fuzzy ? 1000.0f : 1.0f) : (c.fuzzy ? -1000.0f : -1.0f);
        d = quotient ? own / enemy : own - enemy, ref = c.target;
    } else {
        d = c.side == 1 ? enemy : c.side == 0 ? own : own - enemy, ref = c.constant;
    }
    if (c.fuzzy) return kind == 0 ? -std::fabs(d - ref) : kind == 1 ? d - ref : ref - d;
    bool pass = kind == 0 ? std::fabs(d - ref) < 1e-4f : kind == 1 ? d >= ref : d <= ref;
    return pass ? 1.0f : -1.0f;
}

// Prerequisite: the sum of condition x weight. A Required(Positive) condition below 0, or a RequiredNegative one
// above, makes it 0; Advisory Positive / Negative are clipped to >= 0 / <= 0; abort conditions count only for the
// strategy in force.
float Sai::score(int team, const Strategy& s, float t) const {
    auto p = prerequisites.find(s.prerequisite);
    if (p == prerequisites.end()) return 0;
    const Side& sd = side[team];
    bool current = sd.current >= 0 && sd.list[static_cast<size_t>(sd.current)] == s.name;
    float sum = 0;
    for (const auto& [name, w] : p->second) {
        auto c = conditions.find(name);
        if (c == conditions.end() || (c->second.abort && !current)) continue;
        float r = evaluate(team, c->second, t);
        int k = c->second.strength;
        if ((k <= 1 && r < 0) || (k == 2 && r > 0)) return 0;
        if (k == 4) r = std::max(r, 0.0f);
        if (k == 5) r = std::min(r, 0.0f);
        sum += r * w;
    }
    return std::max(0.0f, sum);
}

// Base temperature x the strategy's modifier for each of the area's types and for its tactical state (own: Front
// next to an enemy area, else Safe; Enemy; Neutral), from the table of its status. shortcut: without the strategic
// objects inside (their temperatures) and area-specific modifiers.
float Sai::temperature(int team, const Area& a, const Strategy& s) const {
    int st = a.status[static_cast<size_t>(team)];
    auto mod = [&](const std::string& k) {
        auto it = s.mod[st].find(k);
        return it == s.mod[st].end() ? 1.0f : it->second;
    };
    float t = a.temperature;
    for (const std::string& f : a.flags) t *= mod(f);
    bool front = std::any_of(a.neighbours.begin(), a.neighbours.end(), [&](int j) { return areas[static_cast<size_t>(j)].status[static_cast<size_t>(team)] == Hostile; });
    return t * mod(st == Owned ? (front ? "front" : "safe") : st == Hostile ? "enemy" : "neutral");
}

// Re-chosen when any score moved out of 0.83-1.2 of its last value, or the hold ran out: timeLimit x (2 - 0.5^n)
// after n holds; by roulette over the scores. A new strategy releases every bot.
void Sai::choose(int team, float t, std::mt19937& rng) {
    Side& sd = side[team];
    if (sd.list.empty()) return;
    std::vector<float> now(sd.list.size());
    for (size_t i = 0; i < now.size(); ++i) now[i] = score(team, strategies.at(sd.list[i]), t);
    bool pick = sd.current < 0;
    for (size_t i = 0; i < now.size() && !pick; ++i) {
        float a = sd.score[i], b = now[i];
        if (a == 0 && b == 0) continue;
        if (a == 0 || b == 0 || a / b <= 0.83f || a / b >= 1.2f) pick = true;
    }
    if (!pick && sd.current >= 0) {
        float hold = strategies.at(sd.list[static_cast<size_t>(sd.current)]).time_limit * (2 - std::pow(0.5f, static_cast<float>(sd.holds)));
        if (t - sd.since >= hold) pick = true, ++sd.holds, sd.since = t;
    }
    sd.score = now;
    if (!pick) return;
    float sum = 0;
    for (float s : now) sum += s;
    int chosen = sd.current >= 0 ? sd.current : 0;
    if (sum > 0) {
        float r = std::uniform_real_distribution<float>(0, sum)(rng);
        for (size_t i = 0; i < now.size(); ++i)
            if ((r -= now[i]) <= 0 && now[i] > 0) {
                chosen = static_cast<int>(i);
                break;
            }
    }
    if (chosen != sd.current) sd.current = chosen, sd.since = t, sd.holds = 0, sd.assigned.clear(), sd.attacker.clear();
}

// Attack value (an area not its own with an own neighbour): temperature x 1 / 1.5 / 1.25 (a hostile neighbour /
// only neutral ones / neither) less 1.5 x enemies inside x (1 + friendly share). Defence need (its own): (enemies
// inside + temperature) x 1.5 with a hostile neighbour, 1.25 with a neutral one. Kept: the top numberOfAttacks
// (and up to twice that within 80 % of the last), the top numberOfDefences; values over 0.1. Attackers make up
// aggression of the team. shortcut: strengths are unit counts and the server's unknown X is 0; each bot goes to the
// emptiest area of its role (nearest on a tie) instead of filling each area's wanted strength.
void Sai::distribute(int team, const std::vector<Unit>& units) {
    Side& sd = side[team];
    if (sd.current < 0) return;
    const Strategy& s = strategies.at(sd.list[static_cast<size_t>(sd.current)]);
    std::vector<std::pair<float, int>> attack, defence;
    for (size_t i = 0; i < areas.size(); ++i) {
        const Area& a = areas[i];
        int st = a.status[static_cast<size_t>(team)], friends = 0, enemies = 0;
        for (const Unit& u : units)
            if (a.inside(u.x, u.z)) (u.team == team ? friends : enemies) += 1;
        bool hostile_n = false, neutral_n = false, own_n = false;
        for (int j : a.neighbours) {
            int ns = areas[static_cast<size_t>(j)].status[static_cast<size_t>(team)];
            hostile_n |= ns == Hostile, neutral_n |= ns == Neutral, own_n |= ns == Owned;
        }
        float temp = temperature(team, a, s);
        if (st != Owned && own_n) {
            float share = friends + enemies ? static_cast<float>(friends) / static_cast<float>(friends + enemies) : 0.0f;
            float v = temp * (hostile_n ? 1.0f : neutral_n ? 1.5f : 1.25f) - 1.5f * static_cast<float>(enemies) * (1 + share);
            if (v > 0.1f) attack.push_back({v, static_cast<int>(i)});
        } else if (st == Owned) {
            float v = (static_cast<float>(enemies) + temp) * (hostile_n ? 1.5f : neutral_n ? 1.25f : 1.0f);
            if (v > 0.1f) defence.push_back({v, static_cast<int>(i)});
        }
    }
    auto top = [](std::vector<std::pair<float, int>>& v, size_t n, bool extend) {
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        std::vector<int> out;
        for (size_t i = 0; i < v.size() && i < (extend ? 2 * n : n); ++i)
            if (i < n || v[i].first >= 0.8f * v[n - 1].first) out.push_back(v[i].second);
        return out;
    };
    std::vector<int> att = s.attacks ? top(attack, static_cast<size_t>(s.attacks), true) : std::vector<int>{};
    std::vector<int> def = s.defences ? top(defence, static_cast<size_t>(s.defences), false) : std::vector<int>{};
    sd.attack_areas = att, sd.defence_areas = def;
    std::vector<const Unit*> mine;
    for (const Unit& u : units)
        if (u.team == team && u.id >= 0) mine.push_back(&u);
    // Keep each bot's area while it is still one of its role's; drop the rest and the gone.
    std::map<int, int> keep;
    std::map<int, bool> role;
    for (const Unit* u : mine)
        if (auto it = sd.assigned.find(u->id); it != sd.assigned.end()) {
            const std::vector<int>& set = sd.attacker[u->id] ? att : def;
            if (std::find(set.begin(), set.end(), it->second) != set.end()) keep[u->id] = it->second, role[u->id] = sd.attacker[u->id];
        }
    sd.assigned = keep, sd.attacker = role;
    if (att.empty() && def.empty()) return;
    float total = static_cast<float>(mine.size());
    int attackers = 0;
    std::map<int, int> filled;
    for (const auto& [id, ar] : sd.assigned) attackers += sd.attacker[id], ++filled[ar];
    for (const Unit* u : mine) {
        if (sd.assigned.count(u->id)) continue;
        bool attack_role = def.empty() || (!att.empty() && static_cast<float>(attackers) / total <= s.aggression);
        const std::vector<int>& set = attack_role ? att : def;
        int best = -1;
        float bd = 0;
        for (int ar : set) {
            const Area& a = areas[static_cast<size_t>(ar)];
            float d = (a.centre[0] - u->x) * (a.centre[0] - u->x) + (a.centre[1] - u->z) * (a.centre[1] - u->z);
            if (best < 0 || filled[ar] < filled[best] || (filled[ar] == filled[best] && d < bd)) best = ar, bd = d;
        }
        sd.assigned[u->id] = best, sd.attacker[u->id] = attack_role, ++filled[best], attackers += attack_role;
    }
}

void Sai::update(float t, const std::vector<Unit>& units, const std::vector<ControlPoint>& cps, const float tickets[3], std::mt19937& rng) {
    if (t < next) return;
    next = t + period, now_ = t;
    for (int k = 0; k < 3; ++k) tickets_[k] = tickets[k], units_[k] = 0;
    for (const Unit& u : units)
        if (u.team >= 1 && u.team <= 2) ++units_[u.team];
    // Status: an area with the ControlPoint type follows the control point inside it (neutral: no team owns it);
    // the others go to a team alone inside, if takeable by it.
    bool changed = false;
    for (Area& a : areas) {
        std::array<int, 3> was = a.status;
        if (a.cp == -2) {
            a.cp = -1;
            if (a.has("controlpoint"))
                for (size_t i = 0; i < cps.size() && a.cp < 0; ++i)
                    if (a.inside(cps[i].x, cps[i].z)) a.cp = static_cast<int>(i);
        }
        if (a.cp >= 0 && static_cast<size_t>(a.cp) < cps.size()) {
            int o = cps[static_cast<size_t>(a.cp)].team;
            for (int tm = 1; tm <= 2; ++tm)
                a.status[static_cast<size_t>(tm)] = o == tm ? Owned : o == 3 - tm ? Hostile : a.status[static_cast<size_t>(tm)] == Neutral ? Neutral : Hostile;
        } else {
            int n[3] = {};
            for (const Unit& u : units)
                if (u.team >= 1 && u.team <= 2 && a.inside(u.x, u.z)) ++n[u.team];
            for (int tm = 1; tm <= 2; ++tm) {
                if (n[tm] && !n[3 - tm] && a.takeable[tm]) a.status[static_cast<size_t>(tm)] = Owned;
                if (n[3 - tm] && !n[tm] && a.takeable[3 - tm]) a.status[static_cast<size_t>(tm)] = Hostile;
            }
        }
        changed |= a.status != was;
    }
    for (int tm = 1; tm <= 2; ++tm) {
        if (changed) side[tm].assigned.clear(), side[tm].attacker.clear();  // a status change releases every bot
        choose(tm, t, rng);
        distribute(tm, units);
    }
}

int Sai::order(int id) const {
    for (int tm = 1; tm <= 2; ++tm)
        if (auto it = side[tm].assigned.find(id); it != side[tm].assigned.end()) return it->second;
    return -1;
}

void Sai::order_position(int area, const std::string& map, float out[2]) const {
    const Area& a = areas[static_cast<size_t>(area)];
    auto it = a.orders.find(map);
    if (it == a.orders.end() && map == "infantry") it = a.orders.find("infantery");  // both spellings in retail files
    out[0] = it != a.orders.end() ? it->second[0] : a.centre[0], out[1] = it != a.orders.end() ? it->second[1] : a.centre[1];
}

// BotSpawner::findSuitableSpawnGroup: half the time the group nearest the area it is meant for, but the original never
// notes the least distance, so the last one wins, and they go by number; else by lot, each weighing what the area
// nearest to it does (its temperature) and a tenth of the greatest. shortcut: without the empty vehicles there.
int Sai::spawn_group(int team, const std::map<int, std::array<float, 3>>& groups, std::mt19937& rng) const {
    if (groups.empty()) return 0;
    std::uniform_real_distribution<float> lot(0, 1);
    if (lot(rng) > 0.5f) return groups.rbegin()->first;
    const Side& sd = side[team];
    std::vector<std::pair<int, float>> worth;
    float sum = 0, most = 0;
    for (const auto& [group, at] : groups) {
        const Area* near = nullptr;
        float least = 0;
        for (const Area& a : areas)
            if (const float d = std::hypot(a.centre[0] - at[0] / at[2], a.centre[1] - at[1] / at[2]); !near || d < least) near = &a, least = d;
        const float t = !near ? 0 : sd.current < 0 ? near->temperature : temperature(team, *near, strategies.at(sd.list[static_cast<size_t>(sd.current)]));
        worth.push_back({group, std::max(t, 0.0f)}), sum += worth.back().second, most = std::max(most, t);
    }
    float left = lot(rng) * (sum + 0.1f * most * static_cast<float>(worth.size()));
    for (const auto& [group, w] : worth)
        if ((left -= w + 0.1f * most) <= 0) return group;
    return worth.back().first;
}

const std::string& Sai::strategy(int team) const {
    static const std::string none;
    const Side& sd = side[team];
    return sd.current >= 0 ? sd.list[static_cast<size_t>(sd.current)] : none;
}

}  // namespace obf
