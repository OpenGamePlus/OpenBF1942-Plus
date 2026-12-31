#include "spawnscreen.h"

#include <algorithm>
#include <cstdio>
#include <set>

namespace obf {

SpawnScreen::SpawnScreen(const Vfs& vfs, std::map<std::string, DifFont> fonts, const std::map<std::string, std::string>& words)
    : vfs_(vfs), meme_([&vfs](const std::string& name) { return vfs.read("menu/" + name); }) {
    in_.fonts = std::move(fonts), in_.words = &words;
    try {
        // of the whole in-game HUD, the panels: the transforms around what is shown while Kit/ShowKit (a side) and
        // Scoreboard/SpawnScoreBoard are not 0
        std::vector<MemeObject*> todo = {meme_.file("InGame")};
        std::set<const MemeObject*> seen;
        const MemeObject *kits = meme_.named("Kit/ShowKit"), *scores = meme_.named("Scoreboard/SpawnScoreBoard");
        while (!todo.empty()) {
            MemeObject* o = todo.back();
            todo.pop_back();
            if (!o || !seen.insert(o).second) continue;
            const MemeObject* in = o->cls == "TransformNode" ? o->obj("transformed_node") : nullptr;
            const MemeObject* shown = in && in->cls == "CullNode" ? in->obj("data") : nullptr;
            if (shown && shown == kits) root_ = o;
            if (shown && shown == scores) board_ = o;
            for (auto& [field, v] : o->fields) {
                todo.push_back(v.obj);
                todo.insert(todo.end(), v.list.begin(), v.list.end());
            }
        }
        for (MemeObject* o : {root_, board_})
            if (o) o->fields["next_node"].obj = nullptr;  // the rest of the HUD
    } catch (const std::exception& e) {
        std::printf("spawn screen: %s\n", e.what());
    }
    set("Scoreboard/GameStatusSinglePlayer", 1);  // shortcut: always, which hides the votes, buddies and admin buttons; we have none
    set("Scoreboard/SpawnScoreBoard", 1), set("Scoreboard/FromSpawnScoreboard", 1);
    for (const char* list : {"Scoreboard/AlliedScoreboardList", "Scoreboard/AxisScoreboardList"})
        in_.lists[list].columns = {25, 150, 175, 210, 245, 280}, in_.lists[list].bar = false;  // Scoreboard::registerMenuData
}

void SpawnScreen::set(const std::string& name, double v) {
    if (MemeObject* o = meme_.named(name)) o->fields["value"].num = v;
}

void SpawnScreen::set(const std::string& name, const std::string& v) {
    if (MemeObject* o = meme_.named(name); o && !v.empty()) o->fields["value"].str = v;
}

std::vector<HudQuad> SpawnScreen::frame(Game& game, float x, float y, bool click, float now, int w, int h) {
    const HudInfo hud = game.hud_info();
    if (click)
        if (const HudInfo::SpawnMark* s = spawn_at(hud, x, y)) game.spawn.group = s->group, game.spawn.chosen = true, game.spawn.lost = false;
    if (!root_) return {};
    set("Kit/ShowKit", hud.team), set("Kit/IsAlive", !game.dead()), set("Kit/SelectedKit", game.spawn.kit);
    set("ChangeTeam/ShowChangeTeam", game.online());  // alone the side is chosen beforehand
    const auto counts = game.kit_counts();
    const char* const classes[5] = {"Scout", "Assault", "AT", "Medic", "Engineer"};
    for (int k = 0; k < 5; ++k) {
        const std::string n = std::to_string(k + 1);
        set("Kit/Icons/KitIcon" + n, game.kit_word(k, "setkiticon"));
        set("Kit/Strings/KitName" + n, game.kit_word(k, "setkitname"));
        set("Kit/Strings/ActiveKitName" + n, game.kit_word(k, "setkitactivename"));
        set(std::string("Kit/NrOf") + classes[k], counts[static_cast<size_t>(k)]);
    }
    for (int t = 0; t < 2; ++t)  // menu/texture/flag_us: its large picture is icon_flag_us, where there is one
        if (const std::string& flag = hud.flag_tex[t]; flag.rfind("menu/texture/", 0) == 0) {
            const std::string name = flag.substr(13), large = "icon_" + name;
            set(t ? "ChangeTeam/AlliedTeamFlag" : "ChangeTeam/AxisTeamFlag", (vfs_.has("menu/texture/" + large + ".dds") ? large : name) + ".tga");
        }
    in_.mouse_x = x, in_.mouse_y = y, in_.click = click, in_.now = now;
    MenuFrame f = menu_layout(root_, in_, w, h);
    for (const std::string& c : f.calls)
        if (c == "Kit/OnKitSelect") {
            const int kit = static_cast<int>(meme_.named("Kit/SelectedKit")->num("value"));
            if (kit >= 0 && kit < 5) game.spawn.kit = kit;
        } else if (c == "Kit/DoneSpawnInterface" || c == "Kit/CloseSpawnInterface") game.spawn.open = false;
        else if (c == "ChangeTeam/ChangeTeam") {
            const int side = static_cast<int>(meme_.named("ChangeTeam/NewTeam")->num("value"));
            if (side != hud.team) game.side_wish = side, game.spawn.chosen = game.spawn.lost = false, game.spawn.group = 0;
        } else if (c == "Suicide/Suicide") game.give_up();
        else if (c == "Kit/ScoreboardSpawnInterface") board = board_ != nullptr;
    return std::move(f.quads);
}

// Columns, colours and pictures: the Mac client's paintScoreboard. Its columns for the player's id and medals stay empty.
std::vector<HudQuad> SpawnScreen::scores(const Game& game, const Place& at, float x, float y, bool click, float now, int w, int h) {
    if (!board_) return {};
    const bool over = game.rules().winner != 0;
    const std::vector<ScoreRow> rows = game.scores();
    const HudInfo hud = game.hud_info();
    for (int t = 1; t <= 2; ++t) {
        const std::string side = t == 1 ? "Axis" : "Allied", key = "Scoreboard/" + side;
        MenuInput::List& list = in_.lists[key + "ScoreboardList"];
        list.rows.clear(), list.looks.clear();
        Tally sum;
        int ping = 0;
        for (size_t i = 0; i < rows.size(); ++i) {
            const ScoreRow& r = rows[i];
            if (r.team != t) continue;
            const Tally& c = r.tally;
            sum.kills += c.kills, sum.deaths += c.deaths, ping += r.ping;
            std::string line;
            for (const std::string& cell : {std::string(), r.name, std::string(), std::to_string(c.score), std::to_string(c.kills), std::to_string(c.deaths), std::to_string(r.ping)}) line += cell + "\t";
            list.rows.push_back(line);
            static const char* const classes[5] = {"scout", "assault", "at", "medic", "engineer"};
            static const float colours[2][3][3] = {{{0.859f, 0.333f, 0.333f}, {0.602f, 0.184f, 0.184f}, {1, 0.7f, 0.7f}}, {{0.333f, 0.691f, 0.859f}, {0.164f, 0.394f, 0.508f}, {0.4f, 1, 1}}};
            MenuInput::List::Look look;
            if (over && i < 10) look.icon = "ToolTip/" + std::to_string(i + 1) + "_16x16.tga";  // the round's best
            else if (r.dead) look.icon = std::string("Debriefing/classes/") + (r.person ? "" : "bot_") + "dead_16x16.tga";
            else look.icon = std::string("Debriefing/classes/class_") + (r.person ? "" : "bot_") + classes[std::clamp(r.kit, 0, 4)] + "_16x16.tga";
            std::copy_n(colours[t - 1][r.me ? 2 : r.dead ? 1 : 0], 3, look.text), look.back = r.me ? 0.5f : 0;
            list.looks.push_back(look);
        }
        const int n = static_cast<int>(list.rows.size());
        set(key + "PlayerTotal", n), set(key + "ScoreTotal", game.rules().score[static_cast<size_t>(t)]);
        set(key + "KillsTotal", sum.kills), set(key + "DeathsTotal", sum.deaths), set(key + "PingTotal", n ? ping / n : 0);
        set(key + "RoundWon", 0);  // shortcut: rounds won are not counted; a level's rounds each start a new Game
        set("Scoreboard/ShowScrollBar" + side, list.visible > 0 && n > list.visible);
        if (const std::string& flag = hud.flag_tex[t - 1]; flag.rfind("menu/texture/flag_", 0) == 0) set(side + "TicketFlag", "flag_ticket_" + flag.substr(18) + ".tga");
    }
    set("Scoreboard/GameStatusEndGame", !board);  // its buttons: only DONE, on the spawn screen
    for (const auto& [name, v] : {std::pair<const char*, const std::string&>{"MapName", at.level}, {"ServerName", at.server}, {"ServerIp", at.address}})
        set(std::string("Scoreboard/") + name, v.empty() ? " " : v);
    in_.mouse_x = x, in_.mouse_y = y, in_.click = click, in_.now = now;
    MenuFrame f = menu_layout(board_, in_, w, h);
    for (const std::string& c : f.calls)
        if (c == "Kit/DoneSpawnScoreboard") board = false;
        else if (c.rfind("Scoreboard/Scroll", 0) == 0) in_.lists[c.find("Axis") != c.npos ? "Scoreboard/AxisScoreboardList" : "Scoreboard/AlliedScoreboardList"].first += c.find("Up") != c.npos ? -1 : 1;
    return std::move(f.quads);
}

}  // namespace obf
