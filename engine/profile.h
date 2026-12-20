// The original's player profiles: Settings/Profile.con names the current one, each one a folder under
// Settings/Profiles/ with its options. The menu's Profile/... game calls on them. Spec: docs/formats/profiles.md
#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "meme.h"
#include "menu.h"

namespace obf {

struct Profiles {
    std::filesystem::path settings;  // <BF1942_DIR>/Mods/<mod>/Settings
    std::string current;             // folder named by Profile.con, "" without one
    struct Entry {
        std::string folder, player;  // player: its GeneralOptions.con's player name
    };
    std::vector<Entry> list;  // the folders under Profiles/ but Default, sorted with case ignored

    void load();  // re-reads current and list from settings

    static std::string shown(std::string folder);  // the name the menu shows: '_' as ' '
    // Use (and create) the profile the menu names, with that player name: "" on success, else why not. Writes the
    // profile's GeneralOptions.con and the Settings/*.con files that point at it, each through a temporary file.
    std::string use(const std::string& name, const std::string& player);
    // Delete a profile folder; refused (false) for Custom, Default, the current one and anything not a folder under
    // Profiles/.
    bool remove(const std::string& folder);
};

// A Profile/... game call of the menu on p: fills Profile/ProfileList (rows "player\tprofile"), Profile/ProfileName,
// Options/General/PlayerName and sets Profile/ShowMainProfile, ShowProfile, ShowProfileError. False for other calls.
bool profile_call(const std::string& call, Profiles& p, const Meme& meme, MenuInput::List& list);

}  // namespace obf
