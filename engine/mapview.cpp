// Map viewer and game window: arguments, window, input; the game is engine/game.*, drawing engine/render.*.
// Usage in docs/ai/SYSTEM_SUMMARY.md.
#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#undef near  // macros of old, names of ours
#undef far
#else
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#endif
#define SDL_MAIN_HANDLED  // plain main() on Windows too; no SDL2main to link
#include <SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "conscript.h"
#include "bink.h"
#include "playerinput.h"
#include "game.h"
#include "hostgame.h"
#include "mat.h"
#include "menu.h"
#include "netconn.h"
#include "netgame.h"
#include "profile.h"
#include "query.h"
#include "render.h"
#include "scene.h"
#include "sound.h"
#include "spawnscreen.h"
#include "terrain.h"
#include "touch.h"
#include "update.h"
#include "vfs.h"

using namespace obf;

namespace {

std::string text(const Vfs& vfs, const std::string& path) {
    auto b = vfs.read(path);
    return std::string(b.begin(), b.end());
}

// A ControlMap key name (DirectInput's, without IDKey_) as an SDL scancode; letters, digits, F keys and most others
// share SDL's names.
SDL_Scancode scancode(const std::string& name) {
    static std::map<std::string, SDL_Scancode> cache;
    if (auto it = cache.find(name); it != cache.end()) return it->second;
    static const std::map<std::string, const char*> rename = {
        {"enter", "Return"}, {"arrowup", "Up"}, {"arrowdown", "Down"}, {"arrowleft", "Left"}, {"arrowright", "Right"},
        {"leftshift", "Left Shift"}, {"rightshift", "Right Shift"}, {"leftctrl", "Left Ctrl"}, {"rightctrl", "Right Ctrl"},
        {"leftalt", "Left Alt"}, {"rightalt", "Right Alt"}, {"grave", "`"}, {"capital", "CapsLock"}, {"numpadenter", "Keypad Enter"},
        {"apostrophe", "'"}, {"backslash", "\\"}, {"comma", ","}, {"period", "."}, {"slash", "/"}, {"semicolon", ";"}, {"equals", "="}, {"minus", "-"},
        {"leftbracket", "["}, {"rightbracket", "]"}, {"decimal", "Keypad ."}, {"divide", "Keypad /"}, {"multiply", "Keypad *"}, {"add", "Keypad +"},
        {"subtract", "Keypad -"}, {"numpadcomma", "Keypad ,"}};
    if (name == "oem_102") return SDL_SCANCODE_NONUSBACKSLASH;
    std::string sdl = name;
    if (auto r = rename.find(name); r != rename.end()) sdl = r->second;
    else if (name.rfind("numpad", 0) == 0) sdl = "Keypad " + name.substr(6);
    return cache[name] = SDL_GetScancodeFromName(sdl.c_str());
}

void show_error(const Meme& meme, const std::map<std::string, std::string>& words, const std::string& what) {  // BfMenu::showErrorDialog
    const auto w = words.find(what);
    if (MemeObject* v = meme.named("InfoErrorMessage/ErrorText")) v->fields["value"].str = w == words.end() ? what : w->second;
    if (MemeObject* v = meme.named("InfoErrorMessage/ShowErrorText")) v->fields["value"].num = 1;
}

// The other way, for the keys the original's controls page takes (Mac client Controls::handleControlsInput); "" for others
std::string key_token(SDL_Scancode code) {
    static const char* const names[] = {
        "Apostrophe", "ArrowDown", "ArrowLeft", "ArrowRight", "ArrowUp", "Add", "Backslash", "Backspace", "Capital", "Comma", "Decimal", "Delete", "Divide", "End", "Enter", "Equals",
        "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "Home", "Insert", "LeftAlt", "LeftBracket", "LeftCtrl", "LeftShift", "Minus", "Multiply", "Numlock",
        "Numpad0", "Numpad1", "Numpad2", "Numpad3", "Numpad4", "Numpad5", "Numpad6", "Numpad7", "Numpad8", "Numpad9", "NumpadComma", "NumpadEnter", "OEM_102", "PageDown", "PageUp",
        "Pause", "Period", "PrintScreen", "RightAlt", "RightBracket", "RightCtrl", "RightShift", "ScrollLock", "Semicolon", "Slash", "Space", "Subtract", "Tab"};
    for (const char* n : names)
        if (scancode(lower(n)) == code) return std::string("IDKey_") + n;
    for (char c : std::string("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"))
        if (scancode(lower(std::string(1, c))) == code) return std::string("IDKey_") + c;
    return "";
}

// The mod's lexicon, then bf1942's for the keys it lacks (xpack2's has few); loose files of the mod folders.
std::map<std::string, std::string> all_words(const char* dir, const char* mod) {
    std::map<std::string, std::string> words;
    for (const char* m : {mod, "bf1942"}) {
        std::ifstream lex(folder_in(dir, std::string("Mods/") + m) / "lexiconAll.dat", std::ios::binary);
        words.merge(lexicon_parse(std::vector<uint8_t>((std::istreambuf_iterator<char>(lex)), std::istreambuf_iterator<char>())));
    }
    return words;
}

// The menus' .dif fonts (the English ones, at the top)
std::map<std::string, DifFont> menu_fonts(const Vfs& vfs) {
    std::map<std::string, DifFont> fonts;
    for (const std::string& p : vfs.paths("font/"))
        if (p.size() > 4 && p.compare(p.size() - 4, 4, ".dif") == 0 && p.find('/', 5) == std::string::npos)
            if (std::string tga = p.substr(0, p.size() - 4); vfs.has(tga + ".tga")) {
                DifFont& f = fonts[p.substr(5)] = dif_parse(text(vfs, p), tga);
                auto t = vfs.read(tga + ".tga");  // the header's texture height is not always the image's (standard6)
                if (t.size() >= 18) f.tex_w = t[12] | t[13] << 8, f.tex_h = t[14] | t[15] << 8;
            }
    return fonts;
}

// A phone's screen takes the newest whole picture whatever the swap interval, so nothing tears; and waiting for its
// refresh makes a frame that just misses one wait out the next (Berlin on a Mali-G72: 22 ms became 28). There the
// frames keep the screen's pace themselves: shown at once, and no sooner than a refresh after the last.
#ifdef __ANDROID__
constexpr bool kOwnPace = true;
#else
constexpr bool kOwnPace = false;
#endif
void present(SDL_Window* win) {
    if (kOwnPace) SDL_GL_SetSwapInterval(0);  // every time: it belongs to the surface, and Android makes a new one when the app comes back
    SDL_GL_SwapWindow(win);
    if (!kOwnPace) return;
    static Uint64 next = 0;
    SDL_DisplayMode mode;
    const Uint64 second = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    if (now < next) SDL_Delay(static_cast<Uint32>((next - now) * 1000 / second));
    next = SDL_GetPerformanceCounter() + second / static_cast<Uint64>(SDL_GetCurrentDisplayMode(0, &mode) == 0 && mode.refresh_rate > 0 ? mode.refresh_rate : 60);
}

// The one window of the program, for the menus and every level: made at the first call, closed when the program ends.
// `fresh` (--shot): a new one of w x h. Its context is --gles an OpenGL ES 3.0 one (the API phones have), else desktop
// GL 3.3 core, new each time: the renderer leaves its textures and meshes to it.
struct Window {
    SDL_Window* win;
    SDL_GLContext ctx;

    Window(bool gles, int w, int h, bool fresh) {
#ifdef __ANDROID__
        gles = true;  // there is nothing else
#endif
        static SDL_Window* shared = nullptr;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, gles ? 0 : 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, gles ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        if (shared && fresh) SDL_DestroyWindow(shared), shared = nullptr;
        if (!shared) shared = SDL_CreateWindow("OpenBF1942-Plus", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
        win = shared;
        if (!win) throw std::runtime_error(SDL_GetError());
#ifndef _WIN32  // there: the program's own icon
        static const unsigned char picture[] = {
#include "icon.inc"
        };
        if (SDL_Surface* icon = SDL_LoadBMP_RW(SDL_RWFromConstMem(picture, sizeof picture), 1)) SDL_SetWindowIcon(win, icon), SDL_FreeSurface(icon);
#endif
        ctx = SDL_GL_CreateContext(win);
        if (!ctx) throw std::runtime_error(SDL_GetError());
        SDL_GL_SetSwapInterval(1);
        take();
    }
    // Draws here from now on: at the start, and in a game when the menu over it has gone.
    void take() {
        SDL_GL_MakeCurrent(win, ctx);
        SDL_SetRelativeMouseMode(SDL_FALSE);  // a menu over a game needs its pointer; the game takes the mouse each frame
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_KEYDOWN, SDL_MOUSEWHEEL);  // keys and clicks meant for the screen before; closing the window stays
    }
    ~Window() {
        SDL_SetRelativeMouseMode(SDL_FALSE);
        SDL_StopTextInput();
        SDL_GL_DeleteContext(ctx);
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
};

// The profile's display mode, once at the start and when it changes: a window of that size, or the whole screen without
// borders for one as large as the desktop. shortcut: the screen's own mode is never changed.
void show_mode(SDL_Window* win, const Look& look) {
#ifdef __ANDROID__  // the profile's size is a desktop's
    (void)look;
    SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    return;
#endif
    static std::pair<int, int> last;
    const std::pair<int, int> mode{look.width, look.height};
    if (!mode.first || mode == last) return;
    last = mode;
    SDL_DisplayMode desk;
    const int screen = std::max(SDL_GetWindowDisplayIndex(win), 0);
    const bool whole = SDL_GetDesktopDisplayMode(screen, &desk) == 0 && mode.first >= desk.w && mode.second >= desk.h;
    SDL_SetWindowFullscreen(win, whole ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (whole) return;
    SDL_SetWindowSize(win, mode.first, mode.second);
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED_DISPLAY(screen), SDL_WINDOWPOS_CENTERED_DISPLAY(screen));
}

// The rows of the video options' mode list: this screen's modes from 640 x 480 (Mac client VideoOptions), smallest first
std::vector<std::string> display_modes(SDL_Window* win) {
    std::set<std::pair<int, int>> sizes;
    const int screen = std::max(SDL_GetWindowDisplayIndex(win), 0);
    SDL_DisplayMode m;
    for (int i = 0; i < SDL_GetNumDisplayModes(screen); ++i)
        if (SDL_GetDisplayMode(screen, i, &m) == 0 && m.w >= 640 && m.h >= 480) sizes.insert({m.w, m.h});
    std::vector<std::string> rows;
    for (const auto& [w, h] : sizes) rows.push_back(std::to_string(w) + "x" + std::to_string(h) + "x32");
    return rows;
}

std::vector<uint8_t> whole_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// The menu's or the loading screen's music, over and over, or a movie's sound, once, on a device of its own: SDL's audio
// thread decodes it as it goes (about 1 ms a picture's worth). Silent without the file or a device.
class Music {
public:
    Music(const char* dir, const std::string& mod, const char* which)
        : Music([&] {
              const std::filesystem::path own = music_file(dir, mod, which);
              return own.empty() ? music_file(dir, "bf1942", which) : own;
          }(), true) {}
    Music(const std::filesystem::path& file, bool again) : again_(again) {
        try {
            if (file.empty()) return;
            song_ = std::make_unique<BinkAudio>(whole_file(file));
        } catch (const std::exception& e) {
            if (again) std::printf("music: %s\n", e.what());  // a movie may have no sound
            song_.reset();
            return;
        }
        SDL_AudioSpec want{}, have{};
        want.freq = song_->rate, want.format = AUDIO_F32SYS, want.channels = static_cast<Uint8>(song_->channels), want.samples = 2048, want.userdata = this;
        want.callback = [](void* u, Uint8* buf, int len) { static_cast<Music*>(u)->play(reinterpret_cast<float*>(buf), static_cast<size_t>(len) / sizeof(float)); };
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (device_) SDL_PauseAudioDevice(device_, 0);
    }
    ~Music() {
        if (device_) SDL_CloseAudioDevice(device_);
    }
    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;
    std::atomic<float> volume{0};

private:
    void play(float* out, size_t n) {
        const float v = volume;
        if (v <= 0) return std::fill(out, out + n, 0.0f);  // off: it stands still
        for (int ends = 0; ready_.size() < n && ends < 2;)
            if (!song_->next(ready_)) {
                if (!again_) break;
                song_->rewind(), ++ends;
            }
        const size_t have = std::min(n, ready_.size());
        for (size_t i = 0; i < have; ++i) out[i] = std::clamp(ready_[i] * v, -1.0f, 1.0f);
        std::fill(out + have, out + n, 0.0f);
        ready_.erase(ready_.begin(), ready_.begin() + static_cast<std::ptrdiff_t>(have));
    }
    std::unique_ptr<BinkAudio> song_;
    const bool again_;
    std::vector<float> ready_;
    SDL_AudioDeviceID device_ = 0;
};

// A movie's pictures by the clock, into the renderer's "@movie" texture.
class Movie {
public:
    explicit Movie(const std::filesystem::path& file) : video_(whole_file(file)) {}
    // The picture for `seconds` after its start; again: over and over. False once it is over.
    bool show(Renderer& to, float seconds, bool again) {
        const size_t n = video_.pictures(), due = static_cast<size_t>(std::max(seconds, 0.0f) * video_.fps);
        if (due >= n && !again) return false;
        bool fresh = false;
        for (; done_ <= due; ++done_, fresh = true)
            if (!video_.next()) video_.rewind(), video_.next();
        if (fresh) to.movie(video_.width, video_.height, video_.rgba());
        return true;
    }

private:
    BinkVideo video_;
    size_t done_ = 0;
};

enum class Watched { Over, Enough, Closed };  // the end or a key; Escape: none of the others either; the window was closed

// A movie over the whole window with its sound; a key or button ends it once it has run `skip` seconds (the Mac client's
// RenderSetup::renderBink). Escape ends it at once, and those after it: ours.
Watched watch(const std::filesystem::path& file, float skip, float volume, Window& window, Renderer& renderer) try {
    Movie movie(file);
    Music sound(file, false);
    sound.volume = volume;
    SDL_ShowCursor(SDL_DISABLE);
    struct Cursor { ~Cursor() { SDL_ShowCursor(SDL_ENABLE); } } back;
    for (const Uint32 start = SDL_GetTicks();;) {
        const float t = static_cast<float>(SDL_GetTicks() - start) / 1000.0f;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) return Watched::Closed;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE && !ev.key.repeat) return Watched::Enough;
            if (((ev.type == SDL_KEYDOWN && !ev.key.repeat) || ev.type == SDL_MOUSEBUTTONDOWN) && t >= skip) return Watched::Over;
        }
        if (!movie.show(renderer, t, false)) return Watched::Over;
        int w = 1, h = 1;
        SDL_GL_GetDrawableSize(window.win, &w, &h);
        renderer.clear(w, h);
        renderer.hud({{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 0, 1, 1, {1, 1, 1, 1}, "@movie"}}, w, h, "");
        present(window.win);
    }
} catch (const std::exception& e) {  // a movie that cannot be read is left out
    std::printf("movie: %s: %s\n", file.filename().string().c_str(), e.what());
    return Watched::Over;
}

// The buttons of a touch screen by control map (empty: dead), named as the inputs they stand for; "next weapon", "crouch" (stays)
// and "next seat" act once a touch.
// EDIT moves them (touch.h). shortcut: their sizes are ours; change them there too when people ask.
std::vector<touch::Button> touch_buttons(const std::string& map, bool editing) {
    std::vector<touch::Button> b = {{"c_giingamemenu", "SPAWN", 0.75f, 0.13f, 0.05f}, {"c_gishowscoreboard", "SCORES", 0.88f, 0.13f, 0.05f}};
    if (map.empty()) return b;
    const bool foot = map == "defaultplayerinputcontrolmap";
    b.insert(b.end(), {{"c_pifire", "FIRE", -0.34f, -0.40f, 0.11f}, {"c_pialtfire", foot ? "AIM" : "ALT", -0.58f, -0.33f, 0.075f}, {"c_piuse", foot ? "ENTER" : "EXIT", -0.12f, -0.56f, 0.065f},
                       {"c_pitogglecameramode", "VIEW", 1.01f, 0.13f, 0.05f}, {"c_pimap", "MAP", 1.14f, 0.13f, 0.05f}, {"edit buttons", editing ? "DONE" : "EDIT", 0.62f, 0.13f, 0.05f, true}});
    if (editing) b.push_back({"reset buttons", "RESET", 0.49f, 0.13f, 0.05f, true});
    if (foot) b.insert(b.end(), {{"c_piaction", "JUMP", -0.12f, -0.38f, 0.07f}, {"crouch", "CROUCH", -0.36f, -0.17f, 0.065f}, {"c_pilie", "PRONE", -0.52f, -0.15f, 0.06f},
                                 {"c_pireload", "RELOAD", -0.50f, -0.53f, 0.065f}, {"next weapon", "WEAPON", -0.285f, -0.57f, 0.065f}});
    else b.push_back({"next seat", "SEAT", -0.285f, -0.57f, 0.065f});
    return b;
}

constexpr int kWindowW = 1280, kWindowH = 720;
constexpr int kNext = 3, kClosed = 4;  // run(): the round is over (--maplist, --rounds), the window was closed; Esc is 0
constexpr int kWantsPassword = -1;  // JoinFailed::why
constexpr int kResume = 5, kLeave = 6;  // run_menu() over a game: back to it, or it was given up; 0 quits
enum class MenuAt { Start, Back, Paused };  // the program's start, after a game, over a paused game

// The level list of the skirmish screen: the levels of the mod stack with single player scripts, which a skirmish
// loads, with the game calls behind that screen. shortcut: the original's own filter (flags of its level list) is unread.
struct Skirmish {
    std::vector<std::string> levels;  // folder names, the list's rows in order
    std::string start;                // the level StartSkirmish chose
    std::string team = "1";           // Campaign/Team when it was chosen (1 axis, 2 allies, as the menu's team list)
    std::array<std::string, 5> settings;  // the sliders then: AI skill, bot ratio, lives (1-4), percentages of bots and CPU
    std::string profile;              // whose settings the screen shows
    bool loaded = false;
    std::string join, join_mod, password;  // or the server to join, its mod (empty: the menu's) and the password typed
    std::string wants, wants_mod;     // the server that asked for a password
    std::vector<std::string> host;    // the server to start first, which join is: obf_server's arguments after <dir> <mod>
    bool dedicated = false;           // it alone: this program ends
    std::string mod;                  // or the mod to go on with (CUSTOM GAME)
    int failed = 0;                   // why the last one could not be joined: JoinFailed::why
};

void skirmish_levels(const Vfs& vfs, const std::map<std::string, std::string>& words, Skirmish& sk, MenuInput::List& list) {
    const std::string tail = "/singleplayeraxis.con";
    for (const std::string& p : vfs.paths("bf1942/levels/"))
        if (p.size() > tail.size() && p.compare(p.size() - tail.size(), tail.size(), tail) == 0 && p.find('/', 14) == p.size() - tail.size())
            sk.levels.push_back(p.substr(14, p.size() - tail.size() - 14));
    std::sort(sk.levels.begin(), sk.levels.end(), [&](const auto& a, const auto& b) { return level_name(words, a) < level_name(words, b); });
    list.columns = {8, 200};  // SkirmishMenu::registerMenuData, initSkirmish: the mod's mark, the name
    for (const std::string& n : sk.levels) {
        list.rows.push_back("\t" + level_name(words, n));
        list.looks.emplace_back(), list.looks.back().icon_x = -5, list.looks.back().icon_y = 14;
        const std::string con = "bf1942/levels/" + n + "/menu/init.con";
        if (vfs.has(con)) list.looks.back().icon = con_arg(text(vfs, con), "game.setServerInfoIcon");
    }
    list.selected = sk.levels.empty() ? -1 : 0;  // a level is always chosen (ours; the original's start row unread)
}

// A game call of the skirmish screen; false for the others.
bool skirmish_call(const std::string& call, Skirmish& sk, MenuInput::List& list, const Meme& meme, Profiles& profiles) {
    if (call == "Skirmish/ScrollUpSkirmishLevelsList") --list.first;  // menu_layout clamps it
    else if (call == "Skirmish/ScrollDownSkirmishLevelsList") ++list.first;
    else if (call == "Skirmish/StartSkirmish") {
        if (list.selected < 0 || list.selected >= static_cast<int>(sk.levels.size())) return true;
        MemeObject* game = meme.named("Join/Disconnect/ShowDisconnect");
        MemeObject* sure = meme.named("Skirmish/ShowSkirmishDisconnectConfirm");
        if (game && sure && game->num("value") != 0 && sure->num("value") != 2) {  // over a game: ask; yes sets 2 and calls again
            sure->fields["value"].num = 1;
            return true;
        }
        sk.start = sk.levels[static_cast<size_t>(list.selected)];
        if (const MemeObject* t = meme.named("Campaign/Team")) sk.team = t->num("value") == 2 ? "2" : "1";
        const char* from[] = {"Skirmish/SkirmishAiSkill", "Skirmish/SkirmishBotRatio", "Skirmish/SkirmishNrOfLives", "Options/General/SkirmishPercentageOfBots", "Options/General/SkirmishPercentageOfCpu"};
        for (size_t i = 0; i < 5; ++i)
            if (const MemeObject* v = meme.named(from[i])) sk.settings[i] = std::to_string(static_cast<int>(v->num("value")));
        if (!skirmish_save(profiles, meme, sk.start)) std::printf("menu: the skirmish settings were not saved (no current profile, or not writable)\n");
    } else if (call == "Skirmish/InitSkirmish") {  // the profile's settings, once a profile: the screen keeps later changes
        if (sk.loaded && sk.profile == profiles.current) return true;
        sk.loaded = true, sk.profile = profiles.current;
        std::string map;
        skirmish_load(profiles, meme, map);
        for (size_t i = 0; i < sk.levels.size(); ++i)
            if (sk.levels[i] == lower(map)) list.first = list.selected = static_cast<int>(i);  // menu_layout clamps first
    } else return call == "Skirmish/SelectSkirmishLevel";  // the list keeps the choice
    return true;
}

// The CUSTOM GAME screen: the mods (folders of Mods/ with an init.con). Mac client CustomGameMenu
struct Mods {
    struct Entry { std::string folder, name, version, url, info; };
    std::vector<Entry> list;
};

void show_mod(const Mods& mods, const MenuInput::List& list, const Meme& meme, const std::map<std::string, std::string>& words) {
    if (list.selected < 0 || list.selected >= static_cast<int>(mods.list.size())) return;
    const Mods::Entry& e = mods.list[static_cast<size_t>(list.selected)];
    const auto w = words.find(e.info);
    if (MemeObject* v = meme.named("CustomGame/CustomGameInfo")) v->fields["value"].str = w != words.end() ? w->second : level_name({}, e.info);
    if (MemeObject* v = meme.named("CustomGame/CustomGameUrl")) v->fields["value"].str = e.url;
}

void find_mods(const std::filesystem::path& dir, const std::string& current, Mods& mods, MenuInput::List& list, const std::map<std::string, std::string>& words) {
    std::error_code ec;
    mods.list.clear(), list.rows.clear(), list.looks.clear(), list.selected = -1;
    list.columns = {8, 170, 210};  // CustomGameMenu::registerMenuData: the mod's mark, name, version
    for (const auto& d : std::filesystem::directory_iterator(dir / "Mods", ec)) {
        const std::vector<uint8_t> bytes = whole_file(loose_file(d.path(), "init.con"));
        const std::string con(bytes.begin(), bytes.end());
        const auto of = [&](const char* what) {  // both forms are in the retail files
            const std::string v = con_arg(con, std::string("game.setCustomGame") + what);
            return v.empty() ? con_arg(con, std::string("game.customGame") + what) : v;
        };
        if (std::string name = of("Name"); !name.empty()) mods.list.push_back({d.path().filename().string(), name, of("Version"), of("Url"), of("Info")});
    }
    std::sort(mods.list.begin(), mods.list.end(), [](const auto& a, const auto& b) { return lower(a.folder) < lower(b.folder); });
    for (const Mods::Entry& e : mods.list) {
        list.rows.push_back("\t" + level_name(words, e.name) + "\t" + e.version);
        list.looks.emplace_back();
        if (lower(e.folder) == lower(current)) list.selected = static_cast<int>(list.rows.size()) - 1;
        else std::fill(std::begin(list.looks.back().text), std::end(list.looks.back().text), 0.8f);
    }
}

// --menu: the original front end from menu/Battlefield (C4: drawn, buttons switch screens; the skirmish screen's
// calls are run, the other game calls printed). A started skirmish leaves its level, team and settings in sk.
// behind: a server's game goes on under its menu, run once a frame until false closes the menu.
int run_menu(int argc, char** argv, Skirmish& sk, MenuAt at, const std::function<bool()>& behind = {}) {
    const int failed = sk.failed;
    const bool typed = !sk.password.empty();  // it was not the right one
    const std::string wants = sk.wants, wants_mod = sk.wants_mod;
    sk = {};
    int result = 0;
    std::string shot;
    std::vector<std::array<float, 2>> clicks;  // --click x y, --key button (repeatable): with --shot, clicks there (menu units), or that key (menu.h: keys), at 4 s, 5 s, ...
    std::vector<std::array<std::string, 2>> paths;  // --path layer screen (repeatable): show a screen at the start
    float advance = -1;  // --menu-time s: with --shot, the shot s seconds after the last click, else after 4 s (default: 1 with clicks, else 0)
    std::map<int, std::string> typing;  // --type text: with --shot, typed one frame after the click before it
    Profiles profiles;   // --profiles dir: the Settings folder of the profiles, else the mod's (bf1942's without Profile.con)
    bool gles = false;
    for (int i = 4; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!std::strcmp(argv[i], "--path") && i + 2 < argc) paths.push_back({argv[i + 1], argv[i + 2]}), i += 2;
        else if (!std::strcmp(argv[i], "--click") && i + 2 < argc) clicks.push_back({std::stof(argv[i + 1]), std::stof(argv[i + 2])}), i += 2;
        else if (!std::strcmp(argv[i], "--menu-time") && i + 1 < argc) advance = std::stof(argv[++i]);
        else if (!std::strcmp(argv[i], "--key") && i + 1 < argc) clicks.push_back({-1, std::stof(argv[++i])});
        else if (!std::strcmp(argv[i], "--type") && i + 1 < argc) typing[40 + 10 * (static_cast<int>(clicks.size()) - 1) + 1] = argv[++i];
        else if (!std::strcmp(argv[i], "--profiles") && i + 1 < argc) profiles.settings = argv[++i];
        else if (!std::strcmp(argv[i], "--gles")) {
#ifdef _WIN32
            throw std::runtime_error("--gles is not available on Windows (libepoxy needs ANGLE's libGLESv2.dll there)");
#endif
            gles = true;
        }
    }
    Vfs vfs;
    vfs.mount_mod(argv[1], argv[2]);
    Meme meme([&](const std::string& name) { return vfs.read("menu/" + name); });
    MemeObject* root = meme.file("Battlefield");
    // the game's side: no menu file sets InitEffect to 0, which starts the opening (background, then the menu after
    // 2 s); unverified, read from menu/Background and menu/BattlefieldMenu
    // over a paused game there is no opening, and the menu offers to leave it (2: a single player game, 1: a server's; 0: a skirmish, 2: a server's)
    if (MemeObject* v = meme.named("InitEffect"); v && at != MenuAt::Paused) v->fields["value"].num = 0;
    if (MemeObject* v = meme.named("Profile/ShowMainProfile"); v && at != MenuAt::Start) v->fields["value"].num = 0;  // the profile is chosen already
    if (at == MenuAt::Paused)
        for (auto [name, value] : {std::pair{"Join/Disconnect/ShowDisconnect", behind ? 1 : 2}, {"StartingGame", behind ? 2 : 0}, {"FocusEffect/Init/ShowBackground", 1}, {"FocusEffect/Init/AlphaRight", 1}})
            if (MemeObject* v = meme.named(name)) v->fields["value"].num = value;
    for (auto& [layer, screen] : paths) {  // as a SetPathAction would
        MemeObject *l = meme.named(layer), *d = meme.named(screen);
        if (!l || !d) throw std::runtime_error("--path: no " + (l ? screen : layer));
        l->fields["next_node"].obj = d;
    }
    int records = 0;
    for (auto& [cls, n] : meme.records) records += n;
    std::printf("menu: %d records, %d references to nothing\n", records, meme.unresolved);
    MenuInput in;
    std::map<std::string, std::string> words = all_words(argv[1], argv[2]);
    in.words = &words;
    MenuInput::List& levels = in.lists["Skirmish/SkirmishLevelsList"];
    skirmish_levels(vfs, words, sk, levels);
    // Game::getFullVersion, with the number the game's files give
    if (MemeObject* v = meme.named("Version")) {
        const std::vector<uint8_t> con = whole_file(loose_file(folder_in(argv[1], "Mods/bf1942"), "init.con"));
        v->fields["value"].str = "BF1942 v" + con_arg({con.begin(), con.end()}, "game.setCustomGameVersion");
    }
    // the profiles, read at the start as the original's MenuManager::initProfile does; unverified: which mod's
    // Settings a mod without Profile.con uses (bf1942's here)
    if (profiles.settings.empty()) profiles.settings = settings_folder(argv[1], argv[2]);
    MenuInput::List& profile_list = in.lists["Profile/ProfileList"];
    profile_call("Profile/InitProfile", profiles, meme, profile_list);
    std::printf("menu: %zu profiles in %s, current '%s'\n", profiles.list.size(), profiles.settings.string().c_str(), profiles.current.c_str());
    // The multiplayer screens: the local network's servers, and one given by its address
    struct ServerPage {
        MenuInput::List& list;
        bool filters;
        net::ServerSearch search;
        std::vector<net::FoundServer> shown;  // the list's rows
        int sort = -1;                        // by which heading (kSorts); -1: as they came
        bool down = false;
    };
    ServerPage local{in.lists["Join/Lan/LanServerList"], false, {}, {}}, online{in.lists["Join/Internet/InternetServerList"], true, {}, {}, 1, true};
    local.list.columns = online.list.columns = {69, 223, 283, 323, 419};  // LanMenu::, InternetMenu::registerMenuData
    std::future<std::vector<net::Address>> master;  // the internet's list, on its way
    const auto ask_master = [&] {
        if (master.valid()) return;
        online.search.clear();
        std::packaged_task<std::vector<net::Address>()> task([] { return net::master_list(); });
        master = task.get_future();
        std::thread(std::move(task)).detach();  // leaving the menu does not wait for it
    };
    static const char* const kSorts[] = {"Server", "Players", "Ping", "Game", "Map"};
    static const char* const kKeys[] = {"hostname", "numplayers", "", "gametype", "mapname"};
    const auto show_servers = [&](ServerPage& page) {
        MenuInput::List& list = page.list;
        const auto cell = [](const net::FoundServer& s, int c) { return c == 2 ? std::to_string(s.ping) : s.get(kKeys[c]); };
        const bool picked = list.selected >= 0 && list.selected < static_cast<int>(page.shown.size());
        const std::string chosen = picked ? page.shown[static_cast<size_t>(list.selected)].join.str() : "";
        int players = 0;
        page.shown.clear(), list.rows.clear(), list.looks.clear();
        for (const net::FoundServer& s : page.search.found) {
            players += std::atoi(s.get("numplayers").c_str());
            bool fits = true;
            for (int c = 0; c < 5 && page.filters; ++c)
                if (const MemeObject* v = meme.named(std::string("Filter/") + kSorts[c] + "Filter")) fits = fits && (c == 1 || c == 2 ? net::number_fits(v->str("value"), std::atoi(cell(s, c).c_str())) : lower(cell(s, c)).find(lower(v->str("value"))) != std::string::npos);
            static const struct {  // BfMultiplayerLobby::applyFilter; unverified: which key PURE ONLY asks
                const char *box, *key, *fits, *or_else;
            } kBoxes[] = {{"NonPassword", "password", "0", ""}, {"DedicatedOnly", "dedicated", "1", "2"}, {"PureOnly", "content_check", "1", "2"}, {"PunkbusterOnly", "sv_punkbuster", "1", "1"}};
            const auto ticked = [&](const std::string& box) {
                const MemeObject* v = page.filters ? meme.named("Filter/" + box + "Filter") : nullptr;
                return v && v->num("value") != 0;
            };
            for (const auto& b : kBoxes) fits = fits && (!ticked(b.box) || s.get(b.key) == b.fits || s.get(b.key) == b.or_else);
            if (fits && (!ticked("NonEmptyOnly") || std::atoi(s.get("numplayers").c_str()) > 0)) page.shown.push_back(s);
        }
        if (page.sort >= 0)
            std::stable_sort(page.shown.begin(), page.shown.end(), [&](const net::FoundServer& a, const net::FoundServer& b) {
                const std::string x = lower(cell(page.down ? b : a, page.sort)), y = lower(cell(page.down ? a : b, page.sort));
                return page.sort == 1 || page.sort == 2 ? std::atoi(x.c_str()) < std::atoi(y.c_str()) : x < y;
            });
        for (const auto& [name, n] : {std::pair{"Join/NumServers", static_cast<int>(page.shown.size())}, {"Join/TotServers", static_cast<int>(page.search.found.size())}, {"Join/NumPlayers", players}})
            if (MemeObject* v = meme.named(name)) v->fields["value"].num = n, v->fields["value"].str = std::to_string(n);
        list.selected = page.shown.empty() ? -1 : 0;
        for (const net::FoundServer& s : page.shown) {
            if (s.join.str() == chosen) list.selected = static_cast<int>(list.rows.size());
            list.rows.push_back("\t" + s.get("hostname") + "\t" + s.get("numplayers") + "/" + s.get("maxplayers") + "\t" + std::to_string(s.ping) + "\t" + s.get("gametype") + "\t" + s.get("mapname"));
            list.looks.emplace_back();
            if (s.get("password") == "1") list.looks.back().icon = "Menu/serverinfo/menu_icon_password_16x16.tga";
        }
    };
    const auto clear_filters = [&] {
        for (const char* c : kSorts)
            if (MemeObject* v = meme.named(std::string("Filter/") + c + "Filter")) v->fields["value"].str.clear();
    };
    clear_filters();  // the files hold an example
    HostGame hosting;
    hosting.find(vfs, words, argv[2]);
    Mods mods;
    MenuInput::List& mod_list = in.lists["CustomGame/CustomGameList"];
    // The dialog why a server could not be joined is part of the loading screen
    MemeObject* const main_root = root;
    if (failed) {
        root = meme.file("LoadMenu");
        if (MemeObject* v = meme.named(failed == kWantsPassword ? "Password/ShowPassword" : "Join/ShowFailedToJoin")) v->fields["value"].num = failed != kWantsPassword ? failed : typed ? 1 : 2;
    }
    float post_show = 0;  // BfMenu::postShowEvent: IsMainMenu set when it runs out
    in.fonts = menu_fonts(vfs);
    in.version = std::string("OpenBF1942-Plus ") + (*OBF_VERSION ? OBF_VERSION : "dev") + (*OBF_BUILD ? " (" OBF_BUILD ")" : "");

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(SDL_GetError());
    int W = shot.empty() ? kWindowW : static_cast<int>(kMenuW), H = shot.empty() ? kWindowH : static_cast<int>(kMenuH);
    Window window(gles, W, H, !shot.empty());
    SDL_Window* win = window.win;
    if (shot.empty()) show_mode(win, look_of(profiles));
    if (MemeObject* v = meme.named("Options/Controls/WaitForKey")) v->fields["value"].num = 0;
    float flick_start = 0;
    int flick[2] = {};
    MenuInput::List& modes = in.lists["Options/Video/DisplayModeList"];
    modes.columns = {200}, modes.rows = display_modes(win);
    Renderer renderer(vfs);
    // Menu sounds: the Sound/... game calls play patches of menu/menusound.ssc (no device, or --shot: printed)
    const std::vector<SoundPatch> menu_sounds =
        vfs.has("menu/menusound.ssc") ? ssc_patches("menu/menusound.ssc", [&](const std::string& p) { return vfs.has(p) ? text(vfs, p) : std::string(); })
                                      : std::vector<SoundPatch>{};
    std::map<std::string, std::shared_ptr<const Wav>> menu_wavs;
    Mixer mixer(44100);
    SDL_AudioSpec want{}, have{};
    want.freq = 44100, want.format = AUDIO_F32SYS, want.channels = 2, want.samples = 1024, want.userdata = &mixer;
    want.callback = [](void* u, Uint8* buf, int len) {
        auto* out = reinterpret_cast<float*>(buf);
        int frames = len / static_cast<int>(2 * sizeof(float));
        std::fill(out, out + 2 * frames, 0.0f);
        static_cast<Mixer*>(u)->mix(out, frames);
    };
    SDL_AudioDeviceID audio = 0;
    if (shot.empty() && SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    struct CloseAudio {  // before the mixer goes away
        SDL_AudioDeviceID id;
        ~CloseAudio() {
            if (id) SDL_CloseAudioDevice(id);
        }
    } close_audio{audio};
    // The movies of the start, as the game's script lists them: renderer.playBink <file> <seconds before a key ends it>
    if (at == MenuAt::Start && shot.empty() && !failed && vfs.has("bf1942/game/startup.con")) {
        std::istringstream lines(text(vfs, "bf1942/game/startup.con"));
        for (std::string line; std::getline(lines, line);) {
            std::istringstream words_in(line);
            std::string what, file;
            float skip = 0;
            if (!(words_in >> what >> file >> skip) || lower(what) != "renderer.playbink") continue;
            const std::filesystem::path movie = loose_file(argv[1], file);
            if (movie.empty()) continue;
            const Watched w = watch(movie, skip, master_volume(profiles), window, renderer);
            if (w == Watched::Closed) return 0;
            if (w == Watched::Enough) break;
        }
    }
    std::unique_ptr<Movie> background;
    std::string background_name;
    float background_start = 0;
    std::optional<Music> music;
    if (shot.empty()) music.emplace(argv[1], argv[2], "game.setMenuMusicFilename");
    const auto set_volume = [&] {
        mixer.volume = master_volume(profiles);
        if (music) music->volume = music_volume(profiles);
    };
    set_volume();
    if (audio) SDL_PauseAudioDevice(audio, 0);
    auto play_sound = [&](const std::string& call, int i) {
        if (i >= static_cast<int>(menu_sounds.size())) return;
        std::vector<std::shared_ptr<const Wav>> wavs;
        std::string names;
        for (const SoundLayer& l : menu_sounds[static_cast<size_t>(i)].layers) {
            auto [it, fresh] = menu_wavs.try_emplace(l.wav);
            if (fresh && vfs.has(l.wav)) try {
                    it->second = std::make_shared<const Wav>(wav_parse(vfs.read(l.wav)));
                } catch (const std::exception&) {}  // a bad file: that layer is silent
            wavs.push_back(it->second), names += " " + l.wav;
        }
        const float at[3] = {0, 0, 0};
        if (audio) mixer.play(menu_sounds[static_cast<size_t>(i)], wavs, at);
        else std::printf("menu: %s: patch %d of menu/menusound.ssc,%s\n", call.c_str(), i, names.c_str());
    };
    // --shot: the menu at 10 frames a second, 4 s in (once the opening has run) plus --menu-time
    if (advance < 0) advance = clicks.empty() ? 0.0f : 1.0f;
    // keys of an edit box, as the menus' button indices (menu.h)
    const std::map<SDL_Keycode, int> edit_keys = {{SDLK_ESCAPE, 2}, {SDLK_LEFT, 5}, {SDLK_RIGHT, 7}, {SDLK_HOME, 9}, {SDLK_END, 10},
                                                  {SDLK_DELETE, 14}, {SDLK_BACKSPACE, 15}, {SDLK_RETURN, 18}, {SDLK_KP_ENTER, 18}};
    // and those the screens themselves know (Mac client Ref2System::onPreUpdate, with the retail Controls.con)
    const std::map<SDL_Keycode, int> menu_keys = {{SDLK_BACKSPACE, 3}, {SDLK_LEFT, 5}, {SDLK_UP, 6}, {SDLK_RIGHT, 7}, {SDLK_DOWN, 8}, {SDLK_PAGEUP, 11}, {SDLK_PAGEDOWN, 12},
                                                  {SDLK_DELETE, 14}, {SDLK_TAB, 16}, {SDLK_RETURN, 18}, {SDLK_KP_ENTER, 18}};
    std::optional<std::string> error_heading;  // put aside while the news of a release is shown
    static std::future<std::string> release;  // asked once, when the program starts
    std::string update;                       // the release the player is asked about
    if (at == MenuAt::Start && *OBF_VERSION && !std::getenv("OBF_NO_UPDATE_CHECK")) {
        std::packaged_task<std::string()> task(ask_release);
        release = task.get_future();
        std::thread(std::move(task)).detach();
    }
    const Uint32 start = SDL_GetTicks();
    for (int frame = 0, running = 1; running; ++frame) {
        SDL_Event ev;
        in.click = false, in.wheel = 0, in.typed.clear(), in.keys.clear();
        const float before = in.now;
        in.now = shot.empty() ? static_cast<float>(SDL_GetTicks() - start) / 1000.0f : static_cast<float>(frame) / 10;
        if (post_show > 0) {  // counted down by the frame time from 2 to below 1, then IsMainMenu (Mac client updateMainMenu)
            if (post_show >= 1) post_show -= in.now - before;
            else if (MemeObject* v = meme.named("IsMainMenu")) post_show = 0, v->fields["value"].num = 1;
        }
        if (in.focus && !SDL_IsTextInputActive()) SDL_StartTextInput();
        else if (!in.focus && SDL_IsTextInputActive()) SDL_StopTextInput();
        int ww = 1, wh = 1;
        SDL_GetWindowSize(win, &ww, &wh);
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = result = 0;
                break;
            }
            if (waits_for_key(meme)) {  // the controls page takes the next key or button (Mac client Controls::handleControlsInput)
                static const std::map<int, const char*> buttons = {{SDL_BUTTON_LEFT, "0"}, {SDL_BUTTON_RIGHT, "1"}, {SDL_BUTTON_MIDDLE, "2"}, {SDL_BUTTON_X1, "3"}, {SDL_BUTTON_X2, "4"}};
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    const std::string token = key_token(ev.key.keysym.scancode);
                    const bool none = ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE, bad = ev.key.keysym.scancode == SDL_SCANCODE_GRAVE;
                    if (!token.empty() || none || bad) take_key(token, profiles, meme, words);  // Escape empties the box
                    if (bad) show_error(meme, words, "CONFIRMATION_ILLEGAL_BUTTON_ERROR");
                } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                    if (const auto b = buttons.find(ev.button.button); b != buttons.end()) take_key(std::string("Mouse_IDButton_") + b->second, profiles, meme, words);
                } else if (ev.type == SDL_MOUSEWHEEL && ev.wheel.y) take_key(ev.wheel.y > 0 ? "MWheelUp" : "MWheelDown", profiles, meme, words);
                else if (ev.type == SDL_MOUSEMOTION) {  // a flick: 200 points in a thirtieth of a second (its 0.2, by the game's scale)
                    if (in.now - flick_start > 1.0f / 30) flick_start = in.now, flick[0] = flick[1] = 0;
                    flick[0] += ev.motion.xrel, flick[1] += ev.motion.yrel;
                    const MemeObject* which = meme.named("Options/Controls/Key/ActiveKey");
                    const bool y = std::abs(flick[1]) > std::abs(flick[0]);
                    if (std::abs(flick[y]) > 200 && which && KeyMap::paired(static_cast<int>(which->num("value")))) take_key(y ? "Mouse_IDAxis_1" : "Mouse_IDAxis_0", profiles, meme, words);
                }
                if (ev.type != SDL_MOUSEMOTION) continue;
            }
            if (ev.type == SDL_KEYDOWN && in.focus) {  // an edit box has the keys; Esc ends the typing, not the menu
                if (auto k = edit_keys.find(ev.key.keysym.sym); k != edit_keys.end()) in.keys.push_back(k->second);
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE && !ev.key.repeat)  // a repeat: still held from the game
                running = 0, result = at == MenuAt::Paused ? kResume : 0;
            else if (ev.type == SDL_KEYDOWN && (!ev.key.repeat || ev.key.keysym.sym == SDLK_UP || ev.key.keysym.sym == SDLK_DOWN))
                if (auto k = menu_keys.find(ev.key.keysym.sym); k != menu_keys.end()) in.keys.push_back(k->second);
            if (ev.type == SDL_TEXTINPUT)  // UTF-8 to the fonts' Latin-1; other characters dropped
                for (const char* t = ev.text.text; *t; ++t) {
                    unsigned char a = static_cast<unsigned char>(t[0]), b = static_cast<unsigned char>(t[1]);
                    if (a < 0x80) in.typed += static_cast<char>(a);
                    else if ((a == 0xC2 || a == 0xC3) && (b & 0xC0) == 0x80) in.typed += static_cast<char>(((a & 3) << 6) | (b & 0x3F)), ++t;
                }
            if (ev.type == SDL_MOUSEMOTION)
                in.mouse_x = static_cast<float>(ev.motion.x) * kMenuW / static_cast<float>(ww), in.mouse_y = static_cast<float>(ev.motion.y) * kMenuH / static_cast<float>(wh);
            if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) in.click = true;
            if (ev.type == SDL_MOUSEWHEEL) in.wheel += ev.wheel.y;
        }
        if (!shot.empty() && frame >= 40 && frame % 10 == 0 && static_cast<size_t>(frame / 10 - 4) < clicks.size() && clicks[static_cast<size_t>(frame / 10 - 4)][0] < 0)
            in.keys.push_back(static_cast<int>(clicks[static_cast<size_t>(frame / 10 - 4)][1]));  // --key
        else if (!shot.empty() && frame >= 40 && frame % 10 == 0 && static_cast<size_t>(frame / 10 - 4) < clicks.size())
            in.mouse_x = clicks[static_cast<size_t>(frame / 10 - 4)][0], in.mouse_y = clicks[static_cast<size_t>(frame / 10 - 4)][1], in.click = !waits_for_key(meme);
        in.down = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
        if (MemeObject* v = meme.named("Skirmish/SkirmishOverallDifficulty")) {  // the Mac client's SkirmishMenu::update
            double sum = 0;
            for (const char* n : {"Skirmish/SkirmishAiSkill", "Skirmish/SkirmishBotRatio", "Skirmish/SkirmishNrOfLives"})
                if (const MemeObject* o = meme.named(n)) sum += o->num("value");
            v->fields["value"].num = std::floor(sum / 3 * 25);
        }
        if (MemeObject* v = meme.named("Skirmish/SkirmishMap"); v && levels.selected >= 0 && levels.selected < static_cast<int>(sk.levels.size()))
            v->fields["value"].str = "../bf1942/levels/" + sk.levels[static_cast<size_t>(levels.selected)] + "/menu/thumbnail.tga";  // Level::getThumbnail
        if (!shot.empty() && typing.count(frame) && waits_for_key(meme)) take_key(typing[frame], profiles, meme, words);  // --type IDKey_P
        else if (!shot.empty() && typing.count(frame)) in.typed = typing[frame];
        if (master.valid() && master.wait_for(std::chrono::seconds(0)) == std::future_status::ready) try {
                online.search.ask(master.get(), net::clock_ms());
            } catch (const std::exception& e) {
                std::printf("menu: %s\n", e.what());
                show_error(meme, words, std::string("No server list: ") + net::kMaster + " does not answer");
            }
        if (at != MenuAt::Paused && in.now > 3 && release.valid() && release.wait_for(std::chrono::seconds(0)) == std::future_status::ready)  // after the opening
            if (const std::string newer = newer_release(release.get(), OBF_VERSION); !newer.empty()) {
                std::printf("menu: %s is out, this is %s\n", newer.c_str(), OBF_VERSION);
                MemeObject *ask = meme.named("InfoErrorMessage/ShowInfoText"), *question = meme.named("InfoErrorMessage/InfoText");
                if (std::getenv("OBF_LAUNCHER") && ask && question) {  // play.bat and play.sh can install it
                    question->fields["value"].str = "OpenBF1942-Plus " + newer + " is out; this is " OBF_VERSION ". Update now?";
                    ask->fields["value"].num = 3, update = newer;  // the dialog with YES and NO
                    continue;
                }
                show_error(meme, words, "OpenBF1942-Plus " + newer + " is out; this is " OBF_VERSION ". Get it at github.com/OpenGamePlus/OpenBF1942-Plus/releases");
                error_heading = std::exchange(words["CONFIRMATION_HEADING_ERROR"], "NEW VERSION");  // the dialog's own, until it closes
            }
        if (const MemeObject* v = meme.named("InfoErrorMessage/ShowErrorText"); error_heading && v && v->num("value") == 0)
            words["CONFIRMATION_HEADING_ERROR"] = *std::exchange(error_heading, std::nullopt);
        if (MemeObject* v = meme.named("Join/Internet/Updating")) v->fields["value"].num = master.valid();
        if (local.search.poll(net::clock_ms())) show_servers(local);
        if (online.search.poll(net::clock_ms())) show_servers(online);
        {  // the line under the list (ServerInfo)
            const int at = online.list.selected;
            const net::FoundServer* s = at >= 0 && at < static_cast<int>(online.shown.size()) ? &online.shown[static_cast<size_t>(at)] : nullptr;
            for (const auto& [name, text] : {std::pair<const char*, std::string>{"Name", s ? s->get("hostname") : ""}, {"IpPort", s ? s->join.str() : ""}, {"Ping", s ? std::to_string(s->ping) + " MS" : ""}})
                if (MemeObject* v = meme.named(std::string(name[0] == 'N' ? "ServerInfo/ServerInfo" : "ServerInfo/Server") + name)) v->fields["value"].str = text;
        }
        if (behind && !behind()) return kResume;
        // Over a game the menu asks first: yes sets the question's variable to 2 and calls again
        const auto sure = [&](const char* question) {
            const MemeObject* game = meme.named("Join/Disconnect/ShowDisconnect");
            MemeObject* q = meme.named(question);
            if (!game || !q || game->num("value") == 0 || q->num("value") == 2) return true;
            q->fields["value"].num = 1;
            return false;
        };
        SDL_GL_GetDrawableSize(win, &W, &H);
        renderer.clear(W, H);
        show_conflicts(profiles, meme, words);
        MenuFrame f = menu_layout(root, in, W, H);
        if (f.movie != background_name) {  // the animated background: the mod's, else bf1942's
            background_name = f.movie, background.reset(), background_start = in.now;
            std::filesystem::path file;
            for (const char* m : {const_cast<const char*>(argv[2]), "bf1942"})
                if (file.empty() && !f.movie.empty()) file = loose_file(folder_in(argv[1], std::string("Mods/") + m), f.movie + ".bik");
            try {
                if (!file.empty()) background = std::make_unique<Movie>(file);
            } catch (const std::exception& e) {
                std::printf("menu: %s: %s\n", f.movie.c_str(), e.what());
            }
        }
        if (const MemeObject* v = meme.named("InfoErrorMessage/ShowInfoText"); !update.empty() && v && v->num("value") == 0) {  // answered
            // Both buttons only close the dialog; YES is the left one (x 295 to 359, NO from 480)
            if (in.click && in.mouse_x < 400) std::ofstream("update.txt") << update << "\n", running = result = 0;  // for the launcher
            update.clear();
        }
        in.movie = background != nullptr;
        if (background) background->show(renderer, in.now - background_start, true);
        for (auto& c : f.calls)
            if (c == "Exit/Exit") running = 0;
            else if (c == "Join/Disconnect/Disconnect") running = 0, result = kLeave;
            else if (skirmish_call(c, sk, levels, meme, profiles)) running = running && sk.start.empty();
            else if (profile_call(c, profiles, meme, profile_list)) {
                set_volume();
            } else if (options_call(c, profiles, meme, modes, words)) {
                set_volume();
                if (shot.empty()) show_mode(win, look_of(profiles));
            } else if (c == "Options/Video/ScrollUpDisplayModeList") {
                --modes.first;
            } else if (c == "Options/Video/ScrollDownDisplayModeList") {
                ++modes.first;
            } else if (c == "Options/Video/SelectDisplayModeList") {  // the list keeps the choice
            } else if ((c == "Host/Lan/HostLanGame" && !sure("Host/Lan/ShowLanHostDisconnectConfirm")) || (c == "Host/Internet/HostInternetGame" && !sure("Host/Internet/ShowInternetHostDisconnectConfirm"))
                       || (c == "CustomGame/ActivateCustomGame" && !sure("CustomGame/ShowCustomGameDisconnectConfirm"))) {
            } else if (host_call(c, hosting, profiles, meme, in.lists, words)) {
                if (!hosting.error.empty()) show_error(meme, words, std::exchange(hosting.error, ""));
                else if (!hosting.args.empty()) sk.host = std::exchange(hosting.args, {}), sk.dedicated = hosting.dedicated, sk.password = hosting.password, sk.join = "127.0.0.1", running = 0;
            } else if (c == "CustomGame/InitCustomGame") {
                find_mods(argv[1], argv[2], mods, mod_list, words), show_mod(mods, mod_list, meme, words);
            } else if (c == "CustomGame/SelectCustomGame") {
                show_mod(mods, mod_list, meme, words);
            } else if (c == "CustomGame/ScrollUpCustomGameList") {
                --mod_list.first;
            } else if (c == "CustomGame/ScrollDownCustomGameList") {
                ++mod_list.first;
            } else if (c == "CustomGame/ActivateCustomGame") {
                if (mod_list.selected >= 0 && mod_list.selected < static_cast<int>(mods.list.size())) sk.mod = mods.list[static_cast<size_t>(mod_list.selected)].folder, running = 0;
            } else if (c == "CustomGame/VisitWebPage") {  // web addresses alone: a mod's file names it
                const MemeObject* v = meme.named("CustomGame/CustomGameUrl");
                const std::string url = v ? v->str("value") : "";
                if (shot.empty() && (lower(url).rfind("http://", 0) == 0 || lower(url).rfind("https://", 0) == 0)) SDL_OpenURL(url.c_str());
            } else if (c == "Join/FailedToJoin" || c == "Password/CancelPassword") {
                root = main_root;
            } else if (c == "Password/JoinPassword") {
                if (const MemeObject* v = meme.named("Password/NewPassword")) sk.password = v->str("value");
                sk.join = wants, sk.join_mod = wants_mod, running = 0;
            } else if (c == "Join/Lan/StartLanJoin" || c == "Join/Lan/UpdateLanServers") {
                local.search.ask(net::clock_ms());
            } else if (c == "Join/Lan/ClearLanServers") {
                local.search.clear(), show_servers(local);
            } else if (c == "Join/Lan/ScrollUpLanServerList" || c == "Join/Internet/ScrollUpInternetServerList") {
                --(c[5] == 'L' ? local : online).list.first;
            } else if (c == "Join/Lan/ScrollDownLanServerList" || c == "Join/Internet/ScrollDownInternetServerList") {
                ++(c[5] == 'L' ? local : online).list.first;
            } else if (c == "Join/Lan/SelectLanServer" || c == "Join/Lan/PostHideLanServers" || c == "Join/Internet/SelectInternetServer" || c == "Join/Internet/LoadInternetServers") {  // the list keeps the choice
            } else if (c == "Join/Internet/StartInternetJoin") {  // ours: the original shows the last list until UPDATE is pressed
                if (online.search.found.empty()) ask_master();
                show_servers(online);
            } else if (c == "Join/Internet/UpdateInternetServers") {
                ask_master(), show_servers(online);
            } else if (c == "Join/Internet/PostHideInternetServers") {  // leaving the page, and its STOP button
                master = {};
            } else if (c == "Join/Internet/RefreshInternetServers") {
                std::vector<net::Address> again;
                for (const net::FoundServer& s : online.search.found) again.push_back(s.query);
                if (!again.empty()) online.search.ask(std::move(again), net::clock_ms());
            } else if (c == "Filter/ApplyFilter" || c == "Filter/Filter") {
                show_servers(online);
            } else if (c == "Filter/ClearFilter") {
                clear_filters(), show_servers(online);
            } else if (const auto by = std::find_if(std::begin(kSorts), std::end(kSorts), [&](const char* k) { return c.rfind(std::string("Headings/Sort") + k, 0) == 0; }); by != std::end(kSorts)) {
                online.sort = static_cast<int>(by - std::begin(kSorts)), online.down = c.find("Desc") != std::string::npos;
                show_servers(online);
            } else if (c == "Join/Lan/JoinLanGame" || c == "Join/Internet/JoinInternetGame") {
                const ServerPage& page = c[5] == 'L' ? local : online;
                if (page.list.selected >= 0 && page.list.selected < static_cast<int>(page.shown.size()) && sure(c[5] == 'L' ? "Join/Lan/ShowLanJoinDisconnectConfirm" : "Join/Internet/ShowInternetJoinDisconnectConfirm")) {
                    const net::FoundServer& s = page.shown[static_cast<size_t>(page.list.selected)];
                    sk.join = s.join.str(), sk.join_mod = lower(s.get("gameid")), running = 0;
                }
            } else if (c == "Join/AddServer/JoinAddServer") {
                const MemeObject *ip = meme.named("Join/AddServer/IP1"), *port = meme.named("Join/AddServer/Port");
                if (ip && port && sure("Join/Internet/ShowInternetJoinAddDisconnectConfirm")) sk.join = ip->str("value") + ":" + std::to_string(static_cast<int>(port->num("value"))), running = 0;
            } else if (c == "PlayIntro") {  // Mac client BfMenu::playIntro
                const std::filesystem::path movie = loose_file(argv[1], intro_movie(argv[1], argv[2]));
                if (shot.empty() && !movie.empty()) {
                    music.reset();
                    const Watched w = watch(movie, 0, master_volume(profiles), window, renderer);
                    if (w == Watched::Closed) running = result = 0;
                    music.emplace(argv[1], argv[2], "game.setMenuMusicFilename");
                    set_volume();
                }
            } else if (c == "PostShowEvent") {
                if (const MemeObject* v = meme.named("IsMainMenu"); post_show == 0 && v && v->num("value") == 0) post_show = 2;
            }
            else if (int sp = menu_sound_patch(c); sp >= 0) play_sound(c, sp);
            else std::printf("menu: %s (not implemented)\n", c.c_str());
        renderer.hud(f.quads, W, H, "");
        if (!shot.empty() && in.now >= 4 + static_cast<float>(clicks.empty() ? 0 : clicks.size() - 1) + advance - 0.01f)
            renderer.save_ppm(shot, W, H), running = 0;
        present(win);
    }
    return result;
}

// Why a server was not joined, as Join/ShowFailedToJoin counts it: 1 no connection, 2 another version, 4 full, 5 banned; or kWantsPassword
struct JoinFailed : std::runtime_error {
    int why;
    JoinFailed(const std::string& what, int why_) : std::runtime_error(what), why(why_) {}
};

// A game on a server (--connect): the connection outlives the levels and the window.
struct Online {
    std::string mod, password, name;
    int side;
    uint32_t moving = 0;       // since when it is to join again, as the server goes on to another level; 0: not
    static uint32_t clock() { return net::clock_ms(); }  // the raw clock, as the server's
    net::Socket socket;
    net::Client link;
    std::unique_ptr<Vfs> vfs;  // the scripts the network layer goes by, apart from the window's
    std::unique_ptr<Con> con;
    std::string level, mode, address;
    int round = 0;             // counts the levels the server began
    net::GameClient::OnLevel load;
    net::GameClient view;
    net::Follower follow;

    Online(const std::string& dir, const std::string& mod_, const std::string& to, const std::string& password_, const std::string& name_, int team)
        : mod(mod_), password(password_), name(name_), side(team), link(net::Address::parse(to), password, clock()), load([this, dir](const std::string& l, const std::string& m) -> const Con* {
              con.reset(), vfs = std::make_unique<Vfs>();
              vfs->mount_mod(dir, mod);
              con = std::make_unique<Con>(*vfs);
              con->load_level(l, m);
              level = l, mode = m, ++round;
              return con.get();
          }), view(name, team, load) { address = to; }
    ~Online() {
        link.disconnect();
        pump(socket, link, clock());
    }
    void poll() {
        pump(socket, link, clock());
        for (const net::Event& e : link.events) {
            if (e.kind == net::Event::Denied) {
                const uint32_t r = e.packet.reason;
                throw JoinFailed("the server refuses: reason " + std::to_string(r), r == net::kFull ? 4 : r == net::kVersionOld || r == net::kVersionNew ? 2 : r == 22 ? 5 : r == net::kWrongPassword ? kWantsPassword : 1);
            }
            // Joins again for the next level, for 180 s at most (the original's wait: its server starts anew for each)
            // The reason alone says it as well: a window too slow to have had the notice before the end joins without its password
            const bool put_out = e.kind == net::Event::Disconnected && e.packet.reason == net::kLevelReason, gone = put_out || e.kind == net::Event::TimedOut;
            if (gone && !moving && (put_out || !view.reconnect.empty())) {
                moving = std::max(clock(), 1u), mod = view.next_mod.empty() ? mod : view.next_mod, ++round;
                std::printf("the server goes on to another level\n");
            }
            if (gone && moving && clock() - moving < 180000) {
                const std::string key = view.reconnect;
                link = net::Client(link.link().peer, password, clock(), net::kTransportVersion, key);
                view = net::GameClient(name, side, load), view.reconnect = key;
                return;
            }
            if (e.kind == net::Event::TimedOut) throw std::runtime_error("the server does not answer");
            if (e.kind == net::Event::Disconnected) throw std::runtime_error("disconnected by the server" + (e.packet.message.empty() ? "" : ": " + e.packet.message));
            view.receive(e);
            if (moving && view.playing()) moving = 0, view.reconnect.clear();
        }
        link.events.clear();
    }
    int team() const {         // our side; 0: not told yet
        const auto all = view.soldiers();
        auto me = all.find(view.me());
        return view.playing() && me != all.end() ? me->second.team : 0;
    }
};

struct GivenUp : std::runtime_error {  // Escape while a level loads: back to the menu, no fault to tell of
    GivenUp() : std::runtime_error("loading given up") {}
};

// The original's loading screen (menu/LoadMenu) while a level loads: the picture its menu/init.con names with
// game.setLoadPicture, the level's name and a bar. It draws itself as files are read, until it goes. Escape gives up.
// shortcut: the bar counts files against what the retail levels read (4,400 to 5,900); the original keeps each level's
// kilobytes of the last time in a file.
class LoadScreen {
public:
    LoadScreen(const char* dir, const char* mod, const std::string& level, bool gles)
        : window_(gles, kWindowW, kWindowH, false), renderer_(vfs(dir, mod)), meme_([this](const std::string& name) { return vfs_.read("menu/" + name); }), words_(all_words(dir, mod)) {
        SDL_GL_SetSwapInterval(0);  // loading does not wait for the screen
        root_ = meme_.file("LoadMenu");
        const std::string con = "bf1942/levels/" + lower(level) + "/menu/init.con", key = "game.setloadpicture ";
        const std::string t = vfs_.has(con) ? lower(text(vfs_, con)) : "";
        std::string picture;
        if (const size_t at = t.find(key); at != std::string::npos) std::istringstream(t.substr(at + key.size())) >> picture;
        const auto word = [&](const char* k) { auto w = words_.find(k); return w == words_.end() ? std::string(k) : w->second; };
        if (!picture.empty()) set("Load/LoadPicture")->str = picture;
        set("Load/LevelName")->str = word("BRIEFING_LOADING") + " " + level_name(words_, level);
        set("Briefing/EscapeToCancel")->str = word("LOADING_PRESS_ESCAPE_TO_CANCEL");
        set("StartingGame")->num = 3, set("Load/LoadState")->num = 2;  // as SkirmishMenu::restartStartSkirmish leaves them
        in_.fonts = menu_fonts(vfs_), in_.words = &words_;
        Vfs::on_read = [this] { ++files_, tick(); };
        tick();
    }
    ~LoadScreen() { Vfs::on_read = nullptr; }
    LoadScreen(const LoadScreen&) = delete;
    LoadScreen& operator=(const LoadScreen&) = delete;

    // Draws it anew, 30 times a second at most. Throws from the Escape key on: reading a file does too then, which some
    // readers take for a bad file, so it is to be called between the stages of loading as well.
    void tick() {
        const Uint32 now = SDL_GetTicks();
        if (!given_up_ && now - drawn_ < 33 && drawn_ != 0) return;
        SDL_PumpEvents();
        given_up_ |= SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE] != 0;
        if (given_up_) throw GivenUp();
        drawn_ = now;
        SDL_Window* const other = SDL_GL_GetCurrentWindow();
        const SDL_GLContext game = SDL_GL_GetCurrentContext();
        SDL_GL_MakeCurrent(window_.win, window_.ctx);
        const auto hold = std::exchange(Vfs::on_read, nullptr);  // its own pictures
        int w = 1, h = 1;
        SDL_GL_GetDrawableSize(window_.win, &w, &h);
        set("Load/LoadPercent")->num = std::min(100.0, files_ / 50.0);
        in_.now = static_cast<float>(now) / 1000;
        renderer_.clear(w, h);
        renderer_.hud(menu_layout(root_, in_, w, h).quads, w, h, "");
        SDL_GL_SwapWindow(window_.win);
        Vfs::on_read = hold;
        SDL_GL_MakeCurrent(other, game);
    }

private:
    const Vfs& vfs(const char* dir, const char* mod) { return vfs_.mount_mod(dir, mod), vfs_; }
    MemeObject::Value* set(const char* name) {
        static MemeObject::Value none;
        MemeObject* o = meme_.named(name);
        return o ? &o->fields["value"] : &none;
    }
    Vfs vfs_;
    Window window_;
    Renderer renderer_;
    Meme meme_;
    std::map<std::string, std::string> words_;
    MemeObject* root_ = nullptr;
    MenuInput in_;
    int files_ = 0;
    Uint32 drawn_ = 0;
    bool given_up_ = false;
};

// The menu a game was started from, for Esc to open it again over the game.
struct FromMenu {
    int argc;
    char** argv;
    Skirmish& sk;
};

int play_online(int argc, char** argv, FromMenu* menu = nullptr);

// The server beside this program (obf_server), for a game created in the menu; it ends with this object, or with us.
class OwnServer {
public:
    OwnServer(const std::vector<std::string>& args, bool dedicated);
    ~OwnServer();
    OwnServer(const OwnServer&) = delete;
    OwnServer& operator=(const OwnServer&) = delete;
    bool running();

    static std::string program() {
        char* base = SDL_GetBasePath();
        const std::string dir = base ? base : "";
        SDL_free(base);
#ifdef _WIN32
        return dir + "obf_server.exe";
#else
        return dir + "obf_server";
#endif
    }

private:
#ifdef _WIN32
    PROCESS_INFORMATION process_{};
    HANDLE job_ = nullptr;
#else
    pid_t pid_ = -1;
#endif
};

#ifdef _WIN32
OwnServer::OwnServer(const std::vector<std::string>& args, bool dedicated) {
    std::string line;
    for (const std::string& a : args) {  // quoted as CommandLineToArgvW reads it
        line += line.empty() ? "\"" : " \"";
        size_t slashes = 0;
        for (char c : a) {
            if (c == '"') line.append(slashes + 1, '\\');
            slashes = c == '\\' ? slashes + 1 : 0, line += c;
        }
        line.append(slashes, '\\'), line += '"';
    }
    STARTUPINFOA si{};
    si.cb = sizeof si;
    if (!CreateProcessA(args[0].c_str(), line.data(), nullptr, nullptr, FALSE, dedicated ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW, nullptr, nullptr, &si, &process_)) throw std::runtime_error("the server did not start: " + args[0]);
    if (dedicated) return;
    job_ = CreateJobObjectA(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &info, sizeof info);
    AssignProcessToJobObject(job_, process_.hProcess);
}
OwnServer::~OwnServer() {
    if (job_) TerminateProcess(process_.hProcess, 0), CloseHandle(job_);
    CloseHandle(process_.hThread), CloseHandle(process_.hProcess);
}
bool OwnServer::running() { return WaitForSingleObject(process_.hProcess, 0) == WAIT_TIMEOUT; }
#else
OwnServer::OwnServer(const std::vector<std::string>& args, bool dedicated) {
    std::vector<char*> a;
    for (const std::string& s : args) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    if (access(a[0], X_OK) != 0) throw std::runtime_error("the server did not start: " + args[0]);
    if (dedicated) {  // in our place, in our terminal: Ctrl+C ends it
        execv(a[0], a.data());
        throw std::runtime_error("the server did not start: " + args[0]);
    }
    const pid_t us = getpid();
    pid_ = fork();
    if (pid_ < 0) throw std::runtime_error("the server did not start: " + args[0]);
    if (pid_ == 0) {
#ifdef __linux__
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() != us) _exit(1);
#else
        (void)us;
#endif
        execv(a[0], a.data());
        _exit(127);
    }
}
OwnServer::~OwnServer() {
    if (pid_ > 0) kill(pid_, SIGTERM), waitpid(pid_, nullptr, 0);
}
bool OwnServer::running() {
    if (pid_ > 0 && waitpid(pid_, nullptr, WNOHANG) == pid_) pid_ = -1;
    return pid_ > 0;
}
#endif

// Starts the server the menu asked for and waits until it answers, behind the loading screen; sk.join becomes its address.
std::unique_ptr<OwnServer> start_server(char** argv, Skirmish& sk, bool hidden) {
    std::vector<std::string> args = {OwnServer::program(), argv[1], argv[2]};
    const std::string level = sk.host[0];
    args.insert(args.end(), sk.host.begin(), sk.host.end());
    sk.host.clear();
    uint16_t port = 14567;
    for (;; ++port) try {
            net::Socket free(net::Address{0, port});
            break;
        } catch (const std::runtime_error&) {  // taken, by another server
            if (port == 14599) throw;
        }
    args.insert(args.end(), {"--port", std::to_string(port)});
    auto server = std::make_unique<OwnServer>(args, sk.dedicated);
    if (sk.dedicated) return server;
    sk.join = "127.0.0.1:" + std::to_string(port);
    std::optional<LoadScreen> loading;
    if (!hidden) loading.emplace(argv[1], argv[2], level, false);
    net::Socket socket;
    const auto knock = [&] { return net::Client(net::Address::parse(sk.join), sk.password, net::clock_ms()); };
    net::Client door = knock();
    for (const uint32_t from = net::clock_ms(); door.state() != net::Client::Connected; SDL_Delay(20)) {  // it answers once the level is loaded
        if (!server->running()) throw std::runtime_error("the server ended before it answered");
        if (net::clock_ms() - from > 180000) throw std::runtime_error("the server does not answer");
        if (door.state() == net::Client::Closed) door = knock();
        net::pump(socket, door, net::clock_ms());
        if (loading) loading->tick();
    }
    door.disconnect(), net::pump(socket, door, net::clock_ms());
    return server;
}

// A game on the server the menu's choice names; why it could not be joined goes to sk.failed. False: the program closed.
bool join_from_menu(int argc, char** argv, Skirmish& sk) {
    std::string mod = argv[2];
    std::unique_ptr<OwnServer> own;  // ends with the game
    if (!sk.host.empty()) try {
            own = start_server(argv, sk, std::any_of(argv + 4, argv + argc, [](const char* s) { return !std::strcmp(s, "--shot"); }));
            if (sk.dedicated) return false;
        } catch (const GivenUp&) {
            sk.join.clear();
            return true;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "error: %s\n", e.what());
            sk.join.clear(), sk.host.clear(), sk.failed = 1;
            return true;
        }
    if (!sk.join_mod.empty() && sk.join_mod.find_first_of("/\\:") == std::string::npos && std::filesystem::is_directory(folder_in(argv[1], "Mods/" + sk.join_mod))) mod = sk.join_mod;
    std::vector<std::string> args = {argv[0], argv[1], mod, "--connect", sk.join};
    if (!sk.password.empty()) args.insert(args.end(), {"--password", sk.password});
    sk.wants = sk.join, sk.wants_mod = sk.join_mod, sk.failed = 0;
    for (int i = 4; i < argc; ++i)
        if (!std::strcmp(argv[i], "--gles")) args.push_back(argv[i]);
        else if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) args.insert(args.end(), {argv[i], argv[i + 1]});
    std::vector<char*> a;
    for (std::string& s : args) a.push_back(s.data());
    sk.join.clear(), sk.join_mod.clear();
    try {
        FromMenu from{argc, argv, sk};
        return play_online(static_cast<int>(a.size()), a.data(), &from) != kClosed;
    } catch (const JoinFailed& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        sk.failed = e.why;
    } catch (const GivenUp&) {
    } catch (const std::exception& e) {  // no address, or a level that does not load
        std::fprintf(stderr, "error: %s\n", e.what());
        sk.failed = 1;
    }
    return true;
}

int run(int argc, char** argv, Online* online = nullptr, FromMenu* menu = nullptr) {
    if (argc >= 4 && !std::strcmp(argv[3], "--menu")) {
        Skirmish sk;
        FromMenu from{argc, argv, sk};
        std::string mod = argv[2];
        for (bool again = false, shot = false;; again = true) {  // the menu, a game, and back to the menu
            if (!sk.mod.empty()) mod = std::exchange(sk.mod, ""), argv[2] = mod.data();
            if (sk.start.empty() && sk.join.empty()) run_menu(argc, argv, sk, again ? MenuAt::Back : MenuAt::Start);
            if (!sk.join.empty()) {
                if (!join_from_menu(argc, argv, sk)) return kClosed;
                if (!sk.failed && std::any_of(argv + 4, argv + argc, [](const char* s) { return !std::strcmp(s, "--shot"); })) return 0;
                continue;
            }
            if (!sk.mod.empty()) continue;  // the menu again, of that mod
            if (sk.start.empty()) return 0;
            // the game as these options start it (the menu's --shot and --gles carried over); --rounds 1: it ends, 10 s
            // after the round
            std::printf("menu: skirmish on %s, team %s\n", sk.start.c_str(), sk.team.c_str());
            std::vector<std::string> args = {argv[0], argv[1], argv[2], sk.start, "--play", sk.team, "--mode", sk.team == "2" ? "singleplayerallied" : "singleplayeraxis",
                                             "--skirmish", sk.settings[0], sk.settings[1], sk.settings[2], sk.settings[3], sk.settings[4], "--rounds", "1"};
            for (int i = 4; i < argc; ++i)
                if (!std::strcmp(argv[i], "--gles")) args.push_back(argv[i]);
                else if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) shot = true, args.insert(args.end(), {argv[i], argv[i + 1]});
            std::vector<char*> a;
            for (std::string& s : args) a.push_back(s.data());
            sk.start.clear();  // the menu over the game may choose the next
            int r;
            try {
                r = run(static_cast<int>(a.size()), a.data(), nullptr, &from);
            } catch (const std::exception& e) {  // a level that does not load
                if (shot) throw;
                std::fprintf(stderr, "error: %s\n", e.what());
                continue;
            }
            if (shot || r == kClosed) return r;
        }
    }
    if (argc < 4) {
        std::fprintf(stderr,
                     "usage: obf_mapview <BF1942_DIR> <mod> --menu [--path layer screen]... [--profiles settings_dir] [--shot out.ppm [--click x y | --key button]... [--type text] [--menu-time s]] [--gles]   the original front end (esc: quit; in a game: pause it behind this menu, and back; profiles from <mod>/Settings, written there);\n"
                     "  a skirmish started there plays as <level> --play <team> --mode singleplayeraxis|singleplayerallied --skirmish ... (with --shot, the game's shot)\n"
                     "       obf_mapview <BF1942_DIR> <mod> --connect a.b.c.d:port [--name s] [--team 1|2] [--password p] [--kit 0-4] [--shot out.ppm [--sim s]] [--gles]   play on an obf_server\n"
                     "       obf_mapview <BF1942_DIR> <mod> <level> [--shot out.ppm] [--cam x y z yaw pitch] [--mode conquest|ctf|tdm|coop|objectivemode|singleplayeraxis|singleplayerallied] [--skirmish skill ratio lives bots%% [cpu%%]] [--score-limit n] [--time-limit min] [--maplist file] [--rounds n] [--soldier <template>] [--drive <vehicle>] [--play <team 1|2 or soldier>] [--kit 0-4] [--friendly-fire pct] [--max-players n] [--sim s] [--fire-ahead] [--collision] [--no-objects] [--lod] [--touch] [--gles]\n"
                     "  right mouse: look, WASD/QE: move (or drive), shift: fast, C: collision meshes (driving: first / third person), esc: quit\n"
                     "  aircraft: W/S throttle (held), arrows or the mouse pitch (up = nose down) and roll, A/D rudder; the mouse aims turrets (right button held; with --play always)\n"
                     "  --shot with --drive: settles 2 s, drives 4 s (last 2 s steering right), prints the track;\n"
                     "  aircraft: 20 s take-off run, pulling up from 12 s to 16 s; the vehicle fires from 2 s (--fire-ahead: gun\n"
                     "  straight ahead, no steering)\n"
                     "  --play: walk a soldier, once a spawn point and a kit (mouse or 1-5) are chosen and DONE pressed (Enter: that screen again, M: large map; with --shot at once, anywhere; keys from the profile's Settings/Controls.con, else these defaults: WASD, shift walks, space jumps, the mouse looks (F10 frees it), left mouse fires, R reloads, 1-9 weapons, the right mouse button zooms or, with explosive packs, takes the detonator (fire sets them off), left ctrl crouches, Z lies down, V first / third person, in a vehicle the cockpit or chase view), E gets into / out of the nearest vehicle, 1-8 change seat, F1-F7 radio menu then F1-F7 message\n"
                     "  (parked vehicles are drivable with --play or --drive; --play with --drive starts in the nearest parked one of that kind, else a new one); with --shot: runs 2 s, gets into the nearest vehicle,\n"
                     "  drives 2 s, gets out, then reports how far the parked vehicles moved while settling, then plays --sim seconds\n"
                     "  (default 10) of conquest and prints flag changes and tickets\n"
                     "  --maplist: game.addLevel <level> <GPM_CQ|GPM_CTF|GPM_TDM|GPM_COOP|GPM_OBJECTIVEMODE> <mod> lines (the original's maplist.con);\n"
                     "  10 s after a round ends the next entry loads, from the one naming <level> (else the first), wrapping\n"
                     "  --skirmish: the skirmish screen's AI skill, bot ratio and lives (1 easy - 4 impossible) and percentage of bots (50-400), then of CPU (20: how often bots look round)\n"
                     "  --friendly-fire: percent of damage dealt to your own team (game.server*FriendlyFire*; default 100)\n"
                     "  --max-players: players including you, the rest bots, both teams alike (game.serverMaxPlayers; 2-64, default 32)\n"
                     "  --rounds: rounds on each level before the next (game.serverNumberOfRounds; default 1, -1 the same level forever)\n");
        return 2;
    }
    std::string shot;
    float cx = -1, cy = 0, cz = 0, yaw = 0.6f, pitch = -0.5f;
    bool objects = true, show_collision = false;
    std::string mode = "conquest", soldier, drive, play;
    bool gles = false;       // --gles: OpenGL ES 3.0 instead of desktop GL 3.3
#ifdef __ANDROID__
    bool far_models = true, touch = true;  // --lod, --touch
#else
    bool far_models = false, touch = false;
#endif
    bool look_demo = false;  // --shot vehicle demo: keep the gun straight ahead (--fire-ahead)
    int kit = 1;             // --kit: 0 scout, 1 assault, 2 anti-tank, 3 medic, 4 engineer
    int skirmish[5] = {0, 0, 0, 0, 20};    // --skirmish: skill, ratio, lives, percentage of bots, of CPU (may be left out)
    int score_limit = 0;
    float time_limit = 0;  // --time-limit, minutes
    int max_players = 32;     // --max-players
    float friendly_fire = 1;  // --friendly-fire, percent / 100
    bool rotate = false;   // --maplist / --rounds: return kNext once a round has ended, for main to load the next one
    float sim_seconds = 10;  // --shot with --play: seconds of AI after the demo (--sim)
    for (int i = 4; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!std::strcmp(argv[i], "--no-objects")) objects = false;
        else if (!std::strcmp(argv[i], "--lod")) far_models = true;
        else if (!std::strcmp(argv[i], "--touch")) touch = true;
        else if (!std::strcmp(argv[i], "--collision")) show_collision = true;
        else if (!std::strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
        else if (!std::strcmp(argv[i], "--soldier") && i + 1 < argc) soldier = argv[++i];
        else if (!std::strcmp(argv[i], "--drive") && i + 1 < argc) drive = argv[++i];
        else if (!std::strcmp(argv[i], "--play") && i + 1 < argc) play = argv[++i];
        else if (!std::strcmp(argv[i], "--fire-ahead")) look_demo = true;
        else if (!std::strcmp(argv[i], "--gles")) {
#ifdef _WIN32
            // libepoxy loads ES functions from libGLESv2.dll (ANGLE) on Windows, not through WGL: glGenBuffers missing
            throw std::runtime_error("--gles is not available on Windows (libepoxy needs ANGLE's libGLESv2.dll there)");
#endif
            gles = true;
        }
        else if (!std::strcmp(argv[i], "--kit") && i + 1 < argc) kit = std::clamp(std::atoi(argv[++i]), 0, 4);
        else if (!std::strcmp(argv[i], "--score-limit") && i + 1 < argc) score_limit = std::max(0, std::atoi(argv[++i]));
        else if ((!std::strcmp(argv[i], "--maplist") || !std::strcmp(argv[i], "--rounds")) && i + 1 < argc) rotate = true, ++i;
        else if (!std::strcmp(argv[i], "--time-limit") && i + 1 < argc) time_limit = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 600.0f);
        else if (!std::strcmp(argv[i], "--max-players") && i + 1 < argc) max_players = std::clamp(std::atoi(argv[++i]), 2, 64);
        else if (!std::strcmp(argv[i], "--friendly-fire") && i + 1 < argc) friendly_fire = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 200.0f) / 100;
        else if (!std::strcmp(argv[i], "--skirmish") && i + 4 < argc) {
            for (int k = 0; k < 5 && (k < 4 || (i + 1 < argc && argv[i + 1][0] != '-')); ++k) skirmish[k] = std::atoi(argv[++i]);
        }
        else if (!std::strcmp(argv[i], "--sim") && i + 1 < argc) sim_seconds = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.0f, 3600.0f);
        else if (!std::strcmp(argv[i], "--cam") && i + 5 < argc) {
            cx = std::stof(argv[i + 1]), cy = std::stof(argv[i + 2]), cz = std::stof(argv[i + 3]);
            yaw = std::stof(argv[i + 4]), pitch = std::stof(argv[i + 5]);
            i += 5;
        }
    }

    std::unique_ptr<LoadScreen> loading;
    std::optional<Music> load_music;
    if (shot.empty()) {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(SDL_GetError());
        loading = std::make_unique<LoadScreen>(argv[1], argv[2], argv[3], gles);
        Profiles p;
        p.settings = settings_folder(argv[1], argv[2]), p.load();
        load_music.emplace(argv[1], argv[2], "game.setLoadMusicFilename");
        load_music->volume = music_volume(p);
    }
    const auto stage = [&] { if (loading) loading->tick(); };
    Level level(argv[1], argv[2], argv[3], mode, objects);
    stage();
    Vfs& vfs = level.vfs;
    const TerrainInfo& info = level.info;
    const Heightmap& hm = level.ground;
    Con& con = level.con;
    std::vector<DrawItem>& scene = level.scene;
    std::map<std::string, int>& skipped = level.skipped;
    std::printf("%s: %zu files, heightmap %dx%d, world %.0f m\n", argv[3], vfs.size(), hm.n, hm.n, info.world_size);

    if (objects) {
        if (!soldier.empty()) {  // demo: place one soldier 6 m in front of the start camera, on the ground
            float sx = cx < 0 ? info.world_size * 0.15f : cx, sz = cx < 0 ? info.world_size * 0.15f : cz;
            sx += std::sin(yaw) * 6, sz += std::cos(yaw) * 6;
            float cell = info.world_size / static_cast<float>(hm.n);
            int r = std::clamp(static_cast<int>(sz / cell), 0, hm.n - 1), c = std::clamp(static_cast<int>(sx / cell), 0, hm.n - 1);
            char pos[96];
            std::snprintf(pos, sizeof pos, "%g/%g/%g", sx, hm.height(r, c), sz);
            con.instances.push_back({"", soldier, {{"absoluteposition", {pos}}, {"rotation", {std::to_string(yaw * 57.29578f + 180) + "/0/0"}}}, false, ""});
            level.place();
        }
        std::printf("objects: %zu instances -> %zu meshes drawn; skipped:", con.instances.size(), scene.size());
        for (auto& [why, n] : skipped) std::printf(" %s %d,", why.c_str(), n);
        std::printf("\n");
    }

    GameOptions opt;
    opt.player_name = Controls::player_name(argv[1], argv[2]);
    if (opt.player_name.empty()) opt.player_name = Controls::player_name(argv[1], "bf1942");
    if (opt.player_name.empty()) opt.player_name = "Player";
    opt.drive = drive, opt.play = play, opt.kit = kit, opt.fire_ahead = look_demo, opt.shot = !shot.empty() && !online, opt.score_limit = score_limit, opt.time_limit = time_limit, opt.friendly_fire = friendly_fire, opt.max_players = max_players;
    if (online) opt.client = true, opt.bots = false, opt.max_players = 64, online->follow = {};  // its times are this window's
    opt.spawn_screen = shot.empty() && !play.empty();
    if (skirmish[0]) opt.skirmish(std::atoi(play.c_str()), skirmish[0], skirmish[1], skirmish[2], skirmish[3], skirmish[4]);
    Game game(vfs, con, hm, info, scene, level.spawns, opt, Camera{cx, cy, cz, yaw, pitch}, objects);
    game.words = all_words(argv[1], argv[2]);  // its texts (radio menu and messages); without them keys are shown
    stage();
    std::optional<SpawnScreen> spawn_screen;
    if (opt.spawn_screen) spawn_screen.emplace(vfs, menu_fonts(vfs), game.words);
    for (auto& [why, n] : game.skipped) skipped[why] += n;

    SDL_SetMainReady();
    const bool wslg = std::getenv("WSL_DISTRO_NAME") != nullptr;  // running inside WSL, so input comes through WSLg
    if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(SDL_GetError());
    Uint32 start = SDL_GetTicks();  // the game's times count from here, pauses left out
    // Sound: the game adds voices, SDL's audio thread mixes them; without a device the game runs silent.
    Sounds sounds(vfs, con, 44100);  // the mixer locks its voice list itself; files load outside that lock
    Profiles profile;
    profile.settings = settings_folder(argv[1], argv[2]);
    profile.load(), sounds.mixer.volume = master_volume(profile);
    {
        Uint64 t0 = SDL_GetPerformanceCounter();
        size_t n = sounds.preload();
        std::printf("sounds: %zu sound files preloaded in %.0f ms\n", n,
                    1000.0 * static_cast<double>(SDL_GetPerformanceCounter() - t0) / static_cast<double>(SDL_GetPerformanceFrequency()));
    }
    struct AudioCtx {
        Sounds* s;
        std::atomic<double> worst_ms{0}, worst_gap_ms{0};  // diagnostics: callback time, time between callbacks
        Uint64 last = 0;
    } actx{&sounds};
    SDL_AudioSpec want{}, have{};
    want.freq = 44100, want.format = AUDIO_F32SYS, want.channels = 2, want.samples = 1024, want.userdata = &actx;
    want.callback = [](void* u, Uint8* buf, int len) {
        auto* a = static_cast<AudioCtx*>(u);
        auto* out = reinterpret_cast<float*>(buf);
        int frames = len / static_cast<int>(2 * sizeof(float));
        Uint64 t0 = SDL_GetPerformanceCounter();
        double f = static_cast<double>(SDL_GetPerformanceFrequency()) / 1000;
        if (a->last) a->worst_gap_ms = std::max(a->worst_gap_ms.load(), static_cast<double>(t0 - a->last) / f);
        a->last = t0;
        std::fill(out, out + 2 * frames, 0.0f);
        a->s->mixer.mix(out, frames);
        for (int i = 0; i < 2 * frames; ++i) out[i] = std::clamp(out[i] * 0.5f, -1.0f, 1.0f);  // headroom for many voices
        a->worst_ms = std::max(a->worst_ms.load(), static_cast<double>(SDL_GetPerformanceCounter() - t0) / f);
    };
    SDL_AudioDeviceID audio = 0;
#ifdef __ANDROID__  // shortcut: SDL opens one device at a time there, so no music at a round's end; mix it into the game's when it matters
    load_music.reset();
#endif
    if (shot.empty() && SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    struct CloseAudio {  // before `sounds` goes away, also when an exception leaves run()
        SDL_AudioDeviceID id;
        ~CloseAudio() {
            if (id) SDL_CloseAudioDevice(id);
        }
    } close_audio{audio};
    if (audio) SDL_PauseAudioDevice(audio, 0);
    else if (shot.empty()) std::printf("no audio device (%s): silent\n", SDL_GetError());
    int W = kWindowW, H = kWindowH;
    Window window(gles, W, H, !shot.empty());
    SDL_Window* win = window.win;
    Renderer renderer(vfs, con, hm, info, scene, objects);
    Look picture;
    const auto use_options = [&] {
        picture = look_of(profile);
        renderer.quality = {picture.shadows, picture.mirrors, picture.lightmaps, picture.view, far_models};
        game.set_effects(picture.effects);
        if (shot.empty()) show_mode(win, picture);
    };
    use_options();
    stage();
    loading.reset(), load_music.reset();
    game.print_weapon();
    Font font;
    bool has_font = false;
    try {
        font = font_parse(text(vfs, "font/bf1942.font")), has_font = true;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "HUD font: %s (no HUD)\n", e.what());
    }

    // Playing: the mouse always turns the view (captured); F10 or leaving the window frees it, a click takes it back.
    // Free camera: right mouse held looks, as before.
    PlayerInput player_input;
    Controls& controls = player_input.controls;  // the profile's ControlMap scripts; the mod's own, else bf1942's, else the defaults
    if (!controls.load(argv[1], argv[2]) && !controls.load(argv[1], "bf1942")) std::printf("controls: default keys\n");
    float point_x = -1, point_y = -1;  // the mouse on the spawn screen, in its 800 x 600 layout
    PlayerInput::Keys keys;
    bool clicked = false, fire_held = false;  // there: the button went down this frame; and is still down from there
    touch = touch && !play.empty();
    touch::Pad pad;
#ifdef __ANDROID__
    const std::string pad_file = std::string(argv[1]) + "/../touch.txt";  // beside the game's folder, as play.log
#else
    const std::string pad_file = "touch.txt";
#endif
    if (touch) {
        std::ifstream f(pad_file);
        pad.layout({std::istreambuf_iterator<char>(f), {}});
    }
    Uint32 frame_at = SDL_GetTicks();
    const struct Fingers {  // ours, not SDL's mouse, while the game runs; without a touch screen (--touch on a desktop) the mouse is one
        bool on;
        explicit Fingers(bool t) : on(t) { take(true); }
        ~Fingers() { take(false); }
        void take(bool ours) const { if (on) SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, ours ? "0" : "1"), SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, ours ? "1" : "0"); }
    } fingers(touch);
    bool running = true, look = false, grab = shot.empty() && !play.empty() && !touch;
    Uint64 last = SDL_GetPerformanceCounter();
    std::vector<float> projectiles;
    std::optional<Music> end_music;
    int ended = 0;  // the round's winner, once its music has begun
    Uint32 next_at = 0;  // --maplist: when the next level loads
    bool next = false, closed = false;
    const int round = online ? online->round : 0;
    const Uint32 began = SDL_GetTicks();
    const bool live = shot.empty() || online;  // on a server --shot shows the game after --sim seconds of standing about
    while (running) {
        if (online) {
            online->poll();
            if (online->round != round) {  // the server is on to another round or level
                next = true;
                break;
            }
        }
        SDL_Event ev;
        bool pause = false;
        clicked = false;
        int ww = 1, wh = 1;
        SDL_GetWindowSize(win, &ww, &wh);
        const auto point = [&](int x, int y) { point_x = static_cast<float>(x) * kMenuW / static_cast<float>(ww), point_y = static_cast<float>(y) * kMenuH / static_cast<float>(wh); };
        float mouse_x = 0, mouse_y = 0;  // this frame's look motion (turrets when driving)
        int wheel = 0;                   // this frame's turn: up +, down -
        bool toggle_view = false;        // V, or the profile's camera key: in a vehicle, from inside / outside
        Camera& cam = game.cam;
        while (SDL_PollEvent(&ev)) {
            if (touch && (ev.type == SDL_MOUSEMOTION || ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP)) continue;
            if (ev.type == SDL_FINGERDOWN || ev.type == SDL_FINGERMOTION || ev.type == SDL_FINGERUP) {
                if (!touch) continue;
                if (game.spawn.open) {
                    if (ev.type != SDL_FINGERUP) point(static_cast<int>(ev.tfinger.x * static_cast<float>(ww)), static_cast<int>(ev.tfinger.y * static_cast<float>(wh)));
                    clicked = clicked || ev.type == SDL_FINGERDOWN;
                } else if (const float x = ev.tfinger.x * static_cast<float>(W), y = ev.tfinger.y * static_cast<float>(H); ev.type == SDL_FINGERDOWN) pad.down(ev.tfinger.fingerId, x, y);
                else if (ev.type == SDL_FINGERMOTION) pad.move(ev.tfinger.fingerId, x, y);
                else pad.up(ev.tfinger.fingerId);
                continue;
            }
            if (ev.type == SDL_QUIT) running = false, closed = true;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE && !ev.key.repeat) {
                if (menu) pause = true;
                else running = false;
            }
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_c && !game.controls_camera()) show_collision = !show_collision;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_v && !ev.key.repeat) toggle_view = true;
            if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_RIGHT) look = true;
            if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_RIGHT) look = false;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F10 && !ev.key.repeat && !play.empty()) grab = !grab;
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) grab = false;
            if (ev.type == SDL_MOUSEWHEEL) wheel += ev.wheel.y;
            if (ev.type == SDL_MOUSEBUTTONDOWN && !play.empty() && shot.empty()) grab = true;
            if (game.spawn.open) {  // the mouse points
                if (ev.type == SDL_MOUSEMOTION) point(ev.motion.x, ev.motion.y);
                if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) point(ev.button.x, ev.button.y), clicked = true;
            } else if (ev.type == SDL_MOUSEMOTION && (look || grab)) {
                // By the view math, mouse right with xrel > 0 turns right, which is what the maintainer sees on
                // native Windows; through WSLg both axes arrive flipped, so they are flipped back there only.
                // Turrets follow the same axes.
                float flip = wslg ? -1.0f : 1.0f;
                float yrel = flip * static_cast<float>(ev.motion.yrel), xrel = flip * static_cast<float>(ev.motion.xrel);
                mouse_x += xrel, mouse_y += yrel;
                if (play.empty()) cam.yaw += xrel * 0.004f, cam.pitch = std::clamp(cam.pitch - yrel * 0.004f, -1.5f, 1.5f);
            }
        }
        if (pause && running) {  // the original's: a single player game stands still and silent behind its menu
            const Uint32 from = SDL_GetTicks();
            if (audio) SDL_PauseAudioDevice(audio, 1);
            const Skirmish joined = menu->sk;
            Uint64 then = SDL_GetPerformanceCounter();
            const auto behind = [&] {  // a server's goes on, with nobody at our controls
                online->poll();
                if (online->round != round) return false;
                const Uint64 at = SDL_GetPerformanceCounter();
                const float dt = static_cast<float>(at - std::exchange(then, at)) / static_cast<float>(SDL_GetPerformanceFrequency());
                online->follow.step(online->view, online->link, game, {}, static_cast<float>(SDL_GetTicks() - start) / 1000.0f, dt);
                game.pose();
                return true;
            };
            fingers.take(false), pad.release();
            const int r = run_menu(menu->argc, menu->argv, menu->sk, MenuAt::Paused, online ? std::function<bool()>(behind) : nullptr);
            if (r != kResume) {  // given up, another skirmish chosen, or the program closed
                closed = r == 0 && menu->sk.start.empty() && menu->sk.join.empty() && menu->sk.mod.empty();
                break;
            }
            menu->sk = joined;
            window.take(), fingers.take(true);
            profile.load(), sounds.mixer.volume = master_volume(profile), use_options();  // they may have changed there
            if (!controls.load(argv[1], argv[2])) controls.load(argv[1], "bf1942");
            actx.last = 0;
            if (audio) SDL_PauseAudioDevice(audio, 0);
            const Uint32 away = online ? 0 : SDL_GetTicks() - from;
            start += away, next_at += next_at ? away : 0;
            last = SDL_GetPerformanceCounter(), look = false;
        }
        if (touch) {
            pad.size(static_cast<float>(W), static_cast<float>(H));
            const bool away = game.dead() || game.spawn.open;
            if (game.spawn.open) pad.release();
            if (pad.editing && pad.held("reset buttons")) pad.moved.clear();
            if (const bool h = pad.held("edit buttons"); (h && !std::exchange(player_input.was_held["edit buttons"], h)) || (pad.editing && away)) {
                if (pad.editing && !(std::ofstream(pad_file) << pad.layout())) std::printf("touch: %s not written\n", pad_file.c_str());
                pad.editing = !pad.editing;
            } else player_input.was_held["edit buttons"] = h;
            pad.buttons = touch_buttons(game.dead() ? "" : game.control_map(), pad.editing);
            mouse_x += pad.look()[0] * 720, mouse_y += pad.look()[1] * 720;  // a mouse count is a point of 720 lines
        }
        SDL_SetRelativeMouseMode((look || grab) && !game.spawn.open ? SDL_TRUE : SDL_FALSE);
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(now - last) / static_cast<float>(SDL_GetPerformanceFrequency());
        last = now;
        const Uint32 ticks = SDL_GetTicks(), passed = ticks - std::exchange(frame_at, ticks);
        const bool still = pad.editing && !online;  // the game waits while its buttons are moved; a server's does not
        if (still) start += passed, next_at += next_at ? passed : 0;
        const Uint8* k = SDL_GetKeyboardState(nullptr);
        if (live) {
            Uint32 buttons = touch ? 0 : SDL_GetMouseState(nullptr, nullptr);
            Controls::Down down = [&](const std::string& name) {
                if (name.rfind("button_", 0) == 0) {
                    constexpr int sdl[] = {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE, SDL_BUTTON_X1, SDL_BUTTON_X2};
                    const int b = std::atoi(name.c_str() + 7);
                    return b >= 0 && b < 5 && (buttons & SDL_BUTTON(sdl[b])) != 0;
                }
                if (name.rfind("axis_2", 0) == 0) return name.back() == '+' ? wheel > 0 : wheel < 0;
                SDL_Scancode c = scancode(name);
                return c != SDL_SCANCODE_UNKNOWN && k[c] != 0;
            };
            const std::string map = game.control_map();
            const float moved_by[2] = {mouse_x, mouse_y};
            GameInput in = player_input.read(map, down, pad, moved_by, dt, game.dead(), toggle_view, keys);
            if (!play.empty()) {  // view on foot: 0.004 rad per count at the default sensitivity (shortcut: ours, the original's degrees per count unread)
                // zoomed, slower by the field of view, as the original
                const float turn = 0.004f / 1.35f * controls.scale(map) * cam.fov, moved[2] = {mouse_x * turn, mouse_y * turn};
                Controls::Down none = [](const std::string&) { return false; };
                cam.yaw += controls.axis(map, "c_pimouselookx", none, moved);
                cam.pitch = std::clamp(cam.pitch - controls.axis(map, "c_pimouselooky", none, moved), -1.5f, 1.5f);
            }
            if (keys.next_seat) in.seat = game.next_seat();
            if (keys.map) game.big_map = !game.big_map;
            if (keys.menu && opt.spawn_screen) game.spawn.open = !game.spawn.open;
            if (game.spawn.open || game.dead()) {  // the number keys choose the kit
                if (in.select >= 0 && in.select < 5) game.spawn.kit = in.select;
                in.select = in.seat = -1;
            }
            // the click that closes the screen, or takes a weapon from the bar, is no shot
            fire_held = game.choose_weapon(in) || game.spawn.open || (fire_held && in.fire);
            if (fire_held) in.fire = in.alt_fire = false;
            const float t = static_cast<float>(SDL_GetTicks() - start) / 1000.0f;
            if (online) online->follow.step(online->view, online->link, game, in, t, dt);
            else if (!still) game.step(t, dt, in);
            pad.next_frame();
        } else {
            game.demo(sim_seconds);
        }
        game.pose();
        const Uint64 ph_game = SDL_GetPerformanceCounter();  // phases of this frame, for the timing line
        if (const int winner = game.hud_info().winner; shot.empty() && winner != std::exchange(ended, winner)) {
            end_music.reset();  // none in a draw (Mac client DebriefingMenu::debriefing)
            if (winner > 0) {
                end_music.emplace(argv[1], argv[2], winner == game.hud_info().team ? "game.setWinMusicFilename" : "game.setLoseMusicFilename");
                end_music->volume = music_volume(profile);
            }
        }
        if (rotate && shot.empty()) {  // shortcut: 10 s between rounds, the server's own delay is unread
            if (!next_at && game.hud_info().winner) next_at = SDL_GetTicks() + 10000;
            if (next_at && SDL_GetTicks() >= next_at) running = false, next = true;
        }
        // every 5 s: frame and audio timing, to tell a slow game loop from a starved audio device; the slowest frame's
        // own work split into game (input, step, pose), sound (lazy .wav loads) and drawing (lazy textures, swap)
        static float worst_work = 0, worst_ph[3] = {};
        {
            static float span = 0, worst_frame = 0;
            static int nframes = 0;
            span += dt, worst_frame = std::max(worst_frame, dt), ++nframes;
            if (span >= 5 && audio) {
                std::printf("timing: frames %.1f ms avg, %.1f worst (game %.0f, sound %.0f, draw %.0f); audio voices %zu, callback %.2f ms worst, gap %.1f ms worst (block %.1f ms)\n",
                            1000 * span / static_cast<float>(nframes), 1000 * worst_frame, worst_ph[0], worst_ph[1], worst_ph[2],
                            sounds.mixer.voices(), actx.worst_ms.load(), actx.worst_gap_ms.load(), 1000.0 * have.samples / have.freq);
                std::fflush(stdout);
                span = worst_frame = 0, nframes = 0, actx.worst_ms = 0, actx.worst_gap_ms = 0, worst_work = 0;
            }
        }
        if (audio) {
            Listener ear{{cam.x, cam.y, cam.z}, {std::cos(cam.yaw), 0, -std::sin(cam.yaw)}, {}};
            game.ear_velocity(ear.vel);
            sounds.mixer.listen(ear);
            float now_s = static_cast<float>(SDL_GetTicks() - start) / 1000.0f;
            for (auto& e : game.sounds) {
                if (!e.script.empty()) sounds.soldier(e.script, e.patch, e.pos, e.tmpl);
                else if (e.effect) sounds.effect(e.tmpl, e.pos);
                else if (e.reload) sounds.reload(e.tmpl, e.pos);
                else sounds.shot(e.tmpl, e.pos, e.source, now_s);
            }
            sounds.tick(now_s);
            std::vector<Sounds::Running> running;
            for (const Game::LoopSound& e : game.loop_sounds(dt))
                running.push_back({e.key, e.tmpl, {e.pos[0], e.pos[1], e.pos[2]}, e.control, e.speed, e.accel, e.patch, {e.vel[0], e.vel[1], e.vel[2]}, e.script, e.dive});
            sounds.loops(running);
        }

        const Uint64 ph_sound = SDL_GetPerformanceCounter();
        float speed = (k[SDL_SCANCODE_LSHIFT] ? 400.f : 60.f) * dt * !game.controls_camera();  // free camera
        float fx = std::sin(cam.yaw), fz = std::cos(cam.yaw);
        if (k[SDL_SCANCODE_W]) cam.x += fx * speed, cam.z += fz * speed;
        if (k[SDL_SCANCODE_S]) cam.x -= fx * speed, cam.z -= fz * speed;
        if (k[SDL_SCANCODE_D]) cam.x += fz * speed, cam.z -= fx * speed;
        if (k[SDL_SCANCODE_A]) cam.x -= fz * speed, cam.z += fx * speed;
        if (k[SDL_SCANCODE_E]) cam.y += speed;
        if (k[SDL_SCANCODE_Q]) cam.y -= speed;

        SDL_GL_GetDrawableSize(win, &W, &H);
        game.tracers(projectiles);
        // shortcut: the .baf frame rate is a guess; --shot renders at t = 1 s so captures are repeatable.
        float seconds = live ? static_cast<float>(SDL_GetTicks() - start) / 1000.0f : 1.0f;
        if (game.spawn.open && !picture.world_at_spawn) renderer.clear(W, H);
        else renderer.draw(scene, game.seen(), cam, W, H, seconds, show_collision, projectiles, game.soldiers, game.effect_sprites(), game.effect_meshes());
        if (has_font) {
            std::vector<HudQuad> panel;
            HudInfo hud = game.hud_info();
            std::copy(picture.crosshair, picture.crosshair + 3, hud.crosshair);
            hud.map_alpha = picture.map_alpha, hud.map_turn = picture.map_turns ? cam.yaw : 0;
            if (spawn_screen) {
                spawn_screen->board = spawn_screen->board && game.spawn.open;
                if (keys.scores || hud.winner || spawn_screen->board) {
                    hud.big_map = hud.big_map && keys.scores && !hud.spawn_open;
                    std::string name = argv[3];
                    std::replace(name.begin(), name.end(), '_', ' ');
                    panel = spawn_screen->scores(game, {name, online ? online->view.server_name : "", online ? online->address : ""}, point_x, point_y, clicked, seconds, W, H);
                } else if (game.spawn.open) panel = spawn_screen->frame(game, point_x, point_y, clicked, seconds, W, H);
            }
            std::vector<HudQuad> quads = hud_layout(font, hud, W, H);
            quads.insert(quads.end(), panel.begin(), panel.end());
            if (touch && !game.spawn.open && !hud.winner)
                for (const touch::Disc& d : pad.discs()) {
                    quads.push_back({d.x - d.r, d.y - d.r, d.r * 2, d.r * 2, 0, 0, 1, 1, {1, 1, 1, d.alpha}, "@disc"});
                    const float white[4] = {1, 1, 1, std::min(d.alpha + 0.3f, 1.0f)}, scale = static_cast<float>(H) / 480;
                    hud_text(font, d.label, d.x - text_width(font, d.label, scale) / 2, d.y - 4 * scale, scale, white, quads);
                }
#ifdef __ANDROID__  // a trial build: frames a second and memory, on the screen
            static float shown_for = 1;
            static int frames = 0;
            static std::string stats;
            shown_for += dt, ++frames;
            if (shown_for >= 1) {
                long pages = 0;
                if (std::ifstream in("/proc/self/statm"); in) in >> pages >> pages;
                stats = std::to_string(static_cast<int>(static_cast<float>(frames) / shown_for)) + " fps " + std::to_string(pages * sysconf(_SC_PAGESIZE) / 1048576) + " MB";
                shown_for = 0, frames = 0;
            }
            const float yellow[4] = {1, 1, 0, 1};
            hud_text(font, stats, static_cast<float>(W) * 0.3f, static_cast<float>(H) * 0.92f, static_cast<float>(H) / 360, yellow, quads);
#endif
            renderer.hud(quads, W, H, font.texture);
        }
        if (!shot.empty() && (!online || static_cast<float>(SDL_GetTicks() - began) >= sim_seconds * 1000)) {
            renderer.save_ppm(shot, W, H);
            running = false;
        }
        present(win);
        const Uint64 ph_end = SDL_GetPerformanceCounter();
        const float ms = 1000.0f / static_cast<float>(SDL_GetPerformanceFrequency());
        if (float work = static_cast<float>(ph_end - now) * ms; work > worst_work)
            worst_work = work, worst_ph[0] = static_cast<float>(ph_game - now) * ms, worst_ph[1] = static_cast<float>(ph_sound - ph_game) * ms,
            worst_ph[2] = static_cast<float>(ph_end - ph_sound) * ms;
    }
    return closed ? kClosed : next ? kNext : 0;
}

// --connect: waits for the server's level, plays it, and again with the next.
int play_online(int argc, char** argv, FromMenu* menu) {
    const std::string dir = argv[1], mod = argv[2];
    std::string to, password, name = Controls::player_name(argv[1], argv[2]);
    if (name.empty()) name = Controls::player_name(argv[1], "bf1942");
    if (name.empty()) name = "Player";
    int team = 0;
    std::vector<std::string> rest;  // for run()
    for (int i = 3; i < argc; ++i) {
        const bool more = i + 1 < argc;
        if (!std::strcmp(argv[i], "--connect") && more) to = argv[++i];
        else if (!std::strcmp(argv[i], "--name") && more) name = argv[++i];
        else if (!std::strcmp(argv[i], "--password") && more) password = argv[++i];
        else if (!std::strcmp(argv[i], "--team") && more) team = std::clamp(std::atoi(argv[++i]), 0, 2);
        else rest.push_back(argv[i]);
    }
    SDL_SetMainReady();
    Online online(dir, mod, to, password, name, team);
    std::printf("connecting to %s as %s\n", to.c_str(), name.c_str());
    for (;;) {
        while (!online.team()) {
            online.poll();
            if (online.link.state() == net::Client::Connected) online.view.send(online.link, net::Action{});
            SDL_PumpEvents();  // the last level's window is still open
            if (SDL_HasEvent(SDL_QUIT)) return kClosed;
            if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE]) return 0;
            SDL_Delay(33);
        }
        std::printf("the server plays %s (%s)\n", online.level.c_str(), online.mode.c_str());
        std::vector<std::string> args = {argv[0], dir, online.mod, online.level, "--play", std::to_string(online.team()), "--mode", online.mode};
        args.insert(args.end(), rest.begin(), rest.end());
        std::vector<char*> a;
        for (std::string& s : args) a.push_back(s.data());
        const int r = run(static_cast<int>(a.size()), a.data(), &online, menu);
        if (r != kNext) return r;
    }
}

// Opened with a double click: the launcher beside the program knows the game's folder, or asks for it, and can update.
// Started apart from this one, which ends: an update could not replace a program that runs.
bool launcher() {
#ifdef _WIN32
    std::wstring self(32768, L'\0');
    self.resize(GetModuleFileNameW(nullptr, self.data(), static_cast<DWORD>(self.size())));
    const std::filesystem::path bat = std::filesystem::path(self).replace_filename(L"play.bat");
    return std::filesystem::exists(bat) && reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", bat.c_str(), nullptr, bat.parent_path().c_str(), SW_SHOWNORMAL)) > 32;
#elif defined(__linux__) && !defined(__ANDROID__)
    std::error_code none;
    const std::filesystem::path sh = std::filesystem::read_symlink("/proc/self/exe", none).replace_filename("play.sh");
    if (!none && std::filesystem::exists(sh)) execl(sh.c_str(), sh.c_str(), static_cast<char*>(nullptr));
    return false;
#else
    return false;
#endif
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 1 && launcher()) return 0;
    struct Quit { ~Quit() { SDL_Quit(); } } quit;  // not std::atexit: the GL driver's own handlers would run first (Mesa d3d12 crashes)
#ifdef __ANDROID__  // nobody sees a phone's output: play.log beside the game's folder
    if (const char* dir = SDL_AndroidGetExternalStoragePath()) {
        const std::string log = std::string(dir) + "/play.log";
        if (std::freopen(log.c_str(), "w", stdout)) dup2(fileno(stdout), fileno(stderr));
    }
#endif
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // the phone's Back is Escape
    SDL_SetEventFilter([](void*, SDL_Event* e) {
        if ((e->type == SDL_KEYDOWN || e->type == SDL_KEYUP) && e->key.keysym.sym == SDLK_AC_BACK) e->key.keysym.sym = SDLK_ESCAPE, e->key.keysym.scancode = SDL_SCANCODE_ESCAPE;
        return 1;
    }, nullptr);
#endif
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // unbuffered: a log file or pipe sees each message as it happens
    try {
        if (argc >= 5 && std::any_of(argv + 3, argv + argc, [](const char* s) { return !std::strcmp(s, "--connect"); })) {
            const int r = play_online(argc, argv);
            return r == kClosed ? 0 : r;
        }
        const char* maplist = nullptr;
        int rounds = 1;  // dedicated server gameStatusEndGame: restarts the level while rounds are left, -1 for ever
        for (int i = 4; i + 1 < argc; ++i)
            if (!std::strcmp(argv[i], "--maplist")) maplist = argv[i + 1];
            else if (!std::strcmp(argv[i], "--rounds")) rounds = std::max(-1, std::atoi(argv[i + 1])), rounds = rounds == 0 ? 1 : rounds;
        if ((!maplist && rounds == 1) || argc < 4) {
            int r = run(argc, argv);
            return r == kNext || r == kClosed ? 0 : r;
        }
        // Without a map list the level given is the only entry (its --mode and mod as given).
        auto list = maplist ? read_maplist(maplist) : std::vector<std::array<std::string, 3>>{{argv[3], "", argv[2]}};
        if (list.empty()) throw std::runtime_error("map list has no level");
        size_t at = 0;
        for (size_t i = 0; i < list.size(); ++i)
            if (lower(list[i][0]) == lower(argv[3])) {
                at = i;
                break;
            }
        for (size_t failed = 0, left = static_cast<size_t>(std::max(rounds, 1));;) {
            std::vector<std::string> args(argv, argv + argc);
            args[2] = list[at][2], args[3] = list[at][0];
            if (!list[at][1].empty()) args.insert(args.end(), {"--mode", list[at][1]});  // the last --mode wins
            std::vector<char*> a;
            for (std::string& s : args) a.push_back(s.data());
            std::printf("map list: %s %s (%s)\n", list[at][0].c_str(), list[at][1].c_str(), list[at][2].c_str());
            int r;
            try {
                r = run(static_cast<int>(a.size()), a.data());
            } catch (const std::exception& e) {  // a level that does not load: on to the next, as long as one does
                std::fprintf(stderr, "error: %s\n", e.what());
                if (++failed >= list.size()) return 1;
                at = (at + 1) % list.size(), left = static_cast<size_t>(std::max(rounds, 1));
                continue;
            }
            if (r != kNext) return r == kClosed ? 0 : r;
            failed = 0;
            if (rounds == -1 || --left >= 1) continue;  // another round on this level
            at = (at + 1) % list.size(), left = static_cast<size_t>(std::max(rounds, 1));
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
