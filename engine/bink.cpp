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
        uint32_t v = 0;
        for (int i = 0; i < n; ++i, ++at)
            if (at < size) v |= static_cast<uint32_t>(p[at / 8] >> (at % 8) & 1) << i;
        return v;
    }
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

BinkAudio::BinkAudio(std::vector<uint8_t> file) : file_(std::move(file)) {
    if (file_.size() < 44 || std::memcmp(file_.data(), "BIK", 3) != 0 || file_[3] < 'd') throw std::runtime_error("not a Bink file");
    const size_t count = u32(file_, 8);
    tracks_ = u32(file_, 40);
    if (tracks_ == 0) throw std::runtime_error("bink: no sound");
    if (tracks_ > 256 || count > file_.size() / 4) throw std::runtime_error("bink: bad header");
    size_t at = 44 + (file_[3] == 'k' ? 4 : 0) + 4 * tracks_;
    const uint32_t format = u32(file_, at);  // shortcut: the first track only, all the game's have
    rate = static_cast<int>(format & 0xffff), channels = format >> 16 & 0x2000 ? 2 : 1, cosine_ = format >> 16 & 0x1000;
    if (rate < 4000) throw std::runtime_error("bink: bad rate");
    at += 8 * tracks_;
    for (size_t i = 0; i < count; ++i) frames_.push_back(u32(file_, at + 4 * i) & ~1u);  // bit 0: a key picture
    frames_.push_back(static_cast<uint32_t>(file_.size()));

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

}  // namespace obf
