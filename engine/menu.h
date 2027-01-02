// The front end from its MemeFile tree: a walk that lays the menu out as quads and runs the actions of a clicked
// button. No GL: render.cpp draws the quads. Spec: docs/formats/meme.md (how the menus fit together)
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

#include "hud.h"
#include "meme.h"

namespace obf {

constexpr float kMenuW = 800, kMenuH = 600;  // the menus' coordinate space, stretched per axis to the window

// A .dif bitmap font (font/<name>.dif, text; its gray TGA beside it). Glyph rows: code, left bearing, width, right
// bearing, top above the baseline, then x0 y0 x1 y1 in the texture (x1, y1 exclusive). Read from the files; the
// kerning pairs after the glyphs are not used.
struct DifFont {
    struct Glyph {
        int left = 0, width = 0, right = 0, top = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    std::string texture;  // VFS path without extension
    int tex_w = 256, tex_h = 256, line = 0, ascent = 0;  // ascent: the tallest glyph's top
    std::array<Glyph, 256> glyphs{};  // by Latin-1 code
};
DifFont dif_parse(const std::string& text, const std::string& texture);  // throws std::runtime_error without a header

struct MenuInput {
    std::map<std::string, DifFont> fonts;                       // by .dif file name, lower case ("standard6.dif")
    const std::map<std::string, std::string>* words = nullptr;  // lexicon: BfLocaleStringData key -> text
    std::string version;                                     // written over everything, bottom right
    float mouse_x = -1, mouse_y = -1;                        // menu units
    bool click = false;                                      // left button pressed this frame
    bool down = false;                                       // and still held (a slider's drag)
    int wheel = 0;                                           // the wheel's turn this frame, up +: scrolls the list under the mouse
    float now = 0;                                           // seconds
    bool movie = false;                                      // the renderer has a picture of the movie asked for ("@movie")
    std::map<const MemeObject*, float> started;              // kept by menu_layout: timeout and variable action nodes' state,
                                                             // pointer in / out of event action nodes
    // Kept by menu_layout too: the last frame's time, the layers' screen transitions and the animations.
    float prev_now = -1;
    struct PathState {  // a PathNode: the screen shown and the one going out; phases -2 .. 1 (see menu.cpp)
        const MemeObject *shown = nullptr, *old = nullptr;
        float in = 1, out = 1, in_wait = 0, in_rate = 0, out_wait = 0, out_rate = 0;  // rates: 1 / seconds, 0 at once
        bool old_over = false;
    };
    std::map<const MemeObject*, PathState> paths;
    struct Anim {  // a BfAddSubEffectNode or BfAddSubNextEffectNode running
        bool fresh = true;
        float delay = 0, elapsed = 0, rate0 = 0, rate1 = 0;
    };
    std::map<const MemeObject*, Anim> anims;
    // The game's list boxes (BfNewListBoxNode) by their BfListBoxData's name: the game fills rows and scrolls (first);
    // a click on a row selects it and runs the box's focus_action. visible: rows that fit, set by menu_layout.
    struct List {
        std::vector<std::string> rows;
        int selected = -1, first = 0, visible = 0;
        float clicked = -10;                 // kept by menu_layout: when a row was last clicked, for a double click (select_action)
        std::vector<float> columns = {250};  // where the texts after each tab of a row start
        struct Look {
            std::string icon;  // 16 x 16 at the left, this much over and above the text's line
            float text[3] = {1, 1, 1}, back = 0;  // back: a black ground's alpha
            float icon_x = 0, icon_y = 11;
        };
        bool bar = true;                     // with its scroll bar
        std::vector<Look> looks;             // by row; none: as the state's colour
    };
    std::map<std::string, List> lists;
    std::string list;  // the one the arrow keys move, if it is drawn; else they move the first drawn
    // Typing, set by the caller each frame: the text typed (Latin-1) and the keys pressed as ButtonEvent button indices.
    // For an edit box: Cancel 2 for Esc, Leftwards 5, Rightwards 7, Home 9, End 10, Delete 14, Backspace 15, Enter 18.
    // Without one, for the screens: Back 3, Leftwards 5, Upwards 6, Rightwards 7, Downwards 8, PageUp 11, PageDown 12,
    // Delete 14, Tab 16, Enter 18.
    std::string typed;
    std::vector<int> keys;
    // Kept by menu_layout: the edit box (BfEditNode) a click focused, while it is drawn, and its caret (bytes in).
    const MemeObject* focus = nullptr;
    size_t caret = 0;
    std::string number;  // a number box's text while it is typed in
    // Kept by menu_layout: the slider or scroll bar dragged, and where in its cursor the mouse holds it.
    const MemeObject* drag = nullptr;
    float grab = 0;
};

struct MenuFrame {
    std::vector<HudQuad> quads;      // window pixels, in drawing order
    std::string movie;               // the BfBinkNode playing: its file, without .bik ("Movies/background")
    std::vector<std::string> calls;  // Function objects a click called (the game's side, not implemented)
};

// Lays out the tree from root (menu/Battlefield) for a w x h window, then runs the actions due: the hovered button's
// on a click, timeouts that ran out, finished animations. They switch screens (SetPathAction) and set variables for
// the next frame.
MenuFrame menu_layout(MemeObject* root, MenuInput& in, int w, int h);

// The patch of menu/menusound.ssc a game call such as "Sound/PlayMenuOk" plays (from the Mac client's BfMenu), -1 for
// other calls.
int menu_sound_patch(const std::string& call);

}  // namespace obf
