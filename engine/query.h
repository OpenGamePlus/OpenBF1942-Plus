// The queries behind the game's server lists (GameSpy's first protocol, UDP): what a server answers, and a search of the
// local network. Spec: docs/formats/network.md "Who asks and who answers"
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "udp.h"

namespace obf::net {

constexpr uint16_t kLanFirst = 22000, kLanLast = 22010, kQueryFirst = 23000, kQueryLast = 23099;  // a server takes the first one free

// Keys and values as the datagrams of an answer: \key\value..., each ending in \queryid\<number>.<part>
std::vector<std::string> query_packets(const std::vector<std::pair<std::string, std::string>>& pairs, uint32_t number);
// The keys (lower case) and values of one of them; what is no key or value is left out, control characters are blanks
std::map<std::string, std::string> query_values(const std::string& datagram);

struct FoundServer {
    Address query, join;  // where it answers, and where its game is
    std::map<std::string, std::string> keys;
    uint32_t ping = 0, heard = 0;  // ms; when it last answered
    std::string get(const char* key) const {
        auto k = keys.find(key);
        return k == keys.end() ? "" : k->second;
    }
};

class LanSearch {
public:
    void ask(uint32_t now);   // everybody on the local network, and this machine
    bool poll(uint32_t now);  // takes the answers in; true when `found` changed. One silent for 15 s goes
    void clear() { found.clear(); }
    std::vector<FoundServer> found;

private:
    Socket socket_;
    uint32_t asked_ = 0;
};

}  // namespace obf::net
