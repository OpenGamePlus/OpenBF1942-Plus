// Placed objects -> meshes with world transforms. Rules: docs/formats/conscript.md "Object placement".
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "conscript.h"
#include "damage.h"
#include "mat.h"

namespace obf {

struct DrawItem {
    std::string mesh;  // VFS path of a .sm or .tm file
    Mat4 world;
    // AnimatedMesh only: .skn path, skeleton (.ske) and animation state, inherited from the owning templates.
    std::string skin, skeleton;
    std::vector<std::string> states;  // by setAnimationState index (soldiers: 0 lower body, 1 upper body)
    std::string lightmap;  // <level>/objectlightmaps/<file>_<x>-<y>-<z>.tga for what stands still, a ship's hull's own
    std::string owner;     // lower-case name of the object template that holds the geometry
    bool spawned = false;  // placed by an ObjectSpawner (a vehicle), not part of the static level
    int spawn = -1;        // index into build_scene's spawn points, if spawned
    std::string bone;      // skeleton bone it follows: bindToSkeletonPart / useSkeletonPartAsMain (hand weapons)
    int team = 0;          // a ControlPoint's setTeamGeometry variant (its flag for team 1 or 2); 0 for everything else
    float uv_speed[2] = {};  // AnimatedBundle's setAnimatedTextureSpeed: a tank's track
    float uv[2] = {};        // how far its texture has moved
    int cockpit = 0;       // a cockpit LodObject's part: 1 the outside, 2 the inside (1P_ geometry), shown in first person
    int root = -1;           // the first item of the vehicle it is part of; -1: on its own
    bool casts = false;      // a vehicle whose template says hasDynamicShadow
    float fade = 200;        // m: where its textureFade materials are solid (textureFadeMaxDist)
    std::vector<float> lods{};  // m: from where the mesh's 2nd, 3rd, ... LOD does (setLodDistance)
};

// A visited template of build_object's tree, in pre-order: Camera nodes give the first-person eye.
struct Node {
    std::string name, type;  // lower case
    int depth = 0;
    Mat4 world;
    int parent = -1, nth = 0;  // in the list; the visit of this name (JointFn's occurrence)
    Mat4 move, turn;           // setPosition and setRotation under the parent
};

// What an ObjectSpawner places (the template its team would get) and where.
struct SpawnPoint {
    std::string name;
    Mat4 world;
    int team = 0;  // teamOnVehicle 1: the spawner's team (setTeam) owns what it places, its spawn points included
    std::string label;  // the spawner instance's setName (lower case): objective targets
    float min_delay = -1, max_delay = -1;  // the spawner's MinSpawnDelay / MaxSpawnDelay (or SpawnDelay), s; -1 none
    Abandoned lost;                         // its TimeToLive, Distance and DamageWhenLost
};

// skipped counts what could not be drawn, by reason ("treemesh", "missing template", ...).
// hide: child templates to leave out (lower-case name), e.g. first-person soldier parts.
// spawns: if given, receives every ObjectSpawner's placement (DrawItem::spawn indexes it).
std::vector<DrawItem> build_scene(const Con& con, const Vfs& vfs, std::map<std::string, int>& skipped,
                                  const std::function<bool(const std::string&)>& hide = nullptr,
                                  std::vector<SpawnPoint>* spawns = nullptr);

// Extra local transform of a template node (a moving part), by lower-case template name and the how-many-th visit of
// that name in pre-order (0 for the first). Applied after the node's setPosition / setRotation, so children follow.
using JointFn = std::function<Mat4(const std::string& name, int occurrence)>;
// One template tree (e.g. a vehicle) placed at world, without a level instance. ObjectSpawners inside it (a
// destroyer's landing craft) are not followed: what they place is a vehicle of its own.
std::vector<DrawItem> build_object(const Con& con, const Vfs& vfs, const std::string& name, const Mat4& world,
                                   std::map<std::string, int>& skipped, const JointFn& joint = nullptr,
                                   const std::function<bool(const std::string&)>& hide = nullptr, bool wreck = false,
                                   std::vector<Node>* nodes = nullptr);
// The same tree kept, for what is drawn in every frame: place() moves it, as build_object would, without reading the
// templates again.
struct ObjectPlan {
    std::vector<DrawItem> items;
    std::vector<Node> nodes;
    std::vector<size_t> item_nodes;  // whose each item is
    void place(const Mat4& world, const JointFn& joint = nullptr);
};
// How far an object reaches from its middle, as the original's getBoundingRadius: own[i], how far node i's own mesh does, or
// a part below it and how far off that stands.
float reach(const std::vector<Node>& nodes, std::vector<float> own);
ObjectPlan plan_object(const Con& con, const Vfs& vfs, const std::string& name, std::map<std::string, int>& skipped,
                       const std::function<bool(const std::string&)>& hide = nullptr, bool wreck = false);
// "x/y/z" -> 3 floats; atof semantics, missing parts are 0.
void parse_vec3(const std::string& s, float out[3]);

}  // namespace obf
