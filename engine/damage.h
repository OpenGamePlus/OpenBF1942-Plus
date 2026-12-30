// Damage table from MaterialManager commands (bf1942/game/materialmanagerdefine.con, materialmanagersettings.con and the
// damage_system/ files it runs). Spec: docs/formats/weapons.md
#pragma once
#include "mat.h"
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace obf {

struct Material {
    int att = 0, def = 0;  // materialAttGroup / materialDefGroup
    float damage = 0;      // materialDamage
};

struct DamageTable {
    std::map<int, Material> materials;
    std::map<std::pair<int, int>, float> mods;  // (attGroup, defGroup) -> damageMod
    std::map<std::pair<int, int>, std::string> effects;  // (attGroup, defGroup) -> setEffectTemplate, lower case
    // materialDamage(attacker) x damageMod(attacker's attGroup, target's defGroup); 0 if either is unknown.
    float damage(int attacker, int target) const;
    // The effect (an EffectBundle template) of attacker hitting target; "" if none.
    std::string effect(int attacker, int target) const;
};

// A direct hit's share by how squarely it meets the surface (cos: |cosine| between its path and the normal; Armor's
// angleMod 0: full effect, 1: none) and by how far the shot flew (ProjectileTemplate's minDamage, distToStartLoseDamage,
// distToMinDamage). The original's GameServer::handleCollisionForProjectile and Projectile::getDamage.
float angle_share(float cos, float angle_mod);
// What a soldier takes landing at `speed` m/s, `drop` metres below where he left the ground: times the damage of the
// ground on his material and his speedMod. The original's GameServer::handleCollisionLandOrWater.
float fall_share(float speed, float cos, float drop);
float range_share(float minimum, float start, float end, float flown);
// An explosion's share at d (from its centre) of the given radius; d[1] counts yModOnExplosion times.
float blast_share(const float d[3], float radius, float y_mod);
// Which way an explosion throws what stands `d` from it (heights already times yModOnExplosion): half that way, half along the
// axis of `at` nearest to it. `up` >= 0: a soldier, whose upward half is this much instead.
void blast_way(const float d[3], const Mat4& at, float up, float out[3]);
// Where rays from an explosion look for a soldier, from its position 1 m above the feet (x across, y up, two floats
// each), and what each that arrives is worth: standing at most half the damage (GameServer::checkForHitOnSoldier).
struct Exposure {
    const float (*points)[2];
    int count;
    float each;
};
Exposure exposure(int posture);  // 0 standing, 1 crouched, 2 prone

// What a vehicle loses by itself, a second at a time (the original's Armor::update); defaults: the Armor constructor's.
struct ArmorLoss {
    float critical = 0, burning = 1;  // criticalDamage: at or under it hpLostWhileCriticalDamage a second
    float upside_down = 1;            // hpLostWhileUpSideDown
    bool from_water = false;          // damageFromWater
    float water = 1;                  // hpLostWhileDamageFromWater
    // up: height of its up axis (1 upright); down: it touches something near the ground; wet: its origin is under water
    float second(float hp, float up, bool down, bool wet) const {
        return (hp <= critical ? burning : 0) + (down && up < 0.3f ? upside_down : 0) + (from_water && wet ? water : 0);
    }
};

// A vehicle left alone, a second at a time (the original's PlayerControlObject::handleFrameUpdate); the first three from
// its ObjectSpawner, defaults the ObjectSpawnerTemplate constructor's.
struct Abandoned {
    float time_to_live = 30, distance = 100, damage = 1;  // TimeToLive, Distance, DamageWhenLost
    float left = 30;
    // What it loses. home: within `distance` of its spawner; attended: a crew, or a soldier next to it
    float second(bool home, bool attended, bool outside) {
        if (home || attended) return left = time_to_live, 0.0f;
        if (outside) return 1e6f;
        if (left <= 0) return damage;
        return left -= 1, 0.0f;
    }
};

// Out of the world a player has 10 s, then it (or its vehicle) loses 5 hit points a second (GameServer::init's
// timeAllowedOutSideWorld and damageForBeingOutSideWorld; gameStatusPlaying). since: seconds outside so far.
inline float outside_second(bool outside, int& since) {
    since = outside ? since + 1 : 0;
    return since > 10 ? 5.0f : 0.0f;
}

// commands: (method, args) in order, as Con::settings["materialmanager"].
DamageTable damage_table(const std::vector<std::pair<std::string, std::vector<std::string>>>& commands);

}  // namespace obf
