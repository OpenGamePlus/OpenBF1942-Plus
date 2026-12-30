// The view's shaking when hit, near explosions, firing and walking, from the animation states' setCameraShake calls.
// Spec: docs/formats/anim.md#camera-shake
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace obf {

struct ShakeSlot {
    bool on = false;
    float turn[3][2] = {};   // pitch, yaw, roll: degrees, radians a second
    float shift[3][2] = {};  // right, up, forward: metres, radians a second
    float fade_in = 0, fade_out = 0, least = 0, time = 0;  // shares a second; the smallest share; seconds it lasts (0: open)
};
struct ShakeState { ShakeSlot slot[3]; };  // played one after the other
struct ViewShake { float turn[3] = {}, shift[3] = {}; };  // degrees, metres, in the view's own axes

// By lower-case state name; calls: the animationStateMachine's, as Con keeps them.
std::map<std::string, ShakeState> shake_states(const std::vector<std::pair<std::string, std::vector<std::string>>>& calls);

// One state machine's shake (AnimationStateMachineInstance::getCameraShakeTransform).
class Shaker {
public:
    void set(const std::string& state);  // lower case; the state it is in goes on, for its full time again
    bool add(const std::map<std::string, ShakeState>& states, float dt, ViewShake& out);  // a step; false: nothing (more) to shake

private:
    std::string state_;
    float t_ = 0, share_ = 0, left_ = -1;  // left_ < 0: to be set from the slot
    bool rising_ = true;
    int slot_ = 0;
};

}  // namespace obf
