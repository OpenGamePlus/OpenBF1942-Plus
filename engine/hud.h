// HUD: bitmap fonts (.font) and the on-screen layout as textured / solid quads. No GL: render.cpp draws them.
// Spec: docs/formats/hud.md
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace obf {

struct Glyph {
    int x0 = 0, y = 0, x1 = -1;  // texels, x1 inclusive; x1 < x0: none
};
struct Font {
    std::string texture;  // VFS path
    int tex_w = 128, tex_h = 128, height = 0, between = 1, space = 1;
    std::array<Glyph, 256> glyphs{};  // by Latin-1 code
};
Font font_parse(const std::string& text);  // throws std::runtime_error without a header or glyphs
// lexiconAll.dat (Mods/<mod>/, loose): uint32 records, uint32 strings per record, then UTF-16LE zero-terminated
// strings, a key and one text per language (the first record names them: English, French, Italian, Spanish,
// German, Japanese, Korean, Chinese). Returns key -> text in language `lang` (0 English), as Latin-1 ('?' beyond).
std::map<std::string, std::string> lexicon_parse(const std::vector<uint8_t>& data, int lang = 0);

struct HudQuad {
    float x, y, w, h;          // pixels, top-left origin
    float u0, v0, u1, v1;      // texture coordinates; u0 < 0 without a texture: solid colour
    float rgba[4];
    std::string tex{};         // VFS path without extension; empty: the font; "@minimap": the level's map
    float angle = 0;           // radians, clockwise about the centre
    float turn = 0;            // radians: the picture turned inside the quad, counterclockwise
};

struct MapIcon {  // a minimap marker
    float x = 0, z = 0, yaw = 0;  // world position, heading (radians, 0 = +z, clockwise)
    std::string tex;              // VFS path without extension
    float size = 16;              // setMinimapIconSize (texels at 640 x 480)
    float rgba[4] = {1, 1, 1, 1};
};

// The row of the kit's weapons along the bottom while one is chosen (the Mac client's menu::Weapon). Items count from 1.
struct WeaponBar {
    float until = -1, stay = 0;  // game time it goes at; seconds it stays after the last choice
    int chosen = 0;              // the item lit
    bool by_key = false;         // opened by a number key: the trigger fires, it does not confirm
    bool open(float t) const { return t < until; }
    void turn(int by, int items, int held, float t);  // the wheel: the next (+1) or previous (-1) of `items`, round and round
    void took(int item, float t);                     // that item came to hand
};

// What the game shows; built by Game::hud_info.
struct HudInfo {
    bool on = false;  // a player exists
    int team = 0, hp = 0, winner = 0;
    int tickets[2] = {}, flags[2] = {};
    std::vector<int> flag_teams;  // each control point's owner, in level order (the strip under the minimap)
    std::string weapon, vehicle;
    int vehicle_hp = -1;            // -1: on foot
    float turret_yaw = -100;  // a tank's gun, radians clockwise from the hull's front (the dial); -100 none
    struct Tag {
        float x, y;  // projected: y as NDC, x as NDC x the aspect ratio (so the layout places it for any width)
        std::string name;
        float far = 0;  // m
    };
    std::vector<Tag> tags;  // teammates' names over their heads, the nearest first
    int spawn_in = -1;              // dead: whole seconds to the respawn wave; -1 alive
    std::string spawn_timer = "TIME TO SPAWN:", spawn_text = "SPAWN POINT SELECTED";  // the respawn panel's two boxes
    bool spawn_open = false;        // the spawn screen: large map with the side's spawn points; the soldier's displays give way
    bool big_map = false;           // the large map (the map key, or the spawn screen)
    struct SpawnMark {
        int group;
        float x, z;                 // world position
        bool chosen;
    };
    std::vector<SpawnMark> spawns;  // with spawn_open: where the player's side can come back
    std::vector<std::string> weapon_icons;  // the weapon bar: a picture per item of the kit; empty: closed
    int weapon_chosen = 0;                  // the item lit, from 1
    float hit = 0;                  // a shot of the player's hit someone: 1, down to 0 a second later (the mark on the crosshair)
    float spread = 0;               // weapon deviation as a fraction of the half screen height (opens the crosshair)
    int rounds = -1, spare = 0;     // rounds -1: unlimited (not shown)
    bool reloading = false;
    struct FeedLine {
        std::string text;
        std::string flag;  // the killer's national flag texture (kill messages); empty: none
        int team = 0;      // the killer's team: its colour; 0 white
    };
    std::vector<FeedLine> feed;  // newest last
    // radio bar: closed, the category row (F8 shows / hides it); open, its category on top and a row of messages
    struct RadioButton {
        std::string icon, label;  // menu/texture/radio/icon_<x>; empty icon: nothing on that key
    };
    bool radio_bar = false;
    int radio_open = -1;                  // the open category (0-6), -1 closed
    std::vector<RadioButton> radio_row;   // 8 keys: the categories (closed) or the messages and F8 cancel (open)
    // original HUD textures (VFS paths without extension; empty: drawn as plain bars and text)
    std::string scope;  // zoomed through a scope: its overlay (setScopeIcon), drawn over the whole screen
    std::string soldier_icon;  // the soldier template's setSoldierStandingIcon / CrouchIcon / ProneIcon by posture
    std::string health_empty, health_full;  // menu/texture/ingame/healthbar_*_<kit>_64x64 (the vehicle's on board)
    std::string ammo_empty, ammo_full;      // the weapon's setAmmoBar / setAmmoBarFill
    // setHudAmmoType ATIcon*: setAmmoIcon in place of the magazine, a bar beside the panel (1 ReloadBar and 2 HeatBar: the
    // rounds left, 3 StrengthBar: a throw's strength), its rounds' and (setHasMag) magazines' numbers
    std::string ammo_icon;
    float power = 0;     // the throw's strength, 0 to 1, for ammo_bar 3
    int ammo_bar = 0;
    bool ammo_number = true, ammo_mags = true;
    float ammo_rows = 0;                    // setAmmoBarSize: texels of the fill, from the bottom
    float ammo_x = 5, ammo_y = -11;         // setAmomBarPosX / PosY (sic): from the panel's left, the screen's bottom
    std::string flag_tex[2];
    // in a vehicle: its picture (128 x 128) and the seat's spot on it, its hit points, the seat's weapons
    std::string vehicle_icon;
    float seat_x = -1, seat_y = -1, vehicle_frac = 1;
    struct VehicleWeapon {
        std::string icon;  // setPrimaryAmmoIcon / setSecondaryAmmoIcon
        int bar = 0;       // setPrimaryAmmoBar: 1 ABAmmoBarReloadBar, 2 ABAmmoBarHeatBar, 0 none
        int rounds = -1;   // -1: unlimited or not fired by us (no count, full bar)
        float frac = 1;    // rounds / magSize: the ammunition bar's fill
        float heat = 0;    // 0 to 1, for bar 2
    };
    std::vector<VehicleWeapon> vehicle_weapons;                // teams 1, 2: their soldiers' setMinimapIcon (national flag)
    int mag = 0;                            // magSize: a full fill
    int recover = 0;                        // the medic pack (1) or the wrench (2) at work: Recover/ShowRecover
    float recovered = 0;                    // the hit points of who or what it heals, 0..1
    bool depot_heals = false, depot_repairs = false, depot_ammo = false;  // in a supply depot's reach: its pictures
    float crosshair[3] = {254 / 255.0f, 254 / 255.0f, 0};
    bool outside = false;  // a vehicle seen from outside: no crosshair (Mac client BfMenu::updateHud)
    float map_turn = 0, map_alpha = 1;  // the small map: turned so that this heading (radians) is up; both maps' picture's alpha
    float world = 0, map_x = 0, map_z = 0;  // minimap: world size (0: none), the point it centres on
    bool map_drawn = false;                 // the level's own picture: its grid and the hatching are in it
    float map_area[4] = {};                 // what the large map covers: x, z, width, height; width 0: the whole world
    std::vector<MapIcon> icons;
};

float text_width(const Font& f, const std::string& s, float scale);
void hud_text(const Font& f, const std::string& s, float x, float y, float scale, const float rgba[4], std::vector<HudQuad>& out);
std::vector<HudQuad> hud_layout(const Font& f, const HudInfo& info, int w, int h);
// The spawn point a click on the large map chooses, at x, y in the 800 x 600 layout: the nearest within 0.15 of the map
// (the Mac client's MenuMapNode::onButtonPress); nullptr: none, or off the map.
const HudInfo::SpawnMark* spawn_at(const HudInfo& info, float x, float y);

}  // namespace obf
