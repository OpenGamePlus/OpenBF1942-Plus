# 0007 — Network transport: our own thin UDP socket layer

- Status: Accepted
- Date: 2026-12-20

## Context

[ADR 0005](0005-network-compatibility.md) makes playing with original clients and servers a goal. The original's UDP datagram format (connection request, header with 6-bit sequences and an acknowledgement mask, ping / pong, data) is already decoded and implemented as a pure codec in `engine/net.*` ([network.md](../../formats/network.md)). What is missing is the code that sends and receives datagrams. Networking libraries such as ENet, SDL_net's reliable layers or yojimbo put their own framing, handshakes and reliability on the wire, which an original program cannot read. The parts that remain useful from them (open a socket, send, receive) are a few OS calls.

## Decision

- `engine/udp.*` wraps the OS sockets directly: BSD sockets on Linux and Android, Winsock 2 on Windows. Non-blocking IPv4 UDP only: `Address` (parse, print, resolve) and `Socket` (bind, send, receive one datagram or none, close on destruction).
- No networking library. Reliability, ordering and connection state follow the original's rules in our own code on top of `net.*`.
- `udp.*` is the only module that touches sockets; it includes std and OS headers only, not SDL or GL.

## Consequences

- No new dependency; the bytes on the wire are exactly what `net::encode` writes.
- Windows needs `ws2_32` and per-platform code (`SOCKET`, `closesocket`, `ioctlsocket`, `WSAGetLastError`); that branch is built only by the Windows release job.
- No IPv6: the original game is IPv4 only. If our own engine-to-engine play later needs it, `Address` grows a family.

## Amendment, 2026-12-31

The internet server list comes over TCP. `udp.*` also has `tcp_ask`: connect, read a greeting, send one question, read until the other side hangs up, all within a time limit. It waits, so callers run it on a thread of its own. Still no networking library, and no other use of TCP.

## Amendment, 2027-01-01

The news of a release needs HTTPS, which GitHub alone offers. `update.*` runs the system's `curl` (Windows 10 from 2018 and nearly every Linux have it) with a fixed command and reads three numbers from the answer. No TLS library for one question; without `curl` there is no news and no error. Android has none.
