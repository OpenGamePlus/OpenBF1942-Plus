// Key bindings from the original's ControlMap scripts (Settings/Controls.con and the profile files it runs).
// Spec: docs/formats/conscript.md (Controls)
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace obf {

// The argument of the first line starting with cmd (case ignored), to the end of the line, quotes and blanks trimmed;
// "" when no line has it. ("game.setProfile \"Mine\"" -> Mine)
std::string con_arg(const std::string& body, const std::string& cmd);

class Controls {
public:
    // One binding: a key or mouse button name, lower case without its ID prefix ("w", "arrowup", "button_0"); axes
    // have the key for +1 and for -1.
    // shortcut: the trigger mode (c_CMPushAndHold / c_CMNonRepetive) is not kept; the caller decides which inputs
    // act once per press.
    struct Binding {
        std::string key, negative;
        bool mouse = false, invert = false;  // addAxisToAxisMapping on the mouse: key is "axis_0" (x) or "axis_1" (y)
    };
    struct Mouse {
        float sensitivity = 0.25f;  // game.set<Inf / LandSea / Air>MouseSensitivity
        bool invert = false;        // ...MouseInvert: the y axis
    };
    std::map<std::string, Mouse> mouse;  // by control map
    // map name -> input (c_PIThrottle...) -> bindings, all lower case
    std::map<std::string, std::map<std::string, std::vector<Binding>>> maps;

    Controls();  // the retail default bindings the engine uses
    void parse(const std::string& text);  // ControlMap.create / addKeysToAxisMapping / add*ToTriggerMapping; other lines ignored
    // <game_dir>/Mods/<mod>/Settings/Controls.con, following its run lines (a missing profile file is taken from
    // Profiles/Default). Replaces the defaults; false (defaults kept) when the file is missing or binds nothing.
    bool load(const std::string& game_dir, const std::string& mod);
    // The profile's player name: Settings/Profile.con game.setProfile "<p>", then Profiles/<p>/GeneralOptions.con
    // game.setPlayerName <name> (quotes dropped); empty when either is missing.
    static std::string player_name(const std::string& game_dir, const std::string& mod);

    using Down = std::function<bool(const std::string& key)>;
    // Of the input's bindings the one furthest from 0: keys -1..1, the mouse as given (motion[0] x, [1] y, see scale()).
    float axis(const std::string& map, const std::string& input, const Down& down, const float motion[2] = nullptr) const;
    // The factor on both mouse axes (the original's Controls::setMouse): 5 x sensitivity + 0.1.
    float scale(const std::string& map) const;
    bool held(const std::string& map, const std::string& input, const Down& down) const;
};

}  // namespace obf
