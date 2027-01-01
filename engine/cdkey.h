// The player's own CD key and the proof of it a server in internet mode asks for (GameSpy's; docs/formats/network.md,
// "Joining an original server"). The key goes nowhere else: it is not logged, stored or sent.
#pragma once
#include <cstdint>
#include <string>

namespace obf {

std::string md5(const std::string& data);  // in lower case hex

// The key the installed game keeps in the registry (Windows), else the environment's BF1942_CDKEY, written the same way; empty: none
std::string player_cd_key();

// What answers a challenge: 72 characters, the key's MD5, `salt` in hex, and the MD5 of key, salt and challenge. Empty for no key
std::string cd_key_proof(const std::string& key, const std::string& challenge, uint32_t salt);

}  // namespace obf
