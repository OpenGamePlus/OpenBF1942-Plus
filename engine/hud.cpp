#include "hud.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace obf {

std::map<std::string, std::string> lexicon_parse(const std::vector<uint8_t>& data, int lang) {
    std::map<std::string, std::string> out;
    if (data.size() < 8) return out;
    auto u32 = [&](size_t at) { return uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 | uint32_t(data[at + 2]) << 16 | uint32_t(data[at + 3]) << 24; };
    uint32_t records = u32(0), per = u32(4);
    size_t at = 8;
    auto next = [&](std::string& s) {  // one zero-terminated UTF-16LE string as Latin-1; false at the end of the data
        s.clear();
        for (; at + 1 < data.size(); at += 2) {
            unsigned c = data[at] | unsigned(data[at + 1]) << 8;
            if (!c) return at += 2, true;
            s += c < 256 ? static_cast<char>(c) : '?';
        }
        return false;
    };
    std::vector<std::string> rec(per);
    for (uint32_t r = 0; r < records && per > 1; ++r) {
        for (auto& s : rec)
            if (!next(s)) return out;
        if (r > 0 && static_cast<size_t>(lang) + 1 < per) out[rec[0]] = rec[static_cast<size_t>(lang) + 1];
    }
    return out;
}

Font font_parse(const std::string& text) {
    Font f;
    std::istringstream in(text);
    std::string line;
    bool header = true;
    int glyphs = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (header) {
            if (line.rfind("---", 0) == 0) {
                header = false;
                continue;
            }
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            k.erase(std::remove(k.begin(), k.end(), ' '), k.end());
            v.erase(0, v.find_first_not_of(' '));
            int n = std::atoi(v.c_str());
            if (k == "Texture") f.texture = v;
            else if (k == "TextureWidth") f.tex_w = n;
            else if (k == "TextureHeight") f.tex_h = n;
            else if (k == "Height") f.height = n;
            else if (k == "BetweenWidth") f.between = n;
            else if (k == "SpaceWidth") f.space = n;
            continue;
        }
        if (line.size() < 2) continue;
        // "<char> x0 y x1": the first byte is the character (a space too)
        std::istringstream ls(line.substr(1));
        Glyph g;
        if (!(ls >> g.x0 >> g.y >> g.x1)) continue;
        if (g.x0 < 0 || g.y < 0 || g.x1 >= f.tex_w || g.y + f.height > f.tex_h) continue;
        f.glyphs[static_cast<unsigned char>(line[0])] = g, ++glyphs;
    }
    if (header || f.height <= 0 || f.tex_w <= 0 || f.tex_h <= 0 || !glyphs) throw std::runtime_error("font: no header or glyphs");
    for (char& c : f.texture) c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return f;
}

namespace {
float advance(const Font& f, unsigned char c) {
    const Glyph& g = f.glyphs[c];
    // shortcut: SpaceWidth 1 reads as one texel; spaces get a third of the height until the original is measured
    if (c == ' ') return static_cast<float>(std::max(f.space, f.height / 3) + f.between);
    return g.x1 >= g.x0 ? static_cast<float>(g.x1 - g.x0 + 1 + f.between) : 0.0f;
}
}  // namespace

float text_width(const Font& f, const std::string& s, float scale) {
    float w = 0;
    for (unsigned char c : s) w += advance(f, c);
    return w * scale;
}

void hud_text(const Font& f, const std::string& s, float x, float y, float scale, const float rgba[4], std::vector<HudQuad>& out) {
    for (unsigned char c : s) {
        const Glyph& g = f.glyphs[c];
        if (c != ' ' && g.x1 >= g.x0) {
            float gw = static_cast<float>(g.x1 - g.x0 + 1);
            float tw = static_cast<float>(f.tex_w), th = static_cast<float>(f.tex_h);
            out.push_back({x, y, gw * scale, static_cast<float>(f.height) * scale, static_cast<float>(g.x0) / tw, static_cast<float>(g.y) / th,
                           static_cast<float>(g.x1 + 1) / tw, static_cast<float>(g.y + f.height) / th, {rgba[0], rgba[1], rgba[2], rgba[3]}});
        }
        x += advance(f, c) * scale;
    }
}

namespace {
// The large map on the 800 x 600 layout (the Mac client's MenuMapNode::update)
constexpr float kBigX = 280, kBigY = 30, kBigSize = 512;

struct MapView {  // what a map shows: its middle and half its width and height, metres
    float x, z, rx, rz;
};
MapView big_view(const HudInfo& in) {
    const float* a = in.map_area;
    if (a[2] > 0 && a[3] > 0) return {a[0] + a[2] / 2, a[1] + a[3] / 2, a[2] / 2, a[3] / 2};
    return {in.world / 2, in.world / 2, in.world / 2, in.world / 2};
}
}  // namespace

const HudInfo::SpawnMark* spawn_at(const HudInfo& in, float x, float y) {
    const float u = (x - kBigX) / kBigSize, v = (y - kBigY) / kBigSize;
    if (!in.spawn_open || in.world <= 0 || u < 0 || v < 0 || u > 1 || v > 1) return nullptr;
    const MapView m = big_view(in);
    const HudInfo::SpawnMark* best = nullptr;
    float d = 0.15f;
    for (const HudInfo::SpawnMark& s : in.spawns)
        if (float o = std::hypot((s.x - m.x) / (2 * m.rx) + 0.5f - u, (m.z - s.z) / (2 * m.rz) + 0.5f - v); o < d) d = o, best = &s;
    return best;
}

void WeaponBar::turn(int by, int items, int held, float t) {
    if (items <= 0) return;
    if (!open(t)) by_key = false, stay = 3, chosen = held;
    until = t + stay;
    chosen += by;
    if (chosen > items) chosen = 1;
    if (chosen < 1) chosen = items;
}

void WeaponBar::took(int item, float t) {
    if (open(t)) until = -1;  // confirmed, or a second key: the original closes it
    else by_key = true, stay = 1.5f, chosen = item, until = t + stay;
}

std::vector<HudQuad> hud_layout(const Font& f, const HudInfo& in, int w, int h) {
    std::vector<HudQuad> q;
    if (!in.on) return q;
    const float s = std::max(1.0f, std::round(static_cast<float>(h) / 480.0f)), W = static_cast<float>(w), H = static_cast<float>(h);
    const float white[4] = {1, 1, 1, 0.9f}, shade[4] = {0, 0, 0, 0.45f}, ally[4] = {0.55f, 0.75f, 1, 1}, axis[4] = {1, 0.55f, 0.45f, 1};
    auto solid = [&](float x, float y, float bw, float bh, const float c[4]) { q.push_back({x, y, bw, bh, -1, 0, 0, 0, {c[0], c[1], c[2], c[3]}}); };
    auto text = [&](const std::string& t, float x, float y, const float c[4]) { hud_text(f, t, x, y, s, c, q); };
    const float lh = static_cast<float>(f.height + 2) * s;
    // a scope's overlay first, under the rest of the HUD: the 256 x 256 texture holds an oval window that the 4:3
    // screen stretches round; stretched over the whole screen here as the HUD is
    if (!in.scope.empty()) q.push_back({0, 0, W, H, 0, 0, 1, 1, {1, 1, 1, 1}, in.scope});

    // crosshair, as measured on maintainer captures (1920 x 1080): opaque ticks in the profile's colour (yellow there), 2 px thick, 10
    // units long, 4 from the centre, in the 800 x 600 layout stretched per axis (24 x 18 px), and a 3 x 2 px centre dot.
    // It opens with the weapon's deviation, stretched the same way. shortcut: deviation-to-gap scale unverified.
    if (!in.spawn_open && !in.outside) {
        const float yellow[4] = {in.crosshair[0], in.crosshair[1], in.crosshair[2], 1}, ux = W / 800, uy = H / 600;
        float gap = std::max(4.0f, in.spread * 300), t = std::max(1.0f, std::round(H / 540)), cx = std::round(W / 2), cy = std::round(H / 2);
        float gx = std::round(gap * ux), gy = std::round(gap * uy), lx = std::round(10 * ux), ly = std::round(10 * uy);
        solid(cx - gx - lx, cy - t / 2, lx, t, yellow), solid(cx + gx, cy - t / 2, lx, t, yellow);
        solid(cx - t / 2, cy - gy - ly, t, ly, yellow), solid(cx - t / 2, cy + gy, t, ly, yellow);
        solid(cx - std::round(1.5f * t / 2) , cy - t / 2, std::round(1.5f * t), t, yellow);
        // a hit: four short strokes round the centre, an X with its middle open, fading (menu/InGame, CrossHair/HitIndicationTime)
        if (in.hit > 0) {
            const float fading[4] = {yellow[0], yellow[1], yellow[2], in.hit};
            const float strokes[4][4] = {{387, 288, 1, 3}, {408, 289, 3, 1}, {387, 310, 3, 1}, {409, 309, 1, 3}};
            for (const auto& r : strokes) solid(r[0] * ux, r[1] * uy, r[2] * ux, r[3] * uy, fading), q.back().angle = -0.8f;
        }
    }

    // The original's layout is made for 800 x 600 and stretched to the screen on each axis: these spots and sizes are
    // measured on maintainer captures at 1920 x 1080 (x 2.4, y 1.8), El Alamein; menu/InGame (a MemeFile) holds them.
    const float sx = W / 800, sy = H / 600;
    auto V = [&](float x, float y, float bw, float bh, const std::string& t, float u0, float v0, float u1, float v1, const float* c = nullptr) {
        const float one[4] = {1, 1, 1, 1};
        if (!c) c = one;
        q.push_back({x * sx, y * sy, bw * sx, bh * sy, u0, v0, u1, v1, {c[0], c[1], c[2], c[3]}, t, 0});
    };
    auto vsolid = [&](float x, float y, float bw, float bh, const float c[4]) { solid(x * sx, y * sy, bw * sx, bh * sy, c); };
    const auto whole = [&](float height) { return std::max(1.0f, std::round(height * sy / static_cast<float>(std::max(1, f.height)))); };  // a pixel font: whole scales
    auto vtext = [&](const std::string& t, float x, float y, float height, const float c[4], bool right = false) {
        const float sc = whole(height);
        hud_text(f, t, x * sx - (right ? text_width(f, t, sc) : 0.0f), y * sy, sc, c, q);
    };
    const float frame[4] = {0.08f, 0.08f, 0.08f, 0.8f}, panel[4] = {0.18f, 0.18f, 0.18f, 0.7f};

    // tickets, above the minimap: allies left (blue), an empty box, axis right (red), each with its flag.
    // Larger than the original's 13 units, by the maintainer's choice
    vsolid(621, 5.5f, 66, 20.5f, panel), vsolid(691, 5.5f, 34, 20.5f, panel), vsolid(727, 5.5f, 67, 20.5f, panel);
    for (int k = 0; k < 2; ++k) {  // k 0: team 2 (allies) on the left
        int team = k == 0 ? 2 : 1;
        float bx = k == 0 ? 621 : 727;
        if (!in.flag_tex[team - 1].empty()) V(bx + 4, 9, 18, 13, in.flag_tex[team - 1], 0, 0, 1, 1);
        vtext(std::to_string(in.tickets[team - 1]), bx + 62, 15.75f - whole(20) * static_cast<float>(f.height) / sy / 2, 20, team == 2 ? ally : axis, true);
    }

    const size_t soldier = q.size();
    // health bar (64 x 64 texels at 47.5, 525; the bar is columns 0-21, rows 2-61, filled from the bottom)
    float by = H - 10 * s - lh;
    if (!in.health_empty.empty()) {
        const float top = 2 + (1 - static_cast<float>(std::clamp(in.hp, 0, 100)) / 100) * 59;
        V(47.5f, 525, 64, 64, in.health_empty, 0, 0, 1, 1);
        V(47.5f, 525 + top, 22, 64 - top, in.health_full, 0, top / 64, 22.0f / 64, 1);
        // the soldier's figure right of it, 64 x 64 at (89, 522.5) (maintainer captures: 58 x 116 px of figure at
        // 226, 944 at 1920 x 1080), standing in a vehicle
        if (!in.soldier_icon.empty()) V(89, 522.5f, 64, 64, in.soldier_icon, 0, 0, 1, 1);
        by = 525 * sy - 2 * s;
    } else {
        solid(10 * s, by, 104 * s, lh, shade);
        solid(12 * s, by + 2 * s, static_cast<float>(std::clamp(in.hp, 0, 100)) * s, lh - 4 * s, in.hp > 25 ? ally : axis);
        text(std::to_string(std::max(0, in.hp)), 120 * s, by + s, white);
    }
    // ammunition: the soldier panel (64 x 64 at 691, 527), the weapon's magazine at setAmomBarPosX from the panel and
    // its bottom setAmomBarPosY above the screen's, filled from the bottom; rounds at the top right, magazines in the tab
    if (!in.ammo_empty.empty() && in.rounds >= 0) {
        const float px = 691, py = 527, mx = px + in.ammo_x, my = 600 + in.ammo_y - 64;
        float rows = std::clamp(in.ammo_rows, 0.0f, 64.0f) * (in.mag > 0 ? std::clamp(static_cast<float>(in.rounds) / static_cast<float>(in.mag), 0.0f, 1.0f) : 1.0f);
        V(px, py, 64, 64, "menu/texture/ingame/ammobar_soldier_panel_64x64", 0, 0, 1, 1);
        V(mx, my, 32, 64, in.ammo_empty, 0, 0, 1, 1);
        if (!in.reloading) V(mx, my + 64 - rows, 32, rows, in.ammo_full, 0, (64 - rows) / 64, 1, 1);
        vtext(std::to_string(in.rounds), px + 38, 530, 15, in.rounds == 0 && in.spare == 0 && !in.reloading ? axis : white, true);
        vtext(std::to_string(in.spare), px + 56, 585 - whole(15) * static_cast<float>(f.height) / sy / 2 - 3, 15, white, true);
    } else if (!in.ammo_icon.empty()) {  // menu/InGame, Ammo/AmmoType 2-6; the maintainer's captures of the original agree
        V(691, 527, 64, 64, "menu/texture/ingame/ammobar_soldier_panel_64x64", 0, 0, 1, 1);
        V(694, 552, 64, 32, in.ammo_icon, 0, 0, 1, 1);
        if (in.ammo_bar) {
            const std::string bar = in.ammo_bar == 1 ? "menu/texture/ingame/reloadtimebar_" : "menu/texture/ingame/heatbar_";
            const float rows = in.ammo_bar == 3 ? 42 * std::clamp(in.power, 0.0f, 1.0f) : in.mag <= 0 ? 0 : 42 * std::clamp(static_cast<float>(in.rounds) / static_cast<float>(in.mag), 0.0f, 1.0f);
            V(736, 527, 32, 64, bar + "empty_32x64", 0, 0, 1, 1);
            if (rows > 0) V(736, 527 + 42 - rows, 32, rows, bar + "full_32x64", 0, (42 - rows) / 64, 1, 42 / 64.0f);
        }
        if (in.ammo_number && in.rounds >= 0) vtext(std::to_string(in.rounds), 729, 530, 15, in.rounds == 0 && in.spare == 0 && !in.reloading ? axis : white, true);
        if (in.ammo_mags && in.rounds >= 0) vtext(std::to_string(in.spare), 747, 585 - whole(15) * static_cast<float>(f.height) / sy / 2 - 3, 15, white, true);
    } else if (!in.weapon.empty() && in.vehicle_icon.empty()) {
        std::string wl = in.weapon;
        if (in.rounds >= 0) wl += "  " + std::to_string(in.rounds) + " / " + std::to_string(in.spare) + (in.reloading ? "  RELOADING" : "");
        text(wl, 10 * s, by - lh, in.rounds == 0 && in.spare == 0 && !in.reloading ? axis : white);
    }
    if (!in.vehicle_icon.empty()) {
        // vehicle: its green health bar (32 x 64 at 174, 525.5), its picture (128 x 128 at 199, 450) with the seat's
        // dot at setVehicleIconPos, and per weapon (primary at 550, secondary at 670; one icon: the right slot) a
        // small reload / heat bar, the ammunition bar filled by rounds / magSize and a panel with the weapon's icon
        // and its rounds at the top left
        const float rows = 64 * in.vehicle_frac;
        V(174, 525.5f, 32, 64, "menu/texture/ingame/vehicle_healthbar_empty_32x64", 0, 0, 1, 1);
        V(174, 525.5f + 64 - rows, 32, rows, "menu/texture/ingame/vehicle_healthbar_full_32x64", 0, (64 - rows) / 64, 1, 1);
        V(199, 450, 128, 128, in.vehicle_icon, 0, 0, 1, 1);
        const float dot[4] = {0.2f, 0.45f, 1, 1};
        if (in.seat_x >= 0) V(199 + in.seat_x - 3, 450 + in.seat_y - 3, 6, 6, "menu/texture/minimap/map_dot", 0, 0, 1, 1, dot);
        size_t n = in.vehicle_weapons.size();
        for (size_t i = 0; i < n; ++i) {
            const HudInfo::VehicleWeapon& vw = in.vehicle_weapons[i];
            float x = (n == 1 || i == 1) ? 670 : 550;
            // reload bar: green and segmented in the capture (the vehicle health bar's art, shrunk); heat: the empty heat bar
            if (vw.bar == 1) V(x, 547, 24.4f, 41, "menu/texture/ingame/vehicle_healthbar_full_32x64", 0, 0, 1, 1);
            else if (vw.bar == 2) {
                V(x, 545, 32, 64, "menu/texture/ingame/heatbar_empty_32x64", 0, 0, 1, 1);
                const float hot = 42 * vw.heat;
                if (hot > 0) V(x, 545 + 42 - hot, 32, hot, "menu/texture/ingame/heatbar_full_32x64", 0, (42 - hot) / 64, 1, 42 / 64.0f);
            }
            const float fill = 64 * std::clamp(vw.frac, 0.0f, 1.0f);
            V(x + 19, 525.5f, 32, 64, "menu/texture/ingame/ammobar_empty_32x64", 0, 0, 1, 1);
            V(x + 19, 525.5f + 64 - fill, 32, fill, "menu/texture/ingame/ammobar_full_32x64", 0, (64 - fill) / 64, 1, 1);
            V(x + 40, 525.5f, 64, 64, "menu/texture/ingame/ammobar_vehicle_panel_64x64", 0, 0, 1, 1);
            V(x + 40, 525.5f, 64, 64, vw.icon, 0, 0, 1, 1);
            if (vw.rounds >= 0) vtext(std::to_string(vw.rounds), x + 44, 528.5f, 15, vw.rounds == 0 ? axis : white);
        }
    } else if (in.vehicle_hp >= 0) {
        std::string v = in.vehicle + "  " + std::to_string(in.vehicle_hp);
        text(v, W - 10 * s - text_width(f, v, s), in.ammo_empty.empty() ? by : 527 * sy - lh, white);
    }

    // what the medic pack or the wrench heals, left of the ammunition; at a supply depot, what it gives (menu/InGame)
    if (in.recover) {
        const std::string bar = in.recover == 1 ? "menu/texture/ingame/medicbar_" : "menu/texture/ingame/vehicle_healthbar_";
        const float rows = 64 * std::clamp(in.recovered, 0.0f, 1.0f);
        V(668, 527, 32, 64, bar + "empty_32x64", 0, 0, 1, 1);
        V(668, 527 + 64 - rows, 32, rows, bar + "full_32x64", 0, (64 - rows) / 64, 1, 1);
    }
    if (in.depot_heals) V(720, 302, 64, 64, "menu/texture/icon_heal", 0, 0, 1, 1);
    if (in.depot_repairs) V(720, 372, 64, 64, "menu/texture/icon_repair", 0, 0, 1, 1);
    if (in.depot_ammo) V(720, 442, 64, 64, "menu/texture/icon_reload", 0, 0, 1, 1);

    // the weapon bar (menu/InGame, Weapon/SelectingWeapon): six 64-unit cells from (210, 525), the chosen one's ground lit
    if (!in.weapon_icons.empty()) {
        const float lit[4] = {0.7109375f, 0.8242188f, 0.46875f, 0.4f};  // Weapon/Color
        V(210, 525, 512, 64, "menu/texture/ingame_weaponbar_512x64", 0, 0, 1, 1);
        for (size_t i = 0; i < in.weapon_icons.size() && i < 6; ++i) {
            const float x = 210 + 64 * static_cast<float>(i);
            if (static_cast<int>(i) + 1 == in.weapon_chosen) vsolid(x + 1, 528, 61, 58, lit);
            V(x, 525, 64, 64, in.weapon_icons[i], 0, 0, 1, 1);
        }
    }

    if (in.spawn_open) q.resize(soldier);  // the original hides the soldier's and vehicle's displays behind its spawn screen

    // minimap, top right (173 x 171 at 621, 32), north up, 2 x 200 m around the player (shortcut: span estimated from
    // the grid lines in a capture; zoom levels not read), the level's 8 x 8 grid, markers; or the large map in its place
    if (in.world > 0) {
        const float mx = in.big_map ? kBigX : 621, my = in.big_map ? kBigY : 32, mw = in.big_map ? kBigSize : 173, mh = in.big_map ? kBigSize : 171;
        const MapView m = in.big_map ? big_view(in) : MapView{in.map_x, in.map_z, 200, 200};
        // its edge only: the map lets the world through
        vsolid(mx - 1.5f, my - 1.5f, mw + 3, 1.5f, frame), vsolid(mx - 1.5f, my + mh, mw + 3, 1.5f, frame);
        vsolid(mx - 1.5f, my, 1.5f, mh, frame), vsolid(mx + mw, my, 1.5f, mh, frame);
        const float turn = in.big_map ? 0 : in.map_turn, ct = std::cos(turn), st = std::sin(turn), see[4] = {1, 1, 1, in.map_alpha * (in.big_map ? 0.8f : 1)};  // MenuMapNode::onPaint
        // the level's own picture covers what the large map shows: the combat area where there is one
        const MapView all = in.map_drawn ? big_view(in) : MapView{in.world / 2, in.world / 2, in.world / 2, in.world / 2};
        const float x0 = all.x - all.rx, z0 = all.z - all.rz, w = 2 * all.rx, d = 2 * all.rz;
        V(mx, my, mw, mh, "@minimap", (m.x - m.rx - x0) / w, (m.z + m.rz - z0) / d, (m.x + m.rx - x0) / w, (m.z - m.rz - z0) / d, see), q.back().turn = turn;
        const float grid[4] = {1, 1, 1, 0.35f}, cell = in.world / 8;
        for (int k = 1; k < 8 && !in.map_drawn && turn == 0; ++k) {
            float gx = (static_cast<float>(k) * cell - m.x + m.rx) / (2 * m.rx), gz = (m.z + m.rz - static_cast<float>(k) * cell) / (2 * m.rz);
            if (gx > 0 && gx < 1) vsolid(mx + gx * mw, my, 0.5f, mh, grid);
            if (gz > 0 && gz < 1) vsolid(mx, my + gz * mh, mw, 0.6f, grid);
        }
        auto marker = [&](const MapIcon& ic) {
            const float ex = (ic.x - m.x) / m.rx, ez = (m.z - ic.z) / m.rz;  // east and south of its middle, -1 to 1
            float ix = mx + (ex * ct + ez * st + 1) / 2 * mw, iy = my + (ez * ct - ex * st + 1) / 2 * mh, sz = ic.size * 0.5f;
            if (ix < mx || iy < my || ix > mx + mw || iy > my + mh) return;
            // square on screen, sized by the width scale (captures: the 32-unit ring 77 px round, soldier arrows 19 px), so
            // turning does not squash them
            float px = sz * sx;
            q.push_back({ix * sx - px / 2, iy * sy - px / 2, px, px, 0, 0, 1, 1, {ic.rgba[0], ic.rgba[1], ic.rgba[2], ic.rgba[3]}, ic.tex, ic.yaw - turn});
        };
        for (const MapIcon& ic : in.icons) marker(ic);
        // where the side can come back: white rings 16 units across, the chosen one with a dot (unverified: which pictures)
        for (const HudInfo::SpawnMark& s : in.spawns) {
            marker({s.x, s.z, 0, "menu/texture/minimap/map_circle", 32});
            if (s.chosen) marker({s.x, s.z, 0, "menu/texture/minimap/map_dot", 32});
        }
        // The player's grid cell, bottom left ("D4": columns A-H along x, rows 1-8 from the north), as the captures.
        int col = std::clamp(static_cast<int>((in.map_x - x0) / w * 8), 0, 7), row = 7 - std::clamp(static_cast<int>((in.map_z - z0) / d * 8), 0, 7);
        if (!in.big_map) vtext(std::string(1, static_cast<char>('A' + col)) + std::to_string(row + 1), 627, 189, 10, white);
    }
    // Under the minimap: one 12 x 4.4 bar per control point in its owner's colour, every 22.5 units from x 634
    // (measured on the captures: blue 107 142 206, red 173 44 41); neutral grey.
    if (!in.flag_teams.empty() && !in.big_map) {
        const float strip[4] = {0.1f, 0.075f, 0.06f, 0.85f}, blue[4] = {107 / 255.0f, 142 / 255.0f, 206 / 255.0f, 1},
                    red[4] = {173 / 255.0f, 44 / 255.0f, 41 / 255.0f, 1}, none[4] = {0.5f, 0.5f, 0.5f, 1};
        vsolid(621, 207.5f, 173, 10.5f, strip);
        for (size_t k = 0; k < in.flag_teams.size() && k < 7; ++k)
            vsolid(634 + 22.5f * static_cast<float>(k), 211, 12, 4.4f, in.flag_teams[k] == 2 ? blue : in.flag_teams[k] == 1 ? red : none);
    }

    // kill / capture feed, top left under the radio bar, newest at the bottom. Measured on the maintainer's captures
    // (1920 x 1080): a line every 13.3 units from y 105, text at x 40, ~9 units high, in the killer's team colour (axis
    // 255 89 89, allies 102 153 255); the killer's flag (16 x 10.5) at x 10; a white bar (1.25 wide) at x 5 along all
    // the lines. Ours is half as large again, by the maintainer's choice, and a line as high as its letters need. Captures, wrecks and our own notes are white, without a flag.
    if (!in.feed.empty() && !in.spawn_open) {
        const float red[4] = {1, 89 / 255.0f, 89 / 255.0f, 1}, blue[4] = {102 / 255.0f, 153 / 255.0f, 1, 1};
        const float line = whole(14) * static_cast<float>(f.height) / sy + 4;
        vsolid(5, 103.3f, 1.25f, line * static_cast<float>(in.feed.size()) - 1.7f, white);
        float fy = 105;
        for (const HudInfo::FeedLine& m : in.feed) {
            if (!m.flag.empty()) V(10, fy + (line - 4 - 15.75f) / 2, 24, 15.75f, m.flag, 0, 0, 1, 1);
            vtext(m.text, 40, fy, 14, m.team == 1 ? red : m.team == 2 ? blue : white);
            fy += line;
        }
    }

    // radio bar, top left: 64 x 32-texel buttons (frame and icon) with the key written on them, labels below; key
    // slots measured on the captures. Closed: the categories. Open: its category above its slot, its messages below,
    // labels on two alternating lines (shortcut: all drawn lit; the original greys some, rule unread).
    if ((in.radio_bar || in.radio_open >= 0) && in.spawn_in < 0 && !in.spawn_open) {  // the respawn panel takes its place
        static const float slot[8] = {31, 96, 160, 225, 331, 396, 461, 526};
        const float bh = 27, key_h = 8, line = std::max(11.0f, whole(14) * static_cast<float>(f.height) / sy + 1);
        // the captures' labels are 6.5 units high; by the maintainer's choice ours are as large as the place between two lets the longest
        float sc = whole(14);
        for (const HudInfo::RadioButton& b : in.radio_row)
            while (sc > 1 && text_width(f, b.label, sc) > (in.radio_open < 0 ? 63 : 126) * sx) --sc;
        auto button = [&](int k, float y, const HudInfo::RadioButton& b, float label_y, bool key) {
            if (b.icon.empty()) return;
            V(slot[k], y, 64, bh, b.icon, 0, 0, 1, 1);
            if (key) vtext("F" + std::to_string(k + 1), slot[k] + 5, y + 4.5f, key_h, white);
            if (!b.label.empty()) hud_text(f, b.label, (slot[k] + 31) * sx - text_width(f, b.label, sc) / 2, label_y * sy, sc, white, q);
        };
        if (in.radio_open < 0) {
            for (size_t k = 0; k < in.radio_row.size() && k < 8; ++k) button(static_cast<int>(k), 4.4f, in.radio_row[k], 30, true);
        } else {
            int c = std::clamp(in.radio_open, 0, 7);
            button(c, 3.3f, {"menu/texture/radio/icon_f" + std::to_string(c + 1), ""}, 0, false);
            for (size_t k = 0; k < in.radio_row.size() && k < 8; ++k)
                button(static_cast<int>(k), 29, in.radio_row[k], k % 2 ? 56 + line : 56, true);
        }
    }

    // teammates' names over their heads: "[Name]", centred. The captures have them in the font at its own size in a dark
    // blue (34, 56, 214), all of them; by the maintainer's choice ours are larger within 25 m, in the feed's colours, and
    // one that would lie over a nearer one's is left out
    std::vector<HudQuad> placed;
    for (const HudInfo::Tag& t : in.tags) {
        const float blue[4] = {102 / 255.0f, 153 / 255.0f, 1, 1}, red[4] = {1, 89 / 255.0f, 89 / 255.0f, 1};
        const std::string m = "[" + t.name + "]";
        const float sc = whole(t.far < 25 ? 14 : 9), tw = text_width(f, m, sc), th = sc * static_cast<float>(f.height);
        const float x = W / 2 + t.x * H / 2 - tw / 2, y = H / 2 - t.y * H / 2;
        if (std::any_of(placed.begin(), placed.end(), [&](const HudQuad& o) { return x < o.x + o.w && o.x < x + tw && y < o.y + o.h && o.y < y + th; })) continue;
        placed.push_back({x, y, tw, th, -1, 0, 0, 0, {}});
        hud_text(f, m, x, y, sc, in.team == 1 ? red : blue, q);
    }

    // a tank's turret dial, bottom centre (maintainer capture, 1920 x 1080: the disc 50 units across centred at
    // 425, 565): icon_tank_turn_back, the hull (body) fixed, the gun (pipe) turned about the turret by the gun's angle
    // to the hull (unverified: the capture has the gun ahead)
    if (in.turret_yaw > -50 && !in.spawn_open) {
        const std::string dir = "menu/texture/ingame/icon_tank_turn_";
        const float cx = 425.4f, cy = 565, a = in.turret_yaw;
        V(cx - 26, cy - 26, 64, 64, dir + "back_64x64", 0, 0, 1, 1);
        V(cx - 16, cy - 16, 32, 32, dir + "body_32x32", 0, 0, 1, 1);
        float px = cx + 6.5f * std::sin(a), py = cy - 2.5f - 6.5f * std::cos(a);  // the turret 2.5 above the centre
        q.push_back({(px - 8) * sx, (py - 16) * sy, 16 * sx, 32 * sy, 0, 0, 1, 1, {1, 1, 1, 1}, dir + "pipe_16x32", a});
    }

    // dead: the respawn panel, top centre, as on a maintainer capture (1920 x 1080): two boxes 256 units wide from
    // x 305, black edge and opaque grey (69) fill; "TIME TO SPAWN:" with the seconds right-aligned in the first, the
    // spawn choice in the second; pale text (213, 220, 196), letters ~8 units high, the count ~12. Ours are 14 and
    // 20, by the maintainer's choice.
    if (in.spawn_in >= 0 && !in.winner) {
        const float edge[4] = {0, 0, 0, 1}, fill[4] = {0.27f, 0.27f, 0.27f, 1}, pale[4] = {213 / 255.0f, 220 / 255.0f, 196 / 255.0f, 1};
        // a text too long for its box goes on in a second line, and the box with it
        const float sc = whole(14), high = sc * static_cast<float>(f.height) / sy;
        size_t cut = in.spawn_text.size();
        while (cut != std::string::npos && cut > 0 && text_width(f, in.spawn_text.substr(0, cut), sc) > 246 * sx) cut = in.spawn_text.rfind(' ', cut - 1);
        if (cut == std::string::npos) cut = in.spawn_text.size();
        const bool two = cut < in.spawn_text.size();
        const float lower_h = std::max(31.1f, (two ? 2 * high + 2 : high) + 7);
        for (float y : {6.7f, 32.2f}) {
            float h = y < 10 ? 21.1f : lower_h;
            vsolid(305, y, 256, h, edge), vsolid(305.5f, y + 0.6f, 255, h - 1.2f, fill);
        }
        vtext(in.spawn_timer, 310, 17.25f - high / 2, 14, pale);
        vtext(std::to_string(in.spawn_in), 554, 17.25f - whole(20) * static_cast<float>(f.height) / sy / 2, 20, pale, true);
        vtext(in.spawn_text.substr(0, cut), 310, 35.7f, 14, pale);
        if (two) vtext(in.spawn_text.substr(cut + 1), 310, 35.7f + high + 2, 14, pale);
    }

    if (in.winner) {
        std::string m = in.winner < 0 ? "DRAW" : in.winner == in.team ? "VICTORY" : "DEFEAT";
        hud_text(f, m, W / 2 - text_width(f, m, 2 * s) / 2, H * 0.9f, 2 * s, white, q);  // below the scoreboard, up at the round's end
    }
    return q;
}

}  // namespace obf
