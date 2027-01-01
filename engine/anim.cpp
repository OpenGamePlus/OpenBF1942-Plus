#include "anim.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace obf {

namespace {
struct Reader {
    const std::vector<uint8_t>& d;
    size_t o = 0;
    void need(size_t n) const {
        if (o + n > d.size()) throw std::runtime_error("anim: truncated");
    }
    template <class T>
    T get() {
        need(sizeof(T));
        T v;
        std::memcpy(&v, &d[o], sizeof(T));  // little-endian hosts only
        o += sizeof(T);
        return v;
    }
    std::string name() {
        uint16_t n = get<uint16_t>();
        need(n);
        std::string s(reinterpret_cast<const char*>(&d[o]), n);
        o += n;
        while (!s.empty() && (s.back() == '\0' || s.back() == ' ')) s.pop_back();  // "SIKTE     ", the sniper rifles' scope
        return s;
    }
};

Mat4 from_rows(const float a[12]) {  // row-major [R | t] -> column-major Mat4
    Mat4 m = Mat4::identity();
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) m.m[c * 4 + r] = a[r * 4 + c];
        m.m[12 + r] = a[r * 4 + 3];
    }
    return m;
}

// The rotation of the conjugate quaternion (-x, -y, -z, w): read straight, soldiers lean back with their hips bent
// and weapons cross their hands; conjugated, legs line up with the torso and the left hand lies on the barrel axis.
Mat4 quat_local(float x, float y, float z, float w, float px, float py, float pz) {
    x = -x, y = -y, z = -z;
    Mat4 m = Mat4::identity();
    m.m[0] = 1 - 2 * (y * y + z * z), m.m[4] = 2 * (x * y - z * w), m.m[8] = 2 * (x * z + y * w);
    m.m[1] = 2 * (x * y + z * w), m.m[5] = 1 - 2 * (x * x + z * z), m.m[9] = 2 * (y * z - x * w);
    m.m[2] = 2 * (x * z - y * w), m.m[6] = 2 * (y * z + x * w), m.m[10] = 1 - 2 * (x * x + y * y);
    m.m[12] = px, m.m[13] = py, m.m[14] = pz;
    return m;
}
}  // namespace

Skeleton ske_parse(const std::vector<uint8_t>& d) {
    Reader r{d};
    if (r.get<uint32_t>() != 1) throw std::runtime_error("SKE: unsupported version");
    uint32_t n = r.get<uint32_t>();
    if (n > 4096) throw std::runtime_error("SKE: implausible bone count");
    Skeleton s;
    for (uint32_t i = 0; i < n; ++i) {
        Bone b;
        b.name = r.name();
        b.parent = r.get<int16_t>();
        if (b.parent >= static_cast<int>(i)) throw std::runtime_error("SKE: parent after child");
        float a[12];
        for (float& f : a) f = r.get<float>();
        b.local = from_rows(a);
        s.push_back(std::move(b));
    }
    if (r.o != d.size()) throw std::runtime_error("SKE: trailing bytes");
    return s;
}

void skin_weights(std::vector<SkinInfluence>& inf) {
    std::vector<SkinInfluence> kept, light;
    for (const SkinInfluence& i : inf) (i.weight >= 0.01f ? kept : light).push_back(i);
    std::stable_sort(kept.begin(), kept.end(), [](const SkinInfluence& a, const SkinInfluence& b) { return a.weight > b.weight; });
    if (kept.size() > 4) kept.resize(4);
    if (kept.empty() && !light.empty()) {
        kept.assign(light.begin(), light.begin() + static_cast<std::ptrdiff_t>(std::min<size_t>(light.size(), 4)));
        for (SkinInfluence& i : kept) i.weight = 1.0f / static_cast<float>(inf.size());
    }
    if (kept.size() > 2) kept.resize(2), kept[0].weight = 1 - kept[1].weight;
    inf = std::move(kept);
}

Skin skn_parse(const std::vector<uint8_t>& d) {
    Reader r{d};
    if (r.get<uint32_t>() != 1) throw std::runtime_error("SKN: unsupported version");
    uint32_t n = r.get<uint32_t>();
    if (n > 1000000) throw std::runtime_error("SKN: implausible record count");
    Skin s;
    s.records.resize(n);
    for (auto& rec : s.records) {
        for (float& f : rec.pos) f = r.get<float>();
        uint8_t k = r.get<uint8_t>();
        for (uint8_t j = 0; j < k; ++j) {
            SkinInfluence inf{};
            inf.bone = r.get<uint16_t>();
            inf.weight = r.get<float>();
            for (float& f : inf.offset) f = r.get<float>();
            rec.influences.push_back(inf);
        }
        skin_weights(rec.influences);
    }
    uint16_t nb = r.get<uint16_t>();
    for (uint16_t i = 0; i < nb; ++i) s.bones.push_back(r.name());
    if (r.o != d.size()) throw std::runtime_error("SKN: trailing bytes");
    for (auto& rec : s.records)
        for (auto& inf : rec.influences)
            if (inf.bone >= nb) throw std::runtime_error("SKN: bone index out of range");
    return s;
}

Animation baf_parse(const std::vector<uint8_t>& d) {
    Reader r{d};
    if (r.get<uint32_t>() != 3) throw std::runtime_error("BAF: unsupported version");
    Animation a;
    uint16_t nb = r.get<uint16_t>();
    for (uint16_t i = 0; i < nb; ++i) a.bones.push_back(r.name());
    a.frames = r.get<uint32_t>();
    uint8_t prec = r.get<uint8_t>();
    if (a.frames == 0 || a.frames > 100000 || prec > 30) throw std::runtime_error("BAF: bad header");
    const float pscale = 1.0f / static_cast<float>(1u << prec);
    for (uint16_t b = 0; b < nb; ++b) {
        size_t total = r.get<uint16_t>(), used = 0;
        for (int c = 0; c < 7; ++c) {
            size_t words = r.get<uint16_t>();
            size_t end = r.o + 2 * words;
            r.need(2 * words);
            std::vector<float> vals;
            vals.reserve(a.frames);
            float scale = c < 4 ? 1.0f / 32767.0f : pscale;
            while (r.o < end) {  // blocks: count in low 7 bits; high bit = one repeated value
                uint8_t head = r.get<uint8_t>();
                r.get<uint8_t>();
                int n = head & 0x7f;
                if (head & 0x80) {
                    float v = static_cast<float>(r.get<int16_t>()) * scale;
                    vals.insert(vals.end(), static_cast<size_t>(n), v);
                } else {
                    for (int i = 0; i < n; ++i) vals.push_back(static_cast<float>(r.get<int16_t>()) * scale);
                }
            }
            if (r.o != end || vals.size() != a.frames) throw std::runtime_error("BAF: bad channel");
            used += words;
            a.channels.push_back(std::move(vals));
        }
        if (used != total) throw std::runtime_error("BAF: bone word count mismatch");
    }
    if (r.o != d.size()) throw std::runtime_error("BAF: trailing bytes");
    return a;
}

std::vector<Mat4> pose(const Skeleton& s, const std::vector<const Animation*>& anims, float frame, bool biped_root) {
    return pose(s, anims, std::vector<float>(anims.size(), frame), biped_root);
}

std::vector<Mat4> pose(const Skeleton& s, const std::vector<const Animation*>& anims, const std::vector<float>& frames, bool biped_root, PoseBlend* blend) {
    std::vector<Mat4> local(s.size());
    for (size_t i = 0; i < s.size(); ++i) local[i] = s[i].local;
    if (blend && blend->bones.size() != s.size()) blend->bones.assign(s.size(), {}), blend->weights.clear();
    for (size_t k = 0; k < anims.size(); ++k) {
        const Animation* a = anims[k];
        float frame = k < frames.size() ? frames[k] : 0.0f;
        if (!a || !a->frames) continue;
        // negative frames wrap from the end: states with a negative speed play backwards (Lb_RunBackward -1.6)
        float f = std::isfinite(frame) ? std::fmod(frame, static_cast<float>(a->frames)) : 0.0f;
        if (f < 0) f += static_cast<float>(a->frames);
        if (!(f < static_cast<float>(a->frames))) f = 0;  // fmod rounding at the end
        uint32_t f0 = static_cast<uint32_t>(f), f1 = (f0 + 1) % a->frames;
        float t = f - static_cast<float>(f0);
        for (size_t b = 0, next = 0; b < a->bones.size(); ++b)
            for (size_t tried = 0; tried < s.size(); ++tried) {  // on from the last one found: both list them in nearly one order
                const size_t i = (next + tried) % s.size();
                if (s[i].name != a->bones[b]) continue;
                next = i + 1;
                float v[7];
                float dot = 0;  // q and -q are one turn: go the short way (81 first-person animations flip signs), as the original does
                for (int c = 0; c < 4; ++c) dot += a->channel(b, c)[f0] * a->channel(b, c)[f1];
                for (int c = 0; c < 7; ++c) v[c] = a->channel(b, c)[f0] * (1 - t) + a->channel(b, c)[f1] * (c < 4 && dot < 0 ? -t : t);
                float ql = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);  // nlerp
                if (ql > 0) v[0] /= ql, v[1] /= ql, v[2] /= ql, v[3] /= ql;
                if (blend) {
                    std::array<float, 7>& was = blend->bones[i];
                    const float w = k < blend->weights.size() ? blend->weights[k] : 1;
                    if (w < 1 && was != std::array<float, 7>{}) {
                        const float side = was[0] * v[0] + was[1] * v[1] + was[2] * v[2] + was[3] * v[3] < 0 ? -w : w;
                        for (size_t c = 0; c < 7; ++c) v[c] = was[c] * (1 - w) + v[c] * (c < 4 ? side : w);
                        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
                        if (l > 0) v[0] /= l, v[1] /= l, v[2] /= l, v[3] /= l;
                    }
                    std::copy(v, v + 7, was.begin());
                }
                local[i] = quat_local(v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
                break;
            }
    }
    // Biped rigs animate in 3ds Max space: up -z, facing +y. A quarter turn about x makes them Y-up facing +z.
    if (biped_root && !s.empty()) {
        Mat4 c = Mat4::identity();
        c.m[5] = 0, c.m[6] = 1, c.m[9] = -1, c.m[10] = 0;  // (x, y, z) -> (x, -z, y)
        local[0] = c * local[0];
    }
    std::vector<Mat4> world(s.size());
    for (size_t i = 0; i < s.size(); ++i)
        world[i] = s[i].parent < 0 ? local[i] : world[static_cast<size_t>(s[i].parent)] * local[i];
    return world;
}

void fold_tree(const Skeleton& s, const std::string& bone, std::vector<Mat4>& world) {
    std::vector<char> below(s.size(), 0);
    size_t top = s.size();
    for (size_t i = 0; i < s.size(); ++i) {  // parents come first
        if (top == s.size() && s[i].name == bone) top = i;
        const auto up = static_cast<size_t>(s[i].parent);
        if (s[i].parent >= 0 && (up == top || below[up])) below[i] = 1, world[i] = world[top];
    }
}

std::vector<int> bone_index(const Skin& skin, const Skeleton& s) {
    std::vector<int> out;
    for (auto& name : skin.bones) {
        int found = -1;
        for (size_t i = 0; i < s.size(); ++i)
            if (s[i].name == name) found = static_cast<int>(i);
        out.push_back(found);
    }
    return out;
}

std::vector<int> skin_map(const Skin& skin, const std::vector<float>& v, size_t fpv) {
    std::vector<int> out(v.size() / fpv, -1);
    for (size_t i = 0; i < out.size(); ++i) {
        const float* p = &v[i * fpv];
        float best = 1e-6f;  // 1 mm squared
        for (size_t r = 0; r < skin.records.size(); ++r) {
            const float* q = skin.records[r].pos;
            float d = (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
            if (d <= best) {
                best = d;
                out[i] = static_cast<int>(r);
                if (d == 0) break;
            }
        }
    }
    return out;
}

void skin_apply(const Skin& skin, const std::vector<int>& map, const std::vector<int>& to_ske, const std::vector<Mat4>& world,
                const std::vector<float>& v, size_t fpv, std::vector<float>& out) {
    out.resize(map.size() * 3);
    for (size_t i = 0; i < map.size(); ++i) {
        float* o = &out[i * 3];
        const float* p = &v[i * fpv];
        o[0] = p[0], o[1] = p[1], o[2] = p[2];
        if (map[i] < 0) continue;
        const SkinRecord& rec = skin.records[static_cast<size_t>(map[i])];
        bool ok = true;
        for (auto& inf : rec.influences) ok = ok && to_ske[inf.bone] >= 0;
        if (!ok) continue;
        o[0] = o[1] = o[2] = 0;
        for (auto& inf : rec.influences) {
            const Mat4& m = world[static_cast<size_t>(to_ske[inf.bone])];
            for (int k = 0; k < 3; ++k)
                o[k] += inf.weight * (m.m[k] * inf.offset[0] + m.m[4 + k] * inf.offset[1] + m.m[8 + k] * inf.offset[2] + m.m[12 + k]);
        }
    }
}

namespace {
std::string ascii_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string vfs_key(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    while (!s.empty() && s.front() == '/') s.erase(s.begin());
    return ascii_lower(std::move(s));
}
std::string replace_all(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
    return s;
}
}  // namespace

std::map<std::string, AnimState> anim_states(const std::vector<std::pair<std::string, std::vector<std::string>>>& calls,
                                             const std::function<bool(const std::string&)>& has_file) {
    std::map<std::string, AnimState> states;
    std::string cur;
    float morph = 5;
    for (const auto& [method, args] : calls) {
        if (method == "createstate" && !args.empty()) cur = ascii_lower(args[0]), morph = 5;
        if (method == "setactivestate" && !args.empty()) cur = ascii_lower(args[0]);
        if (method == "setmorphfactor" && !args.empty()) {
            morph = static_cast<float>(std::atof(args[0].c_str()));
            if (!cur.empty()) states[cur].morph = morph;
        }
        if (method == "addtransitionwhendone" && !args.empty() && !cur.empty()) {
            std::string nxt = ascii_lower(args[0]);
            if (nxt != "_pose_" && nxt != "stopdummystate") states[cur].next = std::move(nxt);
        }
        if (method == "setotherstate" && args.size() >= 2 && !cur.empty() && ascii_lower(args[0]) == "c_asmweaponstate")
            states[cur].weapon = ascii_lower(args[1]);
        // the weapons' own speeds, set by name after all states are made
        if ((method == "set3panimationspeed" || method == "set1panimationspeed") && args.size() >= 2)
            if (auto st = states.find(ascii_lower(args[0])); st != states.end())
                if (const float sp = static_cast<float>(std::atof(args[1].c_str())); sp != 0 && std::isfinite(sp))  // retail has a "--1.0"
                    (method[3] == '3' ? st->second.speed : st->second.speed1p) = sp;
        // copyState2 <new> <from> [<3p weapon> <speed> <1p weapon> <speed>]: the state just made, for another
        // weapon: <from> replaced in its name and animation paths (Ub_StandAimThompson -> Ub_StandAimBar1918).
        // copyState (K98 from No4, WalterP38 from Colt) takes the same arguments.
        if ((method == "copystate2" || method == "copystate") && args.size() >= 2 && states.count(cur) && !states[cur].baf.empty()) {
            const std::string to = ascii_lower(args[0]), from = ascii_lower(args[1]), name = replace_all(cur, from, to);
            AnimState st = states[cur];
            // Weapon states pose the weapon's own skeleton: its own animation first (WalterP38Reload, not Colt's).
            const std::string own = replace_all(st.baf, from, to);
            const std::string baf = replace_all(st.baf, from, ascii_lower(args.size() >= 3 ? args[2] : args[0]));
            if (cur.rfind("weapon", 0) == 0 && has_file(own)) st.baf = own;
            else if (has_file(baf)) st.baf = baf;
            const std::string baf1p = replace_all(st.baf1p, from, ascii_lower(args.size() >= 5 ? args[4] : args[0]));
            if (has_file(baf1p)) st.baf1p = baf1p;
            if (!st.next.empty()) st.next = replace_all(st.next, from, to);
            if (!st.weapon.empty()) st.weapon = replace_all(st.weapon, from, to);
            if (name != cur && (!states.count(name) || states[name].baf.empty())) states[name] = std::move(st);
        }
        if (method == "addanimation" && !args.empty() && !cur.empty()) {
            const float sp = args.size() > 1 ? static_cast<float>(std::atof(args[1].c_str())) : 1.0f;
            AnimState& st = states[cur];
            if (st.baf.empty()) st.baf = vfs_key(args[0]), st.speed = std::isfinite(sp) ? sp : 1.0f, st.morph = morph;
            else if (st.baf1p.empty()) st.baf1p = vfs_key(args[0]), st.speed1p = std::isfinite(sp) ? sp : 1.0f;
        }
    }
    return states;
}

ResolvedUpper resolve_upper(const std::map<std::string, AnimState>& states, const ResolvedUpper& in,
                            bool first_person, float hold, float seconds) {
    ResolvedUpper r = in;
    if (r.upper.empty() || r.upper_hold < 0 || hold != -1) return r;
    float elapsed = seconds - r.upper_hold;
    for (int hops = 0; hops < 4; ++hops) {
        const auto st = states.find(r.upper);
        if (st == states.end() || st->second.next.empty()) break;
        const bool one = first_person && !st->second.baf1p.empty();
        const float sp = std::fabs(one ? st->second.speed1p : st->second.speed);
        const float dur = r.span > 0 ? r.span : (sp > 1e-4f ? 1.0f / sp : 0.0f);
        if (dur <= 0.0f || elapsed < dur) break;
        const auto nxt = states.find(st->second.next);
        if (nxt == states.end() || nxt->second.baf.empty()) break;
        elapsed -= dur;
        r.upper_hold += dur;
        r.upper = st->second.next;
        r.span = 0;
        if (!nxt->second.weapon.empty()) {
            r.weapon = nxt->second.weapon;
            r.weapon_hold = r.upper_hold;
        }
    }
    return r;
}

}  // namespace obf
