#include "touch.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace touch {

const Pad::Finger* Pad::on_stick() const {
    for (const auto& [id, f] : fingers_)
        if (f.stick) return &f;
    return nullptr;
}

std::array<float, 2> Pad::centre(const std::string& name, float x, float y) const {
    if (const auto it = moved.find(name); it != moved.end()) x = it->second[0], y = it->second[1];
    return {std::clamp(x < 0 ? w_ + x * h_ : x * h_, 0.0f, w_), std::clamp(y < 0 ? h_ + y * h_ : y * h_, 0.0f, h_)};
}

std::string Pad::layout() const {
    std::ostringstream out;
    for (const auto& [name, at] : moved) out << at[0] << ' ' << at[1] << ' ' << name << '\n';
    return out.str();
}

void Pad::layout(const std::string& text) {
    moved.clear();
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::array<float, 2> at{};
        std::string name;
        if (words >> at[0] >> at[1] && std::getline(words >> std::ws, name)) moved[name] = at;
    }
}

void Pad::down(long long finger, float x, float y) {
    Finger f{false, "", "", x, y, x, y};
    float best = 1.25f;  // a thumb may miss by a quarter of the radius; the nearest wins
    bool fixed = false;
    for (const Button& b : buttons) {
        const auto c = centre(b.name, b.x, b.y);
        if (const float d = std::hypot(x - c[0], y - c[1]) / (b.r * h_); d < best) best = d, f.button = b.name, fixed = b.fixed;
    }
    if (editing && !fixed) {
        const auto c = centre("stick", stick_x, stick_y);
        f.dragged = std::hypot(x - c[0], y - c[1]) / (stick_r * h_) < std::min(best, 1.0f) ? "stick" : f.button;
        f.button.clear();
        fingers_[finger] = f;
        return;
    }
    if (f.button.empty()) f.stick = x < w_ / 2 && !on_stick();
    else tapped_.insert(f.button);
    fingers_[finger] = f;
}

void Pad::move(long long finger, float x, float y) {
    const auto it = fingers_.find(finger);
    if (it == fingers_.end()) return;
    Finger& f = it->second;
    if (!f.dragged.empty()) {
        const Button* b = nullptr;
        for (const Button& i : buttons)
            if (i.name == f.dragged) b = &i;
        auto c = b ? centre(b->name, b->x, b->y) : centre("stick", stick_x, stick_y);
        c = {std::clamp(c[0] + x - f.x, 0.0f, w_ - 1), std::clamp(c[1] + y - f.y, 0.0f, h_ - 1)};
        // kept from the nearer edge, so that it stays under the same thumb on another screen
        moved[f.dragged] = {(c[0] < w_ / 2 ? c[0] : c[0] - w_) / h_, (c[1] < h_ / 2 ? c[1] : c[1] - h_) / h_};
    } else if (!f.stick && !editing) look_[0] += (x - f.x) / h_, look_[1] += (y - f.y) / h_;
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
    const auto rest = f ? std::array<float, 2>{f->from_x, f->from_y} : centre("stick", stick_x, stick_y);
    const float r = stick_r * h_;
    float dx = f ? f->x - rest[0] : 0, dy = f ? f->y - rest[1] : 0;
    if (const float d = std::hypot(dx, dy); d > r) dx *= r / d, dy *= r / d;
    out.push_back({rest[0], rest[1], r, 0.35f, ""});
    out.push_back({rest[0] + dx, rest[1] + dy, r * 0.45f, f ? 0.8f : 0.5f, ""});
    for (const Button& b : buttons) {
        const auto c = centre(b.name, b.x, b.y);
        out.push_back({c[0], c[1], b.r * h_, held(b.name) || editing ? 0.9f : 0.5f, b.label});
    }
    return out;
}

}  // namespace touch
