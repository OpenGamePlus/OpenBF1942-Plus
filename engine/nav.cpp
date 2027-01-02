#include "nav.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <queue>
#include <stdexcept>

#include "sm.h"
#include "terrain.h"

namespace obf {

NavGrid nav_parse(const std::vector<uint8_t>& d, float world_size) {
    if (d.size() < 32) throw std::runtime_error("path map: truncated header");
    uint32_t h[4];
    std::memcpy(h, d.data(), 16);
    if (h[0] != h[1] || h[3] != 0 || h[0] > 8 || h[2] > 10 || h[0] + h[2] > 13) throw std::runtime_error("path map: unsupported header");
    const uint32_t tiles = 1u << h[0], cells = 1u << h[2], words = cells * cells / 32;
    NavGrid g;
    g.n = static_cast<int>(tiles * cells);
    g.cell = world_size / static_cast<float>(g.n);
    if (!(g.cell > 0) || !std::isfinite(g.cell)) throw std::runtime_error("path map: bad world size");
    g.blocked.assign(static_cast<size_t>(g.n) * g.n, 0);
    size_t o = 32, n = static_cast<size_t>(g.n);
    for (uint32_t t = 0; t < tiles * tiles; ++t) {
        if (o + 4 > d.size()) throw std::runtime_error("path map: truncated");
        uint32_t marker;
        std::memcpy(&marker, d.data() + o, 4);
        o += 4;
        size_t tx = t % tiles, tz = t / tiles;
        if (marker == 0xFFFFFFFFu) {  // cells x cells bits, rows of cells / 32 words, bit 0 = lowest x
            if (o + words * 4 > d.size()) throw std::runtime_error("path map: truncated tile");
            for (uint32_t r = 0; r < cells; ++r)
                for (uint32_t wi = 0; wi < cells / 32; ++wi) {
                    uint32_t w;
                    std::memcpy(&w, d.data() + o + (r * (cells / 32) + wi) * 4, 4);
                    for (uint32_t bit = 0; bit < 32 && w; ++bit)
                        if (w >> bit & 1u) g.blocked[(tz * cells + r) * n + tx * cells + wi * 32 + bit] = 1;
                }
            o += words * 4;
        } else if (marker == 1) {  // whole tile blocked
            for (uint32_t r = 0; r < cells; ++r) std::fill_n(&g.blocked[(tz * cells + r) * n + tx * cells], cells, 1);
        } else if (marker != 0) {
            throw std::runtime_error("path map: unknown tile marker");
        }
    }
    if (o != d.size()) throw std::runtime_error("path map: trailing data");
    return g;
}

namespace {
// The infantry line of every retail AIPathFinding.con that has one: ai.addSearchMap Infantry1 0 1.5 30 1.0 0.4 2.0 1
// (waterHeight, waterDepth, maxSlope, brush, lowClip, hiClip); read as metres and degrees, unverified. The brush is
// read as growing blocked cells by one cell, which matches the retail maps best (pathfinding.md). waterDepth is not
// used: deep water stays open because our soldiers swim, and a river with no bridge split levels in two.
constexpr float kLowClip = 0.4f, kHighClip = 2.0f;
}  // namespace

NavGrid nav_build(const Heightmap& hm, float world_size, float water_level, const std::vector<std::pair<const CollisionMesh*, const float*>>& meshes, float steepest) {
    NavGrid g;
    if (hm.n < 2 || !(world_size >= 2) || !std::isfinite(world_size)) return g;
    g.n = std::max(2, static_cast<int>(world_size / 2 + 0.5f) * 2);  // even, so nav_coarse can halve it
    g.cell = world_size / static_cast<float>(g.n);
    const size_t n = static_cast<size_t>(g.n);
    auto centre = [&](int c) { return (static_cast<float>(c) + 0.5f) * g.cell; };
    std::vector<float> terrain(n * n), floor(n * n);
    for (int z = 0; z < g.n; ++z)
        for (int x = 0; x < g.n; ++x) terrain[z * n + x] = terrain_height(hm, world_size, centre(x), centre(z));
    floor = terrain;
    // Every triangle clipped to each cell it touches (y stays linear): f(cell, lowest y, highest y, walkable).
    struct V {
        float x, y, z;
    };
    std::vector<V> poly, next, p;
    auto each = [&](auto&& f) {
        for (const auto& [m, w] : meshes) {
            const size_t nv = m->vertices.size() / 3;
            p.resize(nv);
            for (size_t i = 0; i < nv; ++i) {
                const float* v = &m->vertices[i * 3];
                p[i] = {w[0] * v[0] + w[4] * v[1] + w[8] * v[2] + w[12], w[1] * v[0] + w[5] * v[1] + w[9] * v[2] + w[13],
                        w[2] * v[0] + w[6] * v[1] + w[10] * v[2] + w[14]};
            }
            for (size_t f3 = 0; f3 + 2 < m->faces.size(); f3 += 3) {
                if (m->faces[f3] >= nv || m->faces[f3 + 1] >= nv || m->faces[f3 + 2] >= nv) continue;  // as Physics::add_static
                const V t[3] = {p[m->faces[f3]], p[m->faces[f3 + 1]], p[m->faces[f3 + 2]]};
                float ux = t[1].x - t[0].x, uy = t[1].y - t[0].y, uz = t[1].z - t[0].z, vx = t[2].x - t[0].x, vy = t[2].y - t[0].y, vz = t[2].z - t[0].z;
                float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
                // either winding: a mirrored placement flips it
                bool walkable = ny * ny > (nx * nx + ny * ny + nz * nz) * std::pow(std::cos(steepest * 3.14159265f / 180), 2.0f);
                float lo[2] = {std::min({t[0].x, t[1].x, t[2].x}), std::min({t[0].z, t[1].z, t[2].z})};
                float hi[2] = {std::max({t[0].x, t[1].x, t[2].x}), std::max({t[0].z, t[1].z, t[2].z})};
                if (!std::isfinite(lo[0] + lo[1] + hi[0] + hi[1] + t[0].y + t[1].y + t[2].y)) continue;
                // clamped as floats first: a far-off vertex in file data must not overflow the int
                auto cellof = [&](float v) { return static_cast<int>(std::clamp(std::floor(v / g.cell), -1.0f, static_cast<float>(g.n))); };
                int x0 = std::max(0, cellof(lo[0])), x1 = std::min(g.n - 1, cellof(hi[0]));
                int z0 = std::max(0, cellof(lo[1])), z1 = std::min(g.n - 1, cellof(hi[1]));
                for (int cz = z0; cz <= z1; ++cz)
                    for (int cx = x0; cx <= x1; ++cx) {
                        poly.assign(t, t + 3);
                        const float edge[4] = {static_cast<float>(cx) * g.cell, static_cast<float>(cx + 1) * g.cell, static_cast<float>(cz) * g.cell,
                                               static_cast<float>(cz + 1) * g.cell};
                        for (int e = 0; e < 4 && !poly.empty(); ++e) {
                            auto dist = [&](const V& v) { float c = e < 2 ? v.x : v.z; return e % 2 ? edge[e] - c : c - edge[e]; };
                            next.clear();
                            for (size_t i = 0; i < poly.size(); ++i) {
                                const V &a = poly[i], &c = poly[(i + 1) % poly.size()];
                                float da = dist(a), dc = dist(c);
                                if (da >= 0) next.push_back(a);
                                if ((da < 0) != (dc < 0)) {
                                    float s = da / (da - dc);
                                    next.push_back({a.x + (c.x - a.x) * s, a.y + (c.y - a.y) * s, a.z + (c.z - a.z) * s});
                                }
                            }
                            poly.swap(next);
                        }
                        if (poly.empty()) continue;
                        float ylo = 1e30f, yhi = -1e30f;
                        for (const V& v : poly) ylo = std::min(ylo, v.y), yhi = std::max(yhi, v.y);
                        f(static_cast<size_t>(cz) * n + static_cast<size_t>(cx), ylo, yhi, walkable);
                    }
            }
        }
    };
    // Ground steeper than the slope limit.
    g.blocked.assign(n * n, 0);
    const float tan2 = std::pow(std::tan(steepest * 3.14159265f / 180), 2.0f), d = g.cell / 2;
    for (int z = 0; z < g.n; ++z)
        for (int x = 0; x < g.n; ++x) {
            float cx = centre(x), cz = centre(z);
            float gx = (terrain_height(hm, world_size, cx + d, cz) - terrain_height(hm, world_size, cx - d, cz)) / g.cell;
            float gz = (terrain_height(hm, world_size, cx, cz + d) - terrain_height(hm, world_size, cx, cz - d)) / g.cell;
            g.blocked[z * n + x] = gx * gx + gz * gz > tan2;
        }
    // Floors stand in for the ground: on such ground or under water, the lowest walkable surface above the terrain
    // and the water (bridge decks, from bank to bank); elsewhere the highest one up to a step (0.4 m) above the terrain.
    // Up to 2 m everywhere opened the tops of sandbag walls and low bunkers and agreed less with the retail maps.
    each([&](size_t i, float, float yhi, bool walkable) {
        if (!walkable) return;
        if (g.blocked[i] || terrain[i] < water_level) {
            if (yhi > std::max(terrain[i], water_level) && (floor[i] == terrain[i] || yhi < floor[i])) floor[i] = yhi;
        } else if (yhi > floor[i] && yhi <= terrain[i] + kLowClip) {
            floor[i] = yhi;
        }
    });
    for (size_t i = 0; i < n * n; ++i)
        if (floor[i] != terrain[i]) g.blocked[i] = 0;  // on a deck or floor: the ground under it does not matter
    each([&](size_t i, float ylo, float yhi, bool) {
        if (yhi > floor[i] + kLowClip && ylo < floor[i] + kHighClip) g.blocked[i] = 1;
    });
    std::vector<uint8_t> grown = g.blocked;  // the brush
    for (int z = 0; z < g.n; ++z)
        for (int x = 0; x < g.n; ++x)
            if (g.at(x - 1, z) || g.at(x + 1, z) || g.at(x, z - 1) || g.at(x, z + 1)) grown[z * n + x] = 1;
    g.blocked.swap(grown);
    return g;
}

NavGrid nav_coarse(const NavGrid& g, int f, bool half) {
    NavGrid c;
    if (f < 1 || g.n % f) throw std::runtime_error("nav_coarse: factor must divide the grid");
    c.n = g.n / f, c.cell = g.cell * static_cast<float>(f);
    c.blocked.assign(static_cast<size_t>(c.n) * c.n, 0);
    for (int z = 0; z < c.n; ++z)
        for (int x = 0; x < c.n; ++x) {
            int s = 0;
            for (int j = 0; j < f; ++j)
                for (int k = 0; k < f; ++k) s += g.blocked[static_cast<size_t>(z * f + j) * g.n + x * f + k];
            c.blocked[static_cast<size_t>(z) * c.n + x] = half ? s * 2 >= f * f : s * 2 > f * f;
        }
    // 4 neighbours are enough: nav_path's diagonals need both side cells free.
    c.area.assign(c.blocked.size(), -1);
    std::vector<int> todo;
    for (size_t i = 0, areas = 0; i < c.blocked.size(); ++i) {
        if (c.blocked[i] || c.area[i] >= 0) continue;
        c.area[i] = static_cast<int>(areas), todo.push_back(static_cast<int>(i));
        while (!todo.empty()) {
            int k = todo.back(), x = k % c.n, z = k / c.n;
            todo.pop_back();
            for (auto [nx, nz] : {std::pair(x + 1, z), {x - 1, z}, {x, z + 1}, {x, z - 1}})
                if (!c.at(nx, nz) && c.area[static_cast<size_t>(nz) * c.n + nx] < 0)
                    c.area[static_cast<size_t>(nz) * c.n + nx] = static_cast<int>(areas), todo.push_back(nz * c.n + nx);
        }
        ++areas;
    }
    return c;
}

namespace {

bool line_free(const NavGrid& g, int x0, int z0, int x1, int z1) {  // cells along the segment, both ends included
    int dx = std::abs(x1 - x0), dz = std::abs(z1 - z0), sx = x0 < x1 ? 1 : -1, sz = z0 < z1 ? 1 : -1, err = dx - dz;
    for (;;) {
        if (g.at(x0, z0)) return false;
        if (x0 == x1 && z0 == z1) return true;
        int e2 = 2 * err;
        if (e2 > -dz && e2 < dx) {  // diagonal step: both side cells must be free (no corner cutting)
            if (g.at(x0 + sx, z0) || g.at(x0, z0 + sz)) return false;
        }
        if (e2 > -dz) err -= dz, x0 += sx;
        if (e2 < dx) err += dx, z0 += sz;
    }
}

bool nearest_free(const NavGrid& g, int& x, int& z, int area = -1) {  // area: of that one only
    for (int r = 0; r <= g.reach; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx)
                if ((std::abs(dx) == r || std::abs(dz) == r) && !g.at(x + dx, z + dz) &&
                    (area < 0 || g.area[static_cast<size_t>(z + dz) * static_cast<size_t>(g.n) + static_cast<size_t>(x + dx)] == area)) return x += dx, z += dz, true;
    return false;
}

// The free cells nearest to both ends; where those do not connect, one further off that does (a goal in a walled-in pocket)
bool ends(const NavGrid& g, int& sx, int& sz, int& gx, int& gz) {
    int s[2] = {sx, sz}, e[2] = {gx, gz};
    if (!nearest_free(g, s[0], s[1]) || !nearest_free(g, e[0], e[1])) return false;
    const auto area = [&](const int* c) { return g.area.empty() ? 0 : g.area[static_cast<size_t>(c[1]) * static_cast<size_t>(g.n) + static_cast<size_t>(c[0])]; };
    if (area(s) != area(e)) {
        if (nearest_free(g, gx, gz, area(s))) e[0] = gx, e[1] = gz;
        else if (nearest_free(g, sx, sz, area(e))) s[0] = sx, s[1] = sz;
        else return false;
    }
    return sx = s[0], sz = s[1], gx = e[0], gz = e[1], true;
}

}  // namespace

bool nav_leads(const NavGrid& g, float ax, float az, float bx, float bz) {
    if (g.n <= 0 || g.area.empty() || !std::isfinite(ax + az + bx + bz)) return false;
    auto cellof = [&](float v) { return std::clamp(static_cast<int>(std::floor(v / g.cell)), 0, g.n - 1); };
    int sx = cellof(ax), sz = cellof(az), gx = cellof(bx), gz = cellof(bz);
    return ends(g, sx, sz, gx, gz);
}

int nav_area(const NavGrid& g, float x, float z) {
    if (g.n <= 0 || g.area.empty() || !std::isfinite(x + z)) return -1;
    int cx = std::clamp(static_cast<int>(std::floor(x / g.cell)), 0, g.n - 1), cz = std::clamp(static_cast<int>(std::floor(z / g.cell)), 0, g.n - 1);
    return nearest_free(g, cx, cz) ? g.area[static_cast<size_t>(cz) * static_cast<size_t>(g.n) + static_cast<size_t>(cx)] : -1;
}

std::vector<float> nav_path(const NavGrid& g, float ax, float az, float bx, float bz, int max_expand) {
    if (g.n <= 0 || !std::isfinite(ax + az + bx + bz)) return {};
    auto cellof = [&](float v) { return std::clamp(static_cast<int>(std::floor(v / g.cell)), 0, g.n - 1); };
    int sx = cellof(ax), sz = cellof(az), gx = cellof(bx), gz = cellof(bz);
    if (!ends(g, sx, sz, gx, gz)) return {};
    const size_t n = static_cast<size_t>(g.n), start = static_cast<size_t>(sz) * n + static_cast<size_t>(sx),
                 goal = static_cast<size_t>(gz) * n + static_cast<size_t>(gx);
    // Search state kept between calls and reset only where touched: allocating and filling n x n arrays per call
    // (32 MB on a 2048-cell grid) cost more than most searches.
    struct State {
        std::vector<float> cost;
        std::vector<int> from;
        std::vector<size_t> touched;
    };
    thread_local State st;
    if (st.cost.size() < n * n) st.cost.assign(n * n, 1e30f), st.from.assign(n * n, -1), st.touched.clear();
    struct Reset {
        State& s;
        ~Reset() {
            for (size_t i : s.touched) s.cost[i] = 1e30f, s.from[i] = -1;
            s.touched.clear();
        }
    } reset{st};
    std::vector<float>& cost = st.cost;
    std::vector<int>& from = st.from;
    using Item = std::pair<float, size_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    auto h = [&](size_t i) {
        float dx = std::fabs(static_cast<float>(static_cast<int>(i % n) - gx)), dz = std::fabs(static_cast<float>(static_cast<int>(i / n) - gz));
        return std::max(dx, dz) + 0.41421356f * std::min(dx, dz);  // octile distance
    };
    cost[start] = 0, st.touched.push_back(start), open.push({h(start), start});
    int expanded = 0;
    while (!open.empty() && expanded < max_expand) {
        auto [f, i] = open.top();
        open.pop();
        if (i == goal) break;
        if (f > cost[i] + h(i) + 1e-3f) continue;  // stale entry
        ++expanded;
        int x = static_cast<int>(i % n), z = static_cast<int>(i / n);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((!dx && !dz) || g.at(x + dx, z + dz) || (dx && dz && (g.at(x + dx, z) || g.at(x, z + dz)))) continue;
                size_t j = static_cast<size_t>(z + dz) * n + static_cast<size_t>(x + dx);
                float c = cost[i] + (dx && dz ? 1.41421356f : 1.0f);
                if (c < cost[j]) {
                    if (cost[j] >= 1e30f) st.touched.push_back(j);
                    cost[j] = c, from[j] = static_cast<int>(i), open.push({c + h(j), j});
                }
            }
    }
    if (from[goal] < 0 && goal != start) return {};
    std::vector<size_t> cells;
    for (size_t i = goal; ; i = static_cast<size_t>(from[i])) {
        cells.push_back(i);
        if (i == start) break;
    }
    std::reverse(cells.begin(), cells.end());
    std::vector<float> out;  // string pulling: keep a waypoint only where the straight line from the last one breaks
    size_t anchor = 0;
    auto push = [&](size_t i) { out.insert(out.end(), {(static_cast<float>(i % n) + 0.5f) * g.cell, (static_cast<float>(i / n) + 0.5f) * g.cell}); };
    for (size_t k = 2; k < cells.size(); ++k) {
        size_t a = cells[anchor], c = cells[k];
        if (!line_free(g, static_cast<int>(a % n), static_cast<int>(a / n), static_cast<int>(c % n), static_cast<int>(c / n)))
            push(cells[k - 1]), anchor = k - 1;
    }
    push(cells.back());
    return out;
}

void Feeler::start(const float from[3], const float aim[2], Step step, End end, int most) {
    step_ = std::move(step), end_ = std::move(end), most_ = most, second_ = -1, aim_[0] = aim[0], aim_[1] = aim[1];
    places_.assign(1, {{from[0], from[1], from[2]}, 0, -1}), at_.clear(), at_[{0, 0, 0}] = 0;
    open_ = {}, open_.push({0, 0});
}

bool Feeler::look(int places, std::vector<float>& path) {
    constexpr float kPace = 0.5f;
    // Mostly by what is left: a way that is somewhat longer, for a third of the places looked at
    const auto left = [this](const Place& p) { return 2.5f * std::hypot(p.pos[0] - aim_[0], p.pos[2] - aim_[1]); };
    path.clear();
    int last = -1;
    if (static_cast<int>(places_.size()) >= most_) open_ = {};
    while (last < 0 && places-- > 0 && !open_.empty()) {
        const auto [worth, i] = open_.top();
        open_.pop();
        const Place p = places_[static_cast<size_t>(i)];
        if (worth > p.cost + left(p) + 1e-3f) continue;  // a shorter way there came up
        const int good = end_(p.pos);
        if (good == 2) last = i;
        if (good == 1 && second_ < 0) second_ = i;
        const int x = static_cast<int>(std::lround((p.pos[0] - places_[0].pos[0]) / kPace)), z = static_cast<int>(std::lround((p.pos[2] - places_[0].pos[2]) / kPace));
        for (int dz = -1; last < 0 && dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                Place n{{}, p.cost + kPace * (dx && dz ? 1.41421356f : 1.0f), i};
                if ((!dx && !dz) || !step_(p.pos, static_cast<float>(dx) * kPace, static_cast<float>(dz) * kPace, n.pos)) continue;
                const auto [it, fresh] = at_.try_emplace({x + dx, z + dz, static_cast<int>(std::lround(n.pos[1] - places_[0].pos[1]))}, static_cast<int>(places_.size()));
                if (fresh) places_.push_back(n);
                else if (Place& was = places_[static_cast<size_t>(it->second)]; n.cost < was.cost - 1e-4f) was = n;
                else continue;
                open_.push({n.cost + left(n), it->second});
            }
    }
    if (last < 0 && !open_.empty()) return false;
    open_ = {};
    std::vector<int> way;
    for (int i = last < 0 ? second_ : last; i > 0; i = places_[static_cast<size_t>(i)].from) way.push_back(i);
    for (size_t k = way.size(); k-- > 0;) {  // the corners only
        const float* p = places_[static_cast<size_t>(way[k])].pos;
        if (k > 0) {
            const float *a = places_[static_cast<size_t>(places_[static_cast<size_t>(way[k])].from)].pos, *b = places_[static_cast<size_t>(way[k - 1])].pos;
            if (std::fabs(a[0] + b[0] - 2 * p[0]) + std::fabs(a[2] + b[2] - 2 * p[2]) < 0.01f) continue;
        }
        path.insert(path.end(), {p[0], p[2]});
    }
    return true;
}

PathFinder::~PathFinder() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        over_ = true, work_.clear();
    }
    wake_.notify_all();
    for (std::thread& t : threads_) t.join();
}

int PathFinder::ask(std::vector<const NavGrid*> grids, float ax, float az, float bx, float bz, std::vector<float> first) {
    std::packaged_task<std::vector<float>()> task([=] {
        std::vector<float> p;
        for (const NavGrid* g : grids)
            if (p = nav_path(*g, ax, az, bx, bz); !p.empty()) break;
        if (!p.empty()) p.insert(p.begin(), first.begin(), first.end());
        return p;
    });
    asked_.push_back({++last_, step_ + kSteps, task.get_future()});
    {
        std::lock_guard<std::mutex> lock(mutex_);
        work_.push_back(std::move(task));
    }
    wake_.notify_one();
    while (threads_.size() < 2)
        threads_.emplace_back([this] {
            for (;;) {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait(lock, [this] { return over_ || !work_.empty(); });
                if (over_) return;
                std::packaged_task<std::vector<float>()> next = std::move(work_.front());
                work_.pop_front();
                lock.unlock();
                next();
            }
        });
    return last_;
}

std::vector<PathFinder::Way> PathFinder::step() {
    ++step_;
    std::vector<Way> out;
    for (; !asked_.empty() && asked_.front().due <= step_; asked_.pop_front()) out.push_back({asked_.front().id, asked_.front().path.get()});
    return out;
}

}  // namespace obf
