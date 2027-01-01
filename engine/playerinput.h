// What the player presses, turned into the game's input: the keys and mouse of Controls and the touch screen's Pad
// together, and what acts once per press. Knows nothing of SDL: the window says which keys are down.
#pragma once

#include <map>
#include <string>

#include "controls.h"
#include "game.h"
#include "touch.h"

namespace obf {

class PlayerInput {
public:
    Controls controls;
    std::map<std::string, bool> was_held;  // inputs that act once per press

    struct Keys {  // the window's own, beside the game's
        bool scores = false;  // held: the scoreboard
        bool map = false, menu = false, next_seat = false;  // pressed this frame: the large map, the spawn screen, another seat
    };
    // A frame's input on a control map. mouse: counts moved, right and down; toggle_view: a key of the window's pressed.
    GameInput read(const std::string& map, const Controls::Down& down, const touch::Pad& pad, const float mouse[2], float dt, bool dead, bool toggle_view, Keys& keys);

private:
    bool stays_low_ = false;  // the touch screen's CROUCH
    float mouse_dt_ = 0, mouse_sum_[2] = {}, mouse_rate_[2] = {};
};

}  // namespace obf
