#include "udp.h"

#include <chrono>
#include <ctime>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen_t = int;
using len_t = int;  // Winsock buffer lengths
static int last_error() { return WSAGetLastError(); }
static bool would_block(int e) { return e == WSAEWOULDBLOCK; }
static SOCKET native(uintptr_t s) { return static_cast<SOCKET>(s); }
static void close_socket(uintptr_t s) { closesocket(native(s)); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using len_t = size_t;
static int last_error() { return errno; }
static bool would_block(int e) { return e == EAGAIN || e == EWOULDBLOCK; }
static int native(uintptr_t s) { return static_cast<int>(s); }
static void close_socket(uintptr_t s) { close(native(s)); }
#endif

namespace obf::net {

namespace {

[[noreturn]] void fail(const char* what) {
    int e = last_error();
    throw std::runtime_error(std::string("udp: ") + what + ": " + std::system_category().message(e));
}

void startup() {
#ifdef _WIN32
    // Once per process; cleaned up at exit
    static const struct Wsa {
        Wsa() {
            WSADATA d;
            if (int e = WSAStartup(MAKEWORD(2, 2), &d)) throw std::runtime_error("udp: WSAStartup: " + std::system_category().message(e));
        }
        ~Wsa() { WSACleanup(); }
    } wsa;
#endif
}

sockaddr_in to_sockaddr(const Address& a) {
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(a.ip);
    sa.sin_port = htons(a.port);
    return sa;
}

Address from_sockaddr(const sockaddr_in& sa) { return {ntohl(sa.sin_addr.s_addr), ntohs(sa.sin_port)}; }

// Decimal digits only, at most `max`; false on anything else
bool number(const std::string& s, uint32_t max, uint32_t& v) {
    if (s.empty() || s.size() > 5) return false;
    v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<uint32_t>(c - '0');
    }
    return v <= max;
}

}  // namespace

Address Address::parse(const std::string& s) {
    Address a;
    size_t colon = s.find(':');
    std::string host = s.substr(0, colon);
    uint32_t v = 0;
    if (colon != std::string::npos) {
        if (!number(s.substr(colon + 1), 65535, v)) throw std::runtime_error("udp: bad port in address: " + s);
        a.port = static_cast<uint16_t>(v);
    }
    size_t start = 0;
    for (int i = 0; i < 4; ++i) {
        size_t dot = host.find('.', start);
        if ((i < 3) != (dot != std::string::npos) || !number(host.substr(start, dot - start), 255, v))
            throw std::runtime_error("udp: bad address: " + s);
        a.ip = a.ip << 8 | v;
        start = dot + 1;
    }
    return a;
}

Address Address::resolve(const std::string& host, uint16_t port) {
    startup();
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) throw std::runtime_error("udp: cannot resolve " + host);
    Address a = from_sockaddr(*reinterpret_cast<const sockaddr_in*>(res->ai_addr));
    freeaddrinfo(res);
    a.port = port;
    return a;
}

std::string Address::str() const {
    return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 8 & 255) + "." + std::to_string(ip & 255) + ":" +
           std::to_string(port);
}

Socket::Socket(const Address& bind) {
    startup();
    auto s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
    if (s == INVALID_SOCKET) fail("socket");
    s_ = static_cast<uintptr_t>(s);
    u_long on = 1;
    bool ok = ioctlsocket(s, FIONBIO, &on) == 0;
#else
    if (s < 0) fail("socket");
    s_ = static_cast<uintptr_t>(s);
    bool ok = fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK) == 0;
#endif
    const int broadcast = 1;  // may ask the whole local network (query.h)
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&broadcast), static_cast<socklen_t>(sizeof broadcast));
    sockaddr_in sa = to_sockaddr(bind);
    if (!ok || ::bind(s, reinterpret_cast<const sockaddr*>(&sa), static_cast<socklen_t>(sizeof sa)) != 0) {
        int e = last_error();
        close_socket(s_);
        throw std::runtime_error("udp: bind " + bind.str() + ": " + std::system_category().message(e));
    }
}

Socket::~Socket() { close_socket(s_); }

Address Socket::local() const {
    sockaddr_in sa{};
    socklen_t n = static_cast<socklen_t>(sizeof sa);
    if (getsockname(native(s_), reinterpret_cast<sockaddr*>(&sa), &n) != 0) fail("getsockname");
    return from_sockaddr(sa);
}

void Socket::send(const Address& to, const std::vector<uint8_t>& d) {
    if (d.size() > 65507) throw std::runtime_error("udp: datagram too large");  // the IPv4 UDP payload limit
    sockaddr_in sa = to_sockaddr(to);
    // shortcut: whatever the system answers (a full buffer, no route, port 0) the datagram is lost, as the network loses
    // them: callers resend or time out, and one bad address cannot stop a server. Report it when someone needs the reason.
    (void)sendto(native(s_), reinterpret_cast<const char*>(d.data()), static_cast<len_t>(d.size()), 0,
                 reinterpret_cast<const sockaddr*>(&sa), static_cast<socklen_t>(sizeof sa));
}

bool Socket::receive(std::vector<uint8_t>& d, Address& from) {
    d.resize(65536);  // any IPv4 datagram fits
    for (;;) {
        sockaddr_in sa{};
        socklen_t n = static_cast<socklen_t>(sizeof sa);
        auto got = recvfrom(native(s_), reinterpret_cast<char*>(d.data()), static_cast<len_t>(d.size()), 0,
                            reinterpret_cast<sockaddr*>(&sa), &n);
        if (got >= 0) {
            d.resize(static_cast<size_t>(got));
            from = from_sockaddr(sa);
            return true;
        }
        int e = last_error();
        d.clear();
        if (would_block(e)) return false;
#ifdef _WIN32
        if (e == WSAECONNRESET) continue;  // an ICMP "port unreachable" for an earlier send, not a datagram: skip it
#endif
        fail("recvfrom");
    }
}

uint32_t clock_ms() {
#ifdef CLOCK_MONOTONIC_RAW
    timespec t;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &t) == 0) return static_cast<uint32_t>(static_cast<uint64_t>(t.tv_sec) * 1000 + static_cast<uint64_t>(t.tv_nsec) / 1000000);
#endif
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

}  // namespace obf::net
