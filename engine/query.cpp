#include "query.h"

#include <algorithm>
#include <cstdlib>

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

void LanSearch::ask(uint32_t now) {
    asked_ = now;
    const std::string status = "\\status\\";
    // shortcut: Windows sends a broadcast to one network only; ask each network's own address when someone has several
    for (uint32_t to : {0xffffffffu, 0x7f000001u})
        for (int port = kLanFirst; port <= kLanLast; ++port) socket_.send({to, static_cast<uint16_t>(port)}, {status.begin(), status.end()});
}

bool LanSearch::poll(uint32_t now) {
    bool changed = false;
    std::vector<uint8_t> d;
    Address from;
    while (socket_.receive(d, from)) {
        auto keys = query_values({d.begin(), d.end()});
        auto at = std::find_if(found.begin(), found.end(), [&](const FoundServer& f) { return f.query == from; });
        if (at == found.end()) {
            const int port = keys.count("hostport") ? std::atoi(keys["hostport"].c_str()) : 0;
            if (keys["gamename"] != "bfield1942" || port <= 0 || port > 65535 || found.size() >= 200) continue;
            // this machine answers twice, by its name for itself and by its address: once is enough
            const bool own = std::any_of(found.begin(), found.end(), [&](const FoundServer& f) {
                return (f.query.ip == 0x7f000001 || from.ip == 0x7f000001) && f.query.port == from.port && f.get("hostname") == keys["hostname"] && f.join.port == port;
            });
            if (own) continue;
            FoundServer f;
            f.query = from, f.join = {from.ip, static_cast<uint16_t>(port)};
            at = found.insert(found.end(), f);
        }
        if (keys.count("gamename")) at->keys.clear(), at->ping = now - asked_;  // an answer's first part; the others add to it
        for (auto& [k, v] : keys) at->keys[k] = v;
        at->heard = now, changed = true;
    }
    const size_t before = found.size();
    found.erase(std::remove_if(found.begin(), found.end(), [&](const FoundServer& f) { return now - f.heard > 15000; }), found.end());
    return changed || found.size() != before;
}

}  // namespace obf::net
