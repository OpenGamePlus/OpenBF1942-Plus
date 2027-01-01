#include "terrain.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdexcept>

#include "vfs.h"

namespace obf {

TerrainInfo parse_terrain_con(const std::string& text) {
    TerrainInfo t;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string cmd, arg;
        if (!(ls >> cmd >> arg)) continue;
        cmd = Vfs::key(cmd);
        arg.erase(std::remove(arg.begin(), arg.end(), '"'), arg.end());  // Battle of the Bulge quotes its texture paths
        // atof: retail values carry junk such as "1315.69`"; the original engine ignores it too.
        if (cmd == "geometrytemplate.worldsize") t.world_size = static_cast<float>(std::atof(arg.c_str()));
        else if (cmd == "geometrytemplate.yscale") t.y_scale = static_cast<float>(std::atof(arg.c_str()));
        else if (cmd == "geometrytemplate.waterlevel") t.water_level = static_cast<float>(std::atof(arg.c_str()));
        else if (cmd == "geometrytemplate.file") t.heightmap = arg;
        else if (cmd == "geometrytemplate.texbasename") t.tex_base = arg;
        else if (cmd == "geometrytemplate.detailtexname") t.detail = arg;
        else if (cmd == "geometrytemplate.materialmap") t.material_map = arg;
        else if (cmd == "geometrytemplate.materialsize") t.material_size = std::atoi(arg.c_str());
    }
    if (!(t.world_size > 0) || !(t.y_scale > 0) || !std::isfinite(t.world_size) || !std::isfinite(t.y_scale) || t.heightmap.empty())
        throw std::runtime_error("Terrain.con: missing or invalid settings");
    if (!std::isfinite(t.water_level)) t.water_level = 0;
    return t;
}

Heightmap load_heightmap(const std::vector<uint8_t>& raw, float y_scale) {
    Heightmap m;
    m.n = static_cast<int>(std::lround(std::sqrt(static_cast<double>(raw.size()) / 2.0)));
    if (m.n < 2 || static_cast<size_t>(m.n) * m.n * 2 != raw.size()) throw std::runtime_error("heightmap is not square u16");
    m.h.resize(raw.size() / 2);
    std::memcpy(m.h.data(), raw.data(), raw.size());  // little-endian hosts only
    m.y_scale = y_scale;
    return m;
}

float terrain_height(const Heightmap& hm, float world_size, float x, float z) {
    float cell = world_size / static_cast<float>(hm.n), fx = std::clamp(x / cell, 0.0f, static_cast<float>(hm.n - 1)),
          fz = std::clamp(z / cell, 0.0f, static_cast<float>(hm.n - 1));
    int c = std::min(static_cast<int>(fx), hm.n - 2), r = std::min(static_cast<int>(fz), hm.n - 2);
    float u = fx - static_cast<float>(c), w = fz - static_cast<float>(r);
    return (hm.height(r, c) * (1 - u) + hm.height(r, c + 1) * u) * (1 - w) + (hm.height(r + 1, c) * (1 - u) + hm.height(r + 1, c + 1) * u) * w;
}

std::pair<std::vector<uint32_t>, float> terrain_patch(const Heightmap& hm, int row, int col, int side, int step) {
    std::vector<uint32_t> idx;
    float off = 0;
    const auto h = [&](int r, int c) { return hm.height(row + r, col + c); };
    const auto add = [&](std::array<std::array<int, 2>, 3> t) {  // {row, col}; any winding in, the grid's out
        const auto cross = [](const auto& a, const auto& b, const auto& p) { return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]); };
        if (cross(t[0], t[1], t[2]) < 0) std::swap(t[1], t[2]);
        const int area = cross(t[0], t[1], t[2]);
        if (!area) return;
        for (auto& p : t) idx.push_back(static_cast<uint32_t>((row + p[0]) * hm.n + col + p[1]));
        for (int r = std::min({t[0][0], t[1][0], t[2][0]}); r <= std::max({t[0][0], t[1][0], t[2][0]}); ++r)
            for (int c = std::min({t[0][1], t[1][1], t[2][1]}); c <= std::max({t[0][1], t[1][1], t[2][1]}); ++c) {
                const std::array<int, 2> p{r, c};
                const int u = cross(t[1], t[2], p), v = cross(t[2], t[0], p), w = area - u - v;
                if (u < 0 || v < 0 || w < 0) continue;
                const float flat = (static_cast<float>(u) * h(t[0][0], t[0][1]) + static_cast<float>(v) * h(t[1][0], t[1][1]) + static_cast<float>(w) * h(t[2][0], t[2][1])) / static_cast<float>(area);
                off = std::max(off, std::fabs(flat - h(r, c)));
            }
    };
    for (int r = step; r < side - step; r += step)
        for (int c = step; c < side - step; c += step) add({{{r, c}, {r + step, c}, {r, c + step}}}), add({{{r, c + step}, {r + step, c}, {r + step, c + step}}});
    for (int edge = 0; edge < 4; ++edge) {  // the ring: along the edge every sample, along the inside every step-th
        const auto at = [&](int along, int in) -> std::array<int, 2> {
            if (edge & 1) in = side - in;
            return edge & 2 ? std::array<int, 2>{along, in} : std::array<int, 2>{in, along};
        };
        const auto inner = [&](int k) { return std::clamp((k + step / 2) / step * step, step, side - step); };  // the nearest inside sample
        for (int k = 0; k < side; ++k) {
            add({at(k, 0), at(k + 1, 0), at(inner(k), step)});
            if (inner(k) != inner(k + 1)) add({at(k + 1, 0), at(inner(k), step), at(inner(k + 1), step)});
        }
    }
    return {idx, off};
}

std::vector<TerrainShadow::Patch> lsb_parse(const std::vector<uint8_t>& d) {
    size_t at = 0;
    const auto get = [&](size_t bytes) {
        if (d.size() - at < bytes) throw std::runtime_error("lsb: cut short");
        uint32_t v = 0;
        for (size_t i = 0; i < bytes; ++i) v |= static_cast<uint32_t>(d[at++]) << (8 * i);
        return v;
    };
    std::vector<TerrainShadow::Patch> out;
    while (at < d.size()) {
        TerrainShadow::Patch p;
        const uint32_t w = get(4), h = w ? get(4) : 0;  // width 0: a patch without
        if (w > 8192 || h > 8192) throw std::runtime_error("lsb: patch too large");
        p.w = static_cast<int>(w), p.h = static_cast<int>(h);
        std::vector<uint32_t> more(h);  // runs of each row after its first
        for (uint32_t& m : more) m = get(4);
        p.dark.reserve(static_cast<size_t>(w) * h);
        for (uint32_t r = 0; r < h; ++r) {
            uint32_t sum = 0;
            for (uint32_t k = 0; k <= more[r]; ++k) {
                const uint32_t run = get(2);
                sum += run & 0x1fff;
                if (sum > w) throw std::runtime_error("lsb: row too long");
                p.dark.insert(p.dark.end(), run & 0x1fff, (run & 0x2000) != 0);
            }
            if (sum != w) throw std::runtime_error("lsb: row too short");
        }
        out.push_back(std::move(p));
    }
    return out;
}

float TerrainShadow::at(float u, float v, float over) const {
    if (n < 1 || blocks < 1 || over > cull_y || !(u >= 0 && u < 1 && v >= 0 && v < 1)) return 255;
    const float pu = u * static_cast<float>(n), pv = v * static_cast<float>(n);
    const int px = static_cast<int>(pu), pz = static_cast<int>(pv);
    const Patch& p = patches[static_cast<size_t>(px + pz * n)];
    if (!p.w || !p.h) return 255;
    const int x = static_cast<int>((pu - static_cast<float>(px)) * static_cast<float>(p.w)), z = static_cast<int>((pv - static_cast<float>(pz)) * static_cast<float>(p.h));
    if (!p.dark[static_cast<size_t>(z) * static_cast<size_t>(p.w) + static_cast<size_t>(x)]) return 255;
    return luma[static_cast<size_t>(static_cast<int>(v * static_cast<float>(blocks)) * blocks + static_cast<int>(u * static_cast<float>(blocks)))];
}

std::array<float, 4> WaterLook::at(float depth) const {  // WaterPatch::fillColorVertexBlock
    if (depth < 0) return {shallow[0], shallow[1], shallow[2], shore_alpha};
    const auto part = [&](float full) { return full > 0 ? std::min(depth / full, 1.0f) : 1.0f; };
    const float c = part(colour_depth);
    return {shallow[0] + (deep[0] - shallow[0]) * c, shallow[1] + (deep[1] - shallow[1]) * c, shallow[2] + (deep[2] - shallow[2]) * c, part(alpha_depth)};
}

bool outside_world(float x, float z, float world_size, const float area[4], const std::vector<uint8_t>& mat, int size) {
    if (area[2] > 0 && (x < area[0] || z < area[1] || x > area[0] + area[2] || z > area[1] + area[3])) return true;
    if (mat.empty() || size <= 0 || world_size <= 0 || mat.size() < static_cast<size_t>(size) * static_cast<size_t>(size)) return false;
    auto cell = [&](float v) { return std::min(size - 1, std::max(0, static_cast<int>(v / world_size * static_cast<float>(size)))); };
    return mat[static_cast<size_t>(cell(z)) * static_cast<size_t>(size) + static_cast<size_t>(cell(x))] == 7;
}

}  // namespace obf
