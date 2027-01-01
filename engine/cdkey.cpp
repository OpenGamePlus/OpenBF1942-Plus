#include "cdkey.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace obf {

std::string md5(const std::string& data) {  // RFC 1321
    static const int turns[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
    std::string d = data + '\x80';
    d.resize((d.size() + 8 + 63) / 64 * 64, '\0');
    for (size_t i = 0; i < 8; ++i) d[d.size() - 8 + i] = static_cast<char>(static_cast<uint64_t>(data.size()) * 8 >> (8 * i));
    uint32_t sum[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    for (size_t at = 0; at < d.size(); at += 64) {
        uint32_t a = sum[0], b = sum[1], c = sum[2], e = sum[3];
        for (uint32_t i = 0; i < 64; ++i) {
            const uint32_t round = i / 16;
            const uint32_t mixed = round == 0 ? (b & c) | (~b & e) : round == 1 ? (e & b) | (~e & c) : round == 2 ? b ^ c ^ e : c ^ (b | ~e);
            const size_t word = at + 4 * ((round == 0 ? i : round == 1 ? 5 * i + 1 : round == 2 ? 3 * i + 5 : 7 * i) % 16);
            uint32_t w = 0;
            for (size_t k = 0; k < 4; ++k) w |= static_cast<uint32_t>(static_cast<uint8_t>(d[word + k])) << (8 * k);
            const uint32_t x = a + mixed + w + static_cast<uint32_t>(std::floor(std::fabs(std::sin(i + 1.0)) * 4294967296.0));
            const int turn = turns[round][i % 4];
            a = e, e = c, c = b, b += x << turn | x >> (32 - turn);
        }
        sum[0] += a, sum[1] += b, sum[2] += c, sum[3] += e;
    }
    std::string out;
    for (uint32_t s : sum)
        for (int k = 0; k < 4; ++k) {
            char two[3];
            std::snprintf(two, sizeof two, "%02x", s >> (8 * k) & 255);
            out += two;
        }
    return out;
}

std::string player_cd_key() {
#ifdef _WIN32
    // the original's place, and where Windows puts it for a game installed without an administrator's rights
    static const struct {
        HKEY root;
        const char* path;
    } places[] = {{HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\EA Games\\Battlefield 1942\\ergc"},
                  {HKEY_CURRENT_USER, "SOFTWARE\\Classes\\VirtualStore\\MACHINE\\SOFTWARE\\WOW6432Node\\Electronic Arts\\EA Games\\Battlefield 1942\\ergc"}};
    for (const auto& p : places) {
        HKEY k;
        if (RegOpenKeyExA(p.root, p.path, 0, KEY_READ | KEY_WOW64_32KEY, &k) != ERROR_SUCCESS) continue;
        char text[41] = {};  // the last stays 0
        DWORD type = 0, n = 40;
        const bool ok = RegQueryValueExA(k, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(text), &n) == ERROR_SUCCESS && type == REG_SZ;
        RegCloseKey(k);
        if (ok && text[0]) return text;
    }
#endif
    const char* given = std::getenv("BF1942_CDKEY");
    return given ? given : "";
}

std::string cd_key_proof(const std::string& key, const std::string& challenge, uint32_t salt) {
    if (key.empty()) return "";
    char hex[9];
    std::snprintf(hex, sizeof hex, "%08x", salt);
    return md5(key) + hex + md5(key + std::to_string(salt % 0xffff) + challenge);
}

}  // namespace obf
