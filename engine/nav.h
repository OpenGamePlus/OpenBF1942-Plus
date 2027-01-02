// AI navigation: level-0 path-finding maps (<Map>/Pathfinding/<name>level0map.raw) and A* on a coarse grid.
// Spec: docs/formats/pathfinding.md; reference: tools/pathfinding.py
#pragma once
#include <array>
#include <cstddef>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <queue>
#include <thread>
#include <utility>
#include <vector>

namespace obf {

struct Heightmap;
struct CollisionMesh;

struct NavGrid {
    int n = 0;                     // cells per side
    float cell = 1;                // metres per cell
    std::vector<uint8_t> blocked;  // n * n, row = z, column = x
    std::vector<int> area;         // connected free cells share a number (nav_coarse); empty: not known
    int reach = 8;                 // cells round a place in which a free one is looked for
    bool at(int x, int z) const { return x < 0 || z < 0 || x >= n || z >= n || blocked[static_cast<size_t>(z) * n + x]; }
};

// Level-0 map -> one cell per map cell (world_size / cells metres). Throws std::runtime_error on bad data.
NavGrid nav_parse(const std::vector<uint8_t>& data, float world_size);
// For levels that ship no infantry map: a 1 m blocked map, as a level-0 map, from the terrain and the static collision
// meshes (mesh, world matrix of 16 floats, column-major). Blocked: ground steeper than 30 degrees and cells where a mesh
// lies 0.4-2 m above the floor (walls block; kerbs, roofs and bridges above head height do not), grown by one cell;
// water stays open (soldiers swim). The floor is the terrain or a walkable mesh surface: up to 0.4 m above the terrain,
// or over water or steep ground the lowest one above both (a bridge deck). Thresholds: pathfinding.md.
NavGrid nav_build(const Heightmap& hm, float world_size, float water_level, const std::vector<std::pair<const CollisionMesh*, const float*>>& meshes,
                  float steepest = 30);
// Coarser grid: a cell is blocked when at least half (half = false: more than half) of its factor x factor source
// cells are; at least half keeps a one-cell wall closed at factor 2.
NavGrid nav_coarse(const NavGrid& g, int factor, bool half = true);
// Path from a to b (x, z in metres) through free cells: A* with 8 neighbours (no corner cutting), then shortened to
// the waypoints a straight walk cannot skip. Empty if no path; the start and goal snap to the nearest free cell.
std::vector<float> nav_path(const NavGrid& g, float ax, float az, float bx, float bz, int max_expand = 200000);
// Whether nav_path finds a way between them.
bool nav_leads(const NavGrid& g, float ax, float az, float bx, float bz);
// Connected area of the free cell nearest to x, z (as nav_path snaps); -1 if none within 8 cells or areas unknown.
int nav_area(const NavGrid& g, float x, float z);

// A way felt out on the spot, for where the map is no help: it marks the inside of buildings, bunkers and trenches as solid.
// Half a metre at a time from a soldier's feet, nearest first, over as many floors as there are.
class Feeler {
public:
    using Step = std::function<bool(const float from[3], float dx, float dz, float to[3])>;
    // Whether the way may end there: 2 yes, 1 only if nothing better turns up, 0 no.
    using End = std::function<int(const float pos[3])>;
    // aim (x, z): where it is likely to lead, looked at first
    void start(const float from[3], const float aim[2], Step step, End end, int most = 12000);
    bool busy() const { return !open_.empty(); }
    // Looks on from `places` more places. True once it is over, the way (x, z, ...) in `path`; empty: none.
    bool look(int places, std::vector<float>& path);

private:
    struct Place {
        float pos[3];
        float cost;
        int from;
    };
    Step step_;
    End end_;
    float aim_[2] = {};
    int most_ = 0, second_ = -1;
    std::vector<Place> places_;
    std::map<std::array<int, 3>, int> at_;
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open_;
};

// nav_path on threads of its own: a long way over open ground takes 25 ms on a PC and 200 on a phone, and the game stood
// still. The answer comes a fixed number of steps after the question, ready or not (then step() waits), so that the same
// game runs the same on every machine.
class PathFinder {
public:
    struct Way {
        int id;
        std::vector<float> path;
    };
    PathFinder() = default;
    ~PathFinder();
    PathFinder(const PathFinder&) = delete;
    PathFinder& operator=(const PathFinder&) = delete;
    bool room() const { return asked_.size() < 4; }  // what two threads find in time on a phone
    // A way from a to b on the first of the grids that has one (they must outlive this); its id, from 1. `first`: a point, or none, to go by before it.
    int ask(std::vector<const NavGrid*> grids, float ax, float az, float bx, float bz, std::vector<float> first = {});
    std::vector<Way> step();  // once a step: the answers now due

private:
    static constexpr int kSteps = 8;
    struct Asked {
        int id, due;
        std::future<std::vector<float>> path;
    };
    std::deque<Asked> asked_;
    int step_ = 0, last_ = 0;
    std::vector<std::thread> threads_;  // started by the first question
    std::mutex mutex_;                  // over the two below
    std::deque<std::packaged_task<std::vector<float>()>> work_;
    bool over_ = false;
    std::condition_variable wake_;
};

}  // namespace obf
