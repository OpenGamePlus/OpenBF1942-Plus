#include "profile.h"

#include "controls.h"

#include "vfs.h"
#include <functional>
#include <map>
#include <algorithm>
#include <cctype>
#include <cmath>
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

bool Profiles::set_file(const std::string& file, const std::function<std::string(const std::string& old)>& change) {
    const auto e = std::find_if(list.begin(), list.end(), [&](const Entry& x) { return low(x.folder) == low(current); });
    if (e == list.end()) return false;
    const std::optional<std::string> old = read(settings / "Profiles" / e->folder / file);
    return old && write(settings / "Profiles" / e->folder / file, change(*old));
}

namespace {

// A file's text with these lines (command, value) replaced or added
std::string with_lines(const std::string& old, const std::vector<std::pair<std::string, std::string>>& values) {
    std::istringstream in(old);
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
    return body;
}

}  // namespace

bool Profiles::set_options(const std::string& file, const std::vector<std::pair<std::string, std::string>>& values) {
    return set_file(file, [&](const std::string& old) { return with_lines(old, values); });
}

std::string Profiles::setting(const std::string& file) const { return read(settings / file).value_or(""); }

bool Profiles::set_setting(const std::string& file, const std::vector<std::pair<std::string, std::string>>& values) {
    const std::optional<std::string> old = read(settings / file);
    return old && write(settings / file, with_lines(*old, values));
}

fs::path Profiles::save_setting(const std::string& file, const std::string& body) const {
    std::error_code ec;
    for (const fs::path& to : {settings, fs::temp_directory_path(ec)})
        if (!to.empty() && write(to / file, body)) return to / file;
    return {};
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
const std::vector<Option> kGeneralPage = {{"GeneralOptions.con", "game.setToolTip", "Options/General/ToolTip"},
                                          {"GeneralOptions.con", "game.setRadioToolTip", "Options/General/RadioToolTip"},
                                          {"GeneralOptions.con", "game.setStaticMinimap", "Options/General/StaticMinimap"},
                                          {"GeneralOptions.con", "game.setMinimapTransparency", "Options/General/MinimapTransparency"}};
const std::vector<Option> kVideo = {{"Video.con", "game.setDetailTexture", "Options/Video/DetailTexture"},
                                    {"Video.con", "game.setShadows", "Options/Video/Shadows"},
                                    {"Video.con", "game.setEnvironmentMapping", "Options/Video/EnvironmentMapping"},
                                    {"Video.con", "game.setGraphicsQuality", "Options/Video/GraphicsQuality"},
                                    {"Video.con", "game.setLightmaps", "Options/Video/Lightmaps"},
                                    {"Video.con", "game.setRenderWhenSpawnMenu", "Options/Video/RenderWhenSpawnMenu"},
                                    {"Video.con", "game.setMenuViewdistance", "Options/Video/Viewdistance"},
                                    {"Video.con", "game.setEffectsQuality", "Options/Video/EffectsQuality"},
                                    {"Video.con", "game.setPerformance", "Options/Video/Performance"}};
constexpr const char* kCrossHair[3] = {"CrossHair/CrossHairRed", "CrossHair/CrossHairGreen", "CrossHair/CrossHairBlue"};  // 0 to 255

using Lines = std::vector<std::pair<std::string, std::string>>;

void load_options(const std::vector<Option>& page, const Meme& meme, const std::function<std::string(const char*)>& body) {
    for (const Option& o : page)
        if (MemeObject* v = meme.named(o.variable))
            if (const std::string s = con_arg(body(o.file), o.command); !s.empty()) v->fields["value"].num = std::atof(s.c_str());
}

std::map<std::string, Lines> option_lines(const std::vector<Option>& page, const Meme& meme) {
    std::map<std::string, Lines> files;
    for (const Option& o : page)
        if (const MemeObject* v = meme.named(o.variable)) {
            char text[32];
            std::snprintf(text, sizeof text, o.real ? "%f" : "%.0f", v->num("value"));
            files[o.file].push_back({o.command, text});
        }
    return files;
}

// "1920x1080x32" of game.setGameDisplayMode's "1920 1080 32 60"
std::string mode_row(const std::string& value) {
    int w = 0, h = 0, bits = 32;
    if (std::sscanf(value.c_str(), "%d %d %d", &w, &h, &bits) < 2) return "";
    return std::to_string(w) + "x" + std::to_string(h) + "x" + std::to_string(bits);
}

}  // namespace

namespace {

constexpr const char* kKeyFile[4] = {"Controls/Common.con", "Controls/Infantry.con", "Controls/Land.con", "Controls/Air.con"};

std::string word(const std::map<std::string, std::string>& words, const std::string& key) {
    const auto w = words.find(key);
    return w == words.end() ? key : w->second;
}

// The menu's list of 83 values: fill(i, value) for each it has
void each_of(const Meme& meme, const char* list, const std::function<void(int, MemeObject::Value&)>& fill) {
    if (MemeObject* l = meme.named(list))
        for (size_t i = 0; i < l->fields["data_list"].list.size() && i < KeyMap::kActions; ++i)
            if (MemeObject* v = l->fields["data_list"].list[i]) fill(static_cast<int>(i), v->fields["value"]);
}

void show_keys(const Profiles& p, const Meme& meme, const std::map<std::string, std::string>& words) {
    for (const bool alternate : {false, true})
        each_of(meme, alternate ? "Options/Controls/Key/AlternateKeyList" : "Options/Controls/Key/PrimaryKeyList", [&](int i, MemeObject::Value& v) {
            v.str = word(words, p.keys.keys[alternate][i]);
            if (v.str.rfind("IDKey_", 0) == 0) v.str = v.str.substr(6);  // letters, digits, F1 to F12: not in the lexicon
        });
}

}  // namespace

bool waits_for_key(const Meme& meme) {
    const MemeObject* v = meme.named("Options/Controls/WaitForKey");
    return v && v->num("value") != 0;
}

void take_key(const std::string& key, Profiles& p, const Meme& meme, const std::map<std::string, std::string>& words) {
    const MemeObject *which = meme.named("Options/Controls/Key/ActiveKey"), *alternate = meme.named("Options/Controls/Alternate");
    if (which && alternate) p.keys.set(static_cast<int>(which->num("value")), alternate->num("value") != 0, key);
    if (MemeObject* v = meme.named("Options/Controls/WaitForKey")) v->fields["value"].num = 0;
    show_keys(p, meme, words);
}

void show_conflicts(const Profiles& p, const Meme& meme, const std::map<std::string, std::string>& words) {
    const MemeObject* tab = meme.named("Options/Controls/Tab");
    if (!tab) return;
    bool clash[2][KeyMap::kActions];
    p.keys.conflicts(static_cast<int>(tab->num("value")), clash);
    for (const bool alternate : {false, true})
        each_of(meme, alternate ? "Options/Controls/Conflict/AlternateConflictList" : "Options/Controls/Conflict/PrimaryConflictList", [&](int i, MemeObject::Value& v) { v.num = clash[alternate][i]; });
    if (MemeObject* v = meme.named("Options/Controls/Conflict/ConflictText")) v->fields["value"].str = word(words, "CONTROLS_CONFLICT_DETECTED");
}

bool options_call(const std::string& call, Profiles& p, const Meme& meme, MenuInput::List& modes, const std::map<std::string, std::string>& words) {
    // Default...: the values of Profiles/Default, then saved (the original's; ours keeps the display mode)
    const size_t word = call.rfind("/Default");
    if (word != std::string::npos) {
        const std::string page = call.substr(0, word + 1), what = call.substr(word + 8);
        const std::string own = p.current;
        const MenuInput::List kept = modes;
        p.current = "Default", p.list.push_back({"Default", ""});  // not among the profiles otherwise
        const bool known = options_call(page + "Load" + what, p, meme, modes, words);
        p.current = own, p.list.pop_back(), modes = kept;
        return known && options_call(page + "Save" + what, p, meme, modes, words);
    }
    const auto of_profile = [&](const char* file) { return p.options(file); };
    const auto save = [&](const std::map<std::string, Lines>& files) {
        for (const auto& [file, values] : files)
            if (!p.set_options(file, values)) std::printf("menu: %s was not saved (no current profile, or not writable)\n", file.c_str());
    };
    MemeObject *const performance = meme.named("Options/Video/Performance"), *const player = meme.named("Options/General/PlayerName");
    if (call == "Options/Sound/LoadSoundOptions") load_options(kSound, meme, of_profile);
    else if (call == "Options/Sound/SaveSoundOptions") save(option_lines(kSound, meme));
    else if (call == "Options/Controls/LoadAllControls") {
        load_options(kControls, meme, of_profile);
        std::string files[4];
        for (int i = 0; i < 4; ++i) files[i] = p.options(kKeyFile[i]);
        p.keys.load(files), show_keys(p, meme, words);
        if (MemeObject* v = meme.named("Options/Controls/WaitForKey")) v->fields["value"].num = 0;
    } else if (call == "Options/Controls/SaveAllControls") {
        save(option_lines(kControls, meme));
        for (int i = 0; i < 4; ++i)
            if (!p.set_file(kKeyFile[i], [&](const std::string& old) { return p.keys.saved(i, old); })) std::printf("menu: %s was not saved (no current profile, or not writable)\n", kKeyFile[i]);
    }
    else if (call == "Options/General/LoadGeneralOptions") {
        load_options(kGeneralPage, meme, of_profile);
        const std::string file = p.options("GeneralOptions.con");
        if (const std::string name = con_arg(file, "game.setPlayerName"); player && !name.empty()) player->fields["value"].str = name;
        std::istringstream colour(con_arg(file, "game.setCrossHairColor"));
        double c = 0;
        for (const char* name : kCrossHair)
            if (MemeObject* v = meme.named(name); colour >> c && v) v->fields["value"].num = c;
    } else if (call == "Options/General/SaveGeneralOptions") {
        std::map<std::string, Lines> files = option_lines(kGeneralPage, meme);
        std::string name, colour;
        for (char c : player ? player->str("value") : "")
            if (c != '"' && static_cast<unsigned char>(c) >= ' ') name += c;
        if (!name.empty()) files["GeneralOptions.con"].push_back({"game.setPlayerName", "\"" + name + "\""});
        for (const char* n : kCrossHair)
            if (const MemeObject* v = meme.named(n)) colour += (colour.empty() ? "" : " ") + std::to_string(v->num("value"));
        if (!colour.empty()) files["GeneralOptions.con"].push_back({"game.setCrossHairColor", colour});
        save(files), p.load();  // the list shows the player names
    } else if (call == "Options/Video/LoadVideoOptions") {
        load_options(kVideo, meme, of_profile);
        const auto row = std::find(modes.rows.begin(), modes.rows.end(), mode_row(con_arg(p.options("Video.con"), "game.setGameDisplayMode")));
        modes.selected = row == modes.rows.end() ? -1 : static_cast<int>(row - modes.rows.begin());
        modes.first = std::max(modes.selected - 3, 0);  // in sight
        p.performance = performance ? static_cast<int>(performance->num("value")) : 0;
    } else if (call == "Options/Video/SaveVideoOptions") {
        std::map<std::string, Lines> files = option_lines(kVideo, meme);
        int w = 0, h = 0, bits = 0;
        if (modes.selected >= 0 && modes.selected < static_cast<int>(modes.rows.size()))
            if (const std::string& row = modes.rows[static_cast<size_t>(modes.selected)];
                row != mode_row(con_arg(p.options("Video.con"), "game.setGameDisplayMode")) && std::sscanf(row.c_str(), "%dx%dx%d", &w, &h, &bits) == 3)
                files["Video.con"].push_back({"game.setGameDisplayMode", std::to_string(w) + " " + std::to_string(h) + " " + std::to_string(bits) + " 0"});
        if (performance && performance->num("value") == 0) files["VideoCustom.con"] = files["Video.con"];
        save(files);
    } else if (call == "Options/Video/ChangeVideoPerformance") {
        // Away from custom its values are kept in the profile's VideoCustom.con, and come back with it; the others are
        // the game's own files. Ours leaves the display mode, which those set to 800 x 600.
        const int now = performance ? static_cast<int>(performance->num("value")) : 0;
        if (p.performance == 0 && now != 0) {
            Lines own = option_lines(kVideo, meme)["Video.con"];
            own.erase(std::remove_if(own.begin(), own.end(), [](const auto& l) { return l.first == "game.setPerformance"; }), own.end());
            save({{"VideoCustom.con", own}});
        }
        const char* const preset[] = {"", "Default/VideoLow.con", "Default/VideoMedium.con", "Default/VideoHigh.con"};
        load_options(kVideo, meme, [&](const char*) { return now >= 1 && now <= 3 ? read(loose_file(p.settings, preset[now])).value_or("") : p.options("VideoCustom.con"); });
        if (performance) performance->fields["value"].num = now;
        p.performance = now;
    } else return false;
    return true;
}

Look look_of(const Profiles& p) {
    const std::string video = p.options("Video.con"), general = p.options("GeneralOptions.con");
    const auto number = [](const std::string& file, const char* command, float otherwise) {
        const std::string v = con_arg(file, command);
        const float n = static_cast<float>(std::atof(v.c_str()));
        return v.empty() || !std::isfinite(n) ? otherwise : n;
    };
    Look l;
    if (std::sscanf(con_arg(video, "game.setGameDisplayMode").c_str(), "%d %d", &l.width, &l.height) != 2 || l.width < 640 || l.height < 480 || l.width > 16384 || l.height > 16384)
        l.width = l.height = 0;
    l.shadows = number(video, "game.setShadows", 1) != 0, l.mirrors = number(video, "game.setEnvironmentMapping", 1) != 0;
    l.lightmaps = number(video, "game.setLightmaps", 1) != 0, l.world_at_spawn = number(video, "game.setRenderWhenSpawnMenu", 1) != 0;
    l.view = std::clamp(number(video, "game.setMenuViewdistance", 100), 1.0f, 100.0f) / 100;
    const float effects = number(video, "game.setEffectsQuality", 3);  // Mac client Setup::setIntensityScale's values
    l.effects = effects <= 1 ? 0.3f : effects < 3 ? 0.5f : 1.0f;
    float c[3];
    if (std::sscanf(con_arg(general, "game.setCrossHairColor").c_str(), "%f %f %f", &c[0], &c[1], &c[2]) == 3)
        for (int k = 0; k < 3; ++k)
            if (std::isfinite(c[k])) l.crosshair[k] = std::clamp(c[k] / 255, 0.0f, 1.0f);
    l.map_turns = number(general, "game.setStaticMinimap", 1) == 0;
    l.map_alpha = 1 - std::clamp(number(general, "game.setMinimapTransparency", 0), 0.0f, 100.0f) / 100;
    return l;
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
    const fs::path root = folder_in(dir, "Mods/" + mod);
    std::ifstream in(loose_file(root, "init.con"), std::ios::binary);
    return loose_file(root, con_arg({std::istreambuf_iterator<char>(in), {}}, which));
}

std::string intro_movie(const std::string& dir, const std::string& mod) {
    std::ifstream in(loose_file(folder_in(dir, "Mods/" + mod), "init.con"), std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string what, whose, file;
        if (words >> what >> whose >> file && low(what) == "menu.setintromoviepath" && low(whose) == low(mod)) return file;
    }
    return "Movies/Intro.bik";
}

fs::path settings_folder(const std::string& dir, const std::string& mod) {
    const fs::path own = folder_in(dir, "Mods/" + mod) / "Settings";
    return fs::exists(own / "Profile.con") ? own : folder_in(dir, "Mods/bf1942") / "Settings";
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
