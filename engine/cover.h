// Where a bot takes cover. Spec: docs/formats/weapons.md "Cover"
#pragma once
#include <array>
#include <string>
#include <vector>

#include "nav.h"
#include "scene.h"

namespace obf {

// Something to take cover behind: an object of the level whose AI template says so (aiTemplate.addType ITCover).
struct Cover {
    float at[2] = {};  // x, z
    float radius = 0;  // m, seen from above
    float worth = 0;   // its aiTemplatePlugIn.coverValue, less for one narrower than 3 m or lower than a man twice over
};

std::vector<Cover> cover_objects(const Con& con, const Vfs& vfs, const std::vector<DrawItem>& scene);

// A place behind the best of them for who stands at x, z with the danger at dx, dz; false without one.
// BBTakeCoverInfantry::getCoverObject: within 50 m (coverSearchRadius of every retail soldier), 60 degrees or more off the
// danger, the most worth for its distance; the far side of it has to be free on the path-finding map. Ours: not within 3 m of
// one `taken` by another.
bool take_cover(const std::vector<Cover>& covers, const NavGrid& g, float x, float z, float dx, float dz, const std::vector<std::array<float, 2>>& taken, float out[2]);

// How much a soldier wants to, by how far the danger is (DecleiningSlopeCurve of a hundredth of the metres): 0.15 at 5 m, 0.75 at 30.
float cover_urge(float metres);

}  // namespace obf
