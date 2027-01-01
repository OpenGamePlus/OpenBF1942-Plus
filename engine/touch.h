// On-screen controls for a touch screen: a stick under the left thumb, buttons, and the rest of the screen to look
// round. Knows nothing of the game, of SDL or of OpenGL: give it the fingers, ask it what is held, draw its discs.
// To use it elsewhere copy touch.h and touch.cpp.
#pragma once

#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace touch {

struct Button {
    std::string name, label;  // what held() is asked, and what the screen shows
    float x, y, r;            // centre and radius in screen heights; x < 0 from the right edge, y < 0 from the bottom
};

struct Disc {  // to draw, in pixels
    float x, y, r, alpha;
    std::string label;
};

class Pad {
public:
    std::vector<Button> buttons;           // may change at any time: a finger keeps the button it went down on
    float stick_x = 0.34f, stick_y = -0.36f, stick_r = 0.17f;  // where the stick rests, as a button

    void size(float w, float h) { w_ = w, h_ = h; }  // pixels
    // A finger by its number, in pixels. Left of the middle, off the buttons, it takes the stick, which centres on it.
    void down(long long finger, float x, float y);
    void move(long long finger, float x, float y);
    void up(long long finger);
    void release();    // all of them, as when another screen takes the fingers
    void next_frame();  // after the frame's questions: forgets its taps and its look

    bool held(const std::string& name) const;  // a tap shorter than a frame counts in that frame
    std::array<float, 2> stick() const;        // right and up, each -1 to 1
    std::array<float, 2> look() const { return look_; }  // moved this frame, right and down, in screen heights; a button's finger looks too
    std::vector<Disc> discs() const;

private:
    struct Finger {
        bool stick = false;
        std::string button;
        float x, y, from_x, from_y;
    };
    std::array<float, 2> centre(float x, float y) const { return {x < 0 ? w_ + x * h_ : x * h_, y < 0 ? h_ + y * h_ : y * h_}; }
    const Finger* on_stick() const;
    std::map<long long, Finger> fingers_;
    std::set<std::string> tapped_;
    std::array<float, 2> look_{};
    float w_ = 1, h_ = 1;
};

}  // namespace touch
