// Key bindings from the original's ControlMap scripts (Settings/Controls.con and the profile files it runs).
// Spec: docs/formats/con.md (Controls)
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace obf {

class Controls {
public:
    // One binding: a key or mouse button name, lower case without its ID prefix ("w", "arrowup", "button_0"); axes
    // have the key for +1 and for -1.
    // shortcut: the trigger mode (c_CMPushAndHold / c_CMNonRepetive) is not kept; the caller decides which inputs
    // act once per press.
    struct Binding {
        std::string key, negative;
    };
    // map name -> input (c_PIThrottle...) -> bindings, all lower case
    std::map<std::string, std::map<std::string, std::vector<Binding>>> maps;

    Controls();  // the retail default bindings the engine uses
    void parse(const std::string& text);  // ControlMap.create / addKeysToAxisMapping / add*ToTriggerMapping; other lines ignored
    // <game_dir>/Mods/<mod>/Settings/Controls.con, following its run lines (a missing profile file is taken from
    // Profiles/Default). Replaces the defaults; false (defaults kept) when the file is missing or binds nothing.
    bool load(const std::string& game_dir, const std::string& mod);

    using Down = std::function<bool(const std::string& key)>;
    float axis(const std::string& map, const std::string& input, const Down& down) const;  // -1..1
    bool held(const std::string& map, const std::string& input, const Down& down) const;
};

}  // namespace obf
