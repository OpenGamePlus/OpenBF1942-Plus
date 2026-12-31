#include "bink.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace obf {

struct BinkBits {  // least significant bit first; zeros past the end
    const uint8_t* p;
    size_t size, at = 0;  // bits
    uint32_t get(int n) {
        const uint32_t v = peek(n);
        at += static_cast<size_t>(n);
        return v;
    }
    uint32_t peek(int n) const {  // n up to 32
        uint64_t v = 0;
        for (size_t i = 0; i < 5 && 8 * (at / 8 + i) < size; ++i) v |= static_cast<uint64_t>(p[at / 8 + i]) << (8 * i);
        return static_cast<uint32_t>(v >> (at % 8) & ((uint64_t{1} << n) - 1));
    }
    int sign(int v) { return v != 0 && get(1) ? -v : v; }
    float real() {
        const int power = static_cast<int>(get(5));
        const float f = std::ldexp(static_cast<float>(get(23)), power - 23);
        return get(1) ? -f : f;
    }
};

namespace {
constexpr float kPi = 3.14159265f;

uint32_t u32(const std::vector<uint8_t>& f, size_t at) {
    if (at > f.size() || f.size() - at < 4) throw std::runtime_error("bink: cut short");
    return f[at] | static_cast<uint32_t>(f[at + 1]) << 8 | static_cast<uint32_t>(f[at + 2]) << 16 | static_cast<uint32_t>(f[at + 3]) << 24;
}

// In place, e^(+2 pi i k n / N), N a power of two; turn: that many points of the circle.
void fft(std::vector<std::complex<float>>& a, const std::vector<std::complex<float>>& turn) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len *= 2)
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * turn[k * (n / len)];
                a[i + k] = u + v, a[i + k + len / 2] = u - v;
            }
}
}  // namespace

// Checks the header; gives the offsets of the pictures, and the end.
static std::vector<uint32_t> bink_index(const std::vector<uint8_t>& f, size_t& tracks) {
    if (f.size() < 44 || std::memcmp(f.data(), "BIK", 3) != 0 || f[3] < 'd') throw std::runtime_error("not a Bink file");
    const size_t count = u32(f, 8);
    tracks = u32(f, 40);
    if (tracks > 256 || count == 0 || count > f.size() / 4) throw std::runtime_error("bink: bad header");
    const size_t at = 44 + (f[3] == 'k' ? 4 : 0) + 12 * tracks;
    std::vector<uint32_t> frames;
    for (size_t i = 0; i < count; ++i) frames.push_back(u32(f, at + 4 * i) & ~1u);  // bit 0: a key picture
    frames.push_back(static_cast<uint32_t>(f.size()));
    return frames;
}

BinkAudio::BinkAudio(std::vector<uint8_t> file) : file_(std::move(file)) {
    frames_ = bink_index(file_, tracks_);
    if (tracks_ == 0) throw std::runtime_error("bink: no sound");
    const uint32_t format = u32(file_, 44 + (file_[3] == 'k' ? 4 : 0) + 4 * tracks_);  // shortcut: the first track only, all the game's have
    rate = static_cast<int>(format & 0xffff), channels = format >> 16 & 0x2000 ? 2 : 1, cosine_ = format >> 16 & 0x1000;
    if (rate < 4000) throw std::runtime_error("bink: bad rate");

    length_ = rate < 22050 ? 512 : rate < 44100 ? 1024 : 2048;
    int coded = rate;
    if (cosine_) lanes_ = channels;
    else length_ *= channels, coded *= channels;  // both channels are one lane, sample by sample
    overlap_ = length_ / 16;
    scale_ = 2 / (std::sqrt(static_cast<float>(length_)) * 32768);
    for (int i = 0; i < 96; ++i) steps_.push_back(std::exp(static_cast<float>(i) * 0.152891648f) * scale_);
    static const int edges[] = {100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500};
    const int half = (coded + 1) / 2;
    bands_.push_back(2);
    for (int e : edges)
        if (e < half) bands_.push_back(static_cast<int>(static_cast<int64_t>(e) * length_ / half) & ~1);
    bands_.push_back(length_);
    const size_t points = static_cast<size_t>(cosine_ ? 2 * length_ : length_);
    for (size_t i = 0; i < points; ++i) turn_.push_back(std::polar(1.0f, 2 * kPi * static_cast<float>(i) / static_cast<float>(points)));
}

void BinkAudio::rewind() { at_ = 0, first_ = true; }

void BinkAudio::block(BinkBits& in, std::vector<float>& out) {
    static const int runs[] = {2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64};
    if (cosine_) in.get(2);
    const size_t n = static_cast<size_t>(length_), lanes = static_cast<size_t>(lanes_), shared = static_cast<size_t>(overlap_);
    std::vector<float> wave(n * lanes), c(n);
    std::vector<float> step(bands_.size() - 1);
    for (size_t lane = 0; lane < lanes; ++lane) {
        c[0] = in.real() * scale_, c[1] = in.real() * scale_;
        for (float& s : step) s = steps_[std::min(in.get(8), 95u)];
        size_t band = 0;
        for (int i = 2; i < length_;) {
            const int end = std::min(length_, i + 8 * (in.get(1) ? runs[in.get(4)] : 1)), width = static_cast<int>(in.get(4));
            for (; i < end; ++i) {
                while (band + 1 < step.size() && bands_[band + 1] <= i) ++band;
                const float v = width ? static_cast<float>(in.get(width)) * step[band] : 0.0f;
                c[static_cast<size_t>(i)] = v != 0 && in.get(1) ? -v : v;
            }
        }
        std::vector<std::complex<float>> a(turn_.size());
        if (cosine_) {
            for (size_t k = 0; k < n; ++k) a[k] = c[k] * std::polar(1.0f, kPi * static_cast<float>(k) / static_cast<float>(2 * n));
        } else {  // c: the first and the middle one, then pairs
            a[0] = c[0] / 2, a[n / 2] = c[1] / 2;
            for (size_t k = 1; k < n / 2; ++k) a[k] = {c[2 * k], -c[2 * k + 1]};
        }
        fft(a, turn_);
        for (size_t i = 0; i < n; ++i) wave[i * lanes + lane] = a[i].real();
    }
    if (!first_)
        for (size_t i = 0; i < shared * lanes; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(shared * lanes);
            wave[i] = tail_[i] * (1 - t) + wave[i] * t;
        }
    first_ = false;
    const auto body = wave.begin() + static_cast<std::ptrdiff_t>((n - shared) * lanes);
    out.insert(out.end(), wave.begin(), body), tail_.assign(body, wave.end());
}

bool BinkAudio::next(std::vector<float>& out) {
    if (at_ + 1 >= frames_.size()) return false;
    const size_t from = frames_[at_], to = std::min<size_t>(frames_[at_ + 1], file_.size());
    ++at_;
    if (from + 8 > to) return true;  // a picture without sound
    const size_t size = u32(file_, from);
    if (size <= 4 || size > to - from - 4) return true;
    BinkBits in{file_.data() + from + 8, 8 * (size - 4)};  // after the sound's size when decoded
    while (in.at + 32 <= in.size) block(in, out), in.at = (in.at + 31) / 32 * 32;
    return true;
}

// ---- Pictures ----

namespace {
[[noreturn]] void bad() { throw std::runtime_error("bink: bad picture"); }

// Code lengths of the 16 trees' 16 leaves. The codes are canonical, first bit first, but in the first two trees.
constexpr const char* kTrees[16] = {
    "4444444444444444", "1455555555555555", "2244555555555555", "2334445555555555", "3333444455555555", "3344444444445555",
    "2444444444555555", "1335556666666666", "1255666666666666", "1344555566666666", "2234455555666666", "1444455555666666",
    "2225556666666666", "1333666677777777", "1333567777777777", "2233366666777777"};
struct Leaf { uint8_t leaf, bits; };
const Leaf* tree_table(int tree) {  // by the next 7 bits
    static const std::vector<Leaf> all = [] {
        std::vector<Leaf> t(16 * 128);
        for (size_t k = 0; k < 16; ++k)
            for (int i = 0, code = 0; i < 16; ++i) {
                const int n = kTrees[k][i] - '0';
                if (i > 0) code <<= n - (kTrees[k][i - 1] - '0');
                int bits = 0;
                for (int b = 0; b < n; ++b) bits |= (code >> (n - 1 - b) & 1) << b;
                if (k == 0) bits = i;
                if (k == 1) bits = i == 0 ? 0 : 2 * i - 1 + (i > 8 ? 2 : 0);
                ++code;
                for (int rest = bits; rest < 128; rest += 1 << n) t[k * 128 + static_cast<size_t>(rest)] = {static_cast<uint8_t>(i), static_cast<uint8_t>(n)};
            }
        return t;
    }();
    return &all[static_cast<size_t>(tree) * 128];
}

struct Tree {  // one of the 16, with its leaves' values
    int which = 0;
    int value[16] = {};
    void read(BinkBits& in) {
        which = static_cast<int>(in.get(4));
        for (int i = 0; i < 16; ++i) value[i] = i;
        if (which == 0) return;
        if (in.get(1)) {  // the first few given, the others follow in order
            bool used[16] = {};
            int n = static_cast<int>(in.get(3)) + 1;
            for (int i = 0; i < n; ++i) value[i] = static_cast<int>(in.get(4)), used[value[i]] = true;
            for (int i = 0; i < 16 && n < 16; ++i)
                if (!used[i]) value[n++] = i;
        } else {  // a shuffle: runs merged in pairs, a bit telling which of the two goes on
            const int passes = static_cast<int>(in.get(2)) + 1;
            for (int size = 1, pass = 0; pass < passes; ++pass, size *= 2) {
                int from[16];
                std::copy(value, value + 16, from);
                for (int at = 0, out = 0; at < 16; at += 2 * size)
                    for (int a = at, b = at + size; a < at + size || b < at + 2 * size;)
                        value[out++] = from[b == at + 2 * size || (a < at + size && !in.get(1)) ? a++ : b++];
            }
        }
    }
    int get(BinkBits& in) const {
        const Leaf l = tree_table(which)[in.peek(7)];
        in.at += l.bits;
        return value[l.leaf];
    }
};

// The values of one kind for a row of blocks or more: read ahead when used up.
struct Values {
    int bits = 0;  // of the count
    Tree tree;
    bool over = false;
    size_t at = 0;
    std::vector<int> v;
    int count(BinkBits& in) {  // 0: none to read now
        if (over || at < v.size()) return 0;
        v.clear(), at = 0;
        const int n = static_cast<int>(in.get(bits));
        over = n == 0;
        return n;
    }
    int next() {
        if (at >= v.size()) bad();
        return v[at++];
    }
};
enum Kind { Types, BigTypes, Colours, Patterns, MoveX, MoveY, IntraDc, InterDc, Runs, kKinds };

const int kScan[64] = {0,  1,  8,  9,  2,  3,  10, 11, 4,  5,  12, 13, 6,  7,  14, 15, 20, 21, 28, 29, 22, 23,
                       30, 31, 16, 17, 24, 25, 32, 33, 40, 41, 34, 35, 42, 43, 48, 49, 56, 57, 50, 51, 58, 59,
                       18, 19, 26, 27, 36, 37, 44, 45, 38, 39, 46, 47, 52, 53, 60, 61, 54, 55, 62, 63};
// The 16 ways a block of runs is filled, a pixel a letter: 0-9 A-Z a-z + -.
constexpr const char* kWays[16] = {
    "08GOWemuvnfXPH912AIQYgowxphZRJB34CKSaiqyzrjbTLD56EMUcks+-tldVNF7",
    "xwvumnophgfeWXYZRQPOGHIJBA9801234567FEDCKLMNVUTSabcdlkjiqrst-+zy",
    "PHIQRJB32A9108GOWemuvnfgowxphZYXTLMUVNF76ED54CKSaiqyzrjks+-tldcb",
    "3B2A1908GOHPIQJRZhYgXfWemunvowpxyqzr+s-tldkcjbiaSKTLUMVNF7E6D5C4",
    "OPGH890123ABIJQRSTKLCD4567EFMNUVdclkts-+zyrqjibaZYhgpoxwvunmfeXW",
    "012389ABGHIJOPQRWXYZefghmnopuvwx4567CDEFKLMNSTUVabcdijklqrstyz+-",
    "67FED5C43B2A9108GOHPIQJRKSLTMUNVdlckbjaiZhYgXfWenmuvwoxpyqzrst-+",
    "01234567FEDCBA98GHIJKLMNVUTSRQPOWXYZabcdlkjihgfemnopqrst-+zyxwvu",
    "089123BAIJRQPHGOWefXYZhgonmuvwxpqyz+-tsrjiabckldVNMUTSKLDC456EF7",
    "OPGH890123ABIJQRSTKLCD4567EFMNUVcdklst+-yzqrijabYZghopwxuvmnefWX",
    "08192A3BJRIQHPGOWeXfYgZhpxownvmuyqzr+s-tldkcjbiaVNUMTLSKC4D5E6F7",
    "08GOPQRJB3219HIA4CKSTUVNF765DLMEaiqyz+-tldcbjrskWemuvwxphZYXfnog",
    "089123BAJRQIHGOPXWefgYZhpxwonvumqyzrs+-tldckjiabTSKLMUVNEF765DC4",
    "OG80123BJRQPHA9ISKC4567FNVUTLEDMyqiabcdlt-+zrkjsumeWXYZhpxwvngfo",
    "08912AIHGOPQRJB376EFNMLD54CKSTUV-+stlkjrzyqiabcdumnvwogfeWXYZhpx",
    "0189GHOPWXefmnuvwxopghYZQRIJAB2345CDKLSTabijqryz+-stklcdUVMNEF67"};
int way(const char* w, int i) {
    const char c = w[i];
    return c <= '-' ? (c == '+' ? 62 : 63) : c <= '9' ? c - '0' : c <= 'Z' ? c - 'A' + 10 : c - 'a' + 36;
}

// Quantiser steps by picture position: MPEG's two default matrices x 16 factors x the transform's own scale.
const int* steps(bool inter, int q) {
    static const std::vector<int> all = [] {
        static const int base[2][64] = {
            {16, 16, 16, 19, 16, 19, 22, 22, 22, 22, 26, 24, 26, 22, 22, 27, 27, 27, 26, 26, 26, 29, 29, 29, 27, 27, 27, 26, 34, 34, 34, 29,
             29, 29, 27, 27, 37, 34, 34, 32, 32, 29, 29, 38, 37, 35, 35, 34, 35, 40, 40, 40, 38, 38, 48, 48, 46, 46, 58, 56, 56, 69, 69, 83},
            {16, 17, 17, 18, 18, 18, 19, 19, 19, 19, 20, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21, 22, 22, 22, 22, 22, 22, 22, 23, 23, 23, 23,
             23, 23, 23, 23, 24, 24, 24, 25, 24, 24, 24, 25, 26, 26, 26, 26, 25, 27, 27, 27, 27, 27, 28, 28, 28, 28, 30, 30, 30, 31, 31, 33}};
        static const double factor[16] = {1, 4 / 3., 5 / 3., 2, 8 / 3., 3.5, 4, 5, 6, 8, 12, 17, 22, 28, 34, 44};
        std::vector<int> t;
        const auto c = [](int k) { return k == 0 ? 1.0 : std::sqrt(2.0) * std::cos(k * 3.14159265358979 / 16); };
        for (const auto& b : base)
            for (double f : factor)
                for (int i = 0; i < 64; ++i) t.push_back(static_cast<int>(std::lround(4096 * f * b[i] * c(i / 8) * c(i % 8))));
        return t;
    }();
    return &all[static_cast<size_t>(((inter ? 16 : 0) + q) * 64)];
}

// The transform's and the motion rest's numbers come a bit plane at a time over a tree of groups of 4 (at 4, 24, 44, and a
// first group). An entry: where, and what is there: 0 a group with three more after it, 1 those three, 2 a group, 3 one number.
struct Groups {
    struct Entry { int at, what; } list[128];
    int from = 64, to = 64;
    void add(int at, int what) { list[to++] = {at, what}; }
    template <class Number> void plane(BinkBits& in, Number&& number) {  // number(at): false to stop
        for (int i = from; i < to;) {
            Entry& e = list[i];
            if ((e.at | e.what) == 0 || !in.get(1)) { ++i; continue; }
            int at = e.at;
            const int what = e.what;
            if (what == 1) {
                e.what = 2;
                for (int k = 0; k < 3; ++k) add(at += 4, 2);
            } else if (what == 3) {
                e = {0, 0}, ++i;
                if (!number(at)) return;
            } else {
                if (what == 0) e = {at + 4, 1};
                else e = {0, 0}, ++i;
                for (int k = 0; k < 4; ++k, ++at) {
                    if (in.get(1)) list[--from] = {at, 3};
                    else if (!number(at)) return;
                }
            }
        }
    }
};

// Block of the picture's changes: the first number given, the others read; b gets the 8 x 8 values.
void transform(BinkBits& in, int first, bool inter, int* b) {
    int c[64] = {first};
    Groups g;
    g.add(4, 0), g.add(24, 0), g.add(44, 0), g.add(1, 3), g.add(2, 3), g.add(3, 3);
    for (int bits = static_cast<int>(in.get(4)) - 1; bits >= 0; --bits)
        g.plane(in, [&](int at) {
            c[kScan[at]] = bits == 0 ? (in.get(1) ? -1 : 1) : in.sign(static_cast<int>(in.get(bits)) | 1 << bits);
            return true;
        });
    const int* step = steps(inter, static_cast<int>(in.get(4)));
    for (int i = 0; i < 64; ++i) c[i] = static_cast<int>(static_cast<uint32_t>(c[i]) * static_cast<uint32_t>(step[i])) >> 11;
    const auto mul = [](int x, int y) { return static_cast<int>(static_cast<uint32_t>(x) * static_cast<uint32_t>(y)) >> 11; };
    const auto line = [&](const int* s, int gap, int* d, int round, int shift) {
        const int a0 = s[0] + s[4 * gap], a1 = s[0] - s[4 * gap], a2 = s[2 * gap] + s[6 * gap], a3 = mul(2896, s[2 * gap] - s[6 * gap]);
        const int a4 = s[5 * gap] + s[3 * gap], a5 = s[5 * gap] - s[3 * gap], a6 = s[gap] + s[7 * gap], a7 = s[gap] - s[7 * gap];
        const int b0 = a4 + a6, b1 = mul(3784, a5 + a7), b2 = mul(-5352, a5) - b0 + b1, b3 = mul(2896, a6 - a4) - b2, b4 = mul(2217, a7) + b3 - b1;
        const int out[8] = {a0 + a2 + b0, a1 + a3 - a2 + b2, a1 - a3 + a2 + b3, a0 - a2 - b4, a0 - a2 + b4, a1 - a3 + a2 - b3, a1 + a3 - a2 - b2, a0 + a2 - b0};
        for (int i = 0; i < 8; ++i) d[i * gap] = (out[i] + round) >> shift;
    };
    int mid[64];
    for (int i = 0; i < 8; ++i) line(c + i, 8, mid + i, 0, 0);
    for (int i = 0; i < 8; ++i) line(mid + 8 * i, 1, b + 8 * i, 127, 8);
}

// The rest after a move: at most `most` numbers or bits of them.
void residue(BinkBits& in, int most, int* b) {
    Groups g;
    g.add(4, 0), g.add(24, 0), g.add(44, 0), g.add(0, 2);
    std::vector<int> set;
    for (int mask = 1 << in.get(3); mask != 0; mask >>= 1) {
        for (int i : set)
            if (in.get(1)) {
                b[i] += b[i] < 0 ? -mask : mask;
                if (--most < 0) return;
            }
        g.plane(in, [&](int at) {
            b[kScan[at]] = in.sign(mask), set.push_back(kScan[at]);
            return --most >= 0;
        });
        if (most < 0) return;
    }
}
}  // namespace

BinkVideo::BinkVideo(std::vector<uint8_t> file) : file_(std::move(file)) {
    frames_ = bink_index(file_, tracks_);
    if (file_[3] != 'i' || (u32(file_, 36) & 0x100000) != 0) throw std::runtime_error("bink: a kind of video not read");  // alpha
    width = static_cast<int>(u32(file_, 20)), height = static_cast<int>(u32(file_, 24));
    if (width < 1 || height < 1 || width > 4096 || height > 4096) throw std::runtime_error("bink: bad size");
    const uint32_t over = u32(file_, 32);
    if (over != 0) fps = static_cast<float>(u32(file_, 28)) / static_cast<float>(over);
    for (int i = 0; i < 3; ++i) {
        const int block = i == 0 ? 8 : 16;
        planes_[i].w = (width + block - 1) / block * 8, planes_[i].h = (height + block - 1) / block * 8;
        planes_[i].now.assign(static_cast<size_t>(planes_[i].w) * static_cast<size_t>(planes_[i].h), i == 0 ? 16 : 128);
        planes_[i].before = planes_[i].now;
    }
}

bool BinkVideo::next() {
    if (at_ + 1 >= frames_.size()) return false;
    size_t from = frames_[at_];
    const size_t to = std::min<size_t>(frames_[at_ + 1], file_.size());
    ++at_;
    for (size_t i = 0; i < tracks_; ++i) from += 4 + static_cast<size_t>(u32(file_, from));
    if (from + 4 > to) return true;  // nothing new
    BinkBits in{file_.data() + from + 4, 8 * (to - from - 4)};
    for (int i : {0, 2, 1}) {
        if (in.at >= in.size) break;
        decode(in, planes_[i]);
    }
    return true;
}

void BinkVideo::decode(BinkBits& in, Plane& p) {
    std::swap(p.now, p.before);
    const int bw = p.w / 8, bh = p.h / 8, stride = p.w;
    const auto wide = [](int n) {
        int bits = 0;
        for (n += 511; n > 0; n /= 2) ++bits;
        return bits;
    };
    Values k[kKinds];
    Tree high[16];
    int last_high = 0;
    k[Types].bits = k[MoveX].bits = k[MoveY].bits = k[IntraDc].bits = k[InterDc].bits = wide(bw);
    k[BigTypes].bits = wide(bw / 2), k[Colours].bits = wide(bw * 64), k[Patterns].bits = wide(bw * 8), k[Runs].bits = wide(bw * 48);
    for (int i = 0; i < kKinds; ++i) {
        if (i == Colours)
            for (Tree& t : high) t.read(in);
        if (i != IntraDc && i != InterDc) k[i].tree.read(in);
    }
    const auto types = [&](Values& v) {
        const size_t n = static_cast<size_t>(v.count(in));
        if (n == 0) return;
        if (in.get(1)) return v.v.assign(n, static_cast<int>(in.get(4)));
        static const size_t runs[] = {4, 8, 12, 32};
        for (int last = 0; v.v.size() < n;) {
            const int t = v.tree.get(in);
            if (t < 12) v.v.push_back(last = t);
            else v.v.insert(v.v.end(), runs[t - 12], last);
        }
    };
    const auto simple = [&](Values& v, bool one_for_all, auto&& read) {
        const size_t n = static_cast<size_t>(v.count(in));
        if (n == 0) return;
        if (one_for_all && in.get(1)) return v.v.assign(n, read(true));
        while (v.v.size() < n) v.v.push_back(read(false));
    };
    const auto dcs = [&](Values& v, bool has_sign) {
        const size_t n = static_cast<size_t>(v.count(in));
        if (n == 0) return;
        int now = static_cast<int>(in.get(has_sign ? 10 : 11));
        if (has_sign) now = in.sign(now);
        v.v.push_back(now);
        while (v.v.size() < n) {
            const int bits = static_cast<int>(in.get(4));
            for (int i = 0; i < 8 && v.v.size() < n; ++i) v.v.push_back(now += bits != 0 ? in.sign(static_cast<int>(in.get(bits))) : 0);
        }
    };
    const auto move = [&](Values& v) {
        simple(v, true, [&](bool all) { return in.sign(all ? static_cast<int>(in.get(4)) : v.tree.get(in)); });
    };
    for (int by = 0; by < bh; ++by) {
        if (in.at > in.size) bad();
        types(k[Types]), types(k[BigTypes]);
        simple(k[Colours], true, [&](bool) {
            last_high = high[last_high].get(in);
            return last_high << 4 | k[Colours].tree.get(in);
        });
        simple(k[Patterns], false, [&](bool) {
            const int low = k[Patterns].tree.get(in);
            return low | k[Patterns].tree.get(in) << 4;
        });
        move(k[MoveX]), move(k[MoveY]);
        dcs(k[IntraDc], false), dcs(k[InterDc], true);
        simple(k[Runs], true, [&](bool all) { return all ? static_cast<int>(in.get(4)) : k[Runs].tree.get(in); });

        for (int bx = 0; bx < bw; ++bx) {
            int type = k[Types].next();
            uint8_t* to = &p.now[static_cast<size_t>((by * stride + bx) * 8)];
            if (type == 1 && ((by | bx) & 1) != 0) { ++bx; continue; }  // the lower half of a big block
            const bool big = type == 1;
            if (big) type = k[BigTypes].next();
            int b[64] = {};
            bool add = false;
            if (type == 0 || type == 2 || type == 4 || type == 7) {  // from the picture before, moved or not
                if (big) bad();
                const int x = bx * 8 + (type == 0 ? 0 : k[MoveX].next()), y = by * 8 + (type == 0 ? 0 : k[MoveY].next());
                if (x < 0 || y < 0 || x > p.w - 8 || y > p.h - 8) bad();
                for (int i = 0; i < 8; ++i) std::memcpy(to + i * stride, &p.before[static_cast<size_t>((y + i) * stride + x)], 8);
                add = true;
            }
            switch (type) {
            case 0: case 2: continue;
            case 3: {  // runs of a colour, or of single ones, along one of the ways
                const char* w = kWays[in.get(4)];
                int i = 0;
                while (i < 63) {
                    const int end = i + k[Runs].next() + 1;
                    if (end > 64) bad();
                    const bool same = in.get(1);
                    for (int colour = same ? k[Colours].next() : 0; i < end; ++i) b[way(w, i)] = same ? colour : k[Colours].next();
                }
                if (i == 63) b[way(w, 63)] = k[Colours].next();
                break;
            }
            case 4: residue(in, static_cast<int>(in.get(7)), b); break;
            case 5: transform(in, k[IntraDc].next(), false, b); break;
            case 6: std::fill(b, b + 64, k[Colours].next()); break;
            case 7: transform(in, k[InterDc].next(), true, b); break;
            case 8: {
                const int first = k[Colours].next(), second = k[Colours].next();
                for (int y = 0; y < 8; ++y)
                    for (int x = 0, row = k[Patterns].next(); x < 8; ++x) b[y * 8 + x] = row >> x & 1 ? second : first;
                break;
            }
            case 9:
                for (int& v : b) v = k[Colours].next();
                break;
            default: bad();
            }
            if (big) {
                if (bx + 1 >= bw || by + 1 >= bh) bad();
                for (int y = 0; y < 16; ++y)
                    for (int x = 0; x < 16; ++x) to[y * stride + x] = static_cast<uint8_t>(b[y / 2 * 8 + x / 2]);
                ++bx;
            } else {
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x) to[y * stride + x] = static_cast<uint8_t>(b[y * 8 + x] + (add ? to[y * stride + x] : 0));
            }
        }
    }
    in.at = (in.at + 31) / 32 * 32;
}

std::vector<uint8_t> BinkVideo::rgba() const {
    std::vector<uint8_t> out(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 255);
    const auto byte = [](int v) { return static_cast<uint8_t>(std::clamp(v >> 8, 0, 255)); };
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {  // BT.601, 16 .. 235
            const size_t c = static_cast<size_t>(y / 2 * planes_[1].w + x / 2);
            const int l = 298 * (planes_[0].now[static_cast<size_t>(y * planes_[0].w + x)] - 16) + 128, u = planes_[1].now[c] - 128, v = planes_[2].now[c] - 128;
            uint8_t* to = &out[static_cast<size_t>(y * width + x) * 4];
            to[0] = byte(l + 409 * v), to[1] = byte(l - 100 * u - 208 * v), to[2] = byte(l + 516 * u);
        }
    return out;
}

}  // namespace obf
