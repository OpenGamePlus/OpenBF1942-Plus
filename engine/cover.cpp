#include "cover.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <map>

#include "conscript.h"
#include "sm.h"
#include "text.h"

namespace obf {

std::vector<Cover> cover_objects(const Con& con, const Vfs& vfs, const std::vector<DrawItem>& scene) {
    const auto find = [&](const char* kind, const std::string& name) -> const ConObject* {
        const auto of = con.templates.find(kind);
        if (of == con.templates.end()) return nullptr;
        const auto it = of->second.find(lower(name));
        return it == of->second.end() ? nullptr : &it->second;
    };
    const auto worth = [&](const std::string& object) {
        const ConObject *o = find("objecttemplate", object), *ai = nullptr;
        if (o)
            for (const auto& [k, a] : o->props)
                if (k == "aitemplate" && !a.empty()) ai = find("aitemplate", a[0]);
        bool is = false;
        float value = 0;
        if (ai)
            for (const auto& [k, a] : ai->props) {
                if (k == "addtype" && !a.empty() && lower(a[0]) == "itcover") is = true;
                if (k != "addplugin" || a.empty()) continue;
                if (const ConObject* p = find("aitemplateplugin", a[0]))
                    for (const auto& [pk, pa] : p->props)
                        if (pk == "covervalue" && !pa.empty()) value = static_cast<float>(std::atof(pa[0].c_str()));
            }
        return is ? value : 0;
    };
    std::map<std::string, float> worths;
    std::map<std::string, std::vector<float>> boxes;  // of each mesh; empty: unreadable
    std::vector<Cover> out;
    for (const DrawItem& d : scene) {
        if (d.spawned || d.mesh.size() < 3 || d.mesh.compare(d.mesh.size() - 3, 3, ".sm") != 0) continue;
        const auto [w, fresh] = worths.try_emplace(d.owner, 0.0f);
        if (fresh) w->second = worth(d.owner);
        if (!(w->second > 0)) continue;
        const auto [b, unread] = boxes.try_emplace(d.mesh);
        if (unread) try {
                const SmMesh m = sm_parse(vfs.read(d.mesh));
                b->second.assign(m.bbox, m.bbox + 6);
            } catch (const std::exception&) {
            }
        if (b->second.empty()) continue;
        const std::vector<float>& q = b->second;
        const float wide = q[3] - q[0], high = q[4] - q[1], deep = q[5] - q[2], mx = (q[0] + q[3]) / 2, mz = (q[2] + q[5]) / 2;
        Cover c;
        c.at[0] = d.world.m[12] + d.world.m[0] * mx + d.world.m[8] * mz;
        c.at[1] = d.world.m[14] + d.world.m[2] * mx + d.world.m[10] * mz;
        c.radius = std::hypot(wide, deep) / 2;
        c.worth = w->second * (0.75f * std::clamp(0.5f * high / 1.8f, 0.0f, 1.0f) + 0.25f * std::clamp(0.2f * std::max(wide, deep) / 0.6f, 0.0f, 1.0f));
        out.push_back(c);
    }
    return out;
}

bool take_cover(const std::vector<Cover>& covers, const NavGrid& g, float x, float z, float dx, float dz, const std::vector<std::array<float, 2>>& taken, float out[2]) {
    const float far = std::hypot(dx - x, dz - z);
    float best = 0;
    for (const Cover& c : covers) {
        const float ox = c.at[0] - x, oz = c.at[1] - z, d = std::max(std::hypot(ox, oz), 1.0f);
        if (d > 50 || c.worth / d <= best || ox * (dx - x) + oz * (dz - z) > 0.5f * far * d) continue;
        float ax = c.at[0] - dx, az = c.at[1] - dz;
        const float a = std::hypot(ax, az);
        if (a < 1) continue;
        ax /= a, az /= a;
        // shortcut: the first free metre behind its middle; the original also goes by openings in its AI mesh (portals)
        for (float s = 0.5f * c.radius; s <= 2 * c.radius + 1; s += 0.5f) {
            const float px = c.at[0] + ax * s, pz = c.at[1] + az * s;
            if (g.at(static_cast<int>(px / g.cell), static_cast<int>(pz / g.cell))) continue;
            const bool full = std::any_of(taken.begin(), taken.end(), [&](const auto& o) { return std::hypot(o[0] - px, o[1] - pz) < 3; });
            if (!full && nav_leads(g, x, z, px, pz)) best = c.worth / d, out[0] = px, out[1] = pz;
            break;
        }
    }
    return best > 0;
}

float cover_urge(float metres) {
    const float x = std::clamp(metres / 100, 0.0f, 1.0f);
    return x < 0.19f ? 2.924f * x : (21 * x - 2) / (19 * x);
}

}  // namespace obf
