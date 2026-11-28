#include "controls.h"

#include <algorithm>
#include <cctype>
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
    "ControlMap.addKeyToTriggerMapping c_PIReload IDFKeyboard IDKey_R c_CMNonRepetive\n"
    "ControlMap.addKeyToTriggerMapping c_PICrouch IDFKeyboard IDKey_LeftCtrl c_CMPushAndHold\n"
    "ControlMap.addKeyToTriggerMapping c_PILie IDFKeyboard IDKey_Z c_CMNonRepetive\n"
    "ControlMap.addKeyToTriggerMapping c_PIDrop IDFKeyboard IDKey_G c_CMNonRepetive\n"
    "ControlMap.create LandSeaPlayerInputControlMap\n"
    "ControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_W IDKey_S\n"
    "ControlMap.addKeysToAxisMapping c_PIYaw IDFKeyboard IDKey_D IDKey_A\n"
    "ControlMap.addKeysToAxisMapping c_PIPitch IDFKeyboard IDKey_ArrowUp IDKey_ArrowDown\n"
    "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_0 c_CMPushAndHold\n"
    "ControlMap.addButtonToTriggerMapping c_PIAltFire IDFMouse IDButton_1 c_CMPushAndHold\n"
    "ControlMap.create AirPlayerInputControlMap\n"
    "ControlMap.addKeysToAxisMapping c_PIThrottle IDFKeyboard IDKey_W IDKey_S\n"
    "ControlMap.addKeysToAxisMapping c_PIYaw IDFKeyboard IDKey_D IDKey_A\n"
    "ControlMap.addKeysToAxisMapping c_PIPitch IDFKeyboard IDKey_ArrowUp IDKey_ArrowDown 1\n"
    "ControlMap.addKeysToAxisMapping c_PIRoll IDFKeyboard IDKey_ArrowRight IDKey_ArrowLeft 1\n"
    "ControlMap.addButtonToTriggerMapping c_PIFire IDFMouse IDButton_0 c_CMPushAndHold\n"
    "ControlMap.addButtonToTriggerMapping c_PIAltFire IDFMouse IDButton_1 c_CMPushAndHold\n"
    "ControlMap.addKeyToTriggerMapping c_PIAltFire IDFKeyboard IDKey_Numpad0 c_CMPushAndHold 1\n";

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
        else if (map.empty() || a.size() < 5) continue;
        // input, device, key(s), mode or the negative key; a trailing number picks the second slot (both kept here)
        else if (cmd == "controlmap.addkeystoaxismapping") maps[map][low(a[1])].push_back({key_name(a[3]), key_name(a[4])});
        else if (cmd == "controlmap.addkeytotriggermapping" || cmd == "controlmap.addbuttontotriggermapping")
            maps[map][low(a[1])].push_back({key_name(a[3]), ""});
    }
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
    c.maps.clear();
    c.parse(text);
    if (c.maps.empty()) return false;
    maps = std::move(c.maps);
    return true;
}

float Controls::axis(const std::string& map, const std::string& input, const Down& down) const {
    auto m = maps.find(map);
    if (m == maps.end()) return 0;
    auto in = m->second.find(input);
    if (in == m->second.end()) return 0;
    float v = 0;
    for (const Binding& b : in->second)
        if (!b.negative.empty()) v += static_cast<float>(down(b.key)) - static_cast<float>(down(b.negative));
    return std::clamp(v, -1.0f, 1.0f);
}

bool Controls::held(const std::string& map, const std::string& input, const Down& down) const {
    auto m = maps.find(map);
    if (m == maps.end()) return false;
    auto in = m->second.find(input);
    if (in == m->second.end()) return false;
    return std::any_of(in->second.begin(), in->second.end(), [&](const Binding& b) { return b.negative.empty() && down(b.key); });
}

}  // namespace obf
