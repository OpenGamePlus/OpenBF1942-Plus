#include "touch.h"

#include <algorithm>
#include <cmath>

namespace touch {

const Pad::Finger* Pad::on_stick() const {
    for (const auto& [id, f] : fingers_)
        if (f.stick) return &f;
    return nullptr;
}

void Pad::down(long long finger, float x, float y) {
    Finger f{false, "", x, y, x, y};
    float best = 1.25f;  // a thumb may miss by a quarter of the radius; the nearest wins
    for (const Button& b : buttons) {
        const auto c = centre(b.x, b.y);
        if (const float d = std::hypot(x - c[0], y - c[1]) / (b.r * h_); d < best) best = d, f.button = b.name;
    }
    if (f.button.empty()) f.stick = x < w_ / 2 && !on_stick();
    else tapped_.insert(f.button);
    fingers_[finger] = f;
}

void Pad::move(long long finger, float x, float y) {
    const auto it = fingers_.find(finger);
    if (it == fingers_.end()) return;
    Finger& f = it->second;
    if (!f.stick) look_[0] += (x - f.x) / h_, look_[1] += (y - f.y) / h_;
    f.x = x, f.y = y;
}

void Pad::up(long long finger) { fingers_.erase(finger); }

void Pad::release() { fingers_.clear(), next_frame(); }

void Pad::next_frame() { tapped_.clear(), look_ = {}; }

bool Pad::held(const std::string& name) const {
    return tapped_.count(name) || std::any_of(fingers_.begin(), fingers_.end(), [&](const auto& f) { return f.second.button == name; });
}

std::array<float, 2> Pad::stick() const {
    const Finger* f = on_stick();
    if (!f) return {0, 0};
    float v[2] = {(f->x - f->from_x) / (stick_r * h_), (f->from_y - f->y) / (stick_r * h_)};
    for (float& a : v) a = std::fabs(a) < 0.15f ? 0 : std::clamp(a, -1.0f, 1.0f);  // a resting thumb trembles
    return {v[0], v[1]};
}

std::vector<Disc> Pad::discs() const {
    std::vector<Disc> out;
    const Finger* f = on_stick();
    const auto rest = f ? std::array<float, 2>{f->from_x, f->from_y} : centre(stick_x, stick_y);
    const float r = stick_r * h_;
    float dx = f ? f->x - rest[0] : 0, dy = f ? f->y - rest[1] : 0;
    if (const float d = std::hypot(dx, dy); d > r) dx *= r / d, dy *= r / d;
    out.push_back({rest[0], rest[1], r, 0.35f, ""});
    out.push_back({rest[0] + dx, rest[1] + dy, r * 0.45f, f ? 0.8f : 0.5f, ""});
    for (const Button& b : buttons) {
        const auto c = centre(b.x, b.y);
        out.push_back({c[0], c[1], b.r * h_, held(b.name) ? 0.9f : 0.5f, b.label});
    }
    return out;
}

}  // namespace touch
