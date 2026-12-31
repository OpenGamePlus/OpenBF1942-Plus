#include "hostgame.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "controls.h"

namespace obf {
namespace {

std::string low(std::string s) {
    for (char& c : s) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return s;
}

struct Setting {
    const char *command, *variable, *option;  // option: obf_server's, "" none
};
// The original's lines (Mac client CreateGameMenu::loadServerSettings, Setup::saveServerSettings)
const std::vector<Setting> kNumbers = {{"game.serverDedicated", "Host/Create/Dedicated", ""},
                                       {"game.serverMaxPlayers", "Host/Create/MaxPlayers", "--max-players"},
                                       {"game.serverGameTime", "Host/Create/GameTime", "--time-limit"},
                                       {"game.serverScoreLimit", "Host/Create/ScoreLimit", "--score-limit"},
                                       {"game.serverNumberOfRounds", "Host/Create/NrOfRounds", "--rounds"},
                                       {"game.serverSpawnTime", "Host/Create/SpawnTime", "--spawn-time"},
                                       {"game.serverGameStartDelay", "Host/Create/GameStartDelay", ""},
                                       {"game.serverTicketRatio", "Host/Create/Tickets", "--ticket-ratio"},
                                       {"game.objectiveAttackerTicketsMod", "Host/Create/AttackerTicketsModifier", ""},
                                       {"game.serverSoldierFriendlyFire", "Host/Create/FriendlyFire", "--friendly-fire"},
                                       {"game.serverCoopAiSkill", "Host/Create/Coop/CoopAiSkill", "--ai-skill"},
                                       {"game.serverCoopCpu", "Host/Create/Coop/CoopCpu", "--ai-cpu"},
                                       {"game.serverAxisTeamRatio", "Host/Create/AxisTeamRatio", "--axis-ratio"},
                                       {"game.serverAlliedTeamRatio", "Host/Create/AlliedTeamRatio", "--allied-ratio"}};
// Where ServerSettings.con says nothing: the retail one's, and serverCoopAiSkill 75, serverCoopCpu 20
const std::map<std::string, int> kDefault = {{"--max-players", 32}, {"--rounds", 3}, {"--spawn-time", 20}, {"--ticket-ratio", 100}, {"--friendly-fire", 100}, {"--ai-skill", 75}, {"--ai-cpu", 20}, {"--axis-ratio", 1}, {"--allied-ratio", 1}};

int number(const Meme& meme, const char* name) {
    const MemeObject* v = meme.named(name);
    return v ? static_cast<int>(v->cls == "StringData" ? std::atof(v->str("value").c_str()) : v->num("value")) : 0;
}

std::string shown_text(const Meme& meme, const char* name) {  // fit for a quoted line of the file
    const MemeObject* v = meme.named(name);
    std::string s = v ? v->str("value") : "";
    s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return c == '"' || static_cast<unsigned char>(c) < 32; }), s.end());
    return s;
}

}  // namespace

std::string level_name(const std::map<std::string, std::string>& words, std::string folder) {
    for (const auto& [k, v] : words)
        if (k.size() == folder.size() && !v.empty() && low(k) == low(folder)) return v;  // some of the second expansion's are empty
    std::replace(folder.begin(), folder.end(), '_', ' ');
    return folder;
}

void HostGame::find(const Vfs& vfs, const std::map<std::string, std::string>& words, const std::string& mod_) {
    static const std::set<std::string> known = {"conquest", "coop", "ctf", "objectivemode", "tdm"};
    mod = low(mod_);
    std::map<std::string, Entry> found;
    const std::string root = "bf1942/levels/";
    for (const std::string& p : vfs.paths(root)) {
        const size_t slash = p.find('/', root.size());
        if (slash == std::string::npos || p.size() < slash + 6 || p.compare(p.size() - 4, 4, ".con") != 0) continue;
        if (const std::string mode = p.substr(slash + 1, p.size() - slash - 5); known.count(mode)) found[p.substr(root.size(), slash - root.size())].modes.insert(mode);
    }
    std::set<std::string> any;
    for (auto& [folder, e] : found) {
        std::string about;
        if (const std::string con = root + folder + "/menu/init.con"; vfs.has(con)) {
            const auto bytes = vfs.read(con);
            about.assign(bytes.begin(), bytes.end());
        }
        // The first expansion shows its own levels alone (CreateGameMenu::selectGameType)
        if (mod == "xpack1" && low(con_arg(about, "game.setMapId")) != mod) continue;
        e.folder = folder, e.name = level_name(words, folder), e.icon = con_arg(about, "game.setServerInfoIcon");
        e.picture = "../bf1942/levels/" + folder + "/menu/thumbnail.tga";
        any.insert(e.modes.begin(), e.modes.end());
        levels.push_back(e);
    }
    std::stable_sort(levels.begin(), levels.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    modes.assign(any.begin(), any.end());  // by name; the original's order is unread
}

bool host_call(const std::string& call, HostGame& h, Profiles& p, const Meme& meme, std::map<std::string, MenuInput::List>& lists, const std::map<std::string, std::string>& words) {
    if (call.rfind("Host/", 0) != 0) return false;
    MenuInput::List &open = lists["Host/Create/LevelsList"], &chosen = lists["Host/Create/SelectedLevelsList"], &types = lists["Host/Create/GameTypeList"];
    const std::string what = call.substr(call.rfind('/') + 1);
    const auto fill = [&](MenuInput::List& list, const std::vector<size_t>& of) {
        list.columns = {8, 200}, list.rows.clear(), list.looks.clear();  // CreateGameMenu::registerMenuData
        for (size_t i : of) {
            list.rows.push_back("\t" + h.levels[i].name);
            list.looks.emplace_back(), list.looks.back().icon = h.levels[i].icon, list.looks.back().icon_x = -5, list.looks.back().icon_y = 14;
        }
        list.selected = std::min(list.selected, static_cast<int>(of.size()) - 1);
    };
    const auto show = [&](const std::vector<size_t>& of, const MenuInput::List& list) {
        if (MemeObject* v = meme.named("Host/Create/LevelPicture"); v && list.selected >= 0 && list.selected < static_cast<int>(of.size())) v->fields["value"].str = h.levels[of[static_cast<size_t>(list.selected)]].picture;
    };
    const auto type = [&] {  // the levels that have it; those chosen before go, as in the original
        if (types.selected < 0 || types.selected >= static_cast<int>(h.modes.size())) return;
        const std::string& mode = h.modes[static_cast<size_t>(types.selected)];
        h.open.clear(), h.chosen.clear();
        for (size_t i = 0; i < h.levels.size(); ++i)
            if (h.levels[i].modes.count(mode)) h.open.push_back(i);
        open.selected = 0, open.first = 0, chosen.selected = -1, chosen.first = 0;
        fill(open, h.open), fill(chosen, h.chosen), show(h.open, open);
        const std::map<std::string, int> numbers = {{"ctf", 1}, {"conquest", 2}, {"tdm", 3}, {"coop", 4}, {"objectivemode", 5}};
        if (MemeObject* v = meme.named("Host/Create/GameType")) v->fields["value"].num = numbers.at(mode);
    };
    // The chosen row goes to the other list's end, which selects it; the next one here is chosen, for the arrow again
    const auto move = [&](std::vector<size_t>& from, MenuInput::List& a, std::vector<size_t>& to, MenuInput::List& b) {
        if (a.selected < 0 || a.selected >= static_cast<int>(from.size())) return;
        const auto at = from.begin() + a.selected;
        to.push_back(*at), from.erase(at);
        b.selected = static_cast<int>(to.size()) - 1, b.first = b.selected;  // menu_layout clamps it
        fill(a, from), fill(b, to);
    };
    const auto shift = [&](int by) {
        const int to = chosen.selected + by;
        if (chosen.selected < 0 || to < 0 || to >= static_cast<int>(h.chosen.size())) return;
        std::swap(h.chosen[static_cast<size_t>(chosen.selected)], h.chosen[static_cast<size_t>(to)]);
        chosen.selected = to, fill(chosen, h.chosen);
    };
    if (what == "InitCreateGame") {
        if (h.loaded) return true;  // the screen keeps what was set
        h.loaded = true;
        types.columns = {200}, types.rows.clear();
        for (const std::string& m : h.modes) types.rows.push_back(level_name(words, m));
        types.selected = h.modes.empty() ? -1 : static_cast<int>(std::max<std::ptrdiff_t>(0, std::find(h.modes.begin(), h.modes.end(), "conquest") - h.modes.begin()) % static_cast<std::ptrdiff_t>(h.modes.size()));
        type();
        const std::string body = p.setting("ServerSettings.con");
        for (const Setting& s : kNumbers)
            if (MemeObject* v = meme.named(s.variable)) {
                const std::string text = con_arg(body, s.command);
                const auto d = kDefault.find(s.option);
                v->fields["value"].num = std::max(0.0, text.empty() ? d == kDefault.end() ? 0 : d->second : std::atof(text.c_str()));  // -1 rounds, for ever: 0 here
                v->fields["value"].str = std::to_string(static_cast<int>(v->num("value")));  // the start delay is a text
            }
        if (MemeObject* v = meme.named("Host/Create/Dedicated")) v->fields["value"].num = 0;  // whatever the file says, as the original
        for (const auto& [command, variable] : {std::pair{"game.serverName", "Host/Create/ServerName"}, {"game.serverPassword", "Host/Create/Password"}})
            if (MemeObject* v = meme.named(variable)) v->fields["value"].str = con_arg(body, command);
    } else if (what == "SelectGameType") type();
    else if (what == "SelectLevel") chosen.selected = -1, show(h.open, open);
    else if (what == "SelectSelectedLevel") open.selected = -1, show(h.chosen, chosen);
    else if (what == "AddLevel") move(h.open, open, h.chosen, chosen);
    else if (what == "RemoveLevel") move(h.chosen, chosen, h.open, open);
    else if (what == "MoveUpLevelsList") shift(-1);
    else if (what == "MoveDownLevelsList") shift(1);
    else if (what == "ScrollUpLevelsList") --open.first;
    else if (what == "ScrollDownLevelsList") ++open.first;
    else if (what == "ScrollUpSelectedLevelsList") --chosen.first;
    else if (what == "ScrollDownSelectedLevelsList") ++chosen.first;
    else if (what == "ScrollUpGameTypeList") --types.first;
    else if (what == "ScrollDownGameTypeList") ++types.first;
    else if (what == "HostLanGame" || what == "HostInternetGame") {
        h.args.clear(), h.error.clear();
        const std::string name = shown_text(meme, "Host/Create/ServerName");
        h.password = shown_text(meme, "Host/Create/Password"), h.dedicated = number(meme, "Host/Create/Dedicated") != 0;
        if (h.password.find(' ') != std::string::npos) h.error = "ERROR_PASSWORD";
        else if (number(meme, "Host/Create/MaxPlayers") < 1) h.error = "ERROR_MAX_PLAYERS";
        else if (h.chosen.empty()) h.error = "ERROR_SERVER_LIST";
        if (!h.error.empty()) return true;
        const std::string mode = h.modes[static_cast<size_t>(types.selected)];
        std::string gpm = "GPM_CQ";
        if (mode != "conquest") {
            gpm = "GPM_" + mode;
            for (char& c : gpm) c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c;
        }
        std::string maps, current;
        for (size_t i : h.chosen) {
            const std::string entry = h.levels[i].folder + " " + gpm + " " + h.mod + "\n";
            maps += "game.addLevel " + entry;
            if (current.empty()) current = "game.setCurrentLevel " + entry;
        }
        h.args = {h.levels[h.chosen[0]].folder, "--mode", mode};
        std::vector<std::pair<std::string, std::string>> lines = {{"game.serverName", '"' + name + '"'}, {"game.serverPassword", '"' + h.password + '"'}, {"game.serverInternet", what == "HostInternetGame" ? "1" : "0"}};
        for (const Setting& s : kNumbers) {
            int v = number(meme, s.variable);
            if (std::string(s.option) == "--rounds" && v == 0) v = -1;
            lines.push_back({s.command, std::to_string(v)});
            if (*s.option) h.args.insert(h.args.end(), {s.option, std::to_string(v)});
        }
        const std::string ff = std::to_string(number(meme, "Host/Create/FriendlyFire"));
        for (const char* more : {"game.serverVehicleFriendlyFire", "game.serverSoldierFriendlyFireOnSplash", "game.serverVehicleFriendlyFireOnSplash"}) lines.push_back({more, ff});
        if (!p.set_setting("ServerSettings.con", lines)) std::printf("menu: ServerSettings.con was not saved (not writable)\n");
        const std::filesystem::path list = p.save_setting("maplist.con", maps + current);
        if (list.empty()) std::printf("menu: no place for the map list: the first level alone\n");
        else h.args.insert(h.args.end(), {"--maplist", list.string()});
        if (!name.empty()) h.args.insert(h.args.end(), {"--name", name});
        if (!h.password.empty()) h.args.insert(h.args.end(), {"--password", h.password});
        if (mode != "coop") h.args.push_back("--no-bots");  // as the original's
    } else return what == "ToggleLevelsListFocus";  // the Tab key, which the menu's files turn off
    return true;
}

}  // namespace obf
