#include "profile.h"

#include "controls.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <chrono>
#include <thread>
#include <sstream>
#include <system_error>

namespace obf {

namespace fs = std::filesystem;

namespace {

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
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
    current = con_arg(read(settings / "Profile.con"), "game.setProfile");
    list.clear();
    std::error_code ec;
    for (fs::directory_iterator it(settings / "Profiles", ec), end; !ec && it != end; it.increment(ec)) {
        std::string folder = it->path().filename().string();
        if (!it->is_directory(ec) || low(folder) == "default") continue;  // Default: the template, not listed
        std::string opts = read(it->path() / "GeneralOptions.con");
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
    std::istringstream in(read(dir / "GeneralOptions.con"));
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
