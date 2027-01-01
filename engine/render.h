// OpenGL 3.3 renderer for the map viewer: terrain, colour tiles, water, sky, static, tree and skinned meshes
// (skinned on the CPU), collision wireframes, tracers. Needs a current GL context.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "conscript.h"
#include "game.h"
#include "hud.h"
#include "scene.h"
#include "terrain.h"
#include "vfs.h"

namespace obf {

class Renderer {
public:
    // Uploads everything the scene uses; scene items must not be added or removed afterwards.
    Renderer(const Vfs& vfs, Con& con, const Heightmap& hm, const TerrainInfo& info, const std::vector<DrawItem>& scene, bool objects);
    explicit Renderer(const Vfs& vfs);  // no level: clear and hud only (the menus)
    ~Renderer();
    // The video options, to be set at any time; view: of the level's view distance.
    struct Quality { bool shadows = true, mirrors = true, lightmaps = true; float view = 1; bool far_models = false; } quality;  // far_models: the meshes' own simpler LODs at a distance
    void clear(int w, int h);  // black, for drawing quads without a world
    // hands: what the first-person rig hangs from (cam before it shakes); seconds: animation clock; projectiles: tracer rounds, 6 floats each (position, velocity); sprites: effects.
    void draw(const std::vector<DrawItem>& scene, const Camera& cam, const Camera& hands, int w, int h, float seconds, bool show_collision,
              const std::vector<float>& projectiles, const std::vector<SoldierView>& soldiers, const std::vector<Sprite>& sprites = {},
              const std::vector<MeshParticle>& fx_meshes = {});
    // Screen-space quads over the frame; font_texture: VFS path of the font image (loaded once).
    void hud(const std::vector<HudQuad>& quads, int w, int h, const std::string& font_texture);
    // The texture of the quads whose tex is "@movie": a moving picture's present one, RGBA from the top left.
    void movie(int w, int h, const std::vector<uint8_t>& rgba);
    void save_ppm(const std::string& path, int w, int h) const;
    const float* clear_colour() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace obf
