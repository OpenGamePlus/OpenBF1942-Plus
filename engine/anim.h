// Skeletons (.ske), skins (.skn), animations (.baf), pose and skinning.
// Spec: docs/formats/anim.md; reference: tools/anim.py
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "mat.h"

namespace obf {

struct Bone {
    std::string name;
    int parent;  // -1 = root; parents come first
    Mat4 local;
};
using Skeleton = std::vector<Bone>;

struct SkinInfluence {
    uint16_t bone;  // index into Skin::bones
    float weight, offset[3];
};
struct SkinRecord {
    float pos[3];
    std::vector<SkinInfluence> influences;
};
struct Skin {
    std::vector<SkinRecord> records;
    std::vector<std::string> bones;
};

struct Animation {
    std::vector<std::string> bones;
    uint32_t frames = 0;
    std::vector<std::vector<float>> channels;  // per bone 7 channels (qx qy qz qw px py pz), each `frames` long
    const float* channel(size_t bone, int c) const { return channels[bone * 7 + static_cast<size_t>(c)].data(); }
};

Skeleton ske_parse(const std::vector<uint8_t>& data);
Skin skn_parse(const std::vector<uint8_t>& data);
// The influences a vertex keeps (Mac client dice::anim::Skin): weights >= 0.01, heaviest first, at most 4; none left:
// the read ones (at most 4) with equal weights; more than 2: the first two, the first weighing 1 - the second.
void skin_weights(std::vector<SkinInfluence>& inf);
Animation baf_parse(const std::vector<uint8_t>& data);

// World matrix per skeleton bone. biped_root: turn 3ds Max space (up -z, facing +y) to Y-up facing +z (soldiers).
std::vector<Mat4> pose(const Skeleton& s, const std::vector<const Animation*>& anims, float frame, bool biped_root = false);
// A skeleton as last posed, for the original's way from one state to the next (dice::anim::BoneAnimation::applyOnSkeleton):
// each animation turns the bones it moves from there towards its own by its weight, 1 all the way.
struct PoseBlend {
    std::vector<std::array<float, 7>> bones;  // qx qy qz qw px py pz; empty: not posed yet
    std::vector<float> weights;               // by animation; none: 1
};
// The same with one frame per animation (an upper-body layer playing at its own time).
std::vector<Mat4> pose(const Skeleton& s, const std::vector<const Animation*>& anims, const std::vector<float>& frames, bool biped_root = false, PoseBlend* blend = nullptr);

// Everything below that bone moves onto it (dice::anim::Skeleton::disableBoneTree): what hangs from it folds away there.
void fold_tree(const Skeleton& s, const std::string& bone, std::vector<Mat4>& world);

// Mesh vertex -> skin record (by position; exact, then within 1 mm), -1 = rigid.
std::vector<int> skin_map(const Skin& skin, const std::vector<float>& vertices, size_t floats_per_vertex);
// Skinned positions (3 floats per vertex); rigid vertices keep their mesh position.
void skin_apply(const Skin& skin, const std::vector<int>& map, const std::vector<int>& skin_to_skeleton,
                const std::vector<Mat4>& world, const std::vector<float>& vertices, size_t floats_per_vertex,
                std::vector<float>& out);
std::vector<int> bone_index(const Skin& skin, const Skeleton& s);  // skin bone -> skeleton bone, -1 if absent

// AnimationStateMachine states (animations/*.con) and play-once transition chaining (addTransitionWhenDone).
struct AnimState {
    std::string baf;
    float speed = 1;
    std::string baf1p;   // the state's second animation: first person
    float speed1p = 1;
    float morph = 5;     // how fast a soldier's bones turn to it from the state before (setMorphFactor): 1 / s
    std::string next;    // addTransitionWhenDone target (e.g. ub_fireno4 -> ub_standreloadno4 for bolt cycling)
    std::string weapon;  // setOtherState c_AsmWeaponState target (e.g. weaponreloadno4)
};

// Parse AnimationStateMachine calls into lower-case state names. `has_file` checks normalized VFS keys.
std::map<std::string, AnimState> anim_states(const std::vector<std::pair<std::string, std::vector<std::string>>>& calls,
                                             const std::function<bool(const std::string&)>& has_file);

struct ResolvedUpper {
    std::string upper, weapon;
    float upper_hold = -1, weapon_hold = -1, span = 0;
};
// Follow addTransitionWhenDone chains for a play-once upper-body state at `seconds`.
ResolvedUpper resolve_upper(const std::map<std::string, AnimState>& states, const ResolvedUpper& in,
                            bool first_person, float hold, float seconds);

}  // namespace obf
