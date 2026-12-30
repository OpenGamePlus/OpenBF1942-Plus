#include "damage.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>

namespace obf {

float DamageTable::damage(int attacker, int target) const {
    auto a = materials.find(attacker), t = materials.find(target);
    if (a == materials.end() || t == materials.end()) return 0;
    auto m = mods.find({a->second.att, t->second.def});
    return m == mods.end() ? 0 : a->second.damage * m->second;
}

std::string DamageTable::effect(int attacker, int target) const {
    auto a = materials.find(attacker), t = materials.find(target);
    if (a == materials.end() || t == materials.end()) return "";
    auto e = effects.find({a->second.att, t->second.def});
    return e == effects.end() ? "" : e->second;
}

float angle_share(float cos, float angle_mod) { return std::sin(std::min(1.0f, std::fabs(cos)) * 1.5707964f) * (1 - angle_mod) + angle_mod; }

float range_share(float minimum, float start, float end, float flown) {
    if (minimum >= 1 || start <= 0 || flown <= start) return 1;
    return flown > end ? minimum : minimum + (1 - minimum) * (end - flown) / (end - start);
}

float blast_share(const float d[3], float radius, float y_mod) {
    const float y = d[1] * y_mod;
    return radius > 0 ? std::max(0.0f, 1 - std::sqrt(d[0] * d[0] + y * y + d[2] * d[2]) / radius) : 0.0f;
}

Exposure exposure(int posture) {
    static const float up[9][2] = {{0, -0.1f}, {0, -0.3f}, {0, -0.7f}, {-0.2f, -0.1f}, {-0.2f, -0.3f}, {-0.2f, -0.7f}, {0.2f, -0.1f}, {0.2f, -0.3f}, {0.2f, -0.7f}};
    static const float lying[3][2] = {{0, -0.7f}, {-0.5f, -0.7f}, {0.5f, -0.7f}};
    if (posture == 2) return {lying, 3, 1 / 3.0f};
    return {up, 9, posture == 1 ? 1 / 9.0f : 1 / 18.0f};
}

DamageTable damage_table(const std::vector<std::pair<std::string, std::vector<std::string>>>& commands) {
    DamageTable t;
    Material* cur = nullptr;
    int att = 0, def = 0;
    for (auto& [method, args] : commands) {
        if (args.empty()) continue;
        float v = static_cast<float>(std::atof(args[0].c_str()));  // atof: retail has values like "0.1.0"
        if (!std::isfinite(v)) continue;
        int i = std::atoi(args[0].c_str());
        if (method == "material") cur = &(t.materials[i] = Material{i, i, 0});
        else if (method == "materialattgroup" && cur) cur->att = i;
        else if (method == "materialdefgroup" && cur) cur->def = i;
        else if (method == "materialdamage" && cur) cur->damage = v;
        else if (method == "attgroup") att = i;
        else if (method == "defgroup") def = i;
        else if (method == "damagemod") t.mods[{att, def}] = v;
        else if (method == "seteffecttemplate") {
            std::string e = args[0];
            for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            t.effects[{att, def}] = e;
        }
    }
    return t;
}

}  // namespace obf
