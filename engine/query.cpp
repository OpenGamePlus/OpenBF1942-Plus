#include "query.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace obf::net {

std::vector<std::string> query_packets(const std::vector<std::pair<std::string, std::string>>& pairs, uint32_t number) {
    std::vector<std::string> out{""};
    for (auto [key, value] : pairs) {
        std::replace(value.begin(), value.end(), '\\', '/');  // it parts keys from values
        const std::string pair = "\\" + key + "\\" + value;
        if (!out.back().empty() && out.back().size() + pair.size() > 1300) out.emplace_back();  // a datagram that is not split on its way
        out.back() += pair;
    }
    for (size_t i = 0; i < out.size(); ++i) out[i] += "\\queryid\\" + std::to_string(number) + "." + std::to_string(i + 1);
    return out;
}

std::map<std::string, std::string> query_values(const std::string& d) {
    std::map<std::string, std::string> out;
    if (d.empty() || d[0] != '\\') return out;
    for (size_t at = 1; at < d.size();) {
        const size_t mid = d.find('\\', at);
        if (mid == std::string::npos) break;
        const size_t end = std::min(d.find('\\', mid + 1), d.size());
        std::string key = d.substr(at, mid - at), value = d.substr(mid + 1, end - mid - 1);
        for (char& c : key) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        for (char& c : value) c = static_cast<unsigned char>(c) < ' ' ? ' ' : c;
        out[key] = value;
        at = end + 1;
    }
    return out;
}

bool number_fits(const std::string& filter, int n) {
    const size_t digits = filter.find_first_of("0123456789");
    if (digits == std::string::npos) return true;
    const std::string how = filter.substr(0, digits);
    const int to = std::atoi(filter.c_str() + digits);
    const bool less = how.find('<') != std::string::npos, more = how.find('>') != std::string::npos;
    return (less && n < to) || (more && n > to) || (n == to && ((!less && !more) || how.find('=') != std::string::npos));
}

void ServerSearch::ask(uint32_t now) {
    asked_ = now, local_ = true;
    const std::string status = "\\status\\";
    // shortcut: Windows sends a broadcast to one network only; ask each network's own address when someone has several
    for (uint32_t to : {0xffffffffu, 0x7f000001u})
        for (int port = kLanFirst; port <= kLanLast; ++port) socket_.send({to, static_cast<uint16_t>(port)}, {status.begin(), status.end()});
}

void ServerSearch::ask(std::vector<Address> servers, uint32_t now) {
    const std::string status = "\\status\\";
    for (const Address& a : servers) socket_.send(a, {status.begin(), status.end()});
    silent_ = std::move(servers), asked_ = now, local_ = false;
}

bool ServerSearch::poll(uint32_t now) {
    bool changed = false;
    std::vector<uint8_t> d;
    Address from;
    while (socket_.receive(d, from)) {
        auto keys = query_values({d.begin(), d.end()});
        auto at = std::find_if(found.begin(), found.end(), [&](const FoundServer& f) { return f.query == from; });
        if (at == found.end()) {
            const int port = keys.count("hostport") ? std::atoi(keys["hostport"].c_str()) : 0;
            if (keys["gamename"] != "bfield1942" || port <= 0 || port > 65535 || found.size() >= 500) continue;
            // this machine answers twice, by its name for itself and by its address: once is enough
            const bool own = std::any_of(found.begin(), found.end(), [&](const FoundServer& f) {
                return (f.query.ip == 0x7f000001 || from.ip == 0x7f000001) && f.query.port == from.port && f.get("hostname") == keys["hostname"] && f.join.port == port;
            });
            if (own) continue;
            FoundServer f;
            f.query = from, f.join = {from.ip, static_cast<uint16_t>(port)};
            at = found.insert(found.end(), f);
        }
        silent_.erase(std::remove(silent_.begin(), silent_.end(), from), silent_.end());
        if (keys.count("gamename")) at->keys.clear(), at->ping = now - asked_;  // an answer's first part; the others add to it
        for (auto& [k, v] : keys) at->keys[k] = v;
        at->heard = now, changed = true;
    }
    if (!silent_.empty() && now - asked_ > 1500) ask(std::exchange(silent_, {}), now), silent_.clear();  // datagrams get lost
    const size_t before = found.size();
    if (local_) found.erase(std::remove_if(found.begin(), found.end(), [&](const FoundServer& f) { return now - f.heard > 15000; }), found.end());
    return changed || found.size() != before;
}

// The cipher of GameSpy's "enctype 2", after Luigi Auriemma's published decoder (GPL-2.0-or-later). The answer's first byte
// tells how many bytes of seed follow; the seed, under the game's key, sets a table, and the table makes the key stream.
namespace {

class Enctype2 {
public:
    Enctype2(const std::string& seed) {
        for (size_t lane = 0; lane < 4; ++lane) {
            for (uint32_t i = 0; i < 256; ++i) t_[i] = (t_[i] << 8) + i;
            size_t at = lane;
            for (int twice = 0; twice < 2; ++twice)
                for (size_t i = 0; i < 256; ++i) at = (at + t_[i] + static_cast<uint8_t>(seed[i % seed.size()])) & 255, std::swap(t_[i], t_[at]);
        }
        for (uint32_t i = 0; i < 256; ++i) t_[i] ^= i;
    }
    uint32_t word() {
        for (; step_ < 65536; step_ <<= 1) {
            a_ += step_, b_ += a_, a_ += b_;
            stack_[depth_][0] = a_, stack_[depth_][1] = b_, stack_[depth_][2] = step_, ++depth_;
            stir(a_, b_);
        }
        const uint32_t out = b_ ^ a_;
        --depth_;
        a_ = ~stack_[depth_][0], b_ = stack_[depth_][1], step_ = stack_[depth_][2] * 2 + 1;
        stir(b_, a_);
        return out;
    }

private:
    void stir(uint32_t& left, uint32_t& right) const {
        for (int twice = 0; twice < 2; ++twice) {
            left ^= t_[left & 255], left = left << 8 | left >> 24;
            right = right << 24 | right >> 8, right ^= t_[right & 255];
        }
    }
    uint32_t t_[256] = {}, stack_[17][3] = {}, a_ = 0, b_ = 0, step_ = 1;
    size_t depth_ = 0;  // 16 at most: one for each bit of step_
};

}  // namespace

std::vector<Address> master_entries(const std::string& answer) {
    const std::string key = "HpWx9z", end = "\\final\\";  // the game's, as every program that reads these lists has it
    const size_t n = answer.empty() ? 0 : static_cast<uint8_t>(answer[0]) ^ 0xec;
    if (n == 0 || answer.size() < 1 + std::max(n, key.size())) throw std::runtime_error("master: no list in the answer");
    std::string d = answer.substr(1);
    for (size_t i = 0; i < key.size(); ++i) d[i] = static_cast<char>(d[i] ^ key[i]);
    Enctype2 cipher(d.substr(0, n));
    d.erase(0, n);
    for (size_t at = 0; at < d.size();) {
        uint8_t stream[64];
        for (size_t i = 0; i < 64; i += 4) {
            const uint32_t w = cipher.word();
            for (size_t k = 0; k < 4; ++k) stream[i + k] = static_cast<uint8_t>(w >> (8 * k));
        }
        for (size_t i = 0; i < 63 && at < d.size(); ++i, ++at) d[at] = static_cast<char>(d[at] ^ stream[i]);  // the 64th goes unused
    }
    if (d.size() < end.size() || d.compare(d.size() - end.size(), end.size(), end) != 0) throw std::runtime_error("master: the list is cut short or not one");
    std::vector<Address> out;
    for (size_t i = 0; i + 6 <= d.size() - end.size(); i += 6) {
        uint64_t v = 0;
        for (size_t k = 0; k < 6; ++k) v = v << 8 | static_cast<uint8_t>(d[i + k]);
        const Address a{static_cast<uint32_t>(v >> 16), static_cast<uint16_t>(v)};
        // whoever writes that list decides whom we ask: public addresses alone, each once, and not by the thousand
        const uint32_t b = a.ip >> 24, c = a.ip >> 16;
        const bool ours = b == 0 || b == 10 || b == 127 || b >= 224 || c == 0xa9fe || c == 0xc0a8 || (c & 0xfff0) == 0xac10 || (c & 0xffc0) == 0x6440;
        if (a.port && !ours && out.size() < 500 && std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
    }
    return out;
}

std::vector<Address> master_list(const std::string& host) {
    return master_entries(tcp_ask(Address::resolve(host, 28900), "\\gamename\\bfield1942\\enctype\\2\\final\\\\list\\\\gamename\\bfield1942\\final\\", 8000));
}

}  // namespace obf::net
