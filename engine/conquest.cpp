#include "conquest.h"

#include "scene.h"  // parse_vec3

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace obf {

int Conquest::owned(int team) const {
    return static_cast<int>(std::count_if(flags.begin(), flags.end(), [&](const ConquestFlag& f) { return f.team == team; }));
}

// Dedicated server killPlayer / ScoreManager::scoreEvent: a ticket (a human's death: ticketLosePerDeath) in conquest and co-op; scores
// in every mode: death -1, kill +3 to the killer's team, team kill (own team or self) -3 instead (unverified for self).
void Conquest::death(int team, int killer, int cost) {
    if (team < 1 || team > 2 || winner) return;
    if (tickets_count()) tickets[static_cast<size_t>(team)] = std::max(0.0f, tickets[static_cast<size_t>(team)] - static_cast<float>(cost));
    score[static_cast<size_t>(team)] -= 1;
    if (killer >= 1 && killer <= 2) score[static_cast<size_t>(killer)] += killer != team ? 3 : -3;
}

// shortcut: the retail rules are not documented; these follow the template fields (unverified):
// one team alone in the radius first neutralises an enemy flag (timeToLoseControl), then takes a neutral one
// (timeToGetControl); progress starts over when the attackers leave or only the owner is there (dedicated server
// ControlPoint::control / faildGettingControl reset both timers); both teams present freeze it (unverified). A team at 0 tickets loses.
std::vector<std::string> Conquest::update(float dt, const std::vector<std::array<int, 3>>& present) {
    std::vector<std::string> events;
    if (winner || !(dt > 0)) return events;
    elapsed += dt;
    if (time_limit > 0 && elapsed >= time_limit) {  // dedicated server gameStatusPlaying, at the time limit
        float a = static_cast<float>(score[1]), b = static_cast<float>(score[2]);
        if (tickets_count() || mode == 5) a = tickets[1] / std::max(start_tickets[1], 1.0f), b = tickets[2] / std::max(start_tickets[2], 1.0f);
        winner = a > b ? 1 : b > a ? 2 : -1;
        events.push_back(winner < 0 ? "time up: draw" : "time up: team " + std::to_string(winner) + " wins");
        return events;
    }
    for (size_t i = 0; i < flags.size() && i < present.size(); ++i) {
        ConquestFlag& f = flags[i];
        int t1 = present[i][1], t2 = present[i][2];
        if (f.locked || (t1 > 0 && t2 > 0)) continue;
        int alone = t1 > 0 ? 1 : t2 > 0 ? 2 : 0;
        if (!alone || alone == f.team) {  // nobody, or the owner alone: progress starts over (control, faildGettingControl)
            f.progress = 0, f.attacker = 0;
            continue;
        }
        if (f.attacker != alone) f.attacker = alone, f.progress = 0;
        f.progress += dt / std::max(f.team ? f.to_lose : f.to_get, 0.1f);
        if (f.progress < 1) continue;
        f.progress = 0;
        if (f.team) {
            events.push_back(f.name + " neutralised by team " + std::to_string(alone));
            f.team = 0;
        } else {
            events.push_back(f.name + " captured by team " + std::to_string(alone));
            f.team = alone, f.attacker = 0;
        }
    }
    if (mode == 3) {  // TDM (handleScore): first team at the score limit wins
        for (int t = 1; t <= 2 && score_limit > 0 && !winner; ++t)
            if (score[static_cast<size_t>(t)] >= score_limit) winner = t, events.push_back("team " + std::to_string(t) + " wins");
        return events;
    }
    if (!tickets_count()) return events;  // shortcut: CTF's flag rules not implemented
    // Dedicated server gameStatusPlaying: while the flags a team holds sum to an areaValue of 100 or more, the other
    // team loses its bleed a minute, a whole ticket at a time (both teams can bleed at once); below 100 its countdown
    // starts over. Checked on the Berlin recording: flags worth 110, 10.0 tickets a minute. shortcut: a team without a
    // spawn group (faster with nobody alive, else x sum / 100) is not told apart.
    for (int t = 1; t <= 2; ++t) {
        size_t lose = static_cast<size_t>(3 - t);
        int sum = 0;
        for (const ConquestFlag& f : flags) sum += f.team == t ? f.area_value : 0;
        float per = bleed[lose] > 0 ? 60 / bleed[lose] : 0;
        if (sum < 100 || per <= 0) {
            bleed_timer[lose] = per;
            continue;
        }
        if (bleed_timer[lose] <= 0) bleed_timer[lose] = per;
        bleed_timer[lose] -= dt;
        while (bleed_timer[lose] < 0 && tickets[lose] > 0) tickets[lose] = std::max(0.0f, tickets[lose] - 1), bleed_timer[lose] += per;
    }
    if (tickets[1] <= 0 || tickets[2] <= 0) {
        winner = tickets[1] <= 0 ? 2 : 1;
        events.push_back("team " + std::to_string(winner) + " wins");
    }
    return events;
}

const Objective* find_objective(const std::vector<Objective>& all, const std::string& spawner) {
    for (const Objective& o : all)
        if (o.spawner == spawner) return &o;
    return nullptr;
}

// Dedicated server getCompletion: destroy 1 - hp / max hp (health: the remaining share by target name; a target
// missing counts as destroyed), composite the mean of its children, timer (unread here) the share of its time run.
float Conquest::progress(const std::string& spawner, const std::map<std::string, float>& health) const {
    const Objective* o = find_objective(objectives, spawner);
    if (!o) return 0;
    if (o->done) return 1;
    if (o->kind == 0) {
        auto h = health.find(o->target);
        return h == health.end() ? 1 : 1 - std::clamp(h->second, 0.0f, 1.0f);
    }
    if (o->kind == 2) return o->time_limit > 0 ? std::min(1.0f, o->timer / o->time_limit) : 1;
    float sum = 0;
    for (const std::string& c : o->children) sum += progress(c, health);
    return o->children.empty() ? 0 : sum / static_cast<float>(o->children.size());
}

// Dedicated server Objective::handleUpdate and the evaluate()s: a destroy objective holds once its target is
// destroyed, a composite once all its children are done, a timer once timeLimit has run; after setObjectiveDelay
// it is done. Tickets (gameStatusPlaying, mode 5): each team's start tickets x (1 - the enemy root's completion);
// a team whose root objective is done wins.
std::vector<std::string> Conquest::update_objectives(float dt, const std::map<std::string, float>& health) {
    std::vector<std::string> events;
    if (winner || mode != 5 || !(dt > 0)) return events;
    for (Objective& o : objectives) {
        if (o.done) continue;
        if (o.kind == 2) o.timer += dt;
        bool holds = o.kind == 0 ? progress(o.spawner, health) >= 1 : o.kind == 2 ? o.timer >= o.time_limit : !o.children.empty();
        for (const std::string& c : o.children) {
            const Objective* k = find_objective(objectives, c);
            holds = holds && k && k->done;
        }
        if (!holds) continue;
        o.waited = o.waited < 0 ? 0 : o.waited + dt;
        if (o.waited >= o.delay) o.done = true, events.push_back(o.spawner + " done");
    }
    for (int t = 1; t <= 2; ++t)
        tickets[static_cast<size_t>(t)] = std::round(start_tickets[static_cast<size_t>(t)] * (1 - progress(root[static_cast<size_t>(3 - t)], health)));
    for (int t = 1; t <= 2 && !winner; ++t)
        if (const Objective* o = find_objective(objectives, root[static_cast<size_t>(t)]); o && o->done)
            winner = t, events.push_back("team " + std::to_string(t) + " wins");
    return events;
}

int Conquest::carrying(int id) const {
    for (size_t i = 0; i < ctf.size(); ++i)
        if (ctf[i].carrier == id) return static_cast<int>(i);
    return -1;
}

// Dedicated server Flag::handleUpdate / FlagBase::handleUpdate: at home, a soldier of the base's team on foot inside
// the base radius with the enemy flag captures it (+20, the enemy flag goes home); else the nearest enemy on foot
// there takes it. Dropped (its carrier died), it goes home after TimeToReSpawn, or when a soldier of its team on foot
// touches it (+5, defence), or the nearest enemy picks it up. shortcut: carriers may ride vehicles here (unread).
std::vector<std::string> Conquest::update_ctf(float dt, const std::vector<CtfSoldier>& alive) {
    std::vector<std::string> events;
    if (winner || ctf.empty()) return events;
    auto go_home = [](CtfFlag& f) {
        f.home = true, f.carrier = -1;
        for (int k = 0; k < 3; ++k) f.pos[k] = f.base[k] + f.offset[k];
    };
    auto nearest = [&](const float* at, float r, bool own, int team) -> const CtfSoldier* {
        const CtfSoldier* best = nullptr;
        float bd = r * r;
        for (const CtfSoldier& s : alive) {
            if (!s.on_foot || (s.team == team) != own) continue;
            float dx = s.pos[0] - at[0], dy = s.pos[1] - at[1], dz = s.pos[2] - at[2], d = dx * dx + dy * dy + dz * dz;
            if (d < bd) bd = d, best = &s;
        }
        return best;
    };
    for (CtfFlag& f : ctf) {
        if (f.carrier < 0) continue;
        auto c = std::find_if(alive.begin(), alive.end(), [&](const CtfSoldier& s) { return s.id == f.carrier; });
        if (c == alive.end()) {
            f.carrier = -1, f.timer = f.respawn;  // dropped where it was
            events.push_back("team " + std::to_string(f.team) + " flag dropped");
        } else {
            std::copy(c->pos, c->pos + 3, f.pos), f.pos[1] += 1;
        }
    }
    for (CtfFlag& f : ctf) {
        if (f.home) {
            for (const CtfSoldier& s : alive) {
                int g = carrying(s.id);
                if (s.team != f.team || !s.on_foot || g < 0) continue;
                float dx = s.pos[0] - f.base[0], dy = s.pos[1] - f.base[1], dz = s.pos[2] - f.base[2];
                if (dx * dx + dy * dy + dz * dz >= f.base_radius * f.base_radius) continue;
                go_home(ctf[static_cast<size_t>(g)]);
                ++captures[static_cast<size_t>(f.team)], score[static_cast<size_t>(f.team)] += 20;
                events.push_back("team " + std::to_string(f.team) + " captures the enemy flag");
            }
            if (const CtfSoldier* s = nearest(f.base, f.base_radius, false, f.team)) {
                f.home = false, f.carrier = s->id;
                events.push_back("team " + std::to_string(f.team) + " flag taken");
            }
        } else if (f.carrier < 0) {
            f.timer -= dt;
            if (f.timer < 0) {
                go_home(f), events.push_back("team " + std::to_string(f.team) + " flag returned");
            } else if (nearest(f.pos, f.radius, true, f.team)) {
                go_home(f), score[static_cast<size_t>(f.team)] += 5;
                events.push_back("team " + std::to_string(f.team) + " flag returned");
            } else if (const CtfSoldier* s = nearest(f.pos, f.radius, false, f.team)) {
                f.carrier = s->id;
                events.push_back("team " + std::to_string(f.team) + " flag taken");
            }
        }
    }
    for (int t = 1; t <= 2 && mode == 1 && score_limit > 0 && !winner; ++t)
        if (captures[static_cast<size_t>(t)] >= score_limit) winner = t, events.push_back("team " + std::to_string(t) + " wins");
    return events;
}

Conquest conquest_from(const Con& con, int players, float share) {
    Conquest q;
    q.mode = con.mode == "ctf" ? 1 : con.mode == "tdm" ? 3 : con.mode == "coop" ? 4 : con.mode == "objectivemode" ? 5 : 2;
    auto ot = con.templates.find("objecttemplate");
    for (auto& inst : con.instances) {
        if (inst.deleted || ot == con.templates.end()) continue;
        auto t = ot->second.find(lower(inst.name));
        if (t != ot->second.end() && lower(t->second.type) == "flagbase") {
            CtfFlag f;
            for (auto& [k, a] : t->second.props) {
                if (a.empty()) continue;
                if (k == "team") f.team = std::clamp(std::atoi(a[0].c_str()), 0, 2);
                else if (k == "flagtemplate") f.tmpl = lower(a[0]);
                else if (k == "radius") f.base_radius = std::max(1.0f, static_cast<float>(std::atof(a[0].c_str())));
                else if (k == "setflaglocation") parse_vec3(a[0], f.offset);
            }
            for (auto& [k, a] : inst.props)
                if (k == "absoluteposition" && !a.empty()) parse_vec3(a[0], f.base);
            if (auto ft = ot->second.find(f.tmpl); ft != ot->second.end())
                for (auto& [k, a] : ft->second.props) {
                    if (a.empty()) continue;
                    if (k == "radius") f.radius = std::max(1.0f, static_cast<float>(std::atof(a[0].c_str())));
                    else if (k == "timetorespawn") f.respawn = std::max(0.0f, static_cast<float>(std::atof(a[0].c_str())));
                }
            for (int k = 0; k < 3; ++k) f.pos[k] = f.base[k] + f.offset[k];
            if (f.team) q.ctf.push_back(f);
            continue;
        }
        if (t != ot->second.end() && lower(t->second.type) == "objectspawner") {  // objective mode: what it places
            std::string pick, label;
            for (auto& [k, a] : t->second.props)
                if (k == "setobjecttemplate" && a.size() >= 2 && pick.empty()) pick = lower(a[1]);
            for (auto& [k, a] : inst.props)
                if (k == "setname" && !a.empty()) label = lower(a[0]);
            auto o = ot->second.find(pick);
            std::string ty = o == ot->second.end() ? "" : lower(o->second.type);
            if (ty != "destroytargetobjective" && ty != "andcompositeobjective" && ty != "timerobjective") continue;
            Objective ob;
            ob.spawner = label, ob.kind = ty == "destroytargetobjective" ? 0 : ty == "andcompositeobjective" ? 1 : 2;
            for (auto& [k, a] : o->second.props) {
                if (a.empty()) continue;
                if (k == "settargetname") ob.target = lower(a[0]);
                else if (k == "addobjectivespawnertocomposite") ob.children.push_back(lower(a[0]));
                else if (k == "timelimit") ob.time_limit = std::max(0.0f, static_cast<float>(std::atof(a[0].c_str())));
                else if (k == "setobjectivedelay") ob.delay = std::max(0.0f, static_cast<float>(std::atof(a[0].c_str())));
            }
            q.objectives.push_back(ob);
            continue;
        }
        if (t == ot->second.end() || lower(t->second.type) != "controlpoint") continue;
        ConquestFlag f;
        f.name = f.tmpl = inst.name;
        auto num = [](const std::vector<std::string>& a) {
            float v = static_cast<float>(std::atof(a[0].c_str()));
            return std::isfinite(v) ? v : 0.0f;
        };
        for (auto& [k, a] : t->second.props) {
            if (a.empty()) continue;
            if (k == "setcontrolpointname") f.name = a[0];
            else if (k == "radius") f.radius = std::max(1.0f, num(a));
            else if (k == "team") f.team = std::clamp(std::atoi(a[0].c_str()), 0, 2);
            else if (k == "spawngroupid") f.group = std::atoi(a[0].c_str());
            else if (k == "timetogetcontrol") f.to_get = num(a);
            else if (k == "timetolosecontrol") f.to_lose = num(a);
            else if (k == "unabletochangeteam") f.locked = num(a) != 0;
            else if (k == "areavalue") f.area_value = static_cast<int>(num(a));
        }
        for (auto& [k, a] : inst.props)
            if (k == "absoluteposition" && !a.empty()) {
                std::string s = a[0];
                for (int i = 0; i < 3; ++i) {
                    f.pos[i] = static_cast<float>(std::atof(s.c_str()));
                    auto slash = s.find('/');
                    s = slash == std::string::npos ? "" : s.substr(slash + 1);
                }
            }
        q.flags.push_back(f);
    }
    // The server (gamaStatusFirstPreGame, setTicketLostPerMin) scales tickets and bleed by its player limit / 16; the
    // recording has it: Berlin's 80 / 100 start as 160 / 200 with 32 players. A single player script sets its own limit
    // (game.maxNrofPlayers, else 16) times the bot percentage. Objective mode's tickets are percentages (ours): as they are.
    const bool single = con.mode.rfind("singleplayer", 0) == 0;
    q.players = single ? std::clamp(static_cast<int>(16 * share), 2, 64) : players;
    auto scale = [&] { return q.mode == 5 ? 1.0f : static_cast<float>(q.players) / 16; };
    auto g = con.settings.find("game");
    if (g != con.settings.end())
        for (auto& [m, a] : g->second) {
            if (single && m == "maxnrofplayers" && !a.empty()) q.players = std::clamp(static_cast<int>(std::atof(a[0].c_str()) * share), 2, 64);
            if (a.size() < 2) continue;
            int team = std::atoi(a[0].c_str());
            float v = static_cast<float>(std::atof(a[1].c_str()));
            if (team < 1 || team > 2 || !std::isfinite(v)) continue;
            if (m == "setnumberoftickets") q.tickets[static_cast<size_t>(team)] = v;
            if (m == "setticketlostpermin") q.bleed[static_cast<size_t>(team)] = v * scale();  // by the limit set so far
        }
    for (int t = 1; t <= 2; ++t) q.tickets[static_cast<size_t>(t)] = std::floor(q.tickets[static_cast<size_t>(t)] * scale());
    q.start_tickets = q.tickets;
    if (auto m = con.settings.find("objectivemanager"); m != con.settings.end())
        for (auto& [k, a] : m->second)
            if (k == "setrootobjectspawner" && a.size() >= 2) {
                int team = std::atoi(a[0].c_str());
                if (team == 1 || team == 2) q.root[static_cast<size_t>(team)] = lower(a[1]);
            }
    return q;
}

int team_to_add(int n1, int n2, float r1, float r2, bool coin) {
    if (n1 + n2 == 0) return 1;  // its 0 / 0 compares false throughout
    auto over = [&](int a, int b) { return (static_cast<float>(a) - static_cast<float>(b)) / static_cast<float>(a + b) - (r1 - r2) / (r1 + r2); };
    if (float o = over(n1, n2); o != 0) return o > 0 ? 2 : 1;
    float with1 = std::fabs(over(n1 + 1, n2)), with2 = std::fabs(over(n1, n2 + 1));
    return with1 != with2 ? (with1 < with2 ? 1 : 2) : coin ? 2 : 1;
}

}  // namespace obf
