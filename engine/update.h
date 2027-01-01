#pragma once
// Is a newer release out? Asked of GitHub's releases page with the system's curl (Windows 10 and Linux have it): HTTPS
// without a library of our own for it. Nothing about the player is sent; GitHub sees the address, as of any visitor.

#include <string>

namespace obf {

// The release ("v0.6.2") a reply's Location header leads to, when it is newer than `mine`; else, or when either is unreadable, ""
std::string newer_release(const std::string& reply, const std::string& mine);

std::string ask_release();  // that reply, or "" (no curl, no network); waits up to 10 s, so on a thread of its own

}  // namespace obf
