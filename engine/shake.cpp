#include "shake.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace obf {

std::map<std::string, ShakeState> shake_states(const std::vector<std::pair<std::string, std::vector<std::string>>>& calls) {
    std::map<std::string, ShakeState> out;
    std::string cur;
    static const std::string kSet = "setcamerashake";
    for (const auto& [method, args] : calls) {
        if ((method == "createstate" || method == "setactivestate") && !args.empty()) {
            cur = args[0];
            for (char& c : cur) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (method.rfind(kSet, 0) != 0 || args.size() < 2) continue;
        const int n = std::atoi(args[0].c_str());
        if (n < 0 || n > 2) continue;
        const auto num = [&](size_t i) {
            const float f = i < args.size() ? static_cast<float>(std::atof(args[i].c_str())) : 0;
            return std::isfinite(f) ? f : 0.0f;
        };
        ShakeSlot& s = out[cur].slot[n];
        const std::string what = method.substr(kSet.size());
        float* wave = what == "pitch" ? s.turn[0] : what == "yaw" ? s.turn[1] : what == "roll" ? s.turn[2]
                    : what == "leftright" ? s.shift[0] : what == "updown" ? s.shift[1] : what == "inout" ? s.shift[2] : nullptr;
        if (what == "timetoshake") {
            s.time = num(1);  // alone it does not turn the slot on
            continue;
        }
        if (wave) wave[0] = num(1), wave[1] = num(2);
        else if (what == "fadein") s.fade_in = num(1);
        else if (what == "fadeout") s.fade_out = num(1);
        else if (what == "minfactor") s.least = num(1);
        else continue;
        s.on = true;
    }
    return out;
}

void Shaker::set(const std::string& state) {
    left_ = -1;
    if (state != state_) state_ = state, share_ = 0, rising_ = true, slot_ = 0;
}

bool Shaker::add(const std::map<std::string, ShakeState>& states, float dt, ViewShake& out) {
    const auto it = states.find(state_);
    if (it == states.end() || slot_ < 0) return false;
    if (slot_ > 2 || !it->second.slot[slot_].on) {
        t_ = 0, slot_ = -1;
        return false;
    }
    const ShakeSlot& s = it->second.slot[slot_];
    t_ += dt;
    if (s.time > 0) {
        left_ = (left_ < 0 ? s.time : left_) - dt;
        if (left_ <= 0) {
            t_ = 0, slot_ = -1;
            return false;
        }
    }
    if (rising_) {
        share_ = s.fade_in > 0 ? std::min(1.0f, share_ + s.fade_in * dt) : 1;
        rising_ = share_ < 1;
    } else if (s.fade_out > 0) {
        share_ -= s.fade_out * dt;
        if (share_ < 0.001f) share_ = 0, ++slot_, rising_ = true;
    }
    share_ = std::max(share_, s.least);
    for (int i = 0; i < 3; ++i) {
        out.turn[i] += share_ * s.turn[i][0] * std::sin(t_ * s.turn[i][1]);
        out.shift[i] += share_ * s.shift[i][0] * std::sin(t_ * s.shift[i][1]);
    }
    return true;
}

}  // namespace obf
