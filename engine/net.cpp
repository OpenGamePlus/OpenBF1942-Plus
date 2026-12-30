#include "net.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace obf::net {

namespace {

uint32_t le32(const std::vector<uint8_t>& d, size_t at) {
    if (at + 4 > d.size()) throw std::runtime_error("packet: field past the end");
    return static_cast<uint32_t>(d[at]) | static_cast<uint32_t>(d[at + 1]) << 8 | static_cast<uint32_t>(d[at + 2]) << 16 |
           static_cast<uint32_t>(d[at + 3]) << 24;
}

void put32(std::vector<uint8_t>& d, uint32_t v) {
    for (int i = 0; i < 4; ++i) d.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

// NUL-terminated text in a fixed field (what follows the NUL is junk in the original's packets)
std::string fixed_text(const std::vector<uint8_t>& d, size_t at, size_t n) {
    if (at + n > d.size()) throw std::runtime_error("packet: text past the end");
    size_t len = 0;
    while (len < n && d[at + len]) ++len;
    return std::string(d.begin() + static_cast<std::ptrdiff_t>(at), d.begin() + static_cast<std::ptrdiff_t>(at + len));
}

void put_text(std::vector<uint8_t>& d, const std::string& s, size_t n) {
    for (size_t i = 0; i < n; ++i) d.push_back(i + 1 < n && i < s.size() ? static_cast<uint8_t>(s[i]) : 0);
}

}  // namespace

Packet parse(const std::vector<uint8_t>& d) {
    Packet p;
    if (d.empty()) throw std::runtime_error("packet: empty");
    // Connection request: byte 0 is 1 and header type 1 (the recording's request: 01 f8 13, the other header bits
    // junk); a client given id 1 sends no type-1 packet, so the type tells them apart
    if (d[0] == 1 && (d.size() < 3 || d[2] >> 4 == 1)) {  // then u8 padding, version, unknown, passwords
        if (d.size() != 84) throw std::runtime_error("connection request: not 84 bytes");
        p.request = true, p.version = le32(d, 8), p.request_unknown = le32(d, 12);
        p.password = fixed_text(d, 16, 64), p.reconnect = fixed_text(d, 80, 4);
        return p;
    }
    if (d.size() < 7) throw std::runtime_error("packet: shorter than its header");
    p.connection = d[0];
    const unsigned h = d[1] | static_cast<unsigned>(d[2]) << 8;
    p.seq = static_cast<int>(h & 63), p.ack = static_cast<int>((h >> 6) & 63), p.type = static_cast<int>(h >> 12);
    p.ack_bits = le32(d, 3);
    switch (p.type) {
        case Data: {
            if (d.size() < 9) throw std::runtime_error("data packet: too short");
            size_t n = d[7] | static_cast<size_t>(d[8]) << 8;
            if (n != d.size() - 9) throw std::runtime_error("data packet: length does not match");
            p.payload.assign(d.begin() + 9, d.end());
            break;
        }
        case Ping:
            if (d.size() != 13) throw std::runtime_error("ping: not 13 bytes");
            p.time = le32(d, 8), p.flag = d[12];
            break;
        case Pong:
            if (d.size() != 17) throw std::runtime_error("pong: not 17 bytes");
            p.pad = d[7], p.echo = le32(d, 8), p.time = le32(d, 12), p.flag = d[16];
            break;
        case Accepted:
            if (d.size() != 13) throw std::runtime_error("accepted: not 13 bytes");
            p.given_id = d[8], p.time = le32(d, 9);
            break;
        case Acknowledge:
            if (d.size() != 8) throw std::runtime_error("acknowledge: not 8 bytes");
            break;
        case Disconnect:
            if (d.size() != 524) throw std::runtime_error("disconnect: not 524 bytes");
            p.reason = le32(d, 8), p.message = fixed_text(d, 12, 512);
            break;
        case Denied:
            if (d.size() != 16) throw std::runtime_error("denied: not 16 bytes");
            p.reason = le32(d, 8);
            break;
        case InfoRequest: case Info: break;  // what follows the header is not looked at
        default:
            throw std::runtime_error("packet: unknown type " + std::to_string(p.type));
    }
    return p;
}

std::vector<uint8_t> encode(const Packet& p) {
    std::vector<uint8_t> d;
    if (p.request) {
        d.assign(8, 0);
        d[0] = 1, d[2] = 0x10;  // header type 1
        put32(d, p.version), put32(d, p.request_unknown);
        put_text(d, p.password, 64);
        for (size_t i = 0; i < 4; ++i) d.push_back(i < p.reconnect.size() ? static_cast<uint8_t>(p.reconnect[i]) : 0);
        return d;
    }
    const unsigned h = static_cast<unsigned>(p.seq & 63) | static_cast<unsigned>(p.ack & 63) << 6 | static_cast<unsigned>(p.type & 15) << 12;
    d = {p.connection, static_cast<uint8_t>(h), static_cast<uint8_t>(h >> 8)};
    put32(d, p.ack_bits);
    switch (p.type) {
        case Data:
            if (p.payload.size() > 0xffff) throw std::runtime_error("data packet: payload over 65535 bytes");
            d.push_back(static_cast<uint8_t>(p.payload.size())), d.push_back(static_cast<uint8_t>(p.payload.size() >> 8));
            d.insert(d.end(), p.payload.begin(), p.payload.end());
            break;
        case Ping: d.push_back(0), put32(d, p.time), d.push_back(p.flag); break;
        case Pong: d.push_back(p.pad), put32(d, p.echo), put32(d, p.time), d.push_back(p.flag); break;
        case Accepted: d.push_back(0), d.push_back(p.given_id), put32(d, p.time); break;
        case Acknowledge: d.push_back(0); break;
        case Disconnect: d.push_back(0), put32(d, p.reason), put_text(d, p.message, 512); break;
        case Denied: d.push_back(0), put32(d, p.reason), put32(d, 0); break;
        case InfoRequest: case Info: d.push_back(0); break;
        default: throw std::runtime_error("packet: unknown type " + std::to_string(p.type));
    }
    return d;
}

uint32_t BitReader::u(int n) {
    if (n < 0 || n > 32) throw std::runtime_error("bit reader: width over 32");
    if (static_cast<size_t>(n) > left()) throw std::runtime_error("bit reader: past the end");
    uint32_t v = 0;
    for (int k = 0; k < n;) {  // what is left of each byte
        const int at = static_cast<int>(pos_ & 7), take = std::min(8 - at, n - k);
        v |= ((static_cast<uint32_t>(d_[pos_ >> 3]) >> at) & ((1u << take) - 1)) << k;
        k += take, pos_ += static_cast<size_t>(take);
    }
    return v;
}

int32_t BitReader::s(int n) {
    bool neg = u(1) != 0;
    int32_t v = static_cast<int32_t>(u(n - 1));
    return neg ? -v : v;
}

float BitReader::f32() {
    uint32_t b = u(32);
    float f;
    std::memcpy(&f, &b, 4);
    if (!std::isfinite(f)) throw std::runtime_error("bit reader: not a finite number");  // it would feed the game's sums and indices
    return f;
}

std::array<float, 4> BitReader::quat(int n) {
    bool neg = u(1) != 0;
    float x = sfloat(n), y = sfloat(n), z = sfloat(n);
    float w = std::sqrt(std::max(0.0f, 1 - std::min(1.0f, x * x + y * y + z * z)));
    return {x, y, z, neg ? -w : w};
}

// Compressed-vector bits per component by mode; the narrow ones are the springs'
static constexpr int kVectorBits[2][4] = {{0, 20, 16, 12}, {0, 12, 10, 8}};

std::array<float, 3> BitReader::cvec(float scale, const std::array<float, 3>& base, bool narrow) {
    const int* width = kVectorBits[narrow];
    uint32_t mode = u(2);
    if (mode == 0) {
        float x = f32(), y = f32(), z = f32();
        return {x, y, z};
    }
    std::array<float, 3> v{};
    for (int i = 0; i < 3; ++i) v[static_cast<size_t>(i)] = base[static_cast<size_t>(i)] + scale * static_cast<float>(s(width[mode]));
    return v;
}

std::string BitReader::string() {
    uint32_t n = u(8);
    std::string s;
    for (uint32_t i = 0; i < n; ++i) s += static_cast<char>(u(8));
    return s;
}

void BitWriter::u(uint32_t v, int n) {
    if (n < 0 || n > 32) throw std::runtime_error("bit writer: width over 32");
    for (int k = 0; k < n;) {  // what fits in each byte
        const int at = static_cast<int>(bits_ & 7), take = std::min(8 - at, n - k);
        if (at == 0) d_.push_back(0);
        d_.back() = static_cast<uint8_t>(d_.back() | ((v >> k) & ((1u << take) - 1)) << at);
        k += take, bits_ += static_cast<size_t>(take);
    }
}

void BitWriter::s(int32_t v, int n) {
    u(v < 0 ? 1 : 0, 1);
    u(static_cast<uint32_t>(v < 0 ? -static_cast<int64_t>(v) : v), n - 1);
}

void BitWriter::f32(float v) {
    uint32_t b;
    std::memcpy(&b, &v, 4);
    u(b, 32);
}

void BitWriter::ufloat(float v, int n) {
    const double top = n >= 32 ? 4294967295.0 : static_cast<double>((1u << n) - 1);
    double c = std::isfinite(v) ? std::clamp(static_cast<double>(v), 0.0, 1.0) : 0.0;
    u(static_cast<uint32_t>(std::ceil(c * top - 0.5)), n);  // halves down: 0 is 0x7fff in 16 bits, as the original's
}

void BitWriter::quat(const std::array<float, 4>& q, int n) {
    u(q[3] < 0, 1);
    for (size_t i = 0; i < 3; ++i) sfloat(q[i], n);
}

void BitWriter::cvec(const std::array<float, 3>& v, float scale, const std::array<float, 3>& base, bool narrow) {
    std::array<double, 3> d{};
    for (size_t i = 0; i < 3; ++i) d[i] = (static_cast<double>(v[i]) - static_cast<double>(base[i])) / static_cast<double>(scale);
    const double len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    uint32_t mode = 3;
    while (mode && !(len < (1 << (kVectorBits[narrow][mode] - 1)) - 1)) --mode;  // - 1: room for the rounding
    u(mode, 2);
    for (size_t i = 0; i < 3; ++i) {
        if (mode) s(static_cast<int32_t>(std::lround(d[i])), kVectorBits[narrow][mode]);
        else f32(v[i]);
    }
}

void BitWriter::append(const BitWriter& w) {
    BitReader r(w.d_);
    for (size_t left = w.bits_; left;) {
        int n = static_cast<int>(std::min<size_t>(left, 32));
        u(r.u(n), n);
        left -= static_cast<size_t>(n);
    }
}

void BitWriter::string(const std::string& s) {
    size_t n = std::min<size_t>(s.size(), 255);
    u(static_cast<uint32_t>(n), 8);
    for (size_t i = 0; i < n; ++i) u(static_cast<uint8_t>(s[i]), 8);
}

void Acks::received(int seq, bool data) {
    int ahead = ((seq & 63) - std::max(last, 0) + 64) % 64;  // nothing received counts as 0: the first packet carries 1
    if (ahead == 0 || ahead > 31) return;  // a repeat or an old packet: already counted, late arrivals stay lost
    seq &= 63;
    bits = bits << ahead | (data ? 1 : 0);
    last = seq;
}

}  // namespace obf::net
