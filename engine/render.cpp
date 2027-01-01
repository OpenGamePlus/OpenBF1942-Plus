// Map viewer renderer: the GL part of what used to be mapview.cpp. See render.h.
#include "render.h"
#include "workers.h"
#include <deque>
#include <functional>
#include <unordered_map>

#ifdef __ANDROID__  // OpenGL ES 3.0 alone, the system's own
#include <GLES3/gl3.h>
#else
#include <epoxy/gl.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <array>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>

#include "anim.h"
#include "dds.h"
#include "mat.h"
#include "sm.h"
#include "tm.h"

namespace obf {

namespace {

const char* kVert = R"(#version 330 core
layout(location = 0) in vec3 pos;
layout(location = 1) in vec3 nrm;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec2 corner;  // tree sprites: offset from the shared centre; static meshes: lightmap uv
layout(location = 4) in float layer;  // static meshes: the texture, where they are layers of one array
flat out float tlayer;
uniform mat4 vp;
uniform mat4 model;
uniform int many;         // 1: instances, each with its model and shade in spots, not in those uniforms
uniform vec4 spots[128];  // four each: the model's columns, the shade in the first three's w
uniform vec3 cam_right;
uniform int sprite;  // 1 for tree meshes
uniform vec2 scroll;  // a tank's track: how far its texture has moved
uniform int mode;
uniform vec3 cam_pos;
uniform vec3 sun_dir;    // towards the sun
uniform vec3 ambient;
uniform vec3 skin_ambient;  // skinned meshes' own
uniform vec3 diffuse;
uniform vec3 specular;      // renderer.specularColor
uniform vec3 shade;         // the shadow the object stands in: 1 none
uniform vec3 mat_diffuse;   // the material's, from its .rs
uniform vec4 mat_specular;  // colour, power; 0: none
out vec3 light, shine;
flat out vec3 dim;  // the shade
out vec3 wpos;
out vec3 wnrm;
out vec2 tuv;
out vec2 luv;
void main() {
    mat4 at = model;
    dim = shade;
    if (many == 1) {
        vec4 a = spots[gl_InstanceID * 4], b = spots[gl_InstanceID * 4 + 1], c = spots[gl_InstanceID * 4 + 2];
        at = mat4(vec4(a.xyz, 0.0), vec4(b.xyz, 0.0), vec4(c.xyz, 0.0), spots[gl_InstanceID * 4 + 3]);
        dim = vec3(a.w, b.w, c.w);
    }
    wpos = (at * vec4(pos, 1.0)).xyz;
    wnrm = mat3(at) * nrm;
    luv = corner;
    tlayer = layer;
    if (sprite == 1 && corner != vec2(0.0)) {  // cylindrical billboard: faces the camera, stays upright
        float s = length(at[0].xyz);
        wpos += (cam_right * corner.x - vec3(0.0, 1.0, 0.0) * corner.y) * s;
        wnrm = vec3(0.0, 1.0, 0.0);
    }
    // Lit at the vertices, as Direct3D's fixed pipeline does.
    vec3 n = normalize(wnrm);
    float ndl = max(dot(n, sun_dir), 0.0);
    // A skinned mesh's sun is dimmed by the shadow here, and all of its light once more below.
    light = min(mode == 3 ? skin_ambient + diffuse * shade * ndl : ambient + diffuse * mat_diffuse * ndl, vec3(1.0));
    shine = vec3(0.0);
    if (mode == 2 && ndl > 0.0) shine = specular * mat_specular.rgb * pow(max(dot(n, normalize(normalize(cam_pos - wpos) + sun_dir)), 1e-4), mat_specular.a);
    tuv = uv + scroll;
    gl_Position = vp * vec4(wpos, 1.0);
})";

const char* kFrag = R"(#version 330 core
in vec3 wpos;
in vec3 wnrm;
in vec2 tuv;
in vec2 luv;
in vec3 light, shine;
flat in vec3 dim;
flat in float tlayer;
uniform sampler2DArray texs;  // a mesh's textures of one size, so that its parts are one draw
uniform int arrayed;          // 1: the texture is layer tlayer of texs
uniform sampler2D lmap;
uniform sampler2D detail;     // terrain detail texture (detailTexName), tiled
uniform float detail_scale;   // repeats per metre; 0: none
uniform int has_lm;
uniform float lm_scale;
uniform sampler2DArray tiles;
uniform sampler2D tex;
uniform int ntiles;
uniform float world;
uniform int mode;  // 0 terrain, 1 water, 2 mesh, 3 skinned mesh, 4 sky, 5 collision lines, 6 effect mesh
uniform sampler2D water2;    // Water.texLayer2 (texLayer1 is tex)
uniform sampler2D water_n;   // Water.normalMap: green up
uniform vec3 water_tile;     // repeats per 16 m: layer 1, layer 2, normal map
uniform vec2 water_shift[3];
uniform vec3 water_light, water_specular;
uniform vec4 tint;  // mode 6: the particle's colour
uniform int sprite;
uniform int unlit;          // the material's "lighting false"
uniform float alpha_ref;    // the material's alphaTestRef
uniform float opacity;      // instead of the texture's alpha; below 0: that one
uniform vec3 fog_color;
uniform vec2 fog_range;  // start, end (metres)
uniform vec3 cam_pos;
uniform int casters;                 // moving objects near the camera that shade the ground
uniform mat4 caster[10];             // world to its silhouette, -1 to 1
uniform float caster_alpha[10];
uniform int mirror;                  // the material's "envmap true", in the sun
uniform samplerCube surroundings;
uniform sampler2D silhouettes;       // a square each, four a row: one pass draws them all
out vec4 color;
vec4 fogged(vec4 c) {
    float f = clamp((distance(wpos, cam_pos) - fog_range.x) / max(fog_range.y - fog_range.x, 1.0), 0.0, 1.0);
    return vec4(mix(c.rgb, fog_color, f), c.a);
}
void main() {
    if (mode == 7) { color = vec4(1.0); return; }  // a silhouette
    if (mode == 4) { color = vec4(texture(tex, tuv).rgb, 1.0); return; }  // drawn before the fog is set (RenderSetup::renderWorld)
    if (mode == 5) { color = vec4(1.0, 0.15, 0.1, 1.0); return; }
    if (mode == 6) { color = fogged(texture(tex, tuv) * tint); return; }  // unlit
    if (mode == 1) {
        // The original's two passes in one (PatchTerrainShader::beginPass): layer 1 x layer 2 x the vertex colour, then
        // added on top the sun's glitter: normal map . half vector x specular colour. Both weigh by the depth's opacity.
        vec2 at = wpos.xz / 16.0;
        vec3 c = texture(tex, at * water_tile.x + water_shift[0]).rgb * texture(water2, at * water_tile.y + water_shift[1]).rgb * wnrm;
        vec3 r = reflect(normalize(wpos - cam_pos), vec3(0.0, 1.0, 0.0));
        vec3 h = normalize(normalize(vec3(-r.x, r.y, -r.z)) + water_light);
        vec3 n = texture(water_n, at * water_tile.z + water_shift[2], min(0.0, abs(cam_pos.y - wpos.y) * 0.3 - 5.0)).rgb * 2.0 - 1.0;
        c = min(c, 1.0) + water_specular * clamp(dot(n, h), 0.0, 1.0);
        color = vec4(fogged(vec4(c, 1.0)).rgb * tuv.x, tuv.x);  // premultiplied
        return;
    }
    vec4 base;
    if (mode >= 2) {
        base = arrayed == 1 ? texture(texs, vec3(tuv, tlayer)) : texture(tex, tuv);
        // Foliage: cut out by the full-size texture's alpha; mipmapped, thin leaves fell under the threshold with distance.
        if (sprite == 1 ? textureLod(tex, tuv, 0.0).a < 0.5 : opacity < 0.0 && base.a <= alpha_ref) discard;
        if (opacity >= 0.0) base.a = opacity;
    } else {
        vec2 uv = clamp(wpos.xz / world, 0.0, 0.9999) * float(ntiles);
        ivec2 t = ivec2(floor(uv));
        // Tx<a>x<b>: a along x, b along z, texture u along x, v along z (checked visually: seamless only this way).
        int layer = t.x * ntiles + t.y;
        // Neighbouring tiles share 2 texels (a tile's rows 0 and 1 repeat the previous one's last two; measured on
        // Omaha Beach): a tile of n texels spans n - 2 of the map, from texel centre 0 to centre n - 2. Gradients
        // come from the continuous uv: fract() jumps at tile edges.
        float n = float(textureSize(tiles, 0).x), span = (n - 2.0) / n;
        vec2 tuv = (0.5 + fract(uv) * (n - 2.0)) / n;
        base = ntiles > 0 ? textureGrad(tiles, vec3(tuv, float(layer)), dFdx(uv) * span, dFdy(uv) * span) : vec4(0.6);
    }
    // Skinned meshes: normals recomputed each frame from the posed triangles (smooth over welded seams).
    // Terrain colour tiles have lighting and shadows baked in: drawn unlit.
    if (mode == 0) {
        // The original's texture stage (PatchTerrain::draw): D3DTOP_ADDSIGNED, mip bias -1.5, at every distance.
        if (detail_scale > 0.0) base.rgb = clamp(base.rgb + texture(detail, wpos.xz * detail_scale, -1.5).rgb - 0.5, 0.0, 1.0);
        color = fogged(vec4(base.rgb, 1.0));
        for (int i = 0; i < casters; ++i) {  // ShadowManager::apply: black, over the fog
            vec3 q = (caster[i] * vec4(wpos, 1.0)).xyz;
            if (max(abs(q.x), abs(q.y)) < 1.0 && q.z > -1.0) color.rgb *= 1.0 - caster_alpha[i] * textureLod(silhouettes, (vec2(float(i % 4), float(i / 4)) + clamp(q.xy * 0.5 + 0.5, 0.5 / 128.0, 1.0 - 0.5 / 128.0)) / vec2(4.0, 3.0), 0.0).r;  // within its square: no neighbour bleeds in
        }
        return;
    }
    // The original's texture stages (StandardMeshShader::beginPass): D3DTOP_MODULATE2X with the vertex light or the
    // object lightmap, times the shadow as texture factor; the shine is added after them, so no shadow dims it.
    if (mirror == 1 && has_lm == 0) {  // D3DTOP_BLENDCURRENTALPHA: the less alpha, the more mirror; its cube is turned 180 degrees
        vec3 r = reflect(normalize(wpos - cam_pos), normalize(wnrm));
        base.rgb = mix(texture(surroundings, vec3(-r.x, r.y, -r.z)).rgb, unlit == 1 ? base.rgb : min(base.rgb * light * 2.0, 1.0), base.a);
        color = fogged(vec4(base.rgb + shine, base.a));
        return;
    }
    vec3 c = has_lm == 1 ? min(base.rgb * texture(lmap, luv).rgb * lm_scale, 1.0) : (unlit == 1 ? base.rgb : min(base.rgb * light * 2.0, 1.0)) * dim + shine;
    color = fogged(vec4(c, base.a));
})";

#ifdef __ANDROID__  // the two questions we ask epoxy elsewhere
bool epoxy_is_desktop_gl() { return false; }
bool epoxy_has_gl_extension(const char* name) {
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; ++i)
        if (const GLubyte* e = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)); e && !std::strcmp(reinterpret_cast<const char*>(e), name)) return true;
    return false;
}
#endif

// Anisotropic filtering (GL 4.6 core, EXT before): ground textures seen at grazing angles stay sharp, as in the original.
}
namespace {
void anisotropic(GLenum target) {
    if (!epoxy_has_gl_extension("GL_EXT_texture_filter_anisotropic") && !epoxy_has_gl_extension("GL_ARB_texture_filter_anisotropic")) return;
    GLfloat most = 1;
    glGetFloatv(0x84FF, &most);  // GL_MAX_TEXTURE_MAX_ANISOTROPY
    glTexParameterf(target, 0x84FE, std::min(most, 8.0f));  // GL_TEXTURE_MAX_ANISOTROPY
}

// The shaders are written for desktop GL 3.3 core; on an OpenGL ES 3.0 context (--gles, phones) only the header
// differs: ES has no default float precision in fragment shaders and none at all for array samplers.
GLuint compile(GLenum type, const char* src) {
    std::string text = src;
    const std::string desktop = "#version 330 core";
    if (!epoxy_is_desktop_gl() && text.compare(0, desktop.size(), desktop) == 0)
        text.replace(0, desktop.size(), "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2DArray;");
    const char* c = text.c_str();
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("shader: ") + log);
    }
    return s;
}

std::string text(const Vfs& vfs, const std::string& path) {
    auto b = vfs.read(path);
    return std::string(b.begin(), b.end());
}

// The level's surroundings for shiny metal: a .rcm names a picture for each side of a cube. 0 if any is missing (Coral Sea's).
GLuint upload_cube(const Vfs& vfs, const std::string& rcm) {
    if (!vfs.has(rcm)) return 0;
    std::istringstream in(text(vfs, rcm));
    std::map<std::string, std::string> side;
    for (std::string l; std::getline(in, l);)
        if (const size_t eq = l.find('='); eq != std::string::npos) side[lower(l.substr(0, l.find_last_not_of(" \t", eq - 1) + 1))] = Vfs::key(l.substr(l.find_first_not_of(" \t", eq + 1), l.find_last_not_of(" \t\r") + 1 - l.find_first_not_of(" \t", eq + 1)));
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_CUBE_MAP, t);
    GLenum face = GL_TEXTURE_CUBE_MAP_POSITIVE_X;
    try {
        for (const char* k : {"positivex", "negativex", "positivey", "negativey", "positivez", "negativez"}) {
            const Image img = dds_decode(vfs.read(side[k]));
            glTexImage2D(face++, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "reflections %s: %s\n", rcm.c_str(), e.what());
        glDeleteTextures(1, &t);
        return 0;
    }
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_CUBE_MAP, k, GL_CLAMP_TO_EDGE);
    return t;
}

GLuint upload_texture(const Image& img) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    anisotropic(GL_TEXTURE_2D);
    return t;
}

// Textures by VFS path without extension; .dds first, then .tga. Missing or broken -> white.
class Textures {
public:
    Textures(const Vfs& vfs, std::vector<std::string> alt_paths) : vfs_(vfs), alt_(std::move(alt_paths)) {
        white_ = upload_texture(Image{1, 1, {255, 255, 255, 255}});
    }
    GLuint get(const std::string& name) {
        std::string key = Vfs::key(name);
        if (key.empty()) return white_;  // effect particles without a texture
        auto it = cache_.find(key);
        if (it != cache_.end()) return it->second;
        Image img;
        const GLuint t = load(key, img) ? upload_texture(img) : white_;
        if (t == white_) ++missing, std::fprintf(stderr, "texture %s: not found (drawn white)\n", key.c_str());
        return cache_[key] = t;
    }
    // The same picture as a layer of an array that all of its size share: what differs in nothing but the texture can
    // then be one draw (a house has 20 to 40 materials, and each draw costs a phone's processor 15 to 20 us).
    // {its array's name once build() has made it, layer}; {nullptr, 0}: no such picture.
    std::pair<const GLuint*, int> layer(const std::string& name) {
        const std::string key = Vfs::key(name);
        if (const auto it = layer_of_.find(key); it != layer_of_.end()) return it->second;
        std::pair<const GLuint*, int> at{nullptr, 0};
        Image img;
        if (!key.empty() && load(key, img) && img.w > 0 && img.h > 0) {
            Layers*& open = open_[{img.w, img.h}];
            if (!open || open->id || open->pending.size() == 256) open = &arrays_.emplace_back();  // 256: what OpenGL ES 3.0 promises, and a byte a vertex
            at = {&open->id, static_cast<int>(open->pending.size())};
            open->pending.push_back(std::move(img));
            unbuilt_ = true;
        }
        return layer_of_[key] = at;
    }
    void build() {  // before drawing: the arrays that got pictures since
        if (!std::exchange(unbuilt_, false)) return;
        for (Layers& l : arrays_) {
            if (l.id) continue;
            const Image& one = l.pending[0];
            glGenTextures(1, &l.id);
            glBindTexture(GL_TEXTURE_2D_ARRAY, l.id);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, one.w, one.h, static_cast<GLsizei>(l.pending.size()), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            for (size_t k = 0; k < l.pending.size(); ++k)
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, static_cast<GLint>(k), one.w, one.h, 1, GL_RGBA, GL_UNSIGNED_BYTE, l.pending[k].rgba.data());
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            anisotropic(GL_TEXTURE_2D_ARRAY);
            std::vector<Image>().swap(l.pending);
        }
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
    // Whether nothing of it is cut out: no alpha of the picture is at or under `ref`, so none of its filtered ones is.
    bool solid(const std::string& name, float ref) const {
        const auto it = least_alpha_.find(Vfs::key(name));
        return (it == least_alpha_.end() ? 255 : it->second) > ref * 255 + 0.5f;  // not there: drawn white
    }
    int missing = 0, failed = 0;

private:
    bool load(const std::string& key, Image& img) {
        // shortcut: alternativePath is tried as "<alt>/<file name>" before the given path; unverified.
        std::vector<std::string> candidates;
        auto slash = key.rfind('/');
        for (auto& a : alt_) candidates.push_back(Vfs::key(a) + "/" + key.substr(slash == std::string::npos ? 0 : slash + 1));
        candidates.push_back(key);
        for (auto& c : candidates) {
            try {
                if (vfs_.has(c + ".dds")) img = dds_decode(vfs_.read(c + ".dds"));
                else if (vfs_.has(c + ".tga")) {
                    img = tga_decode(vfs_.read(c + ".tga"));
                    const std::string pal = c.substr(0, c.rfind('/') + 1) + "palette.pal";
                    if (c.find("/objectlightmaps/") != std::string::npos && vfs_.has(pal)) lightmap_palette(img, vfs_.read(pal));
                }
                else continue;
                uint8_t& least = least_alpha_[key] = 255;
                for (size_t i = 3; i < img.rgba.size(); i += 4) least = std::min(least, img.rgba[i]);
                return true;
            } catch (const std::exception& e) {
                std::fprintf(stderr, "texture %s: %s\n", c.c_str(), e.what());
                ++failed;
            }
            break;
        }
        return false;
    }
    struct Layers {
        GLuint id = 0;
        std::vector<Image> pending;  // until built
    };
    const Vfs& vfs_;
    std::vector<std::string> alt_;
    std::map<std::string, GLuint> cache_;
    std::deque<Layers> arrays_;  // they stay where they are: the parts point at their names
    std::map<std::pair<int, int>, Layers*> open_;  // by size: the one still taking pictures
    std::map<std::string, std::pair<const GLuint*, int>> layer_of_;
    std::map<std::string, uint8_t> least_alpha_;  // of each picture read
    bool unbuilt_ = false;
    GLuint white_;
};

struct GpuMesh {
    GLuint vao = 0, vbo = 0;
    GLuint col_vao = 0;      // collision wireframe (first block), drawn with GL_LINES
    GLsizei col_count = 0;
    struct Part {
        GLuint tex;
        GLsizei count;
        size_t offset;  // bytes into the index buffer
        const GLuint* arr = nullptr;  // not tex: the array its vertices name a layer of (Textures::layer)
        bool blend = false, additive = false;  // .rs transparent; blendDest one
        bool depth = true, unlit = false, mirror = false;  // depthWrite; lighting false; envmap
        bool fade = false;                     // textureFade: the farther, the more solid
        bool solid = false;                    // nothing of it is cut out: for the program that cannot
        float alpha_ref = 0;                   // alphaTestRef
        float diffuse[3] = {1, 1, 1}, specular[4] = {0, 0, 0, 20};  // materialDiffuse; materialSpecular and its power
    };
    static bool alike(const Part& q, const Part& p) {
        return q.tex == p.tex && q.arr == p.arr && q.blend == p.blend && q.additive == p.additive && q.depth == p.depth && q.unlit == p.unlit && q.mirror == p.mirror &&
               q.fade == p.fade && q.solid == p.solid && q.alpha_ref == p.alpha_ref && std::equal(q.diffuse, q.diffuse + 3, p.diffuse) && std::equal(q.specular, q.specular + 4, p.specular);
    }
    static void add(std::vector<Part>& to, const Part& p) {  // one draw with the part before where only the triangles differ
        if (!to.empty()) {
            Part& q = to.back();
            if (q.offset + static_cast<size_t>(q.count) * 4 == p.offset && alike(q, p)) {
                q.count += p.count;
                return;
            }
        }
        to.push_back(p);
    }
    std::vector<Part> parts;
    std::vector<std::vector<Part>> far_parts;  // the same of its simpler LODs, from the 2nd
    bool blends = false;  // any part does
    float lo[3] = {}, size[3] = {};  // its box: least corner and sides
};

// One VBO (10 floats: pos, normal, uv, sprite corner) and one index buffer per mesh file.
void upload_buffers(GpuMesh& g, const std::vector<float>& verts, const std::vector<uint32_t>& idx, const std::vector<uint8_t>* layers = nullptr) {
    GLuint ebo;
    glGenVertexArrays(1, &g.vao);
    glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * 4), verts.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 40, nullptr);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 40, reinterpret_cast<void*>(12));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 40, reinterpret_cast<void*>(24));
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 40, reinterpret_cast<void*>(32));
    for (GLuint a = 0; a < 4; ++a) glEnableVertexAttribArray(a);
    if (layers) {  // a byte a vertex, in a buffer of its own
        GLuint lbo;
        glGenBuffers(1, &lbo);
        glBindBuffer(GL_ARRAY_BUFFER, lbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(layers->size()), layers->data(), GL_STATIC_DRAW);
        glVertexAttribPointer(4, 1, GL_UNSIGNED_BYTE, GL_FALSE, 1, nullptr);
        glEnableVertexAttribArray(4);
        glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    }
}

// A .sm, all its LODs (with keep_... the first alone); lightmap uv dropped. Textures come from the .rs next to it.
// arrays: solid parts take their texture from Textures::layer and, alike in all else, are one draw.
std::unique_ptr<GpuMesh> upload_sm(const SmMesh& m, const std::string& path, const Vfs& vfs, Textures& tex,
                                   std::vector<float>* keep_vertices = nullptr, std::vector<uint32_t>* keep_indices = nullptr, bool arrays = false) {
    auto g = std::make_unique<GpuMesh>();
    if (m.lods.empty()) return g;
    std::string rs_path = path.substr(0, path.size() - 3) + ".rs";
    auto shaders = vfs.has(rs_path) ? rs_parse(text(vfs, rs_path)) : decltype(rs_parse("")){};
    std::vector<float> verts;
    std::vector<uint32_t> idx;
    std::vector<uint8_t> layers;  // by vertex
    const size_t lods = keep_vertices || keep_indices ? 1 : m.lods.size();
    for (size_t lod = 0; lod < lods; ++lod) {
    if (lod) g->far_parts.emplace_back();
    std::vector<GpuMesh::Part> looks;
    std::vector<size_t> order, group;  // the first of its look: they go together
    std::vector<int> layer_of;
    for (auto& mat : m.lods[lod]) {
        auto s = shaders.find(lower(mat.name));
        GpuMesh::Part p{0, 0, 0};
        if (s != shaders.end()) {
            const auto is = [&](const char* k, const char* v) { return s->second.count(k) && lower(s->second.at(k)) == v; };
            const auto numbers = [&](const char* k, float* v, int n) {
                if (!s->second.count(k)) return;
                std::istringstream in(s->second.at(k));
                for (float x; n-- > 0 && in >> x;) *v++ = x;
            };
            p.blend = is("transparent", "true"), p.additive = p.blend && is("blenddest", "one"), p.depth = !is("depthwrite", "false"), p.unlit = is("lighting", "false"), p.mirror = is("envmap", "true"), p.fade = is("texturefade", "true");
            if (p.fade) p.blend = true, p.depth = p.additive = false;
            if (!p.blend) numbers("alphatestref", &p.alpha_ref, 1);
            numbers("materialdiffuse", p.diffuse, 3), numbers("materialspecularpower", p.specular + 3, 1);
            if (is("lightingspecular", "true")) std::fill_n(p.specular, 3, 1.0f), numbers("materialspecular", p.specular, 3);
        }
        const std::string name = s != shaders.end() && s->second.count("texture") ? s->second.at("texture") : "";
        int layer = 0;
        if (arrays && !p.blend) std::tie(p.arr, layer) = tex.layer(name);  // blended ones keep their order, and a draw each
        if (!p.arr) p.tex = tex.get(name);
        p.solid = !p.blend && tex.solid(name, p.alpha_ref);
        size_t like = looks.size();
        for (size_t k = 0; k < looks.size() && like == looks.size() && p.arr; ++k)
            if (GpuMesh::alike(looks[k], p)) like = group[k];
        order.push_back(looks.size()), group.push_back(like), looks.push_back(p), layer_of.push_back(layer);
    }
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return group[a] < group[b]; });
    for (const size_t at : order) {
        auto& mat = m.lods[lod][at];
        uint32_t base = static_cast<uint32_t>(verts.size() / 10);
        size_t fl = mat.stride / 4;
        for (size_t v = 0; v < mat.vertex_count(); ++v) {
            verts.insert(verts.end(), mat.vertices.data() + v * fl, mat.vertices.data() + v * fl + 8);
            if (fl >= 10) verts.insert(verts.end(), mat.vertices.data() + v * fl + 8, mat.vertices.data() + v * fl + 10);
            else verts.insert(verts.end(), {0.f, 0.f});
        }
        layers.insert(layers.end(), mat.vertex_count(), static_cast<uint8_t>(layer_of[at]));
        size_t first = idx.size();
        for (uint32_t i : sm_triangles(mat)) idx.push_back(base + i);
        GpuMesh::Part p = looks[at];
        p.count = static_cast<GLsizei>(idx.size() - first), p.offset = first * 4;
        g->blends = g->blends || p.blend;
        GpuMesh::add(lod ? g->far_parts.back() : g->parts, p);
    }
    for (size_t k = 0; k < 3 && !lod && !verts.empty(); ++k) {
        float lo = verts[k], hi = lo;
        for (size_t v = k; v < verts.size(); v += 10) lo = std::min(lo, verts[v]), hi = std::max(hi, verts[v]);
        g->lo[k] = lo, g->size[k] = hi - lo;
    }
    }
    upload_buffers(*g, verts, idx, arrays ? &layers : nullptr);
    if (keep_vertices) *keep_vertices = std::move(verts);
    if (keep_indices) *keep_indices = idx;
    if (!m.collision.empty()) {  // edges of the collision block physics uses (the last), same 10-float layout
        const CollisionMesh& c = m.collision.back();
        std::vector<float> cv;
        for (size_t i = 0; i < c.vertices.size(); i += 3) cv.insert(cv.end(), {c.vertices[i], c.vertices[i + 1], c.vertices[i + 2], 0, 1, 0, 0, 0, 0, 0});
        std::vector<uint32_t> ci;
        for (size_t f = 0; f < c.faces.size(); f += 3)
            for (int e = 0; e < 3; ++e) ci.insert(ci.end(), {c.faces[f + static_cast<size_t>(e)], c.faces[f + static_cast<size_t>((e + 1) % 3)]});
        GpuMesh tmp;
        upload_buffers(tmp, cv, ci);
        g->col_vao = tmp.vao;
        g->col_count = static_cast<GLsizei>(ci.size());
    }
    return g;
}

// A skinned mesh instance: its own vertex buffer, re-skinned every frame on the CPU.
struct Animated {
    size_t item;
    std::unique_ptr<GpuMesh> gpu;
    std::vector<float> base;  // 10 floats per vertex, as uploaded
    std::vector<float> out;   // and as posed
    std::shared_ptr<Skeleton> skeleton;
    std::shared_ptr<Skin> skin;
    std::vector<int> map, to_ske;
    std::vector<std::shared_ptr<Animation>> anims;
    float speed = 1, phase = 0;
    bool biped = false;
    float hold = -1;  // >= 0: play once from this time and stay on the last frame (deaths)
    std::vector<std::shared_ptr<Animation>> anims0;  // as loaded from the item's states
    std::vector<Mat4> bones;  // last pose (model space)
    std::vector<uint32_t> idx;  // triangles, for the posed normals
    std::vector<uint32_t> weld; // per vertex: the first vertex at the same rest position (seams shade smoothly)
    float normal_sign = 1;      // posed face normals point the stored normals' way
    float upper_speed = 0, upper_hold = -1;  // the upper-body layer's own speed (0: the item's) and play-once start
    float span = 0;                          // > 0: the play-once upper layer is stretched to this many seconds
    float lower_speed = 0, lower_hold = -1;  // the lower-body state's own speed (0: the item's) and play-once start
    PoseBlend blend;                         // from the states it was in
    std::string in[2];                       // the lower and upper state it is in
    bool first_person = false;
    bool was_held = false;                   // dead
    bool half = false;                       // without legs
    float posed = -1;                        // when
};

// Tree mesh: all three groups share one buffer; group 3 sprites carry corner offsets.
std::unique_ptr<GpuMesh> upload_tm(const TmMesh& m, Textures& tex) {
    auto g = std::make_unique<GpuMesh>();
    std::vector<uint32_t> idx(m.indices.begin(), m.indices.end());
    for (int gi = 0; gi < 3; ++gi)
        for (auto& p : m.groups[gi]) {
            size_t count = static_cast<size_t>(p.count) * kTmIndicesPer[gi];
            if (p.first + count > idx.size()) throw std::runtime_error("TM: part outside index buffer");
            g->parts.push_back({tex.get(p.texture), static_cast<GLsizei>(count), static_cast<size_t>(p.first) * 4});
        }
    upload_buffers(*g, m.vertices, idx);
    return g;
}

Mat4 rigid_inverse(const Mat4& m) {  // rotation and translation only
    Mat4 r = Mat4::identity();
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b) r.m[a * 4 + b] = m.m[b * 4 + a];
    for (int a = 0; a < 3; ++a) r.m[12 + a] = -(r.m[a] * m.m[12] + r.m[4 + a] * m.m[13] + r.m[8 + a] * m.m[14]);
    return r;
}

}  // namespace

struct Renderer::Impl {
    std::unique_ptr<Textures> textures;
    GLuint vao = 0, prog = 0;
    GLuint hud_prog = 0, hud_vao = 0, hud_vbo = 0, hud_tex = 0;
    std::string hud_font;
    struct Patch {
        float mid[3], radius;
        size_t offset;  // bytes into the index buffer
        GLsizei count;
        struct Simple { size_t offset; GLsizei count; float off; } simple[2] = {};  // with fewer triangles, and by how many metres they are off
    };
    std::vector<Patch> patches;  // the ground's, in the index buffer's order
    std::vector<GLuint> item_lightmap;  // per scene item, 0 none; looked up at first use
    size_t water_first = 0;
    int water_count = 0;
    GLuint water_tex[3] = {};                     // layer 1, layer 2, normal map
    float water_scroll[6] = {}, water_tile[3] = {1, 1, 1}, water_light[3] = {}, water_specular[3] = {};  // scroll: repeats per second
    float ws = 0, fogc[3] = {};
    std::string sky_rot;
    std::unique_ptr<GpuMesh> sky;
    std::map<std::string, std::unique_ptr<GpuMesh>> meshes;
    std::vector<const GpuMesh*> item_mesh;
    std::vector<Animated> animated;
    std::vector<int> anim_of_item;  // scene item -> animated index, or -1
    std::map<std::string, AnimState> states;
    std::map<std::string, std::shared_ptr<Animation>> anims;
    std::map<std::string, std::shared_ptr<Skeleton>> skeletons;  // by path
    TerrainShadow shadow;
    Workers workers;
    Heightmap ground;
    float shadow_ambient[3] = {10, 10, 10}, shadow_fade = 0.5f, sun_flat[2] = {};  // Terrain.ShadowAmbient, ShadowBorderFadeTime; towards the sun on the map
    struct Shade { float pos[3] = {}, light = 255, when = -1; };
    std::vector<Shade> shades;         // by item: its light the last time it was drawn
    float view_dist = 500, fog_start = 75, fog_end = 500;  // metres, as the level has them
    Quality quality;
    float shadow_opacity = 0, shadow_sun[3] = {0, 1, 0};  // shadow.shadowColor; towards the sun, never lower than 0.8
    GLuint shadow_fbo = 0, shadow_tex = 0;
    GLuint surroundings = 0;  // cube
    int cast_shadows(const std::vector<DrawItem>& scene, const std::vector<SoldierView>& soldiers, const Camera& cam);
    float shade_of(const std::vector<DrawItem>& scene, size_t i, float now);
    std::multimap<size_t, std::pair<Mat4, size_t>> held;  // this frame's held-weapon parts and whose body; a networked game shares a model between soldiers
    GLuint ground_prog = 0;
    int casters = 0;  // this frame's, as cast_shadows left them: world to silhouette, and how dark
    float caster_at[10 * 16], caster_alpha[10];
    GLint u_scroll = -1, u_sprite = -1, u_has_lm = -1, u_vp = -1, u_model = -1, u_mode = -1, u_right = -1, u_cam = -1;
    GLuint solid_prog = 0;
    struct Places { GLint shade, arrayed, mirror, opacity, many, spots, unlit, ref, diffuse, specular, model, mode, sprite, has_lm, scroll; } cut_at, solid_at;  // the objects' uniforms in prog and solid_prog; -1, which GL ignores: fixed there
    const Vfs& vfs;

    Impl(const Vfs& vfs, Con& con, const Heightmap& hm, const TerrainInfo& info, const std::vector<DrawItem>& scene, bool objects);
    explicit Impl(const Vfs& v) : textures(std::make_unique<Textures>(v, std::vector<std::string>{})), vfs(v) {}  // screen-space only
    // A state's animation, loaded once; each name is looked up once (32 soldiers ask every frame)
    struct StateAnim { std::shared_ptr<Animation> anim; float speed = 0; bool known = false; };
    std::unordered_map<std::string, StateAnim> state_anims[2];  // third and first person
    std::shared_ptr<Animation> state_anim(const std::string& name, bool first_person = false, float* speed = nullptr) {
        const auto [at, anew] = state_anims[first_person].try_emplace(name);
        StateAnim& e = at->second;
        if (anew)
            if (const auto st = states.find(name); st != states.end()) {
                const bool one = first_person && !st->second.baf1p.empty();
                const std::string& baf = one ? st->second.baf1p : st->second.baf;
                e.known = true, e.speed = one ? st->second.speed1p : st->second.speed;
                if (vfs.has(baf)) {
                    auto& an = anims[baf];
                    if (!an) an = std::make_shared<Animation>(baf_parse(vfs.read(baf)));
                    e.anim = an;
                }
            }
        if (speed && e.known) *speed = e.speed;
        return e.anim;
    }
    std::unordered_map<std::string, float> state_morphs;
    float state_morph(const std::string& name) {
        const auto [at, anew] = state_morphs.try_emplace(name, 5.0f);
        if (anew)
            if (const auto st = states.find(name); st != states.end()) at->second = st->second.morph;
        return at->second;
    }
    void draw(const std::vector<DrawItem>& scene, const Camera& cam, const Camera& hands, int W, int H, float seconds, bool show_collision,
              const std::vector<float>& projectiles, const std::vector<SoldierView>& soldiers, const std::vector<Sprite>& sprites,
              const std::vector<MeshParticle>& fx_meshes);
    void draw_sprites(const std::vector<Sprite>& sprites, const Camera& cam, const Mat4& vp);
    void draw_meshes(const std::vector<MeshParticle>& ms);
    GLuint fx_prog = 0, fx_vao = 0, fx_vbo = 0;
    std::unique_ptr<Effects> fx1p;  // the first-person muzzle flash, at the 1p weapon (drawn with the arms)
    float fx1p_shot = -1, fx1p_clock = -1;
    GLuint movie_tex = 0, disc_tex = 0;  // disc: a ring and a faint inside, white, for the touch controls
    GLuint minimap_tex = 0;  // the colour tiles shrunk to one texture, water tinted: row = z, column = x
};

// Mesh particles (muzzle flashes, debris): their .rs says how they blend (the flashes add, without writing depth);
// loaded on first use. Drawn with the main program, current view-projection.
void Renderer::Impl::draw_meshes(const std::vector<MeshParticle>& ms) {
    if (ms.empty()) return;
    GLint u_tint = glGetUniformLocation(prog, "tint");
    glUniform1i(u_mode, 6);
    glUniform1i(u_sprite, 0);
    glUniform1i(u_has_lm, 0);
    for (const MeshParticle& mp : ms) {
        auto& g = meshes[*mp.mesh];
        if (!g) {
            try {
                g = upload_sm(sm_parse(vfs.read(*mp.mesh)), *mp.mesh, vfs, *textures);
            } catch (const std::exception& e) {
                std::fprintf(stderr, "mesh %s: %s\n", mp.mesh->c_str(), e.what());
                g = std::make_unique<GpuMesh>();
            }
        }
        if (!g->vao) continue;
        glUniformMatrix4fv(u_model, 1, GL_FALSE, mp.world.m);
        glUniform4f(u_tint, mp.rgba[0], mp.rgba[1], mp.rgba[2], mp.rgba[3]);
        glBindVertexArray(g->vao);
        glUniform3f(glGetUniformLocation(prog, "shade"), 1, 1, 1);  // shortcut: rounds and debris are not dimmed in the shadow
        for (auto& p : g->parts) {
            if (p.blend) glEnable(GL_BLEND), glDepthMask(GL_FALSE), glBlendFunc(GL_SRC_ALPHA, p.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            glBindTexture(GL_TEXTURE_2D, p.tex);
            glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, reinterpret_cast<void*>(p.offset));
            if (p.blend) glDisable(GL_BLEND), glDepthMask(GL_TRUE), glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    }
    glUniform1i(u_mode, 2);
}

// Effect particles: camera-facing quads, farthest first, depth-tested without writing depth; BMOne adds, the rest
// blends by alpha. A texture of numAnimationFrames is read as a square grid of frames, row by row (unverified).
void Renderer::Impl::draw_sprites(const std::vector<Sprite>& sprites, const Camera& cam, const Mat4& vp) {
    if (sprites.empty()) return;
    if (!fx_prog) {
        static const char* vs = R"(#version 330 core
layout(location = 0) in vec3 pos; layout(location = 1) in vec2 uv; layout(location = 2) in vec4 col;
uniform mat4 vp; out vec2 v_uv; out vec4 v_col;
void main() { gl_Position = vp * vec4(pos, 1.0); v_uv = uv; v_col = col; })";
        static const char* fs = R"(#version 330 core
in vec2 v_uv; in vec4 v_col; uniform sampler2D tex; out vec4 o;
void main() { o = texture(tex, v_uv) * v_col; })";
        fx_prog = glCreateProgram();
        glAttachShader(fx_prog, compile(GL_VERTEX_SHADER, vs));
        glAttachShader(fx_prog, compile(GL_FRAGMENT_SHADER, fs));
        glLinkProgram(fx_prog);
        glGenVertexArrays(1, &fx_vao);
        glBindVertexArray(fx_vao);
        glGenBuffers(1, &fx_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, fx_vbo);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, nullptr);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, reinterpret_cast<void*>(12));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 36, reinterpret_cast<void*>(20));
        for (GLuint a = 0; a < 3; ++a) glEnableVertexAttribArray(a);
    }
    float cy = std::cos(cam.yaw), sy = std::sin(cam.yaw), cp = std::cos(cam.pitch), sp = std::sin(cam.pitch);
    float fwd[3] = {sy * cp, sp, cy * cp}, right[3] = {cy, 0, -sy};
    float up[3] = {fwd[1] * right[2] - fwd[2] * right[1], fwd[2] * right[0] - fwd[0] * right[2], fwd[0] * right[1] - fwd[1] * right[0]};
    std::vector<std::pair<float, const Sprite*>> order;
    order.reserve(sprites.size());
    for (const Sprite& s : sprites) {
        float d = (s.pos[0] - cam.x) * fwd[0] + (s.pos[1] - cam.y) * fwd[1] + (s.pos[2] - cam.z) * fwd[2];
        if (d > 0.1f) order.push_back({d, &s});
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    glUseProgram(fx_prog);
    glUniformMatrix4fv(glGetUniformLocation(fx_prog, "vp"), 1, GL_FALSE, vp.m);
    glUniform1i(glGetUniformLocation(fx_prog, "tex"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(fx_vao);
    glBindBuffer(GL_ARRAY_BUFFER, fx_vbo);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    std::vector<float> v;
    for (size_t i = 0; i < order.size();) {  // runs of one texture and blend mode
        const Sprite& first = *order[i].second;
        v.clear();
        for (; i < order.size() && *order[i].second->texture == *first.texture && order[i].second->additive == first.additive; ++i) {
            const Sprite& s = *order[i].second;
            int n = std::max(1, static_cast<int>(std::lround(std::sqrt(static_cast<float>(s.frames)))));
            float nf = static_cast<float>(n), u0 = static_cast<float>(s.frame % n) / nf, v0 = static_cast<float>((s.frame / n) % n) / nf, du = 1.0f / nf;
            float h = s.size * 0.5f, w = h * (s.ratio > 0 ? s.ratio : 1.0f), a = s.rotation * 3.14159265f / 180, ca = std::cos(a), sa = std::sin(a);
            float cx[4] = {-w, w, -w, w}, cyy[4] = {-h, -h, h, h}, uu[4] = {u0, u0 + du, u0, u0 + du}, vv[4] = {v0 + du, v0 + du, v0, v0};
            for (int c : {0, 1, 2, 2, 1, 3}) {
                float x = cx[c] * ca - cyy[c] * sa, y = cx[c] * sa + cyy[c] * ca;
                v.insert(v.end(), {s.pos[0] + right[0] * x + up[0] * y, s.pos[1] + right[1] * x + up[1] * y, s.pos[2] + right[2] * x + up[2] * y,
                                   uu[c], vv[c], s.rgba[0], s.rgba[1], s.rgba[2], s.rgba[3]});
            }
        }
        glBlendFunc(GL_SRC_ALPHA, first.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, textures->get(*first.texture));
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * 4), v.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size() / 9));
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(prog);
}

Renderer::Impl::Impl(const Vfs& vfs_, Con& con, const Heightmap& hm, const TerrainInfo& info, const std::vector<DrawItem>& scene, bool objects)
    : vfs(vfs_) {
    const Vfs& vfs = vfs_;
    // Terrain grid: one vertex per sample, normals from central differences. Layout as meshes (pos, normal, uv).
    const int n = hm.n;
    const float cell = info.world_size / static_cast<float>(n);
    std::vector<float> verts;
    verts.reserve(static_cast<size_t>(n) * n * 10);
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < n; ++c) {
            float dx = hm.height(r, std::min(c + 1, n - 1)) - hm.height(r, std::max(c - 1, 0));
            float dz = hm.height(std::min(r + 1, n - 1), c) - hm.height(std::max(r - 1, 0), c);
            float nx = -dx, ny = 2 * cell, nz = -dz, l = std::sqrt(nx * nx + ny * ny + nz * nz);
            verts.insert(verts.end(), {static_cast<float>(c) * cell, hm.height(r, c), static_cast<float>(r) * cell, nx / l, ny / l, nz / l, 0, 0, 0, 0});
        }
    float wl = info.water_level;
    ws = info.world_size;
    water_first = verts.size() / 10;
    // Water: vertices every 16 m, as the original's, their colour in the normal and their opacity in u.
    const auto water_arg = [&](const char* key, const char* other = "") {
        std::string v;
        for (auto& [k, a] : con.settings["water"])
            if ((k == key || k == other) && !a.empty()) v = a[0];
        return v;
    };
    const auto water_num = [&](const char* key, float def) {
        const std::string s = water_arg(key);
        const float v = s.empty() ? def : static_cast<float>(std::atof(s.c_str()));
        return std::isfinite(v) ? v : def;
    };
    const auto water_vec = [&](const std::string& s, float* v) {
        if (s.empty()) return;
        parse_vec3(s, v);
        if (s.find('/') == std::string::npos) v[1] = v[2] = v[0];  // one value: grey
    };
    WaterLook look;
    water_vec(water_arg("color", "shallowcolor"), look.shallow);  // one setting under two names
    water_vec(water_arg("deepcolor"), look.deep);
    look.colour_depth = water_num("watercolordepth", look.colour_depth);
    look.alpha_depth = water_num("wateralphadepth", look.alpha_depth);
    look.shore_alpha = std::clamp(water_num("watershallowalpha", look.shore_alpha), 0.0f, 1.0f);
    const int wn = wl != 0 && hm.n > 1 ? static_cast<int>(std::ceil(ws / 16)) : 0;  // level 0: none (PatchTerrain::drawWater)
    const auto water_vertex = [&](int i, int j) {
        const float x = std::min(static_cast<float>(i) * 16, ws), z = std::min(static_cast<float>(j) * 16, ws);
        const auto c = look.at(wl - terrain_height(hm, ws, x, z));
        verts.insert(verts.end(), {x, wl, z, c[0], c[1], c[2], c[3], 0, 0, 0});
    };
    for (int j = 0; j < wn; ++j)
        for (int i = 0; i < wn; ++i)
            for (auto [a, b] : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}) water_vertex(i + a, j + b);
    water_count = wn * wn * 6;
    std::vector<uint32_t> idx;
    idx.reserve(static_cast<size_t>(n - 1) * (n - 1) * 6);
    const int side = 16;  // cells of a patch: what is left out together when out of view
    for (int r0 = 0; r0 + 1 < n; r0 += side)
        for (int c0 = 0; c0 + 1 < n; c0 += side) {
            const int r1 = std::min(r0 + side, n - 1), c1 = std::min(c0 + side, n - 1);
            const size_t first = idx.size();
            float lo = hm.height(r0, c0), hi = lo;
            for (int r = r0; r <= r1; ++r)
                for (int c = c0; c <= c1; ++c) lo = std::min(lo, hm.height(r, c)), hi = std::max(hi, hm.height(r, c));
            for (int r = r0; r < r1; ++r)
                for (int c = c0; c < c1; ++c) {
                    uint32_t a = static_cast<uint32_t>(r * n + c), b = a + 1, d = a + static_cast<uint32_t>(n), e = d + 1;
                    idx.insert(idx.end(), {a, d, b, b, d, e});
                }
            const float w = static_cast<float>(c1 - c0) * cell, h = hi - lo, l = static_cast<float>(r1 - r0) * cell;
            patches.push_back({{static_cast<float>(c0) * cell + w / 2, lo + h / 2, static_cast<float>(r0) * cell + l / 2}, std::sqrt(w * w + h * h + l * l) / 2, first * 4, static_cast<GLsizei>(idx.size() - first)});
        }

    for (int s = 0; s < 2; ++s)
        for (Patch& p : patches) {
            const int r = static_cast<int>(idx[p.offset / 4]) / n, c = static_cast<int>(idx[p.offset / 4]) % n;
            if (r + side >= n || c + side >= n) continue;  // the last ones are cut short: whole always
            const auto [tris, off] = terrain_patch(hm, r, c, side, 2 << s);
            p.simple[s] = {idx.size() * 4, static_cast<GLsizei>(tris.size()), off};
            idx.insert(idx.end(), tris.begin(), tris.end());
        }

    GpuMesh terrain;
    upload_buffers(terrain, verts, idx);
    vao = terrain.vao;

    // Colour tiles Tx<a>x<b>.dds, ntiles x ntiles of equal size, as one texture array.
    int ntiles = 0;
    auto tile = [&](int a, int b) {
        char s[32];
        std::snprintf(s, sizeof s, "%02dx%02d.dds", a, b);
        return info.tex_base + s;
    };
    // Some maps leave tiles out (open sea): grid size comes from the highest index present.
    Image first;
    for (int a = 0; a < 64; ++a)
        for (int b = 0; b < 64; ++b)
            if (vfs.has(tile(a, b))) {
                ntiles = std::max({ntiles, a + 1, b + 1});
                if (first.w == 0) first = dds_decode(vfs.read(tile(a, b)));
            }
    GLuint tiles;
    glGenTextures(1, &tiles);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, tiles);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (ntiles > 0)
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, first.w, first.h, ntiles * ntiles, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    // shortcut: missing tiles are drawn neutral grey; what the original engine shows there is unverified.
    std::vector<uint8_t> grey(first.rgba.size(), 110);
    const int mm_n = 512;  // minimap texels per side
    std::vector<uint8_t> mm(static_cast<size_t>(mm_n) * mm_n * 4, 110);
    for (int a = 0; a < ntiles; ++a)
        for (int b = 0; b < ntiles; ++b) {
            Image img = vfs.has(tile(a, b)) ? dds_decode(vfs.read(tile(a, b))) : Image{first.w, first.h, grey};
            if (img.w != first.w || img.h != first.h) throw std::runtime_error("colour tiles differ in size: " + tile(a, b));
            const int side = img.w / 4;
            if (shadow.luma.empty()) shadow.blocks = side * ntiles, shadow.luma.resize(static_cast<size_t>(shadow.blocks) * shadow.blocks);
            for (int by = 0; by < side; ++by)
                for (int bx = 0; bx < side; ++bx) {
                    float sum = 0;
                    for (int k = 0; k < 16; ++k) {
                        const uint8_t* c = &img.rgba[(static_cast<size_t>(std::min(by * 4 + k / 4, img.h - 1)) * img.w + bx * 4 + k % 4) * 4];
                        sum += static_cast<float>(c[0]) * 0.3f + static_cast<float>(c[1]) * 0.59f + static_cast<float>(c[2]) * 0.11f;
                    }
                    shadow.luma[static_cast<size_t>(b * side + by) * shadow.blocks + a * side + bx] = static_cast<uint8_t>(sum / 16);
                }
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, a * ntiles + b, img.w, img.h, 1, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
            // the tile's share of the minimap, nearest texel (u along x, v along z as the terrain shader samples)
            for (int i = a * mm_n / ntiles; i < (a + 1) * mm_n / ntiles; ++i)
                for (int j = b * mm_n / ntiles; j < (b + 1) * mm_n / ntiles; ++j) {
                    float fu = (static_cast<float>(i) + 0.5f) * static_cast<float>(ntiles) / mm_n - static_cast<float>(a);
                    float fv = (static_cast<float>(j) + 0.5f) * static_cast<float>(ntiles) / mm_n - static_cast<float>(b);
                    int px = std::clamp(static_cast<int>(fu * static_cast<float>(img.w)), 0, img.w - 1);
                    int py = std::clamp(static_cast<int>(fv * static_cast<float>(img.h)), 0, img.h - 1);
                    std::copy_n(&img.rgba[(static_cast<size_t>(py) * img.w + px) * 4], 4, &mm[(static_cast<size_t>(j) * mm_n + i) * 4]);
                }
        }
    if (hm.n > 0 && info.world_size > 0)  // under water: tinted as the water plane is drawn
        for (int j = 0; j < mm_n; ++j)
            for (int i = 0; i < mm_n; ++i) {
                int row = std::min(hm.n - 1, j * hm.n / mm_n), col = std::min(hm.n - 1, i * hm.n / mm_n);
                if (hm.height(row, col) >= info.water_level) continue;
                uint8_t* c = &mm[(static_cast<size_t>(j) * mm_n + i) * 4];
                const float w[3] = {0.12f, 0.30f, 0.45f};
                for (int k = 0; k < 3; ++k) c[k] = static_cast<uint8_t>(static_cast<float>(c[k]) * 0.25f + w[k] * 255 * 0.75f);
            }
    // Alpha marks what the original counts as outside the world (terrain.md): past game.setActiveCombatArea or on
    // material 7; the HUD hatches it (0 outside, 255 inside).
    {
        for (size_t k = 3; k < mm.size(); k += 4) mm[k] = 255;
        float area[4] = {};
        for (auto& [m, a] : con.settings["game"])
            if (m == "setactivecombatarea" && a.size() >= 4)
                for (int k = 0; k < 4; ++k) area[k] = static_cast<float>(std::atof(a[static_cast<size_t>(k)].c_str()));
        std::vector<uint8_t> mat;
        if (!info.material_map.empty() && vfs.has(Vfs::key(info.material_map) + ".raw")) mat = vfs.read(Vfs::key(info.material_map) + ".raw");
        for (int j = 0; j < mm_n; ++j)
            for (int i = 0; i < mm_n; ++i) {
                float x = (static_cast<float>(i) + 0.5f) / mm_n * info.world_size, z = (static_cast<float>(j) + 0.5f) / mm_n * info.world_size;
                if (outside_world(x, z, info.world_size, area, mat, info.material_size)) mm[(static_cast<size_t>(j) * mm_n + i) * 4 + 3] = 0;
            }
    }
    glActiveTexture(GL_TEXTURE0);
    Image map{mm_n, mm_n, mm};
    if (const std::string own = con.level_dir + "/textures/ingamemap.dds"; vfs.has(own)) {  // drawn by hand, with water, grid and the outside hatched
        map = dds_decode(vfs.read(own));
        const size_t row = static_cast<size_t>(map.w) * 4;
        for (int a = 0, b = map.h - 1; a < b; ++a, --b)  // its first row is the north, ours z = 0
            std::swap_ranges(&map.rgba[static_cast<size_t>(a) * row], &map.rgba[static_cast<size_t>(a) * row] + row, &map.rgba[static_cast<size_t>(b) * row]);
        for (size_t k = 3; k < map.rgba.size(); k += 4) map.rgba[k] = 255;
    }
    minimap_tex = upload_texture(map);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE1);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    anisotropic(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glActiveTexture(GL_TEXTURE0);
    std::printf("colour tiles: %dx%d\n", ntiles, ntiles);
    // Detail texture (Berlin: grey gravel, 512 x 512 DXT5), on unit 3.
    float detail_scale = 0;
    if (!info.detail.empty() && vfs.has(Vfs::key(info.detail) + ".dds")) {
        try {
            Image d = dds_decode(vfs.read(Vfs::key(info.detail) + ".dds"));
            GLuint dt;
            glGenTextures(1, &dt);
            glActiveTexture(GL_TEXTURE3);
            glBindTexture(GL_TEXTURE_2D, dt);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, d.w, d.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, d.rgba.data());
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            anisotropic(GL_TEXTURE_2D);
            glActiveTexture(GL_TEXTURE0);
            detail_scale = 1.0f / 4.0f;  // shortcut: one repeat per 4 m, pebble size matched by eye to the original
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "detail texture: %s\n", ex.what());
        }
    }

    // Meshes: one GPU copy per file, shared by all instances.
    std::vector<std::string> alt;
    for (auto& [method, args] : con.settings["texturemanager"])
        if (method == "alternativepath" && !args.empty()) alt.push_back(args[0]);
    textures = std::make_unique<Textures>(vfs, alt);
    // Level look: sky box, sun, fog and light colours (Init.con, Init/SkyAndSun.con).
    auto setting = [&](const std::string& sub, const std::string& key) -> std::string {
        std::string v;
        for (auto& [k, a] : con.settings[sub])
            if (k == key && !a.empty()) v = a[0];
        return v;
    };
    // a colour written as one value is grey (Battle_of_Britain: renderer.globalAmbientColor 0.08; read as r/0/0 it lit
    // every shadow red); 9 levels of the three mods write ambient, diffuse or specular colours so
    auto vec3_or = [&](const std::string& s, float x, float y, float z) {
        float v[3] = {x, y, z};
        if (!s.empty()) parse_vec3(s, v);
        if (!s.empty() && s.find('/') == std::string::npos) v[1] = v[2] = v[0];
        return std::vector<float>{v[0], v[1], v[2]};
    };
    auto sun = vec3_or(setting("sky", "sunlightdirectionvec"), 0.4f, 0.8f, 0.3f);
    auto amb = vec3_or(setting("renderer", "globalambientcolor"), 0.15f, 0.15f, 0.15f);
    auto amb2 = vec3_or(setting("renderer", "ambientcolor"), 0.1f, 0.1f, 0.1f);
    auto dif = vec3_or(setting("renderer", "diffusecolor"), 0.4f, 0.4f, 0.4f);
    auto fog = vec3_or(setting("renderer", "fogcolorvec"), 0.62f, 0.72f, 0.82f);
    std::copy(fog.begin(), fog.end(), fogc);
    // RenderSetup::setViewDistance / setFogStart / setFogEnd, in the script's order: a view distance sets both ends again
    // (Coral Sea, Omaha and others give their fog first, in vain); until one is set, 500 m with fog from 75 m.
    view_dist = 500, fog_start = 75, fog_end = 500;
    for (auto& [k, a] : con.settings["renderer"]) {
        const float v = a.empty() ? NAN : static_cast<float>(std::atof(a[0].c_str()));
        if (!std::isfinite(v)) continue;
        if (k == "setviewdistance") {
            const float cut = v * 0.25f > 50 ? 50.0f : 0.0f;
            view_dist = v, fog_start = v * 0.25f - cut, fog_end = v - cut;
        } else if (k == "fogstart" && v < view_dist && v < fog_end) fog_start = v;
        else if (k == "fogend" && v < view_dist) fog_end = v;
    }
    if (water_count > 0) {
        const char* const tex[3] = {"texlayer1", "texlayer2", "normalmap"};
        const char* const tile[3] = {"tilelayer1", "tilelayer2", "tilenormalmap"};
        const char* const speed[3] = {"scrolllayer1", "scrolllayer2", "scrollnormalmap"};
        const char* const dir[3] = {"scrolldirection1", "scrolldirection2", "scrolldirectionnormalmap"};
        const float dir0[3][3] = {{0, 1, 0}, {1, 0, 0}, {0, 1, 0}};
        for (int k = 0; k < 3; ++k) {
            water_tex[k] = textures->get(water_arg(tex[k]));
            water_tile[k] = water_num(tile[k], 1);
            float d[3] = {dir0[k][0], dir0[k][1], 0};
            if (const std::string s = water_arg(dir[k]); !s.empty()) d[0] = d[1] = 0, parse_vec3(s, d);
            const float l = std::sqrt(d[0] * d[0] + d[1] * d[1]), v = l > 0 ? water_num(speed[k], 0) / l : 0;
            water_scroll[k * 2] = d[0] * v, water_scroll[k * 2 + 1] = d[1] * v;
        }
        // the light's height shrunk by specularStreakFactor: the glitter becomes a streak towards the sun
        water_vec(water_arg("lightdirection"), water_light);
        water_light[1] *= water_num("specularstreakfactor", 1);
        const float l = std::sqrt(water_light[0] * water_light[0] + water_light[1] * water_light[1] + water_light[2] * water_light[2]);
        for (float& c : water_light) c = l > 0 ? c / l : 0;
        if (water_num("specularenable", 0) != 0) water_specular[0] = water_specular[1] = water_specular[2] = 1, water_vec(water_arg("specularcolor"), water_specular);
    }
    sky_rot = setting("sky", "setrotangle");
    std::string sky_file;
    if (con.templates.count("geometrytemplate") && con.templates["geometrytemplate"].count("skybox"))
        for (auto& [k, a] : con.templates["geometrytemplate"]["skybox"].props)
            if (k == "file" && !a.empty()) sky_file = "standardmesh/" + Vfs::key(a[0]) + ".sm";

    // Animation states: createState / setActiveState / copyState* / addTransitionWhenDone / setOtherState.
    states = anim_states(con.settings["animationstatemachine"], [&](const std::string& p) { return vfs.has(p); });
    fx1p = std::make_unique<Effects>(con);
    {
        const auto a = vec3_or(setting("terrain", "shadowambient"), 10, 10, 10);
        std::copy_n(a.data(), 3, shadow_ambient);
        if (const std::string t = setting("terrain", "shadowborderfadetime"); !t.empty()) shadow_fade = static_cast<float>(std::atof(t.c_str()));
        if (const std::string t = setting("terrain", "shadowsamplingcully"); !t.empty()) shadow.cull_y = static_cast<float>(std::atof(t.c_str()));
        if (const float l = std::hypot(sun[0], sun[2]); l > 1e-6f) sun_flat[0] = sun[0] / l, sun_flat[1] = sun[2] / l;
        ground = hm;
        // shortcut: a colour of several numbers gives its first; the original's silhouette is black, only the opacity counts
        for (auto& [k, a] : con.settings["shadermanager"])
            if (k == "settextureparam" && a.size() > 1 && lower(a[0]) == "envmap") surroundings = upload_cube(vfs, Vfs::key(a[1]));
        if (const std::string t = setting("shadow", "shadowcolor"); !t.empty()) shadow_opacity = std::clamp(static_cast<float>(std::atof(t.c_str())), 0.0f, 1.0f);
        std::copy_n(sun.data(), 3, shadow_sun);
        for (int k = 0; k < 8; ++k) {  // ShadowManager::setLightDirection
            const float l = std::sqrt(shadow_sun[0] * shadow_sun[0] + shadow_sun[1] * shadow_sun[1] + shadow_sun[2] * shadow_sun[2]);
            for (float& x : shadow_sun) x /= std::max(l, 1e-6f);
            if (shadow_sun[1] >= 0.8f) break;
            shadow_sun[1] = 0.82f;
        }
        if (const std::string own = con.level_dir + "/textures/lightmapshadowbits.lsb"; vfs.has(own)) {
            shadow.patches = lsb_parse(vfs.read(own));
            shadow.n = static_cast<int>(std::lround(std::sqrt(static_cast<double>(shadow.patches.size()))));
            if (static_cast<size_t>(shadow.n) * shadow.n != shadow.patches.size()) shadow.n = 0;
        }
    }
    item_mesh.assign(scene.size(), nullptr);
    anim_of_item.assign(scene.size(), -1);
    std::map<std::string, std::shared_ptr<Skin>> skins;
    int anim_errors = 0;
    for (size_t i = 0; i < scene.size(); ++i) {
        const DrawItem& item = scene[i];
        if (item.skin.empty()) continue;
        try {
            Animated a;
            a.item = i;
            a.gpu = upload_sm(sm_parse(vfs.read(item.mesh)), item.mesh, vfs, *textures, &a.base, &a.idx, true);
            {  // weld by rest position; winding sign from the stored normals
                size_t n = a.base.size() / 10;
                std::map<std::array<float, 3>, uint32_t> at;
                a.weld.resize(n);
                for (size_t v = 0; v < n; ++v)
                    a.weld[v] = at.emplace(std::array<float, 3>{a.base[v * 10], a.base[v * 10 + 1], a.base[v * 10 + 2]}, static_cast<uint32_t>(v)).first->second;
                double agree = 0;
                for (size_t t = 0; t + 2 < a.idx.size(); t += 3) {
                    const float *p0 = &a.base[a.idx[t] * 10], *p1 = &a.base[a.idx[t + 1] * 10], *p2 = &a.base[a.idx[t + 2] * 10];
                    float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
                    float fn[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                    agree += fn[0] * p0[3] + fn[1] * p0[4] + fn[2] * p0[5];
                }
                a.normal_sign = agree < 0 ? -1.0f : 1.0f;
            }
            auto& sk = skeletons[item.skeleton];
            if (!sk) sk = std::make_shared<Skeleton>(ske_parse(vfs.read(item.skeleton)));
            auto& sn = skins[item.skin];
            if (!sn) sn = std::make_shared<Skin>(skn_parse(vfs.read(item.skin)));
            a.skeleton = sk, a.skin = sn;
            a.map = skin_map(*sn, a.base, 10);
            a.to_ske = bone_index(*sn, *sk);
            for (auto& name : item.states) {
                if (name.empty()) continue;
                // shortcut: weapon-specific states ("Ub_StandAim" + weapon) resolve to the first state with that prefix.
                auto st = states.lower_bound(name);
                if (st == states.end() || st->first.compare(0, name.size(), name) != 0 || !vfs.has(st->second.baf)) continue;
                auto& an = anims[st->second.baf];
                if (!an) an = std::make_shared<Animation>(baf_parse(vfs.read(st->second.baf)));
                a.anims.push_back(an);
                a.speed = st->second.speed;
            }
            // Biped rigs (soldiers): 3ds Max space turned Y-up facing +z by pose() (docs/formats/anim.md).
            a.biped = !sk->empty() && (*sk)[0].name == "Bip01";
            a.phase = static_cast<float>(i % 17) / 17;  // shortcut: stands in for setUserRandomStartTime
            item_mesh[i] = a.gpu.get();
            a.anims0 = a.anims;
            anim_of_item[i] = static_cast<int>(animated.size());
            animated.push_back(std::move(a));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "animated %s: %s\n", item.mesh.c_str(), e.what());
            ++anim_errors;
        }
    }
    int mesh_errors = 0;
    for (auto& item : scene) {
        if (!item.skin.empty() || meshes.count(item.mesh)) continue;
        try {
            bool tree = item.mesh.size() > 3 && item.mesh.compare(item.mesh.size() - 3, 3, ".tm") == 0;
            meshes[item.mesh] = tree ? upload_tm(tm_parse(vfs.read(item.mesh)), *textures)
                                     : upload_sm(sm_parse(vfs.read(item.mesh)), item.mesh, vfs, *textures, nullptr, nullptr, true);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "mesh %s: %s\n", item.mesh.c_str(), e.what());
            meshes[item.mesh] = std::make_unique<GpuMesh>();
            ++mesh_errors;
        }
    }
    for (size_t i = 0; i < scene.size(); ++i)
        if (!item_mesh[i] && meshes.count(scene[i].mesh)) item_mesh[i] = meshes[scene[i].mesh].get();
    if (!sky_file.empty() && vfs.has(sky_file)) sky = upload_sm(sm_parse(vfs.read(sky_file)), sky_file, vfs, *textures);
    if (objects)
        std::printf("meshes: %zu unique, %d errors; animated %zu (%zu with animation), %d errors; textures missing %d, failed %d\n",
                    meshes.size(), mesh_errors, animated.size(),
                    static_cast<size_t>(std::count_if(animated.begin(), animated.end(), [](const Animated& a) { return !a.anims.empty(); })),
                    anim_errors, textures->missing, textures->failed);

    prog = glCreateProgram();
    glAttachShader(prog, compile(GL_VERTEX_SHADER, kVert));
    glAttachShader(prog, compile(GL_FRAGMENT_SHADER, kFrag));
    glLinkProgram(prog);
    // Two of its own for the solid: the same shaders with the mode fixed and no cut-outs. A phone's chip puts off whatever
    // might cut out, hidden or not.
    const auto fixed = [](std::initializer_list<std::pair<const char*, const char*>> changes) {
        const GLuint made = glCreateProgram();
        for (const auto& [type, src] : {std::pair{GL_VERTEX_SHADER, kVert}, {GL_FRAGMENT_SHADER, kFrag}}) {
            std::string text = src;
            for (const auto& [from, to] : changes)
                if (const size_t at = text.find(from); at != std::string::npos) text.replace(at, std::strlen(from), to);
            glAttachShader(made, compile(type, text.c_str()));
        }
        glLinkProgram(made);
        return made;
    };
    ground_prog = fixed({{"uniform int mode;", "const int mode = 0;"}});
    solid_prog = fixed({{"uniform int mode;", "const int mode = 2;"}, {"uniform int sprite;", "const int sprite = 0;"}, {"uniform float opacity;", "const float opacity = -1.0;"}, {"discard;", "{}"}});
    const auto places = [](GLuint of) {
        const auto at = [&](const char* name) { return glGetUniformLocation(of, name); };
        return Places{at("shade"), at("arrayed"), at("mirror"), at("opacity"), at("many"), at("spots"), at("unlit"), at("alpha_ref"), at("mat_diffuse"), at("mat_specular"),
                      at("model"), at("mode"), at("sprite"), at("has_lm"), at("scroll")};
    };
    cut_at = places(prog), solid_at = places(solid_prog);
    u_scroll = glGetUniformLocation(prog, "scroll"), u_sprite = glGetUniformLocation(prog, "sprite"), u_has_lm = glGetUniformLocation(prog, "has_lm");
    u_vp = glGetUniformLocation(prog, "vp"), u_model = glGetUniformLocation(prog, "model"), u_mode = glGetUniformLocation(prog, "mode"),
    u_right = glGetUniformLocation(prog, "cam_right"), u_cam = glGetUniformLocation(prog, "cam_pos");
    for (const GLuint one : {ground_prog, solid_prog, prog}) {  // the last stays in use
        glUseProgram(one);
        for (const auto& [name, unit] : {std::pair{"tex", 0}, {"tiles", 1}, {"lmap", 2}, {"detail", 3}, {"water2", 4}, {"water_n", 5}, {"silhouettes", 6}, {"surroundings", 7}, {"texs", 8}})
            glUniform1i(glGetUniformLocation(one, name), unit);
        glUniform1i(glGetUniformLocation(one, "ntiles"), ntiles);
        glUniform1f(glGetUniformLocation(one, "world"), info.world_size);
        glUniform1f(glGetUniformLocation(one, "detail_scale"), detail_scale);
        glUniform1f(glGetUniformLocation(one, "lm_scale"), 2.0f);
        glUniformMatrix4fv(glGetUniformLocation(one, "model"), 1, GL_FALSE, Mat4::identity().m);
        float l = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
        // sky.sunLightDirectionVec points at the sun (RenderSetup::renderWorld lights along its negative); the shadows
        // baked into the colour tiles fall away from it.
        glUniform3f(glGetUniformLocation(one, "sun_dir"), sun[0] / l, sun[1] / l, sun[2] / l);
        glUniform3f(glGetUniformLocation(one, "ambient"), amb[0] + amb2[0], amb[1] + amb2[1], amb[2] + amb2[2]);
        const auto spec = vec3_or(setting("renderer", "specularcolor"), 1, 1, 1);
        const auto skin = vec3_or(setting("renderer", "animatedmeshambientcolor"), amb[0], amb[1], amb[2]);
        glUniform3f(glGetUniformLocation(one, "skin_ambient"), skin[0] + amb2[0], skin[1] + amb2[1], skin[2] + amb2[2]);
        glUniform3f(glGetUniformLocation(one, "shade"), 1, 1, 1);
        glUniform3f(glGetUniformLocation(one, "specular"), spec[0], spec[1], spec[2]);
        glUniform3f(glGetUniformLocation(one, "diffuse"), dif[0], dif[1], dif[2]);
        glUniform3f(glGetUniformLocation(one, "fog_color"), fogc[0], fogc[1], fogc[2]);
        glUniform2f(glGetUniformLocation(one, "fog_range"), fog_start, fog_end);
    }
    glEnable(GL_DEPTH_TEST);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

// How much light an item stands in, 0 to 255 (terrain.md, "Objects in the shadow").
float Renderer::Impl::shade_of(const std::vector<DrawItem>& scene, size_t i, float now) {
    const bool moves = scene[i].root >= 0 || !scene[i].skin.empty();
    if (scene[i].root >= 0) i = static_cast<size_t>(scene[i].root);
    if (shades.size() < scene.size()) shades.resize(scene.size());
    Shade& s = shades[i];
    if (s.when == now) return s.light;
    const float *p = scene[i].world.m + 12, since = now - s.when;
    const bool first = s.when < 0 || since < 0 || since > 1;
    s.when = now;
    const auto at = [&](float x, float z) { return shadow.at(x / ws, z / ws, p[1] - terrain_height(ground, ws, x, z)); };
    if (moves) {
        const float part = first || shadow_fade <= 0 ? 1.0f : std::min(since / shadow_fade, 1.0f);
        return s.light += (at(p[0], p[2]) - s.light) * part;
    }
    if (!first && std::equal(p, p + 3, s.pos)) return s.light;
    std::copy(p, p + 3, s.pos);
    s.light = 255;
    const GpuMesh* g = item_mesh[i];
    if (!g || std::max({g->size[0], g->size[1], g->size[2]}) > 5 || at(p[0], p[2]) >= 100) return s.light;
    // five points just outside it, towards the sun: in the shadow if most of them are. shortcut: its radius is half
    // its box's diagonal; the original's own is not read
    const float r = 0.55f * std::sqrt(g->size[0] * g->size[0] + g->size[1] * g->size[1] + g->size[2] * g->size[2]);
    float sum = 0;
    int dark = 0;
    for (float turn : {-0.3927f, -0.2356f, -0.0785f, 0.0785f, 0.2356f}) {
        const float c = std::cos(turn), d = std::sin(turn);
        const float l = at(p[0] + (c * sun_flat[0] + d * sun_flat[1]) * r, p[2] + (c * sun_flat[1] - d * sun_flat[0]) * r);
        if (l < 100) sum += l, ++dark;
    }
    if (dark > 2) s.light = sum / static_cast<float>(dark);
    return s.light;
}

// The silhouettes of what moves near the camera, one square each, seen from the sun (ShadowManager, Mac client); how many.
int Renderer::Impl::cast_shadows(const std::vector<DrawItem>& scene, const std::vector<SoldierView>& soldiers, const Camera& cam) {
    constexpr int kMost = 10, kSide = 128;  // numberOfActiveShadows; the original's texture. The shader knows both, and the four a row
    if (shadow_opacity <= 0 || !quality.shadows) return 0;
    struct Caster { float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}, dist = 0; std::vector<std::pair<size_t, Mat4>> items; };
    std::vector<Caster> all;
    const auto near_by = [&](const Mat4& m) { return std::hypot(m.m[12] - cam.x, m.m[13] - cam.y, m.m[14] - cam.z) < 50; };
    const auto grow = [](Caster& c, const Mat4& m, const float p[3]) {
        for (int k = 0; k < 3; ++k) {
            const float x = m.m[k] * p[0] + m.m[4 + k] * p[1] + m.m[8 + k] * p[2] + m.m[12 + k];
            c.lo[k] = std::min(c.lo[k], x), c.hi[k] = std::max(c.hi[k], x);
        }
    };
    for (size_t i = 0; i < scene.size(); ++i) {
        const DrawItem& item = scene[i];
        if (!item.casts || item.root < 0 || item.cockpit == 2 || !item.skin.empty() || !item_mesh[i] || !item_mesh[i]->vao || !near_by(scene[static_cast<size_t>(item.root)].world) || !near_by(item.world)) continue;
        if (all.empty() || scene[all.back().items[0].first].root != item.root) all.emplace_back();
        all.back().items.push_back({i, item.world});
        const GpuMesh& g = *item_mesh[i];
        for (int corner = 0; corner < 8; ++corner) {
            const float p[3] = {g.lo[0] + g.size[0] * static_cast<float>(corner & 1), g.lo[1] + g.size[1] * static_cast<float>(corner >> 1 & 1), g.lo[2] + g.size[2] * static_cast<float>(corner >> 2)};
            grow(all.back(), item.world, p);
        }
    }
    for (const SoldierView& sv : soldiers) {
        if (sv.first_person) continue;
        Caster c;
        for (size_t i = sv.first; i < sv.first + sv.parts && i < scene.size(); ++i) {
            if (anim_of_item[i] < 0 || !item_mesh[i] || !item_mesh[i]->vao || !near_by(scene[i].world)) continue;
            c.items.push_back({i, scene[i].world});
            for (const Mat4& b : animated[static_cast<size_t>(anim_of_item[i])].bones) grow(c, scene[i].world, b.m + 12);
        }
        if (c.items.empty()) continue;
        for (int k = 0; k < 3; ++k) c.lo[k] -= 0.2f, c.hi[k] += 0.2f;  // flesh around the bones
        for (auto& [i, at] : held)
            if (std::any_of(c.items.begin(), c.items.end(), [&](auto& x) { return x.first == at.second; }) && item_mesh[i] && item_mesh[i]->vao) c.items.push_back({i, at.first});
        all.push_back(std::move(c));
    }
    if (all.empty()) return 0;
    for (Caster& c : all) c.dist = std::hypot((c.lo[0] + c.hi[0]) / 2 - cam.x, (c.lo[1] + c.hi[1]) / 2 - cam.y, (c.lo[2] + c.hi[2]) / 2 - cam.z);
    std::sort(all.begin(), all.end(), [](const Caster& a, const Caster& b) { return a.dist < b.dist; });  // the original: whoever comes first
    if (all.size() > kMost) all.resize(kMost);

    GLint fbo = 0, port[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo), glGetIntegerv(GL_VIEWPORT, port);
    if (!shadow_fbo) {
        glGenTextures(1, &shadow_tex), glGenFramebuffers(1, &shadow_fbo);
        glActiveTexture(GL_TEXTURE6), glBindTexture(GL_TEXTURE_2D, shadow_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kSide * 4, kSide * 3, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
        for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_LINEAR);
        for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
        glActiveTexture(GL_TEXTURE0);
        glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shadow_tex, 0);
    }
    glActiveTexture(GL_TEXTURE6), glBindTexture(GL_TEXTURE_2D, 0), glActiveTexture(GL_TEXTURE0);  // not read while written
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo);
    glViewport(0, 0, kSide * 4, kSide * 3);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);  // once, and one pass for all: each change of target is a pass of its own to a phone's chip
    glUniform1i(u_mode, 7), glUniform1i(u_sprite, 0);
    const float* s = shadow_sun;
    const float l = std::hypot(s[0], s[2]), right[3] = {l > 1e-4f ? -s[2] / l : 1, 0, l > 1e-4f ? s[0] / l : 0};
    const float up[3] = {s[1] * right[2] - s[2] * right[1], s[2] * right[0] - s[0] * right[2], s[0] * right[1] - s[1] * right[0]};
    int n = 0;
    for (const Caster& c : all) {
        float mid[3], r = 0;
        for (int k = 0; k < 3; ++k) mid[k] = (c.lo[k] + c.hi[k]) / 2, r += (c.hi[k] - mid[k]) * (c.hi[k] - mid[k]);
        r = 1.02f * std::sqrt(r);
        const float over = std::fabs(mid[1] - (c.hi[1] - c.lo[1]) / 2 - terrain_height(ground, ws, mid[0], mid[2]));
        const float alpha = shadow_opacity * (1 - over / 10) * std::clamp((50 + r - c.dist) / 5, 0.0f, 1.0f);
        if (alpha <= 0) continue;
        Mat4 m = Mat4::identity();
        for (int k = 0; k < 3; ++k) m.m[k * 4] = right[k] / r, m.m[k * 4 + 1] = up[k] / r, m.m[k * 4 + 2] = -s[k] / r;
        for (int row = 0; row < 3; ++row) m.m[12 + row] = -(m.m[row] * mid[0] + m.m[4 + row] * mid[1] + m.m[8 + row] * mid[2]);
        glViewport(n % 4 * kSide, n / 4 * kSide, kSide, kSide);
        glUniformMatrix4fv(u_vp, 1, GL_FALSE, m.m);
        for (auto& [i, at] : c.items) {
            glUniformMatrix4fv(u_model, 1, GL_FALSE, at.m);
            glBindVertexArray(item_mesh[i]->vao);
            size_t from = 0;
            GLsizei count = 0;  // a silhouette has no look: solid parts that follow one another are one draw
            const auto run = [&] { if (count) glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, reinterpret_cast<void*>(from)); };
            for (auto& p : item_mesh[i]->parts) {
                if (p.blend) continue;
                if (count && from + static_cast<size_t>(count) * 4 == p.offset) count += p.count;
                else run(), from = p.offset, count = p.count;
            }
            run();
        }
        std::copy(m.m, m.m + 16, caster_at + n * 16), caster_alpha[n] = alpha;
        ++n;
    }
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(fbo)), glViewport(port[0], port[1], port[2], port[3]);
    glActiveTexture(GL_TEXTURE6), glBindTexture(GL_TEXTURE_2D, shadow_tex), glActiveTexture(GL_TEXTURE0);
    return n;
}

void Renderer::Impl::draw(const std::vector<DrawItem>& scene, const Camera& cam, const Camera& hands, int W, int H, float seconds, bool show_collision,
                          const std::vector<float>& projectiles, const std::vector<SoldierView>& soldiers, const std::vector<Sprite>& sprites,
                          const std::vector<MeshParticle>& fx_meshes) {
    const Mat4 identity = Mat4::identity();
    fx1p->step(fx1p_clock < 0 ? 0.0f : std::clamp(seconds - fx1p_clock, 0.0f, 0.1f));
    fx1p_clock = seconds;
    textures->build();
        // near plane 0.1 m, the original's (RenderView::RenderView): a swimmer's eyes are 0.25 m above the water
        float fog_at[2];
        {  // RenderSetup::setViewDistance again, with the options' part of the level's (Mac client BfMenu::updateHud)
            const float v = view_dist * quality.view, cut = v * 0.25f > 50 ? 50.0f : 0.0f;
            const bool whole = quality.view >= 1;
            fog_at[0] = whole ? fog_start : v * 0.25f - cut, fog_at[1] = whole ? fog_end : v - cut;
            glUniform2fv(glGetUniformLocation(prog, "fog_range"), 1, fog_at);
        }
        const auto sees = [&](float end) { return perspective(cam.fov, static_cast<float>(W) / static_cast<float>(H), 0.1f, end) * view(cam.x, cam.y, cam.z, cam.yaw, cam.pitch, cam.roll); };
        glUniform3f(u_cam, cam.x, cam.y, cam.z);
        const Mat4 vp = sees(0.1f + view_dist * quality.view);  // nothing beyond the view distance (RenderView::updateProjectionMatrix, getFrustum)
        glUniformMatrix4fv(u_vp, 1, GL_FALSE, vp.m);
        glUniform3f(u_right, std::cos(cam.yaw), 0.0f, -std::sin(cam.yaw));

        // Soldier animation states chosen by the game (lower / upper body, death hold).
        for (const SoldierView& sv : soldiers) {
            const ResolvedUpper res = resolve_upper(states, {sv.upper, sv.weapon, sv.upper_hold, sv.weapon_hold, sv.span},
                                                    sv.first_person, sv.hold, seconds);
            // the same for all its parts
            float ls = 0, us = 0;
            const auto lower = sv.lower.empty() ? nullptr : state_anim(sv.lower, sv.first_person, &ls);
            const auto upper = res.upper.empty() ? nullptr : state_anim(res.upper, sv.first_person, &us);
            const float morphs[2] = {state_morph(sv.lower), state_morph(res.upper)};
            for (size_t i = sv.first; i < sv.first + sv.parts && i < anim_of_item.size(); ++i) {
                if (anim_of_item[i] < 0) continue;
                Animated& a = animated[static_cast<size_t>(anim_of_item[i])];
                if (a.anims0.empty()) continue;
                a.phase = static_cast<float>(sv.first % 17) / 17;  // one for all its parts: apart, the hands slid along the gun
                a.anims = a.anims0, a.hold = sv.hold, a.upper_speed = 0, a.upper_hold = res.upper_hold, a.span = res.span;
                a.lower_speed = 0, a.lower_hold = sv.lower_hold;
                if (lower) a.anims[0] = lower, a.lower_speed = ls;
                // First person: the 1p arms' animations only; the legs' 3p states lifted the hands (and the gun) into view.
                if (sv.first_person) a.anims[0] = nullptr;
                if (upper && a.anims.size() >= 2) a.anims[1] = upper, a.upper_speed = us;
                // On to a new state from the pose of the last one (AnimationStateMachineInstance::updateState), but
                // for one who stood up from the dead, changed view or was not drawn for a while
                const float since = seconds - a.posed;
                const bool anew = since < 0 || since > 0.25f || a.first_person != sv.first_person || (a.was_held && sv.hold == -1);
                a.blend.weights.resize(2, 1);
                for (size_t k = 0; k < 2; ++k) {
                    const std::string& to = k ? res.upper : sv.lower;
                    const float morph = morphs[k];
                    float& w = a.blend.weights[k];
                    if (anew || morph > 1000) w = 1;
                    else w = a.in[k] == to ? std::min(1.0f, w + since * morph) : 0;
                    a.in[k] = to;
                }
                a.first_person = sv.first_person, a.was_held = sv.hold != -1, a.half = sv.half;
            }
        }
        // Skinning on the CPU. A state's speed is cycles of its animation per second, however many frames that has
        // (AnimationStateMachineInstance::updateState, BoneAnimation::applyOnSkeleton); once: held on the last frame.
        const auto at = [](const Animation& an, float cycles, bool once) {
            const float n = static_cast<float>(an.frames);
            return once ? std::clamp(cycles, 0.0f, 1.0f) * std::max(n - 1.01f, 0.0f) : (cycles - std::floor(cycles)) * n;
        };
        std::vector<Animated*> posed;
        const Animated* lead = nullptr;  // the last one posed: a soldier's parts share skeleton, animations and time
        std::vector<const Animation*> lead_list;
        std::vector<float> lead_frames;
        PoseBlend lead_from;
        for (auto& a : animated) {
            if (a.anims.empty()) continue;
            float dx = scene[a.item].world.m[12] - cam.x, dz = scene[a.item].world.m[14] - cam.z;
            if (dx * dx + dz * dz > 300.f * 300.f) continue;
            // out of sight, and its shadow too (cast_shadows: to 50 m, under 10 m high, the sun never low)
            if (!ball_in_view(vp, scene[a.item].world.m + 12, dx * dx + dz * dz > 60.f * 60.f ? 6 : 12)) continue;
            std::vector<const Animation*> list;
            for (auto& an : a.anims) list.push_back(an.get());
            std::vector<float> frames(list.size(), 0.0f);
            for (size_t k = 0; k < list.size(); ++k)
                if (list[k]) frames[k] = a.hold != -1 ? at(*list[k], (seconds - a.hold) * a.speed, true) : at(*list[k], seconds * a.speed + a.phase, false);
            // the upper body at its own speed / start; reloads fill the weapon's reloadTime
            if (list.size() >= 2 && list[1] && a.hold == -1 && a.upper_speed != 0)
                frames[1] = a.upper_hold < 0 ? at(*list[1], seconds * a.upper_speed + a.phase, false)
                                             : at(*list[1], (seconds - a.upper_hold) * (a.span > 0 ? 1 / a.span : a.upper_speed), true);
            if (a.hold == -1 && !list.empty() && list[0] && a.lower_speed != 0)  // the legs at their state's speed
                frames[0] = a.lower_hold < 0 ? at(*list[0], seconds * a.lower_speed + a.phase, false)
                                             : at(*list[0], (seconds - a.lower_hold) * std::fabs(a.lower_speed), true);
            if (lead && lead->skeleton == a.skeleton && lead->biped == a.biped && lead->half == a.half && list == lead_list && frames == lead_frames &&
                a.blend.weights == lead_from.weights && a.blend.bones == lead_from.bones) {
                a.bones = lead->bones, a.blend = lead->blend;
            } else {
                lead_from = a.blend;
                auto world = pose(*a.skeleton, list, frames, a.biped, a.biped ? &a.blend : nullptr);
                if (a.half) fold_tree(*a.skeleton, "Bip01 Pelvis", world);  // BFSoldier::setUseSeat
                a.bones = std::move(world);
                lead = &a, lead_list = std::move(list), lead_frames = std::move(frames);
            }
            a.posed = seconds;
            posed.push_back(&a);
        }
        const std::function<void(size_t)> skin = [&](size_t n) {
            Animated& a = *posed[n];
            thread_local std::vector<float> skinned, acc;
            skin_apply(*a.skin, a.map, a.to_ske, a.bones, a.base, 10, skinned);
            if (a.out.size() != a.base.size()) a.out = a.base;
            for (size_t v = 0; v < skinned.size() / 3; ++v) std::memcpy(&a.out[v * 10], &skinned[v * 3], 12);
            // Smooth normals of the posed mesh: area-weighted face normals summed per welded vertex.
            acc.assign(skinned.size(), 0.0f);
            for (size_t t = 0; t + 2 < a.idx.size(); t += 3) {
                uint32_t i0 = a.idx[t], i1 = a.idx[t + 1], i2 = a.idx[t + 2];
                if ((static_cast<size_t>(std::max({i0, i1, i2})) + 1) * 3 > skinned.size()) continue;
                const float *p0 = &skinned[i0 * 3], *p1 = &skinned[i1 * 3], *p2 = &skinned[i2 * 3];
                float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
                float fn[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                for (uint32_t i : {i0, i1, i2})
                    for (int k = 0; k < 3; ++k) acc[a.weld[i] * 3 + static_cast<size_t>(k)] += fn[k];
            }
            for (size_t v = 0; v < skinned.size() / 3; ++v) {
                const float* n3 = &acc[a.weld[v] * 3];
                const float l = std::sqrt(n3[0] * n3[0] + n3[1] * n3[1] + n3[2] * n3[2]);
                for (size_t k = 0; k < 3; ++k) a.out[v * 10 + 3 + k] = l > 1e-12f ? n3[k] / l * a.normal_sign : a.base[v * 10 + 3 + k];
            }
        };
        workers.run(posed.size(), skin);  // each its own buffer; the uploads below are the context's thread's
        for (const Animated* a : posed) {
            glBindBuffer(GL_ARRAY_BUFFER, a->gpu->vbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(a->out.size() * 4), a->out.data());
        }

        // Held weapons: parts on their weapon-skeleton bones, the weapon's main bone (Base) on the soldier's right hand.
        // The main bone's frame is turned 180 degrees about y: as stored, the barrel points back through the body and
        // the left hand lies on its axis behind the grip; turned, the hand is on the forestock (unverified reading).
        held.clear();
        for (const SoldierView& sv : soldiers) {
            const Animated* body = nullptr;
            int rh = -1;
            for (size_t i = sv.first; i < sv.first + sv.parts && i < anim_of_item.size() && !body; ++i) {
                if (anim_of_item[i] < 0) continue;
                const Animated& a = animated[static_cast<size_t>(anim_of_item[i])];
                for (size_t b = 0; b < a.skeleton->size() && !a.bones.empty() && !body; ++b)
                    if ((*a.skeleton)[b].name == "Bip01 R Hand") body = &a, rh = static_cast<int>(b);
            }
            if (!body) continue;
            const ResolvedUpper res = resolve_upper(states, {sv.upper, sv.weapon, sv.upper_hold, sv.weapon_hold, sv.span},
                                                    sv.first_person, sv.hold, seconds);
            Mat4 at_hand = scene[body->item].world * body->bones[static_cast<size_t>(rh)];
            float wspeed = 1;
            std::shared_ptr<Animation> wanim = res.weapon.empty() ? nullptr : state_anim(res.weapon, false, &wspeed);
            for (size_t i = sv.held_first; i < sv.held_first + sv.held_parts && i < scene.size(); ++i) {
                const DrawItem& it = scene[i];
                auto& ws = skeletons[it.skeleton];
                if (!ws && vfs.has(it.skeleton)) ws = std::make_shared<Skeleton>(ske_parse(vfs.read(it.skeleton)));
                if (!ws || ws->size() < 2) continue;
                // The weapon's own state (bolt, magazine) poses its skeleton; parts sit at their bone relative to
                // the main bone, which stays on the hand.
                std::vector<const Animation*> wl;
                std::vector<float> wf;
                if (wanim)
                    wl.push_back(wanim.get()), wf.push_back(res.weapon_hold < 0 ? at(*wanim, seconds * wspeed, false)
                                                            : at(*wanim, (seconds - res.weapon_hold) * (res.span > 0 ? 1 / res.span : wspeed), true));
                std::vector<Mat4> wp = pose(*ws, wl, wf);
                size_t bi = 1;
                for (size_t b = 0; b < ws->size(); ++b)
                    if (lower((*ws)[b].name) == it.bone) bi = b;
                // The turn applies to the meshes, not to the bone offsets: turned with them, the Colt's slide sat
                // 4 cm behind the frame and the MP40's magazine under the pistol grip.
                held.emplace(i, std::pair{at_hand * (*ws)[1].local * rigid_inverse(wp[1]) * wp[bi] * rotation_ypr(180, 0, 0), body->item});
                // a new shot: the weapon's first-person muzzle emitters at its muzzle (the template's setPosition
                // for the effect, on the main bone's mesh frame), facing along the barrel
                if (sv.first_person && i == sv.held_first && sv.shot >= 0 && sv.shot != fx1p_shot && !sv.muzzle.empty()) {
                    fx1p_shot = sv.shot;
                    fx1p->spawn(sv.muzzle, at_hand * (*ws)[1].local * rotation_ypr(180, 0, 0) * translate(sv.muzzle_pos[0], sv.muzzle_pos[1], sv.muzzle_pos[2]),
                                nullptr, 1);
                    fx1p->step(1e-4f);  // its first particles, this frame
                }
            }
        }

        // The shadows first, once the soldiers are posed: to leave the picture for them and come back would cost a phone's
        // chip a copy of all of it, out and in.
        casters = cast_shadows(scene, soldiers, cam);
        glViewport(0, 0, W, H);
        glClearColor(fogc[0], fogc[1], fogc[2], 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (sky) {  // box around the camera, behind everything
            Mat4 m = translate(cam.x, cam.y, cam.z) * rotation_ypr(static_cast<float>(std::atof(sky_rot.c_str())), 0, 0);
            glUniformMatrix4fv(u_vp, 1, GL_FALSE, sees(4000).m);
            glUniformMatrix4fv(u_model, 1, GL_FALSE, m.m);
            glUniform1i(u_mode, 4);
            glDepthMask(GL_FALSE);
            glBindVertexArray(sky->vao);
            for (auto& p : sky->parts) {
                glBindTexture(GL_TEXTURE_2D, p.tex);
                glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, reinterpret_cast<void*>(p.offset));
            }
            glDepthMask(GL_TRUE);
        }
        glUniformMatrix4fv(u_vp, 1, GL_FALSE, vp.m);

        // First-person arms and their weapon: drawn last, over everything, with their own field of view.
        std::vector<char> overlay(scene.size(), 0);
        float fov1p = 0;
        for (const SoldierView& sv : soldiers) {
            if (!sv.first_person) continue;
            fov1p = sv.fov > 0 ? sv.fov : 1.0f;
            for (size_t i = sv.first; i < sv.first + sv.parts && i < scene.size(); ++i) overlay[i] = 1;
            for (size_t i = sv.held_first; i < sv.held_first + sv.held_parts && i < scene.size(); ++i) overlay[i] = 1;
        }
        // A vehicle's cockpit inside in view (the game hides the others far below): drawn last like the 1p arms,
        // with the world's field of view so it frames the scene.
        for (size_t i = 0; i < scene.size(); ++i)
            if (scene[i].cockpit == 2 && scene[i].world.m[13] > -5000) overlay[i] = 1, fov1p = fov1p > 0 ? fov1p : 1.0f;
        glActiveTexture(GL_TEXTURE7), glBindTexture(GL_TEXTURE_CUBE_MAP, surroundings), glActiveTexture(GL_TEXTURE0);
        const Places* u = &cut_at;  // the program's in use
        const auto in_view = [&](size_t i, const Mat4& at, const GpuMesh& g) {
            float mid[3], ball = 0, scale = 0;
            if (const int n = anim_of_item[i]; n >= 0 && !animated[static_cast<size_t>(n)].bones.empty()) {  // about its bones, and flesh or cloth around them
                for (const Mat4& b : animated[static_cast<size_t>(n)].bones) ball = std::max(ball, std::hypot(b.m[12], b.m[13], b.m[14]));
                return ball_in_view(vp, at.m + 12, ball + 2);
            }
            for (size_t k = 0; k < 3; ++k) {
                mid[k] = at.m[12 + k];
                for (size_t c = 0; c < 3; ++c) mid[k] += at.m[c * 4 + k] * (g.lo[c] + g.size[c] / 2);
                ball += g.size[k] * g.size[k] / 4, scale = std::max(scale, std::hypot(at.m[k * 4], at.m[k * 4 + 1], at.m[k * 4 + 2]));
            }
            return ball_in_view(vp, mid, std::sqrt(ball) * scale);
        };
        // What the shader was last given, to send only what changes; forget() where others may have set it.
        struct { float mode, sprite, has_lm, shade[3], opacity, mirror, unlit, ref, diffuse[3], specular[4], arrayed; } sent;
        GLuint sent_tex = 0, sent_lm = 0, sent_arr = 0;
        const auto forget = [&] { std::fill_n(&sent.mode, sizeof sent / sizeof(float), -1e30f), sent_tex = sent_lm = sent_arr = 0; };
        const auto changes = [](float* had, const float* v, size_t n) {
            if (std::equal(v, v + n, had)) return false;
            std::copy_n(v, n, had);
            return true;
        };
        const auto send_i = [&](GLint where, float& had, bool v) { if (const float f = v; changes(&had, &f, 1)) glUniform1i(where, v); };
        const auto send_f = [&](GLint where, float& had, float v) { if (changes(&had, &v, 1)) glUniform1f(where, v); };
        item_lightmap.resize(scene.size(), ~0u);
        struct Batch {  // what looks alike and has no lightmap of its own: bushes, fences, sandbags
            const GpuMesh* mesh;
            const std::vector<GpuMesh::Part>* parts;
            bool sprite, mirror;
            std::vector<float> spots;
        };
        std::vector<Batch> batches;  // as they come: the order decides between faces in one plane
        std::map<std::pair<const void*, bool>, size_t> batch_of;
        const auto send_look = [&](const GpuMesh::Part& p, bool mirrors) {
            send_i(u->arrayed, sent.arrayed, p.arr != nullptr);
            if (!p.arr) {
                if (p.tex != sent_tex) glBindTexture(GL_TEXTURE_2D, sent_tex = p.tex);
            } else if (*p.arr != sent_arr)
                glActiveTexture(GL_TEXTURE8), glBindTexture(GL_TEXTURE_2D_ARRAY, sent_arr = *p.arr), glActiveTexture(GL_TEXTURE0);
            send_i(u->mirror, sent.mirror, p.mirror && mirrors), send_i(u->unlit, sent.unlit, p.unlit), send_f(u->ref, sent.ref, p.alpha_ref);
            if (changes(sent.diffuse, p.diffuse, 3)) glUniform3fv(u->diffuse, 1, p.diffuse);
            if (changes(sent.specular, p.specular, 4)) glUniform4fv(u->specular, 1, p.specular);
        };
        enum Pass { kSolid, kCut, kBlended };
        struct Left { size_t i; Mat4 at; size_t whose; };
        std::vector<Left> left;  // what the solid pass found to have more to draw
        auto draw_at = [&](size_t i, const Mat4& at, size_t whose, Pass pass) {
            const bool blended = pass == kBlended;
            const DrawItem& item = scene[i];
            float dx = at.m[12] - cam.x, dy = at.m[13] - cam.y, dz = at.m[14] - cam.z;
            if (dx * dx + dz * dz > 1500.f * 1500.f) return;  // shortcut: plain distance cull, no LOD
            if (!item_mesh[i] || !item_mesh[i]->vao) return;
            const GpuMesh& g = *item_mesh[i];
            if (blended && !g.blends) return;
            if (!overlay[i] && !in_view(i, at, g)) return;  // the overlay has a view of its own
            const std::vector<GpuMesh::Part>* parts = &g.parts;
            if (quality.far_models && !overlay[i]) {  // the last whose distance is under ours to the mesh's edge (the Mac client's BStandardMesh::getLod, its two factors unread)
                const float radius2 = (g.size[0] * g.size[0] + g.size[1] * g.size[1] + g.size[2] * g.size[2]) / 4, edge = dx * dx + dy * dy + dz * dz - radius2;
                if (radius2 < 1 && !item.lods.empty() && item.lods.back() * item.lods.back() + 50 * 50 < edge) return;  // VideoDefault.con's globalLodRadius
                for (size_t k = 0; k < std::min(item.lods.size(), g.far_parts.size()); ++k)
                    if (item.lods[k] * item.lods[k] < edge) parts = &g.far_parts[k];
            }
            if (parts->empty()) return;
            const bool tree = item.mesh.size() > 3 && item.mesh.compare(item.mesh.size() - 3, 3, ".tm") == 0;
            // the far ones have no uv for it (all 0 where looked): lit as what has no lightmap; the original's way is unread
            GLuint lm = item.lightmap.empty() || !quality.lightmaps || parts != &g.parts ? 0 : item_lightmap[i];
            if (lm == ~0u) lm = item_lightmap[i] = textures->get(item.lightmap.substr(0, item.lightmap.size() - 4)), sent_tex = 0;  // loading binds
            const bool rolls = item.uv[0] != 0 || item.uv[1] != 0;
            bool sunny = false;
            if (!lm) {
                const float light = shade_of(scene, whose, seconds);
                sunny = light >= 254.5f && item.skin.empty();  // g_disableEnvMap
                float s[3];
                for (size_t k = 0; k < 3; ++k) s[k] = std::min((light + shadow_ambient[k]) / 255, 1.0f);
                if (!blended && !overlay[i] && !rolls && item.skin.empty() && !show_collision) {
                    const bool mirror = sunny && surroundings && quality.mirrors && std::any_of(parts->begin(), parts->end(), [](auto& p) { return p.mirror; });
                    const auto [b, anew] = batch_of.try_emplace({parts, mirror}, batches.size());
                    if (anew) batches.push_back({&g, parts, tree, mirror, {}});
                    std::vector<float>& spots = batches[b->second].spots;
                    for (size_t c = 0; c < 4; ++c) spots.insert(spots.end(), {at.m[c * 4], at.m[c * 4 + 1], at.m[c * 4 + 2], c < 3 ? s[c] : 1});
                    return;
                }
                if (changes(sent.shade, s, 3)) glUniform3fv(u->shade, 1, s);
            }
            // one pass for what goes over the picture or shows its collision, and for the skinned, lit by another mode
            const auto pass_of = [&](const GpuMesh::Part& p) { return p.blend ? kBlended : p.solid && item.skin.empty() && !overlay[i] && !show_collision ? kSolid : kCut; };
            if (pass == kSolid) {
                if (std::any_of(parts->begin(), parts->end(), [&](auto& p) { return pass_of(p) == kCut; })) left.push_back({i, at, whose});
                if (std::none_of(parts->begin(), parts->end(), [&](auto& p) { return pass_of(p) == kSolid; })) return;
            }
            if (const float mode = item.skin.empty() ? 2 : 3; changes(&sent.mode, &mode, 1)) glUniform1i(u->mode, static_cast<GLint>(mode));
            send_i(u->sprite, sent.sprite, tree), send_i(u->has_lm, sent.has_lm, lm != 0);
            if (lm && lm != sent_lm) {
                sent_lm = lm;
                glActiveTexture(GL_TEXTURE2);
                glBindTexture(GL_TEXTURE_2D, lm);
                glActiveTexture(GL_TEXTURE0);
            }
            glUniformMatrix4fv(u->model, 1, GL_FALSE, at.m);
            glBindVertexArray(g.vao);
            if (rolls) glUniform2f(u->scroll, item.uv[0], item.uv[1]);
            for (auto& p : *parts) {
                if (pass_of(p) != pass) continue;
                send_f(u->opacity, sent.opacity, p.fade ? std::min((dx * dx + dy * dy + dz * dz) / (item.fade * item.fade), 1.0f) : -1.0f);
                send_look(p, sunny && surroundings && quality.mirrors);
                if (blended) glDepthMask(p.depth ? GL_TRUE : GL_FALSE), glBlendFunc(GL_SRC_ALPHA, p.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
                glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, reinterpret_cast<void*>(p.offset));
            }
            if (rolls) glUniform2f(u->scroll, 0, 0);
            if (show_collision && g.col_vao && !blended) {
                glUniform1i(u->mode, 5), sent.mode = 5;
                glDisable(GL_DEPTH_TEST);
                glBindVertexArray(g.col_vao);
                glDrawElements(GL_LINES, g.col_count, GL_UNSIGNED_INT, nullptr);
                glEnable(GL_DEPTH_TEST);
            }
        };
        auto draw_item = [&](size_t i, Pass pass) {
            auto [first, last] = held.equal_range(i);
            if (first == last) draw_at(i, scene[i].world, i, pass);
            for (; first != last; ++first) draw_at(i, first->second.first, first->second.second, pass);
        };
        auto draw_blended = [&](const std::vector<char>& which, char want) {  // glass, nets, wire: over the solid parts, farthest first
            std::vector<std::pair<float, size_t>> order;
            for (size_t i = 0; i < scene.size(); ++i)
                if (which[i] == want && item_mesh[i] && item_mesh[i]->blends) order.push_back({-std::hypot(scene[i].world.m[12] - cam.x, scene[i].world.m[13] - cam.y, scene[i].world.m[14] - cam.z), i});
            std::sort(order.begin(), order.end());
            glEnable(GL_BLEND);
            forget();
            for (auto& [d, i] : order) draw_item(i, kBlended);
            glDisable(GL_BLEND), glDepthMask(GL_TRUE), glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        };
        for (const Pass pass : {kSolid, kCut}) {
            u = pass == kSolid ? &solid_at : &cut_at;
            glUseProgram(pass == kSolid ? solid_prog : prog);
            forget();
            if (pass == kSolid) {
                glUniformMatrix4fv(glGetUniformLocation(solid_prog, "vp"), 1, GL_FALSE, vp.m);
                glUniform3f(glGetUniformLocation(solid_prog, "cam_pos"), cam.x, cam.y, cam.z);
                glUniform2fv(glGetUniformLocation(solid_prog, "fog_range"), 1, fog_at);
                for (size_t i = 0; i < scene.size(); ++i)
                    if (!overlay[i]) draw_item(i, kSolid);
            } else
                for (const Left& l : left) draw_at(l.i, l.at, l.whose, kCut);
            if (const float mode = 2; !batches.empty() && changes(&sent.mode, &mode, 1)) glUniform1i(u->mode, 2);
            glUniform1i(u->many, 1);
            for (const Batch& b : batches) {
                const auto here = [&](const GpuMesh::Part& p) { return !p.blend && p.solid == (pass == kSolid); };
                if (std::none_of(b.parts->begin(), b.parts->end(), here)) continue;
                send_i(u->sprite, sent.sprite, b.sprite), send_i(u->has_lm, sent.has_lm, false), send_f(u->opacity, sent.opacity, -1);
                glBindVertexArray(b.mesh->vao);
                for (size_t k = 0; k < b.spots.size(); k += 128 * 4) {
                    const GLsizei spots = static_cast<GLsizei>(std::min<size_t>(b.spots.size() - k, 128 * 4) / 4);
                    glUniform4fv(u->spots, spots, &b.spots[k]);
                    for (const GpuMesh::Part& p : *b.parts) {
                        if (!here(p)) continue;
                        send_look(p, b.mirror);
                        glDrawElementsInstanced(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, reinterpret_cast<void*>(p.offset), spots / 4);
                    }
                }
            }
            glUniform1i(u->many, 0);
        }

        // The ground after what stands on it: what that hides is not worked out. Its patches in two lots, those a shadow falls on
        // and the rest: most are out of their reach.
        glUseProgram(ground_prog);
        glUniformMatrix4fv(glGetUniformLocation(ground_prog, "vp"), 1, GL_FALSE, vp.m);
        glUniform3f(glGetUniformLocation(ground_prog, "cam_pos"), cam.x, cam.y, cam.z);
        glUniform3f(glGetUniformLocation(ground_prog, "fog_color"), fogc[0], fogc[1], fogc[2]);
        glUniform2fv(glGetUniformLocation(ground_prog, "fog_range"), 1, fog_at);
        if (casters) glUniformMatrix4fv(glGetUniformLocation(ground_prog, "caster"), casters, GL_FALSE, caster_at), glUniform1fv(glGetUniformLocation(ground_prog, "caster_alpha"), casters, caster_alpha);
        glBindVertexArray(vao);
        std::vector<std::pair<size_t, GLsizei>> seen[2];  // in no shadow, and in one
        for (const Patch& p : patches) {
            if (!ball_in_view(vp, p.mid, p.radius)) continue;
            bool shaded = false;
            for (int i = 0; i < casters && !shaded; ++i) {  // its ball in the shader's box, whose sides are 2 over the scale
                const float* m = caster_at + i * 16;
                const auto q = [&](int row) { return m[row] * p.mid[0] + m[4 + row] * p.mid[1] + m[8 + row] * p.mid[2] + m[12 + row]; };
                const float r = p.radius * std::hypot(m[0], m[4], m[8]);
                shaded = std::fabs(q(0)) < 1 + r && std::fabs(q(1)) < 1 + r && q(2) > -1 - r;
            }
            auto& lot = seen[shaded];
            lot.push_back({p.offset, p.count});
            const float far = std::hypot(p.mid[0] - cam.x, p.mid[1] - cam.y, p.mid[2] - cam.z) - p.radius;
            if (quality.far_models)
                for (auto& s : p.simple)
                    if (s.count && s.off < far * 0.0015f) lot.back() = {s.offset, s.count};  // about a pixel of 720 lines
        }
        for (auto& lot : seen) {
            glUniform1i(glGetUniformLocation(ground_prog, "casters"), &lot == seen ? 0 : casters);
            size_t from = 0;
            GLsizei count = 0;
            const auto flush = [&] { if (count) glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, reinterpret_cast<void*>(from)); count = 0; };
            std::sort(lot.begin(), lot.end());
            for (const auto& [offset, n] : lot) {  // neighbours in the buffer go together
                if (from + static_cast<size_t>(count) * 4 != offset) flush(), from = offset;
                count += n;
            }
            flush();
        }
        glUseProgram(prog);

        glUniformMatrix4fv(u_model, 1, GL_FALSE, identity.m);
        glBindVertexArray(vao);
        glEnable(GL_BLEND);
        glUniform1i(u_mode, 1);
        if (water_count > 0) {
            float shift[6];
            for (int k = 0; k < 6; ++k) shift[k] = std::fmod(seconds * water_scroll[k], 1.0f);
            glUniform2fv(glGetUniformLocation(prog, "water_shift"), 3, shift);
            glUniform3fv(glGetUniformLocation(prog, "water_tile"), 1, water_tile);
            glUniform3fv(glGetUniformLocation(prog, "water_light"), 1, water_light);
            glUniform3fv(glGetUniformLocation(prog, "water_specular"), 1, water_specular);
            for (int k = 2; k >= 0; --k) glActiveTexture(k ? GL_TEXTURE3 + static_cast<GLenum>(k) : GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, water_tex[k]);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArrays(GL_TRIANGLES, static_cast<GLint>(water_first), water_count);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        glDisable(GL_BLEND);
        draw_blended(overlay, 0);
        {  // tracers (setTracerTemplate rounds): Tracer_Projectile's TLight_m1, a 1 m glowing rod along z, trailing the
            // round, scaled by its tracerScaler 50 (shortcut: scaled whole; how the original applies the scaler is unread)
            static const std::string rod = "standardmesh/tlight_m1.sm";
            std::vector<MeshParticle> rods;
            for (size_t i = 0; i + 5 < projectiles.size(); i += 6) {
                const float* q = &projectiles[i];
                float sp = std::sqrt(q[3] * q[3] + q[4] * q[4] + q[5] * q[5]);
                if (sp < 1) continue;
                float z[3] = {-q[3] / sp, -q[4] / sp, -q[5] / sp}, up[3] = {0, 1, 0};
                if (std::fabs(z[1]) > 0.9f) up[0] = 1, up[1] = 0;
                float x[3] = {up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0]};
                float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
                for (float& c : x) c /= xl;
                float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
                MeshParticle mp{Mat4::identity(), &rod, {1, 1, 1, 1}};
                for (int k = 0; k < 3; ++k) mp.world.m[k] = x[k] * 50, mp.world.m[4 + k] = y[k] * 50, mp.world.m[8 + k] = z[k] * 50, mp.world.m[12 + k] = q[k];
                rods.push_back(mp);
            }
            draw_meshes(rods);
        }
        draw_meshes(fx_meshes), draw_sprites(sprites, cam, vp);
        glBindVertexArray(vao);
        if (fov1p > 0) {  // the 1p rig sits 0.2-0.5 m from the eye: a near plane of 5 cm, depth cleared
            glClear(GL_DEPTH_BUFFER_BIT);
            Mat4 vp1 = perspective(fov1p, static_cast<float>(W) / static_cast<float>(H), 0.05f, 50.0f) * view(hands.x, hands.y, hands.z, hands.yaw, hands.pitch, hands.roll);
            glUniformMatrix4fv(u_vp, 1, GL_FALSE, vp1.m);
            forget();
            for (size_t i = 0; i < scene.size(); ++i)
                if (overlay[i]) draw_item(i, kCut);
            draw_blended(overlay, 1);
            draw_meshes(fx1p->meshes());
            draw_sprites(fx1p->sprites(), hands, vp1);
            glBindVertexArray(vao);
            glUniformMatrix4fv(u_vp, 1, GL_FALSE, vp.m);
        }
}

Renderer::Renderer(const Vfs& vfs, Con& con, const Heightmap& hm, const TerrainInfo& info, const std::vector<DrawItem>& scene, bool objects)
    : p_((std::printf("OpenGL: %s (%s)\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                      reinterpret_cast<const char*>(glGetString(GL_RENDERER))),
          std::make_unique<Impl>(vfs, con, hm, info, scene, objects))) {}

Renderer::Renderer(const Vfs& vfs) : p_(std::make_unique<Impl>(vfs)) {}

Renderer::~Renderer() = default;

void Renderer::clear(int w, int h) {
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::draw(const std::vector<DrawItem>& scene, const Camera& cam, const Camera& hands, int w, int h, float seconds, bool show_collision,
                    const std::vector<float>& projectiles, const std::vector<SoldierView>& soldiers, const std::vector<Sprite>& sprites,
                    const std::vector<MeshParticle>& fx_meshes) {
    p_->quality = quality;
    p_->draw(scene, cam, hands, w, h, seconds, show_collision, projectiles, soldiers, sprites, fx_meshes);
}

const float* Renderer::clear_colour() const { return p_->fogc; }

void Renderer::hud(const std::vector<HudQuad>& quads, int w, int h, const std::string& font_texture) {
    Impl& p = *p_;
    if (!p.hud_prog) {
        static const char* vs = R"(#version 330 core
layout(location = 0) in vec2 pos; layout(location = 1) in vec2 uv; layout(location = 2) in vec4 col;
uniform vec2 screen; out vec2 v_uv; out vec4 v_col;
void main() { gl_Position = vec4(pos.x / screen.x * 2.0 - 1.0, 1.0 - pos.y / screen.y * 2.0, 0.0, 1.0); v_uv = uv; v_col = col; })";
        static const char* fs = R"(#version 330 core
in vec2 v_uv; in vec4 v_col; uniform sampler2D font; uniform int alpha_only; uniform vec2 screen; out vec4 o;
void main() {
    if (alpha_only == 1 && v_uv.x < 0.0) { o = v_col; return; }  // a plain quad; the minimap's u goes below 0 at the west edge
    vec4 t = texture(font, v_uv);
    if (alpha_only == 1) { o = vec4(v_col.rgb, v_col.a * t.a); return; }
    if (alpha_only == 2) {  // the minimap: alpha 0 is outside the world, hatched red as the original's (stripes rising
        // to the right, ~10 px apart at 1080 lines; maintainer capture), in screen space so the zoom keeps them
        float s = fract((gl_FragCoord.y - 0.6 * gl_FragCoord.x) / (10.0 * screen.y / 1080.0));
        vec3 c = t.a < 0.5 ? (s < 0.5 ? mix(t.rgb, vec3(0.55, 0.12, 0.1), 0.45) : t.rgb * 0.8) : t.rgb;
        o = v_col * vec4(c, 1.0);
        return;
    }
    o = v_col * t;
})";
        p.hud_prog = glCreateProgram();
        glAttachShader(p.hud_prog, compile(GL_VERTEX_SHADER, vs));
        glAttachShader(p.hud_prog, compile(GL_FRAGMENT_SHADER, fs));
        glLinkProgram(p.hud_prog);
        glGenVertexArrays(1, &p.hud_vao);
        glBindVertexArray(p.hud_vao);
        glGenBuffers(1, &p.hud_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, p.hud_vbo);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 32, nullptr);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(8));
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(16));
        for (GLuint a = 0; a < 3; ++a) glEnableVertexAttribArray(a);
    }
    if (font_texture != p.hud_font) {
        p.hud_font = font_texture;
        Image img{1, 1, {255, 255, 255, 255}};
        try {
            if (p.vfs.has(font_texture)) img = tga_decode(p.vfs.read(font_texture));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "font %s: %s\n", font_texture.c_str(), e.what());
        }
        if (!p.hud_tex) glGenTextures(1, &p.hud_tex);
        glBindTexture(GL_TEXTURE_2D, p.hud_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);  // pixel font, integer scales
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    if (quads.empty()) return;
    if (!p.disc_tex && std::any_of(quads.begin(), quads.end(), [](const HudQuad& q) { return q.tex == "@disc"; })) {
        Image img{128, 128, std::vector<uint8_t>(128 * 128 * 4, 255)};
        for (int k = 0; k < 128 * 128; ++k) {
            const float r = std::hypot(static_cast<float>(k % 128) - 63.5f, static_cast<float>(k / 128) - 63.5f);
            img.rgba[static_cast<size_t>(k) * 4 + 3] = static_cast<uint8_t>(255 * std::clamp(63 - r, 0.0f, 1.0f) * (0.25f + 0.75f * std::clamp(r - 57, 0.0f, 1.0f)));
        }
        p.disc_tex = upload_texture(img);
    }
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(p.hud_prog);
    glUniform2f(glGetUniformLocation(p.hud_prog, "screen"), static_cast<float>(w), static_cast<float>(h));
    glUniform1i(glGetUniformLocation(p.hud_prog, "font"), 0);
    GLint u_alpha = glGetUniformLocation(p.hud_prog, "alpha_only");
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(p.hud_vao);
    glBindBuffer(GL_ARRAY_BUFFER, p.hud_vbo);
    std::vector<float> v;
    for (size_t k = 0; k < quads.size();) {  // runs of one texture, in order
        const std::string& tex = quads[k].tex;
        v.clear();
        for (; k < quads.size() && quads[k].tex == tex; ++k) {
            const HudQuad& q = quads[k];
            float hw = q.w / 2, hh = q.h / 2, cx = q.x + hw, cy = q.y + hh, ca = std::cos(q.angle), sa = std::sin(q.angle);
            float x[2] = {-hw, hw}, y[2] = {-hh, hh}, u[2] = {q.u0, q.u1}, t[2] = {q.v0, q.v1};
            const float um = (q.u0 + q.u1) / 2, tm = (q.v0 + q.v1) / 2, uh = (q.u1 - q.u0) / 2, th = (q.v1 - q.v0) / 2, ct = std::cos(q.turn), st = std::sin(q.turn);
            for (int c : {0, 1, 2, 2, 1, 3}) {
                int i = c & 1, j = c >> 1;
                v.insert(v.end(), {cx + x[i] * ca - y[j] * sa, cy + x[i] * sa + y[j] * ca, tex.empty() && q.u0 < 0 ? -1.0f : q.turn == 0 ? u[i] : um + (static_cast<float>(2 * i - 1) * ct - static_cast<float>(2 * j - 1) * st) * uh,
                                   q.turn == 0 ? t[j] : tm + (static_cast<float>(2 * i - 1) * st + static_cast<float>(2 * j - 1) * ct) * th,
                                   q.rgba[0], q.rgba[1], q.rgba[2], q.rgba[3]});
            }
        }
        glBindTexture(GL_TEXTURE_2D, tex.empty() ? p.hud_tex : tex == "@minimap" ? p.minimap_tex : tex == "@movie" ? p.movie_tex : tex == "@disc" ? p.disc_tex : p.textures->get(tex));
        if (!tex.empty() && tex != "@minimap") {  // HUD art: no wrap, or the far edge bleeds in as a thin line
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        // the fonts' gray TGAs (the HUD's, the menus' font/<name>) are coverage; other textures are colour
        glUniform1i(u_alpha, tex.empty() || tex.rfind("font/", 0) == 0 ? 1 : tex == "@minimap" ? 2 : 0);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * 4), v.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(v.size() / 8));
    }
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glUseProgram(p.prog);
}

void Renderer::movie(int w, int h, const std::vector<uint8_t>& rgba) {
    if (!p_->movie_tex) glGenTextures(1, &p_->movie_tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p_->movie_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

void Renderer::save_ppm(const std::string& path, int w, int h) const {
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4);  // RGBA: the one format OpenGL ES must read back
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (size_t i = 0, n = static_cast<size_t>(w) * h; i < n; ++i)
        for (size_t k = 0; k < 3; ++k) px[i * 3 + k] = px[i * 4 + k];
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("cannot write " + path);
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y) std::fwrite(&px[static_cast<size_t>(y) * w * 3], 1, static_cast<size_t>(w) * 3, f);
    std::fclose(f);
}


}  // namespace obf
