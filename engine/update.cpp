#include "update.h"

#include <array>
#include <cstdio>

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#define OBF_QUIET " 2>nul"
#else
#define OBF_QUIET " 2>/dev/null"
#endif

namespace obf {

std::string newer_release(const std::string& reply, const std::string& mine) {
    const size_t at = reply.find("/releases/tag/v");
    std::array<unsigned, 3> a{}, b{};
    const auto read = [](const char* s, std::array<unsigned, 3>& v) { return std::sscanf(s, "v%5u.%5u.%5u", &v[0], &v[1], &v[2]) == 3; };
    if (at == std::string::npos || !read(reply.c_str() + at + 14, a) || !read(mine.c_str(), b) || a <= b) return "";
    return "v" + std::to_string(a[0]) + "." + std::to_string(a[1]) + "." + std::to_string(a[2]);  // the numbers only: nothing else of the reply is shown
}

std::string ask_release() {
    std::string reply;
    FILE* p = popen("curl -sI -m 10 https://github.com/OpenGamePlus/OpenBF1942-Plus/releases/latest" OBF_QUIET, "r");
    if (!p) return reply;
    char part[512];
    while (std::fgets(part, sizeof part, p)) reply += part;
    pclose(p);
    return reply;
}

}  // namespace obf
