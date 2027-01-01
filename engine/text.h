// Lower case, as the original compares names, for every module.
#pragma once
#include <cctype>
#include <string>

namespace obf {

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// A path's: with / for the game's \ as well
inline std::string lower_path(std::string s) {
    for (char& c : s) c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace obf
