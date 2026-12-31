#include "profile.h"

#include "controls.h"

#include <map>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <chrono>
#include <optional>
#include <sstream>
#include <thread>
#include <system_error>

namespace obf {

namespace fs = std::filesystem;

namespace {

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// "" for a missing file; none for one that is there and cannot be read whole: writing it back would lose its lines
std::optional<std::string> read(const fs::path& p) {
    std::error_code ec;
    const auto size = fs::file_size(p, ec);
    if (ec == std::errc::no_such_file_or_directory) return "";
    if (ec) return std::nullopt;
    std::string s(static_cast<size_t>(size), '\0');
    std::ifstream f(p, std::ios::binary);
    if (!f.read(s.data(), static_cast<std::streamsize>(s.size()))) return std::nullopt;
    return s;
}

// Through a temporary file beside it, so that a failed write leaves the old file whole.
bool write(const fs::path& p, const std::string& text) {
    fs::path tmp = p;
    tmp += ".obf-tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!(f << text) || !f.flush()) return false;
    }
    // A few tries: on Windows a virus scanner can hold the fresh file for a moment.
    std::error_code ec;
    for (int i = 0; i < 5; ++i) {
        fs::rename(tmp, p, ec);
        if (!ec) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::error_code ignored;
    fs::remove(tmp, ignored);
    return false;
}

}  // namespace

void Profiles::load() {
    current = con_arg(read(settings / "Profile.con").value_or(""), "game.setProfile");
    list.clear();
    std::error_code ec;
    for (fs::directory_iterator it(settings / "Profiles", ec), end; !ec && it != end; it.increment(ec)) {
        std::string folder = it->path().filename().string();
        if (!it->is_directory(ec) || low(folder) == "default") continue;  // Default: the template, not listed
        std::string opts = read(it->path() / "GeneralOptions.con").value_or("");
        std::string player = con_arg(opts, "game.setPlayerName");
        if (player.empty()) player = con_arg(opts, "PlayerName=");
        list.push_back({folder, player});
    }
    std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) { return low(a.folder) < low(b.folder); });
}

std::string Profiles::shown(std::string folder) {
    std::replace(folder.begin(), folder.end(), '_', ' ');
    return folder;
}

std::string Profiles::use(const std::string& name, const std::string& player) {
    if (name.empty() || name.find_first_of("/\\.*?\":<>|';!") != std::string::npos) return "not a valid profile name";
    std::string folder = name;
    std::replace(folder.begin(), folder.end(), ' ', '_');
    if (low(folder) == "custom") folder = "Custom";
    else if (low(folder) == "default") folder = "Default";
    const fs::path profiles = settings / "Profiles", dir = profiles / folder;
    std::error_code ec;
    if (!fs::is_directory(dir)) {  // a new profile: a copy of the current one (of Default without one)
        fs::path from = profiles / (current.empty() ? "Default" : current);
        if (!fs::is_directory(from)) from = profiles / "Default";
        fs::create_directories(dir, ec);
        if (!ec && fs::is_directory(from)) fs::copy(from, dir, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        if (ec) return "cannot create " + dir.string() + ": " + ec.message();
    }
    // the player name: its line in the profile's GeneralOptions.con replaced, else added
    std::string who;
    for (char c : player)
        if (c != '"' && static_cast<unsigned char>(c) >= ' ') who += c;
    const std::string line = "game.setPlayerName \"" + who + "\"";
    const std::optional<std::string> old = read(dir / "GeneralOptions.con");
    if (!old) return "cannot read " + (dir / "GeneralOptions.con").string();
    std::istringstream in(*old);
    std::string body;
    bool put = false;
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        size_t at = l.find_first_not_of(" \t");
        std::string lo = at == std::string::npos ? "" : low(l.substr(at));
        if (lo.rfind("game.setplayername", 0) == 0 || lo.rfind("playername=", 0) == 0) l = line, put = true;
        body += l + "\n";
    }
    if (!put) body += line + "\n";
    if (!write(dir / "GeneralOptions.con", body)) return "cannot write " + (dir / "GeneralOptions.con").string();
    // the files the game runs at start, pointing at the profile (the original's Profile::saveProfile)
    const std::string rem = "rem ** " + folder + " **\n", at = "run Profiles/" + folder + "/";
    const std::pair<const char*, std::string> files[] = {
        {"Profile.con", rem + "game.setProfile \"" + folder + "\""},
        {"Controls.con", rem + at + "Controls/Common.con\n" + at + "Controls/Infantry.con\n" + at + "Controls/Land.con\n" + at + "Controls/Air.con\n"},
        {"Sound.con", rem + at + "Sound.con\n"},
        {"Video.con", rem + at + "Video.con\n"},
        {"GeneralOptions.con", rem + at + "GeneralOptions.con\n"}};
    for (auto& [file, text] : files)
        if (!write(settings / file, text)) return "cannot write " + (settings / file).string();
    load();
    return "";
}

std::string Profiles::options(const std::string& file) const {
    for (const Entry& e : list)  // only a listed folder, so never a path
        if (low(e.folder) == low(current)) return read(settings / "Profiles" / e.folder / file).value_or("");
    return "";
}

bool Profiles::set_options(const std::string& file, const std::vector<std::pair<std::string, std::string>>& values) {
    const auto e = std::find_if(list.begin(), list.end(), [&](const Entry& x) { return low(x.folder) == low(current); });
    if (e == list.end()) return false;
    const std::optional<std::string> old = read(settings / "Profiles" / e->folder / file);
    if (!old) return false;
    std::istringstream in(*old);
    std::string body;
    std::vector<bool> put(values.size());
    for (std::string l; std::getline(in, l);) {
        const std::string end = !l.empty() && l.back() == '\r' ? "\r\n" : "\n";
        if (end.size() == 2) l.pop_back();
        std::string cmd;
        std::istringstream(l) >> cmd;
        for (size_t i = 0; i < values.size(); ++i)
            if (low(cmd) == low(values[i].first)) l = values[i].first + " " + values[i].second, put[i] = true;
        body += l + end;
    }
    for (size_t i = 0; i < values.size(); ++i)
        if (!put[i]) body += values[i].first + " " + values[i].second + "\n";
    return write(settings / "Profiles" / e->folder / file, body);
}

namespace {

// The menu variable of each skirmish option, by file (the Mac client's saveSinglePlayerSettings, saveGeneralOptions).
const std::vector<std::pair<const char*, const char*>> kSkirmish = {{"Game.setSkirmishAiSkill", "Skirmish/SkirmishAiSkill"},
                                                                    {"Game.setSkirmishBotRatio", "Skirmish/SkirmishBotRatio"},
                                                                    {"Game.setSkirmishNrOfLives", "Skirmish/SkirmishNrOfLives"},
                                                                    {"Game.setSkirmishTeam", "Campaign/Team"},
                                                                    {"Game.setSkirmishDifficulty", "Skirmish/SkirmishDifficultyLevel"}};
const std::vector<std::pair<const char*, const char*>> kGeneral = {{"game.setSkirmishPercentageOfBots", "Options/General/SkirmishPercentageOfBots"},
                                                                   {"game.setSkirmishPercentageOfCpu", "Options/General/SkirmishPercentageOfCpu"}};

}  // namespace

void skirmish_load(const Profiles& p, const Meme& meme, std::string& map) {
    const std::string single = p.options("SinglePlayerSettings.con"), general = p.options("GeneralOptions.con");
    for (auto* set : {&kSkirmish, &kGeneral})
        for (auto& [cmd, var] : *set)
            if (std::string v = con_arg(set == &kSkirmish ? single : general, cmd); !v.empty())
                if (MemeObject* o = meme.named(var)) o->fields["value"].num = std::atoi(v.c_str());
    if (MemeObject* o = meme.named("Skirmish/SkirmishCustom"))  // difficulty 1 is "custom": the sliders are shown
        if (const MemeObject* d = meme.named("Skirmish/SkirmishDifficultyLevel")) o->fields["value"].num = d->num("value") == 1;
    map = con_arg(single, "Game.setSavedSkirmishMap");
}

bool skirmish_save(Profiles& p, const Meme& meme, const std::string& map) {
    auto values = [&](auto& set) {
        std::vector<std::pair<std::string, std::string>> v;
        for (auto& [cmd, var] : set)
            if (const MemeObject* o = meme.named(var)) v.push_back({cmd, std::to_string(static_cast<int>(o->num("value")))});
        return v;
    };
    auto single = values(kSkirmish);
    const std::string saved = con_arg(p.options("SinglePlayerSettings.con"), "Game.setSavedSkirmishMap");
    single.push_back({"Game.setSavedSkirmishMap", low(saved) == low(map) ? saved : map});  // the original's spelling kept
    return p.set_options("SinglePlayerSettings.con", single) && p.set_options("GeneralOptions.con", values(kGeneral));
}

namespace {

struct Option {
    const char *file, *command, *variable;
    bool real = false;
};
const std::vector<Option> kSound = {{"Sound.con", "game.setDisableSound", "Options/Sound/DisableSound"},
                                    {"Sound.con", "game.setMasterVolume", "Options/Sound/MasterVolume"},
                                    {"Sound.con", "game.setMenuMusicVolume", "Options/Sound/MusicVolume"},
                                    {"Sound.con", "game.setMusicOnOff", "Options/Sound/MusicOnOff"},
                                    {"Sound.con", "game.setQuality", "Options/Sound/Quality"},
                                    {"Sound.con", "game.setSoundDetail", "Options/Sound/SoundDetail"}};
const std::vector<Option> kControls = {{"Controls/Infantry.con", "game.setInfMouseSensitivity", "Options/Controls/Infantry/InfMouseSensitivity", true},
                                       {"Controls/Infantry.con", "game.setInfMouseInvert", "Options/Controls/Infantry/InfMouseInvert"},
                                       {"Controls/Land.con", "game.setLandSeaMouseSensitivity", "Options/Controls/LandSea/LandSeaMouseSensitivity", true},
                                       {"Controls/Land.con", "game.setLandSeaMouseInvert", "Options/Controls/LandSea/LandSeaMouseInvert"},
                                       {"Controls/Air.con", "game.setAirMouseSensitivity", "Options/Controls/Air/AirMouseSensitivity", true},
                                       {"Controls/Air.con", "game.setAirMouseInvert", "Options/Controls/Air/AirMouseInvert"}};

}  // namespace

bool options_call(const std::string& call, Profiles& p, const Meme& meme) {
    const bool sound = call == "Options/Sound/LoadSoundOptions" || call == "Options/Sound/SaveSoundOptions";
    if (!sound && call != "Options/Controls/LoadAllControls" && call != "Options/Controls/SaveAllControls") return false;
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> files;
    for (const Option& o : sound ? kSound : kControls) {
        MemeObject* v = meme.named(o.variable);
        if (!v) continue;
        if (call.find("/Load") != std::string::npos) {
            if (const std::string s = con_arg(p.options(o.file), o.command); !s.empty()) v->fields["value"].num = std::atof(s.c_str());
        } else {
            char text[32];
            std::snprintf(text, sizeof text, o.real ? "%f" : "%.0f", v->num("value"));
            files[o.file].push_back({o.command, text});
        }
    }
    for (const auto& [file, values] : files)
        if (!p.set_options(file, values)) std::printf("menu: %s was not saved (no current profile, or not writable)\n", file.c_str());
    return true;
}

float master_volume(const Profiles& p) {
    const std::string file = p.options("Sound.con"), v = con_arg(file, "game.setMasterVolume");
    if (std::atoi(con_arg(file, "game.setDisableSound").c_str()) != 0) return 0;
    return v.empty() ? 1.0f : std::clamp(static_cast<float>(std::atof(v.c_str())) / 100, 0.0f, 1.0f);  // unverified: its curve
}

float music_volume(const Profiles& p) {  // Mac client BfMenu::updateMusic: volume / 100 x master / 100
    const std::string file = p.options("Sound.con"), on = con_arg(file, "game.setMusicOnOff"), v = con_arg(file, "game.setMenuMusicVolume");
    if (!on.empty() && std::atoi(on.c_str()) == 0) return 0;
    return master_volume(p) * (v.empty() ? 0.5f : std::clamp(static_cast<float>(std::atof(v.c_str())) / 100, 0.0f, 1.0f));
}

fs::path loose_file(const fs::path& root, std::string name) {
    std::error_code ec;
    const auto inside = [&](const fs::path& at, const std::string& part) {
        if (part != "..")
            for (const auto& e : fs::directory_iterator(at, ec))
                if (low(e.path().filename().string()) == low(part)) return e.path();
        return fs::path();
    };
    std::replace(name.begin(), name.end(), '\\', '/');
    fs::path at = root;
    std::istringstream parts(name);
    for (std::string part; !at.empty() && std::getline(parts, part, '/');) at = inside(at, part);
    return name.empty() || !fs::is_regular_file(at, ec) ? fs::path() : at;
}

fs::path music_file(const std::string& dir, const std::string& mod, const std::string& which) {
    const fs::path root = fs::path(dir) / "Mods" / mod;
    std::ifstream in(loose_file(root, "init.con"), std::ios::binary);
    return loose_file(root, con_arg({std::istreambuf_iterator<char>(in), {}}, which));
}

std::string intro_movie(const std::string& dir, const std::string& mod) {
    std::ifstream in(loose_file(fs::path(dir) / "Mods" / mod, "init.con"), std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string what, whose, file;
        if (words >> what >> whose >> file && low(what) == "menu.setintromoviepath" && low(whose) == low(mod)) return file;
    }
    return "Movies/Intro.bik";
}

fs::path settings_folder(const std::string& dir, const std::string& mod) {
    const fs::path own = fs::path(dir) / "Mods" / mod / "Settings";
    return fs::exists(own / "Profile.con") ? own : fs::path(dir) / "Mods" / "bf1942" / "Settings";
}

bool Profiles::remove(const std::string& folder) {
    const std::string lo = low(folder);
    if (lo == "custom" || lo == "default" || lo == low(current) ||
        std::none_of(list.begin(), list.end(), [&](const Entry& e) { return e.folder == folder; }))
        return false;  // only a listed folder, so never a path
    std::error_code ec;
    const fs::path dir = settings / "Profiles" / folder;
    if (!fs::is_directory(fs::symlink_status(dir, ec)) || ec) return false;  // a link is not followed
    const fs::path real = fs::canonical(dir, ec);
    if (ec || real.parent_path() != fs::canonical(settings / "Profiles", ec) || ec) return false;
    fs::remove_all(dir, ec);
    load();
    return !ec;
}

bool profile_call(const std::string& call, Profiles& p, const Meme& meme, MenuInput::List& list) {
    auto var = [&](const char* name) -> MemeObject::Value* {
        MemeObject* o = meme.named(name);
        return o && o->fields.count("value") ? &o->fields["value"] : nullptr;
    };
    auto set = [&](const char* name, const std::string& s, double n = 0) {
        if (MemeObject::Value* v = var(name)) v->str = s, v->num = n;
    };
    auto get = [&](const char* name) { return var(name) ? var(name)->str : std::string(); };
    const auto pick = [&](size_t i) {
        set("Profile/ProfileName", Profiles::shown(p.list[i].folder)), set("Options/General/PlayerName", p.list[i].player);
    };
    auto fill = [&] {  // the original's Profile::initProfile
        p.load();
        list.rows.clear(), list.selected = -1;
        for (size_t i = 0; i < p.list.size(); ++i) {
            list.rows.push_back(p.list[i].player + "\t" + Profiles::shown(p.list[i].folder));
            if (low(p.list[i].folder) == low(p.current)) list.selected = static_cast<int>(i), pick(i);
        }
    };
    const bool chosen = list.selected >= 0 && list.selected < static_cast<int>(p.list.size());
    if (call == "Profile/InitProfile") fill();
    else if (call == "Profile/ScrollUpProfileList") --list.first;  // menu_layout clamps it
    else if (call == "Profile/ScrollDownProfileList") ++list.first;
    else if (call == "Profile/SelectProfile") {  // shortcut: fills the boxes; the original also makes it current at once
        if (chosen) pick(static_cast<size_t>(list.selected));
    } else if (call == "Profile/NewProfile") {
        set("Profile/ProfileName", ""), set("Options/General/PlayerName", "");
    } else if (call == "Profile/UseProfile") {
        std::string err = p.use(get("Profile/ProfileName"), get("Options/General/PlayerName"));
        if (!err.empty()) {
            std::printf("menu: Profile/UseProfile: %s\n", err.c_str());
            set("Profile/ShowProfileError", "", 1);
            return true;
        }
        set("Profile/ShowMainProfile", "", 0), set("Profile/ShowProfile", "", 0);
        fill();
    } else if (call == "Profile/DeleteProfile") {
        if (!chosen || !p.remove(p.list[static_cast<size_t>(list.selected)].folder))
            std::printf("menu: Profile/DeleteProfile: not deleted (Custom, Default and the current profile are kept)\n");
        fill();
    } else return false;
    return true;
}

}  // namespace obf
