// The menu's CREATE GAME screen: its lists, the server's settings (Settings/ServerSettings.con, maplist.con) and what
// obf_server is to be started with. Spec: docs/formats/profiles.md (Server settings)
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "menu.h"
#include "profile.h"
#include "vfs.h"

namespace obf {

struct HostGame {
    struct Entry {
        std::string folder, name, icon, picture;
        std::set<std::string> modes;  // conquest, coop, ctf, objectivemode, tdm: the scripts it has
    };
    std::string mod;
    std::vector<Entry> levels;           // by name
    std::vector<std::string> modes;      // the game type list's rows
    std::vector<size_t> open, chosen;    // the rows of the two level lists, as indices into levels
    bool loaded = false;                 // the settings, at the screen's first showing
    // A game was asked for: the server's arguments after <BF1942_DIR> <mod>. error: why not, a word of the lexicon.
    std::vector<std::string> args;
    std::string error, password;
    bool dedicated = false;

    void find(const Vfs& vfs, const std::map<std::string, std::string>& words, const std::string& mod);
};

// A Host/... game call; false for the others. The question whether to leave a running game first is the caller's.
bool host_call(const std::string& call, HostGame& h, Profiles& p, const Meme& meme, std::map<std::string, MenuInput::List>& lists, const std::map<std::string, std::string>& words);

// The name of a level or game mode in the lexicon, whatever its case; without one the folder's, '_' as ' '
std::string level_name(const std::map<std::string, std::string>& words, std::string folder);

}  // namespace obf
