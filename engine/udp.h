// Non-blocking IPv4 UDP sockets over the OS (POSIX / Winsock): the only module that touches sockets (ADR 0007).
// Datagrams go out and come in as bytes; net.h gives them meaning.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace obf::net {

struct Address {
    uint32_t ip = 0;    // host byte order: 127.0.0.1 is 0x7f000001; 0 is any interface
    uint16_t port = 0;  // 0: any port (bind)
    // "a.b.c.d" or "a.b.c.d:port"; throws std::runtime_error on anything else
    static Address parse(const std::string& s);
    // A host name or dotted address through the OS resolver (first IPv4 result); throws when none
    static Address resolve(const std::string& host, uint16_t port);
    std::string str() const;  // "a.b.c.d:port"
    bool operator==(const Address& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Address& o) const { return !(*this == o); }
};

class Socket {
public:
    explicit Socket(const Address& bind = {});  // opens, makes non-blocking and binds; throws with the OS error text
    ~Socket();
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Address local() const;  // the bound address (the port the OS chose for port 0)
    void send(const Address& to, const std::vector<uint8_t>& d);  // one the system refuses is lost, silently
    // One waiting datagram into `d` and its sender into `from`; false when none is waiting (never blocks)
    bool receive(std::vector<uint8_t>& d, Address& from);

private:
    uintptr_t s_;  // SOCKET on Windows, int elsewhere
};

// One exchange over TCP with a server that speaks first: its greeting, our question, and its answer up to where it hangs up.
// Waits up to `ms` in all; throws when it cannot be reached or takes longer, and for an answer over 1 MiB
std::string tcp_ask(const Address& to, const std::string& question, uint32_t ms);

// Milliseconds at the hardware's pace, from any start. The two ends of a connection count time apart, and Linux's steady
// clock can be sped up: WSL ran it 10 % fast to catch up with Windows (2026-12-26), and the server with it.
uint32_t clock_ms();

}  // namespace obf::net
