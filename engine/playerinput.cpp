#include "playerinput.h"

#include <algorithm>

namespace obf {

GameInput PlayerInput::read(const std::string& map, const Controls::Down& down, const touch::Pad& pad, const float mouse[2], float dt, bool dead, bool toggle_view, Keys& keys) {
    // The mouse as the original's 30 Hz input reads it: counts x 0.001 x scale / seconds of the tick.
    mouse_dt_ += dt, mouse_sum_[0] += mouse[0], mouse_sum_[1] += mouse[1];
    if (mouse_dt_ >= 1.0f / 30) {
        for (int i = 0; i < 2; ++i) mouse_rate_[i] = mouse_sum_[i] * 0.001f * controls.scale(map) / mouse_dt_, mouse_sum_[i] = 0;
        mouse_dt_ = 0;
    }
    const auto axis = [&](const char* input, float most = 1) { return std::clamp(controls.axis(map, input, down, mouse_rate_), -most, most); };
    const auto held = [&](const std::string& input) { return controls.held(map, input, down) || pad.held(input); };
    const auto always = [&](const std::string& input) { return controls.held("defaultgamecontrolmap", input, down) || pad.held(input); };  // whatever the map
    const auto once = [&](const std::string& input, bool h) {  // once per press (c_CMNonRepetive)
        const bool was = was_held[input];
        return was_held[input] = h, h && !was;
    };
    const auto pressed = [&](const std::string& input) { return once(input, held(input)); };
    GameInput in;
    in.throttle = in.forward = std::clamp(axis("c_pithrottle") + pad.stick()[1], -1.0f, 1.0f);
    in.yaw = in.right = std::clamp(axis("c_piyaw") + pad.stick()[0], -1.0f, 1.0f);
    in.pitch = axis("c_pipitch", 16), in.roll = axis("c_piroll");
    in.look_x = axis("c_pimouselookx", 16), in.look_y = axis("c_pimouselooky", 16);  // mouse right / down = +
    in.jump = held("c_piaction"), in.slow = held("c_piwalk"), in.use = pressed("c_piuse"), in.reload = held("c_pireload");
    in.crouch = held("c_picrouch"), in.prone = pressed("c_pilie"), in.view = pressed("c_pitogglecameramode") || toggle_view;
    for (int n = 0; n < 9; ++n)  // on foot a kit weapon, in a vehicle a seat (as the original's c_PIMenuSelect)
        if (pressed("c_pimenuselect" + std::to_string(n + 1))) in.select = in.seat = n;
    for (int n = 0; n < 8; ++n)
        if (pressed("c_piradio" + std::to_string(n + 1))) in.radio = n;
    in.wheel = held("c_pinextitem") || pressed("next weapon") ? 1 : held("c_piprevitem") ? -1 : 0;
    if (pressed("crouch")) stays_low_ = !stays_low_;
    stays_low_ = stays_low_ && !in.jump && !in.prone && !dead;
    in.crouch = in.crouch || stays_low_;
    in.fire = held("c_pifire"), in.alt_fire = held("c_pialtfire");
    keys.next_seat = pressed("next seat"), keys.map = pressed("c_pimap");
    keys.scores = held("c_pishowscoreboard") || always("c_gishowscoreboard");
    keys.menu = once("c_giingamemenu", always("c_giingamemenu"));
    return in;
}

}  // namespace obf
