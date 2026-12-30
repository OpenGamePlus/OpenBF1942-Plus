// The original game's UDP transport and payload bit stream: packets in and out, no sockets.
// Spec: docs/formats/network.md (reference reader: tools/bfnet.py).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace obf::net {

// Header types (bits 12-15 of the u16 at byte 1).
enum Type : int { Accepted = 2, Denied = 3, Acknowledge = 4, Disconnect = 5, Ping = 7, Pong = 8, InfoRequest = 9, Info = 10, Data = 15 };

// One datagram. A connection request (first byte 1) fills `request`; every other packet the header and its type's fields.
struct Packet {
    bool request = false;     // connection request (84 bytes, client to server)
    uint8_t connection = 0;   // byte 0: the connection id the server gave (0 for its only client in the recordings)
    int seq = 0, ack = 0;     // 6-bit sequence of data packets, 6-bit last sequence received from the other side
    int type = Data;
    uint32_t ack_bits = 0;    // one bit per recent packet received from the other side
    std::vector<uint8_t> payload;  // Data
    uint32_t time = 0;        // Ping: sender's clock (ms); Pong: own clock; Accepted: server clock
    uint32_t echo = 0;        // Pong: the ping's clock echoed
    uint8_t flag = 0;         // Ping / Pong: 1 once the sender has sent data
    uint8_t pad = 0;          // Pong: the padding byte (the server leaves 5)
    uint8_t given_id = 0;     // Accepted: the connection id given
    uint32_t reason = 0;      // Disconnect (13: the client quits) / Denied (2 full, 17 wrong password, 23 / 24 version)
    std::string message;      // Disconnect: up to 511 characters
    // Connection request fields
    uint32_t version = 0x1002, request_unknown = 0x64a;  // transport version; a u32 of unknown meaning (0x64a seen)
    std::string password, reconnect;                      // server password (63 max), reconnect password: 4 characters, all used
};

// Parses one datagram; throws std::runtime_error when it is malformed (sizes are checked before every read).
Packet parse(const std::vector<uint8_t>& d);
// The datagram for a packet, as the original lays it out (paddings zero).
std::vector<uint8_t> encode(const Packet& p);

// Least-significant bit first across bytes; multi-byte values little-endian. Reads past the end throw.
class BitReader {
public:
    explicit BitReader(const std::vector<uint8_t>& d, size_t bit = 0) : d_(d), pos_(bit) {}
    size_t left() const { return d_.size() * 8 - pos_; }
    size_t pos() const { return pos_; }
    uint32_t u(int n);                      // n <= 32
    int32_t s(int n);                       // sign bit, then an (n - 1)-bit magnitude
    float f32();                            // a raw IEEE float; throws when it is not finite
    float ufloat(int n) { return static_cast<float>(u(n)) / static_cast<float>((n >= 32 ? 0xffffffffu : (1u << n) - 1)); }
    float sfloat(int n) { return ufloat(n) * 2 - 1; }
    std::array<float, 4> quat(int n = 16);  // x, y, z, w: sign of w, then x, y, z as n-bit signed floats
    // Compressed vector: u2 mode; 0 a full vector, 1-3 base + scale x three signed integers of 20 / 16 / 12 bits
    // (springs: 12 / 10 / 8)
    std::array<float, 3> cvec(float scale, const std::array<float, 3>& base, bool narrow = false);
    std::string string();                   // 8-bit length, then 8-bit characters

private:
    const std::vector<uint8_t>& d_;
    size_t pos_;
};

class BitWriter {
public:
    void u(uint32_t v, int n);
    void s(int32_t v, int n);
    void f32(float v);
    void ufloat(float v, int n);  // clamped to [0, 1], rounded
    void sfloat(float v, int n) { ufloat((v + 1) / 2, n); }
    void quat(const std::array<float, 4>& q, int n = 16);
    // The narrowest mode the offset's length fits, as the original (which truncates where we round)
    void cvec(const std::array<float, 3>& v, float scale, const std::array<float, 3>& base, bool narrow = false);
    void string(const std::string& s);  // at most 255 characters
    void append(const BitWriter& w);    // another stream's bits
    size_t bits() const { return bits_; }
    const std::vector<uint8_t>& bytes() const { return d_; }

private:
    std::vector<uint8_t> d_;
    size_t bits_ = 0;
};

// Acknowledgement state of one side of a connection: the last data sequence received and the bitmask of the 32
// latest (bit 0 that one), as the header carries them. Sequences wrap at 64. data false: a ping repeated a sequence
// that never arrived, so its packet is lost.
struct Acks {
    int last = -1;
    uint32_t bits = 0;
    void received(int seq, bool data = true);
};

}  // namespace obf::net
