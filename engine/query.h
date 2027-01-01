// The queries behind the game's server lists (GameSpy's first protocol, UDP): what a server answers, a search of the
// local network, and the list of a master server (TCP). Spec: docs/formats/network.md "Who asks and who answers"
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

// A filter typed over a list's numbers: "<100", ">=4", "=0" or "8"; nothing typed fits all
bool number_fits(const std::string& filter, int n);

struct FoundServer {
    Address query, join;  // where it answers, and where its game is
    std::map<std::string, std::string> keys;
    uint32_t ping = 0, heard = 0;  // ms; when it last answered
    std::string get(const char* key) const {
        auto k = keys.find(key);
        return k == keys.end() ? "" : k->second;
    }
};

constexpr const char* kMaster = "master.bf1942.org";  // the players' own, since GameSpy's closed in 2014
// Where the servers known to a master answer queries. Waits for the network, up to 8 s and the name's lookup; throws when there is no list
std::vector<Address> master_list(const std::string& host = kMaster);
// The list out of a master's answer (GameSpy's "enctype 2"); throws on anything else
std::vector<Address> master_entries(const std::string& answer);

class ServerSearch {
public:
    void ask(uint32_t now);   // everybody on the local network, and this machine; one silent for 15 s goes
    void ask(std::vector<Address> servers, uint32_t now);  // these, the silent ones once more; they stay until clear()
    bool poll(uint32_t now);  // takes the answers in; true when `found` changed
    void clear() { found.clear(), silent_.clear(); }
    std::vector<FoundServer> found;

private:
    Socket socket_;
    uint32_t asked_ = 0;
    std::vector<Address> silent_;  // asked by address, no answer yet; empty after the second time
    bool local_ = true;
};

}  // namespace obf::net
