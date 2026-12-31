// The original's player profiles: Settings/Profile.con names the current one, each one a folder under
// Settings/Profiles/ with its options. The menu's Profile/... game calls on them. Spec: docs/formats/profiles.md
#pragma once
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "meme.h"
#include "menu.h"
#include "controls.h"

namespace obf {

struct Profiles {
    std::filesystem::path settings;  // <BF1942_DIR>/Mods/<mod>/Settings
    std::string current;             // folder named by Profile.con, "" without one
    struct Entry {
        std::string folder, player;  // player: its GeneralOptions.con's player name
    };
    KeyMap keys;              // the controls page's, from Load to Save
    int performance = 0;      // the video page's last choice of Options/Video/Performance (0: custom)
    std::vector<Entry> list;  // the folders under Profiles/ but Default, sorted with case ignored

    void load();  // re-reads current and list from settings

    static std::string shown(std::string folder);  // the name the menu shows: '_' as ' '
    // Use (and create) the profile the menu names, with that player name: "" on success, else why not. Writes the
    // profile's GeneralOptions.con and the Settings/*.con files that point at it, each through a temporary file.
    std::string use(const std::string& name, const std::string& player);
    // The options in one of the current profile's files ("" without a listed profile), and setting some of them: their
    // lines (command, value) replaced or added, the others kept. False when not written,
    // so also when the file is there and cannot be read.
    std::string options(const std::string& file) const;
    bool set_file(const std::string& file, const std::function<std::string(const std::string& old)>& change);  // likewise, as a whole
    bool set_options(const std::string& file, const std::vector<std::pair<std::string, std::string>>& values);
    // The same for a file of the Settings folder itself (ServerSettings.con), "" and false likewise; save_setting writes one
    // whole, or into the system's temporary folder where it may not: the file written, empty if neither.
    std::string setting(const std::string& file) const;
    bool set_setting(const std::string& file, const std::vector<std::pair<std::string, std::string>>& values);
    std::filesystem::path save_setting(const std::string& file, const std::string& body) const;
    // Delete a profile folder; refused (false) for Custom, Default, the current one and anything not a folder under
    // Profiles/.
    bool remove(const std::string& folder);
};

// A Profile/... game call of the menu on p: fills Profile/ProfileList (rows "player\tprofile"), Profile/ProfileName,
// Options/General/PlayerName and sets Profile/ShowMainProfile, ShowProfile, ShowProfileError. False for other calls.
bool profile_call(const std::string& call, Profiles& p, const Meme& meme, MenuInput::List& list);

// The skirmish screen's settings: from the current profile's SinglePlayerSettings.con and GeneralOptions.con into the
// menu's variables, and back. map: the level's folder name ("" none saved).
void skirmish_load(const Profiles& p, const Meme& meme, std::string& map);
bool skirmish_save(Profiles& p, const Meme& meme, const std::string& map);

// The options' screens: Options/{Sound,General,Video}/{Load,Save,Default}...Options, Options/Controls/{Load,Save,Default}AllControls, between the current profile's files and the menu's variables, and Options/Video/ChangeVideoPerformance.
// modes: Options/Video/DisplayModeList, its rows ("1920x1080x32") the caller's. False for other calls.
// words: the lexicon, for the keys' names.
bool options_call(const std::string& call, Profiles& p, const Meme& meme, MenuInput::List& modes, const std::map<std::string, std::string>& words = {});
// The controls page waits for a key (Options/Controls/WaitForKey): the one pressed, as KeyMap names it, goes to the box
// clicked; "" empties it.
bool waits_for_key(const Meme& meme);
void take_key(const std::string& key, Profiles& p, const Meme& meme, const std::map<std::string, std::string>& words);
// Which keys clash on the tab shown, for the warning over their boxes; each frame.
void show_conflicts(const Profiles& p, const Meme& meme, const std::map<std::string, std::string>& words);
// What the general and video options say of the game's picture; without a profile, the original's best.
struct Look {
    int width = 0, height = 0;  // the display mode; 0: none given
    bool shadows = true, mirrors = true, lightmaps = true, world_at_spawn = true;
    float view = 1;             // of the level's view distance
    float effects = 1;          // of the particles a second
    float crosshair[3] = {254 / 255.0f, 254 / 255.0f, 0};
    bool map_turns = false;     // the minimap, with the player
    float map_alpha = 1;
};
Look look_of(const Profiles& p);
// The master volume of the current profile, 0 to 1; 0 with the sound off; 1 without a profile
float master_volume(const Profiles& p);
float music_volume(const Profiles& p);  // the music's own times the master one; 0 with the music off
// The file a mod's init.con names for `which` ("game.setMenuMusicFilename"), whatever its case on disk; empty: none
std::filesystem::path music_file(const std::string& dir, const std::string& mod, const std::string& which);
// The Settings folder of a mod's profiles: its own with a Profile.con in it, else bf1942's
// A file named from a folder with / or \ between, whatever its case; empty without one.
std::filesystem::path loose_file(const std::filesystem::path& root, std::string name);
// The INTRO button's movie, from the install: menu.setIntroMoviePath <mod> <file> in the mod's init.con, else Movies/Intro.bik.
std::string intro_movie(const std::string& dir, const std::string& mod);
std::filesystem::path settings_folder(const std::string& dir, const std::string& mod);

}  // namespace obf
