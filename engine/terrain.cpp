#include "terrain.h"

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

bool outside_world(float x, float z, float world_size, const float area[4], const std::vector<uint8_t>& mat, int size) {
    if (area[2] > 0 && (x < area[0] || z < area[1] || x > area[0] + area[2] || z > area[1] + area[3])) return true;
    if (mat.empty() || size <= 0 || world_size <= 0 || mat.size() < static_cast<size_t>(size) * static_cast<size_t>(size)) return false;
    auto cell = [&](float v) { return std::min(size - 1, std::max(0, static_cast<int>(v / world_size * static_cast<float>(size)))); };
    return mat[static_cast<size_t>(cell(z)) * static_cast<size_t>(size) + static_cast<size_t>(cell(x))] == 7;
}

}  // namespace obf
