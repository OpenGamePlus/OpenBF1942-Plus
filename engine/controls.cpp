#include "controls.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace obf {

namespace {

std::string low(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string key_name(const std::string& token) {  // IDKey_W -> w, IDButton_0 -> button_0
    std::string k = low(token);
    if (k.rfind("idkey_", 0) == 0) return k.substr(6);
    if (k.rfind("id", 0) == 0) return k.substr(2);
    return k;
}

bool read_file(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    out = s.str();
    return out.size() < (1u << 20);  // a control script is a few kB
}

// The bindings the engine has always used: the retail Profiles/Default ones it implements.
const char* kDefaults =
    "ControlMap.create defaultPlayerInputControlMap\n"
    "ControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_W IDKey_S\n"
    "ControlMap.addKeysToAxisMapping c_PIYaw IDFKeyboard IDKey_D IDKey_A\n"
    "ControlMap.addKeyToTriggerMapping c_PIAction IDFKeyboard IDKey_Space c_CMNonRepetive\n"
    "ControlMap.addAxisToTriggerMapping c_PINextItem c_PIPrevItem IDFMouse IDAxis_2\n"
    "ControlMap.addKeyToTriggerMapping c_PIWalk IDFKeyboard IDKey_LeftShift c_CMPushAndHold\n"
    "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_0 c_CMPushAndHold\n"
    "ControlMap.addButtonToTriggerMapping c_PIAltFire IDFMouse IDButton_1 c_CMPushAndHold\n"
    "ControlMap.addKeyToTriggerMapping c_PIReload IDFKeyboard IDKey_R c_CMNonRepetive\n"
    "ControlMap.addKeyToTriggerMapping c_PICrouch IDFKeyboard IDKey_LeftCtrl c_CMPushAndHold\n"
    "ControlMap.addKeyToTriggerMapping c_PILie IDFKeyboard IDKey_Z c_CMNonRepetive\n"
    "ControlMap.addKeyToTriggerMapping c_PIDrop IDFKeyboard IDKey_G c_CMNonRepetive\n"
    "ControlMap.addAxisToAxisMapping c_PIMouseLookX IDFMouse IDAxis_0 0\n"
    "ControlMap.addAxisToAxisMapping c_PIMouseLookY IDFMouse IDAxis_1 0\n"
    "ControlMap.create LandSeaPlayerInputControlMap\n"
    "ControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_W IDKey_S\n"
    "ControlMap.addKeysToAxisMapping c_PIYaw IDFKeyboard IDKey_D IDKey_A\n"
    "ControlMap.addKeysToAxisMapping c_PIPitch IDFKeyboard IDKey_ArrowUp IDKey_ArrowDown\n"
    "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_0 c_CMPushAndHold\n"
    "ControlMap.addButtonToTriggerMapping c_PIAltFire IDFMouse IDButton_1 c_CMPushAndHold\n"
    "ControlMap.addAxisToAxisMapping c_PIMouseLookX IDFMouse IDAxis_0 0\n"
    "ControlMap.addAxisToAxisMapping c_PIMouseLookY IDFMouse IDAxis_1 0\n"
    "ControlMap.create AirPlayerInputControlMap\n"
    "ControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_W IDKey_S\n"
    "ControlMap.addKeysToAxisMapping c_PIYaw IDFKeyboard IDKey_D IDKey_A\n"
    "ControlMap.addKeysToAxisMapping c_PIPitch IDFKeyboard IDKey_ArrowUp IDKey_ArrowDown 1\n"
    "ControlMap.addKeysToAxisMapping c_PIRoll IDFKeyboard IDKey_ArrowRight IDKey_ArrowLeft 1\n"
    "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_0 c_CMPushAndHold\n"
    "ControlMap.addButtonToTriggerMapping c_PIAltFire IDFMouse IDButton_1 c_CMPushAndHold\n"
    "ControlMap.addKeyToTriggerMapping c_PIAltFire IDFKeyboard IDKey_Numpad0 c_CMPushAndHold 1\n"
    "ControlMap.addAxisToAxisMapping c_PIMouseLookX IDFMouse IDAxis_0 0\n"
    "ControlMap.addAxisToAxisMapping c_PIMouseLookY IDFMouse IDAxis_1 0\n"
    "ControlMap.addAxisToAxisMapping c_PIPitch IDFMouse IDAxis_1 0\n"
    "ControlMap.addAxisToAxisMapping c_PIRoll IDFMouse IDAxis_0 0\n"
    "game.setAirMouseSensitivity 0.75\n"
    "game.setAirMouseInvert 1\n";

}  // namespace

Controls::Controls() {
    parse(kDefaults);
    maps["defaultgamecontrolmap"]["c_giingamemenu"].push_back({"enter", ""});
    maps["defaultgamecontrolmap"]["c_gishowscoreboard"].push_back({"tab", ""});
    for (auto& [name, m] : maps) {  // every map: use (E), camera (C), map (M), menu select / seat 1-9, radio F1-F8
        m["c_piuse"].push_back({"e", ""});
        m["c_pitogglecameramode"].push_back({"c", ""});
        m["c_pimap"].push_back({"m", ""});
        for (int i = 1; i <= 9; ++i) m["c_pimenuselect" + std::to_string(i)].push_back({std::to_string(i), ""});
        for (int i = 1; i <= 8; ++i) m["c_piradio" + std::to_string(i)].push_back({"f" + std::to_string(i), ""});
    }
}

void Controls::parse(const std::string& text) {
    std::istringstream lines(text);
    std::string line, map;
    while (std::getline(lines, line)) {
        std::istringstream ws(line);
        std::vector<std::string> a;
        for (std::string w; ws >> w;) a.push_back(w);
        if (a.empty()) continue;
        std::string cmd = low(a[0]);
        if (cmd == "controlmap.create" && a.size() >= 2) map = low(a[1]), maps[map];
        else if (cmd.rfind("game.set", 0) == 0 && a.size() >= 2) {
            for (auto [prefix, m] : {std::pair("game.setinf", "defaultplayerinputcontrolmap"), {"game.setlandsea", "landseaplayerinputcontrolmap"}, {"game.setair", "airplayerinputcontrolmap"}}) {
                float v = static_cast<float>(std::atof(a[1].c_str()));
                if (cmd == std::string(prefix) + "mousesensitivity" && std::isfinite(v)) mouse[m].sensitivity = std::clamp(v, 0.0f, 100.0f);
                if (cmd == std::string(prefix) + "mouseinvert") mouse[m].invert = v != 0;
            }
        } else if (map.empty() || a.size() < 5) continue;
        // input, device, key(s), mode or the negative key; a trailing number picks the second slot (both kept here)
        else if (cmd == "controlmap.addkeystoaxismapping" || cmd == "controlmap.addbuttonstoaxismapping") maps[map][low(a[1])].push_back({key_name(a[3]), key_name(a[4])});
        else if (cmd == "controlmap.addaxistoaxismapping" && low(a[2]) == "idfmouse")
            maps[map][low(a[1])].push_back({key_name(a[3]), "", true, std::atoi(a[4].c_str()) != 0});
        else if ((cmd == "controlmap.addkeyandbuttontoaxismapping" || cmd == "controlmap.addbuttonandkeytoaxismapping") && a.size() >= 6)
            maps[map][low(a[1])].push_back({key_name(a[3]), key_name(a[5])});
        else if (cmd == "controlmap.addaxistotriggermapping" && low(a[3]) == "idfmouse")  // an input for each way it moves
            maps[map][low(a[1])].push_back({key_name(a[4]) + "+", ""}), maps[map][low(a[2])].push_back({key_name(a[4]) + "-", ""});
        else if (cmd == "controlmap.addkeytotriggermapping" || cmd == "controlmap.addbuttontotriggermapping")
            maps[map][low(a[1])].push_back({key_name(a[3]), ""});
    }
}

std::string con_arg(const std::string& body, const std::string& cmd) {
    const std::string lc = low(cmd);
    std::istringstream lines(body);
    for (std::string l; std::getline(lines, l);) {
        size_t at = l.find_first_not_of(" \t");
        if (at == std::string::npos || low(l.substr(at, lc.size())) != lc) continue;
        std::string v = l.substr(at + lc.size());
        if (!v.empty() && (std::isalnum(static_cast<unsigned char>(v[0])) || v[0] == '_')) continue;  // a longer command
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ' || v.back() == '\t' || v.back() == '"')) v.pop_back();
        size_t b = v.find_first_not_of(" \t\"");
        return b == std::string::npos ? std::string() : v.substr(b);
    }
    return "";
}

std::string Controls::player_name(const std::string& game_dir, const std::string& mod) {
    std::string settings = game_dir + "/Mods/" + mod + "/Settings/", text;
    if (!read_file(settings + "Profile.con", text)) return "";
    std::string profile = con_arg(text, "game.setprofile");
    if (profile.empty() || !read_file(settings + "Profiles/" + profile + "/GeneralOptions.con", text)) return "";
    return con_arg(text, "game.setplayername");
}

bool Controls::load(const std::string& game_dir, const std::string& mod) {
    std::string settings = game_dir + "/Mods/" + mod + "/Settings/", root;
    if (!read_file(settings + "Controls.con", root)) return false;
    std::string text = root;
    std::istringstream lines(root);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream ws(line);
        std::string cmd, path;
        if (!(ws >> cmd >> path) || low(cmd) != "run") continue;
        std::replace(path.begin(), path.end(), '\\', '/');
        std::string body;
        if (!read_file(settings + path, body)) {
            std::string l = low(path);
            if (size_t at = l.find("profiles/"); at != std::string::npos)
                if (size_t end = l.find('/', at + 9); end != std::string::npos)
                    read_file(settings + path.substr(0, at) + "Profiles/Default" + path.substr(end), body);
        }
        text += "\n" + body;
    }
    Controls c;
    c.maps.clear(), c.mouse.clear();
    c.parse(text);
    if (c.maps.empty()) return false;
    maps = std::move(c.maps), mouse = std::move(c.mouse);
    return true;
}

float Controls::axis(const std::string& map, const std::string& input, const Down& down, const float motion[2]) const {
    auto m = maps.find(map);
    if (m == maps.end()) return 0;
    auto in = m->second.find(input);
    if (in == m->second.end()) return 0;
    float v = 0;
    auto ms = mouse.find(map);
    for (const Binding& b : in->second) {
        float x = 0;
        if (!b.negative.empty()) x = static_cast<float>(down(b.key)) - static_cast<float>(down(b.negative));
        else if (b.mouse && motion && (b.key == "axis_0" || b.key == "axis_1")) {
            bool y = b.key == "axis_1";
            x = motion[y] * (b.invert != (y && ms != mouse.end() && ms->second.invert) ? -1.0f : 1.0f);
        }
        if (std::fabs(x) > std::fabs(v)) v = x;
    }
    return v;
}

float Controls::scale(const std::string& map) const {
    auto m = mouse.find(map);
    return 5 * (m == mouse.end() ? Mouse{} : m->second).sensitivity + 0.1f;
}

bool Controls::held(const std::string& map, const std::string& input, const Down& down) const {
    auto m = maps.find(map);
    if (m == maps.end()) return false;
    auto in = m->second.find(input);
    if (in == m->second.end()) return false;
    return std::any_of(in->second.begin(), in->second.end(), [&](const Binding& b) { return !b.mouse && b.negative.empty() && down(b.key); });
}

namespace {

// What each number of the menu is in the files: the page's file, the input (c_PI..., or c_GI... in Common.con's game map)
// and which way of it: 0 a trigger, 1 and -1 the two of an axis, 2 and -2 those of the wheel's next and previous.
// The numbers are the menu's own; which input each is: by their names and the Default profile's keys.
struct Action {
    int number, page;
    const char *input, *game;  // game: c_GI... of the same key, "" none
    int way = 0;
    bool held = false;  // c_CMPushAndHold, else c_CMNonRepetive
};
const std::vector<Action> kTable = {
    {0, 0, "Use", "", 0, true}, {1, 0, "MenuSelect9", ""}, {2, 0, "SayAll", "SayAll"}, {3, 0, "SayTeam", "SayTeam"},
    {4, 0, "CameraMode1", ""}, {5, 0, "CameraMode2", ""}, {42, 0, "CameraMode3", ""}, {61, 0, "CameraMode4", ""},  // by the rows they are on, not their names
    {56, 0, "Map", ""}, {57, 0, "ZoomMap", ""}, {58, 0, "ShowScoreBoard", "ShowScoreBoard", 0, true}, {60, 0, "", "InGameMenu"},
    {64, 0, "", "TogglePause"}, {65, 0, "ToolTip", "ToolTip"}, {66, 0, "ToggleCameraMode", ""}, {68, 0, "ScreenShot", "ScreenShot"},
    {69, 0, "Radio1", ""}, {70, 0, "Radio2", ""}, {71, 0, "Radio3", ""}, {72, 0, "Radio4", ""},
    {73, 0, "Radio5", ""}, {74, 0, "Radio6", ""}, {75, 0, "Radio7", ""}, {76, 0, "Radio8", ""},
    {80, 0, "ShowMapVote", "ShowMapVote", 0, true}, {81, 0, "VoteYes", ""}, {82, 0, "VoteNo", ""},
    {6, 1, "Throttle", "", 1}, {7, 1, "Throttle", "", -1}, {8, 1, "Yaw", "", 1}, {9, 1, "Yaw", "", -1},
    {10, 1, "Action", ""}, {11, 1, "Walk", "", 0, true}, {13, 1, "Fire", "", 0, true}, {14, 1, "Reload", ""}, {15, 1, "AltFire", "", 0, true},
    {16, 1, "NextItem", "", 2}, {17, 1, "PrevItem", "", -2}, {18, 1, "MenuSelect1", ""}, {19, 1, "MenuSelect2", ""}, {20, 1, "MenuSelect3", ""},
    {21, 1, "MenuSelect4", ""}, {22, 1, "MenuSelect5", ""}, {23, 1, "MenuSelect6", ""}, {24, 1, "Crouch", "", 0, true}, {25, 1, "Lie", ""}, {59, 1, "Drop", ""},
    {26, 2, "Throttle", "", 1}, {27, 2, "Throttle", "", -1}, {28, 2, "Yaw", "", 1}, {29, 2, "Yaw", "", -1}, {30, 2, "Pitch", "", 1}, {31, 2, "Pitch", "", -1},
    {34, 2, "AltFire", "", 0, true}, {35, 2, "MenuSelect1", ""}, {36, 2, "MenuSelect2", ""}, {37, 2, "MenuSelect3", ""}, {38, 2, "MenuSelect4", ""},
    {39, 2, "MenuSelect5", ""}, {40, 2, "MenuSelect6", ""}, {62, 2, "Fire", "", 0, true},
    {43, 3, "Throttle", "", 1}, {44, 3, "Throttle", "", -1}, {45, 3, "Yaw", "", 1}, {46, 3, "Yaw", "", -1}, {47, 3, "Pitch", "", 1}, {48, 3, "Pitch", "", -1},
    {49, 3, "Roll", "", 1}, {50, 3, "Roll", "", -1}, {51, 3, "AltFire", "", 0, true}, {53, 3, "MenuSelect1", ""}, {54, 3, "MenuSelect2", ""}, {55, 3, "MenuSelect3", ""},
    {77, 3, "MenuSelect4", ""}, {78, 3, "MenuSelect5", ""}, {79, 3, "MenuSelect6", ""}, {63, 3, "Fire", "", 0, true}, {67, 3, "MouseLook", "", 0, true}};
const char* const kGameMap = "defaultGameControlMap";
const char* const kPlayerMap[4] = {"defaultPlayerInputControlMap", "defaultPlayerInputControlMap", "LandSeaPlayerInputControlMap", "AirPlayerInputControlMap"};

const Action* action(int number) {
    const auto a = std::find_if(kTable.begin(), kTable.end(), [&](const Action& x) { return x.number == number; });
    return a == kTable.end() ? nullptr : &*a;
}

const Action* partner(const Action& a) {
    const auto b = std::find_if(kTable.begin(), kTable.end(), [&](const Action& x) { return a.way && x.page == a.page && x.way == -a.way && (std::abs(a.way) == 2 || !std::strcmp(x.input, a.input)); });
    return b == kTable.end() ? nullptr : &*b;
}

bool is_axis(const std::string& key) { return key.find("_IDAxis_") != std::string::npos; }

std::string prefix_of(const std::string& device) {
    const std::string d = low(device);
    return d == "idfmouse" ? "Mouse_" : d.rfind("idfgamecontroller", 0) == 0 ? "Joystick_" : "";
}

// A key's device and name in the files
std::pair<std::string, std::string> in_file(const std::string& key) {
    if (key.rfind("Mouse_", 0) == 0) return {"IDFMouse", key.substr(6)};
    if (key.rfind("Joystick_", 0) == 0) return {"IDFGameController_0", key.substr(9)};
    return {"IDFKeyboard", key};
}

std::vector<std::string> words_of(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> a;
    for (std::string w; in >> w;) a.push_back(w);
    return a;
}

}  // namespace

bool KeyMap::paired(int number) {
    const Action* a = action(number);
    return a && std::abs(a->way) == 1;
}

void KeyMap::load(const std::string files[4]) {
    *this = {};
    for (int page = 0; page < 4; ++page) {
        std::istringstream in(files[page]);
        bool game = false;
        for (std::string line; std::getline(in, line);) {
            const std::vector<std::string> a = words_of(line);
            if (a.empty()) continue;
            const std::string cmd = low(a[0]);
            if (cmd == "controlmap.create") game = a.size() > 1 && low(a[1]) == low(kGameMap);
            if (cmd.rfind("controlmap.add", 0) != 0 || a.size() < 5) continue;
            // the input's two ways, or a trigger's one; the number at the end tells an alternate
            const auto put = [&](const std::string& input, int way, const std::string& key, size_t args, bool inverted = false) {
                for (const Action& x : kTable) {
                    const bool of_game = !*x.input;
                    if (x.page != page || of_game != game || (std::abs(x.way) == 1 ? x.way : 0) != way || low(input) != low((game ? "c_GI" : "c_PI") + std::string(game ? x.game : x.input))) continue;
                    const bool alternate = a.size() > args && std::atoi(a[args].c_str()) != 0;
                    keys[alternate][x.number] = key, inverted_[alternate][x.number] = inverted;
                }
            };
            if (cmd == "controlmap.addkeytotriggermapping" || cmd == "controlmap.addbuttontotriggermapping") put(a[1], 0, prefix_of(a[2]) + a[3], 5);
            else if (cmd == "controlmap.addkeystoaxismapping" || cmd == "controlmap.addbuttonstoaxismapping")
                put(a[1], 1, prefix_of(a[2]) + a[3], 5), put(a[1], -1, prefix_of(a[2]) + a[4], 5);
            else if ((cmd == "controlmap.addkeyandbuttontoaxismapping" || cmd == "controlmap.addbuttonandkeytoaxismapping") && a.size() >= 6)
                put(a[1], 1, prefix_of(a[2]) + a[3], 6), put(a[1], -1, prefix_of(a[4]) + a[5], 6);
            else if (cmd == "controlmap.addaxistoaxismapping")
                for (int way : {1, -1}) put(a[1], way, prefix_of(a[2]) + a[3], 5, std::atoi(a[4].c_str()) != 0);
            else if (cmd == "controlmap.addaxistotriggermapping" && low(a[3]) == "idfmouse") put(a[1], 0, "MWheelUp", 5), put(a[2], 0, "MWheelDown", 5);
        }
    }
}

std::string KeyMap::saved(int file, const std::string& old) const {
    // the lines of a control map: the actions of the page, and in every file the common ones
    const auto lines = [&](bool game) {
        std::string out;
        std::vector<std::string> wheel[2][2];
        const auto line = [&](const std::string& what, const std::string& rest, bool alternate) { out += "ControlMap." + what + "Mapping " + rest + (alternate ? " 1\n" : "\n"); };
        for (const int page : {file, 0}) {
            for (const Action& a : kTable) {
                const std::string input = game ? a.game : a.input, name = (game ? "c_GI" : "c_PI") + input;
                if (a.page != page || input.empty()) continue;
                for (const bool alt : {false, true}) {
                    const std::string& key = keys[alt][a.number];
                    const auto [device, id] = in_file(key);
                    if (key.empty()) continue;
                    if (std::abs(a.way) == 1) {
                        if (a.way < 0) continue;  // written with the other way; half an axis is not, as in the original
                        const std::string& back = keys[alt][partner(a)->number];
                        const auto [device2, id2] = in_file(back);
                        if (back.empty() || key.rfind("MWheel", 0) == 0 || back.rfind("MWheel", 0) == 0 || (is_axis(key) && key != back)) continue;
                        if (is_axis(key)) line("addAxisToAxis", name + " " + device + " " + id + (inverted_[alt][a.number] ? " 1" : " 0"), alt);
                        else if (device == device2) line(device == "IDFKeyboard" ? "addKeysToAxis" : "addButtonsToAxis", name + " " + device + " " + id + " " + id2, alt);
                        else line(device == "IDFKeyboard" ? "addKeyAndButtonToAxis" : "addButtonAndKeyToAxis", name + " " + device + " " + id + " " + device2 + " " + id2, alt);
                    } else if (key.rfind("MWheel", 0) == 0) wheel[alt][key == "MWheelDown"].push_back(name);
                    else if (!is_axis(key)) line(device == "IDFKeyboard" ? "addKeyToTrigger" : "addButtonToTrigger", name + " " + device + " " + id + (a.held ? " c_CMPushAndHold" : " c_CMNonRepetive"), alt);
                }
            }
            if (file == 0) break;
        }
        for (const bool alt : {false, true})  // both ways of the wheel share a line
            for (size_t i = 0; i < std::max(wheel[alt][0].size(), wheel[alt][1].size()); ++i)
                line("addAxisToTrigger", (i < wheel[alt][0].size() ? wheel[alt][0][i] : "c_PINone") + " " + (i < wheel[alt][1].size() ? wheel[alt][1][i] : "c_PINone") + " IDFMouse IDAxis_2", alt);
        return out;
    };
    const auto ours = [&](std::string input, bool game) {
        input = low(input);
        return input == "c_pinone" || std::any_of(kTable.begin(), kTable.end(), [&](const Action& a) {
            const std::string name = game ? a.game : a.input;
            return (a.page == file || a.page == 0) && !name.empty() && input == low((game ? "c_GI" : "c_PI") + name);
        });
    };
    std::istringstream in(old);
    std::string out, map;
    bool put[2] = {file != 0, false};  // the game's map (Common.con's only), the player's
    for (std::string line; std::getline(in, line);) {
        const std::vector<std::string> a = words_of(line);
        const std::string cmd = a.empty() ? "" : low(a[0]);
        if (cmd == "controlmap.create" && a.size() > 1) {
            map = low(a[1]), out += line + "\n";
            for (const bool player : {false, true})
                if (map == low(player ? kPlayerMap[file] : kGameMap) && !put[player]) out += lines(!player), put[player] = true;
        } else if (cmd.rfind("controlmap.add", 0) != 0 || a.size() < 2 || !ours(a[1], map == low(kGameMap))) out += line + "\n";
    }
    for (const bool player : {false, true})
        if (!put[player]) out += std::string("\nControlMap.create ") + (player ? kPlayerMap[file] : kGameMap) + "\n" + lines(!player);
    return out;
}

void KeyMap::set(int number, bool alternate, const std::string& key) {
    const Action* a = action(number);
    if (!a) return;
    const Action* other = std::abs(a->way) == 1 ? partner(*a) : nullptr;
    if (is_axis(key) && !other) return;  // ours: the original binds it, and then nothing reads it
    const auto one = [&](int n, const std::string& k) {
        const bool alt = alternate && !keys[0][n].empty();
        keys[alt][n] = k, inverted_[alt][n] = false;
        if (keys[0][n] == keys[1][n]) keys[1][n].clear();
    };
    if (other && is_axis(keys[alternate][number])) keys[alternate][other->number].clear();
    one(number, key);
    if (is_axis(key)) one(other->number, key);
}

void KeyMap::conflicts(int tab, bool out[2][kActions]) const {
    std::fill(&out[0][0], &out[0][0] + 2 * kActions, false);
    for (int page = 1; page < 4; ++page) {
        if (tab > 1 && page != tab - 1) continue;
        for (const Action& a : kTable)
            for (const Action& b : kTable) {
                if (&a == &b || (a.page && a.page != page) || (b.page && b.page != page) || (tab == 1 && a.page && b.page)) continue;
                for (const bool i : {false, true})
                    for (const bool j : {false, true})
                        if (!keys[i][a.number].empty() && keys[i][a.number] == keys[j][b.number] && !(is_axis(keys[i][a.number]) && partner(a) == &b)) out[i][a.number] = out[j][b.number] = true;
            }
    }
}

}  // namespace obf
