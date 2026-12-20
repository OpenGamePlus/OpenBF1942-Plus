#include "controls.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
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
    for (auto& [name, m] : maps) {  // every map: use (E), menu select / seat 1-9, radio F1-F8
        m["c_piuse"].push_back({"e", ""});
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
        else if (cmd == "controlmap.addkeystoaxismapping") maps[map][low(a[1])].push_back({key_name(a[3]), key_name(a[4])});
        else if (cmd == "controlmap.addaxistoaxismapping" && low(a[2]) == "idfmouse")
            maps[map][low(a[1])].push_back({key_name(a[3]), "", true, std::atoi(a[4].c_str()) != 0});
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

}  // namespace obf
