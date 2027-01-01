// Terrain: Init/Terrain.con settings + Heightmap.raw. Spec: docs/formats/terrain.md
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace obf {

struct TerrainInfo {
    float world_size = 0, y_scale = 0, water_level = 0;
    std::string heightmap, tex_base;  // VFS paths without extension
    std::string detail;               // detailTexName: VFS path without extension; empty if none
    std::string material_map;         // materialMap: VFS path without extension; empty if none
    int material_size = 0;            // materialSize: cells per side
};

// shortcut: scans GeometryTemplate.<key> lines instead of running the CON interpreter;
// replace when the engine gets a C++ CON interpreter (placing objects needs it).
TerrainInfo parse_terrain_con(const std::string& text);

struct Heightmap {
    int n = 0;  // samples per side
    std::vector<uint16_t> h;
    float y_scale = 0;
    // row = z / cell, column = x / cell (verified against object positions on all maps)
    float height(int row, int col) const { return h[static_cast<size_t>(row) * n + col] * y_scale / 256.0f; }
};

Heightmap load_heightmap(const std::vector<uint8_t>& raw, float y_scale);
// Terrain height under world (x, z), bilinear between samples, clamped to the edge.
float terrain_height(const Heightmap& hm, float world_size, float x, float z);
// Triangles (sample indices row * n + col) of the square patch of `side` cells at (row, col) with only every `step`-th
// sample inside and all of them along its edges, so that it meets its neighbours whatever their step. `step` divides
// `side`, at most a quarter of it. Returns also how far (m) the samples left out are from it at most.
std::pair<std::vector<uint32_t>, float> terrain_patch(const Heightmap& hm, int row, int col, int side, int step);

// The water's colour and opacity by depth (Water.* in Init.con); defaults as in the original (WaterPatch::WaterPatch).
struct WaterLook {
    float shallow[3] = {1, 1, 1}, deep[3] = {0.3f, 0.3f, 0.3f};
    float colour_depth = 5, alpha_depth = 1.7f;  // metres to the deep colour, to full opacity
    float shore_alpha = 0;                       // opacity where the ground is above the water
    std::array<float, 4> at(float depth) const;  // depth < 0: dry ground
};

// Where the terrain lies in shadow (LightmapShadowBits.lsb) and how dark it is there: what the original dims objects by
// (PatchTerrain::getIntensity).
struct TerrainShadow {
    struct Patch { int w = 0, h = 0; std::vector<bool> dark; };  // rows along x, first z = 0
    int n = 0;                   // patches per side; [px + pz * n]
    std::vector<Patch> patches;
    int blocks = 0;              // 4 x 4 texel blocks of the colour tiles, per map side
    std::vector<uint8_t> luma;   // their brightness, [bx + bz * blocks]
    float cull_y = 15;           // Terrain.ShadowSamplingCullY: higher over the ground, no shadow
    // 0 to 255; 255: in the sun, outside, or `over` the ground by more than cull_y. at: x and z over the map's side
    float at(float u, float v, float over) const;
};
// The patches of a .lsb file. Throws std::runtime_error if its rows do not fit.
std::vector<TerrainShadow::Patch> lsb_parse(const std::vector<uint8_t>& data);

// What the original counts as outside the world (terrain.md): past the combat area (game.setActiveCombatArea x z
// width height; area[2] <= 0: the whole terrain) or on a material-map cell of 7 (mat: row = z, size per side).
bool outside_world(float x, float z, float world_size, const float area[4], const std::vector<uint8_t>& mat, int size);

}  // namespace obf
