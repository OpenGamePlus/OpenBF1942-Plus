#include "menu.h"

#include "conscript.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace obf {

namespace {

constexpr int kMaxEval = 64;        // nesting of data expressions
constexpr int kMaxVisits = 200000;  // nodes painted per frame: named objects can make cycles
constexpr int kMaxNest = 1000;      // nested transforms and splits

// Event and button indices of TypeEvent / ButtonEvent: the names are the Mac client's (Event::name, Button::buttonName)
enum MenuEvent { kButtonPress = 1, kPointerIn = 9, kPointerOut = 10, kPreShow = 13, kPostShow = 14, kPreHide = 15, kPostHide = 16,
                 kPreWaitShow = 17, kPreWaitHide = 18 };
constexpr int kSelect = 1;  // the button a left click is (our reading)

double num(const MemeObject* o, int depth = 0);

std::string text(const MemeObject* o, const MenuInput& in, int depth = 0) {
    if (!o || depth > kMaxEval) return "";
    const std::string& c = o->cls;
    if (c == "WstringData" || c == "StringData") return o->str("value");
    if (c == "BfLocaleStringData") {  // string_id holds the lexicon key
        std::string key = text(o->obj("string_id"), in, depth + 1);
        if (in.words)
            if (auto it = in.words->find(key); it != in.words->end()) return it->second;
        return key;
    }
    if (c == "IndexDataData") {
        const MemeObject* list = o->obj("data");
        double i = num(o->obj("index"), depth + 1);
        if (list && list->fields.count("data_list") && i >= 0 && i < static_cast<double>(list->fields.at("data_list").list.size()))
            return text(list->fields.at("data_list").list[static_cast<size_t>(i)], in, depth + 1);
        return "";
    }
    if (c == "IntData" || c == "FloatData") {
        char b[32];
        std::snprintf(b, sizeof b, "%g", o->num("value"));
        return b;
    }
    return "";
}

bool is_string(const MemeObject* o) { return o && (o->cls == "StringData" || o->cls == "WstringData"); }

double num(const MemeObject* o, int depth) {
    if (!o || depth > kMaxEval) return 0;
    const std::string& c = o->cls;
    if (c == "BoolData" || c == "IntData" || c == "FloatData") return o->num("value");
    if (c == "StringData") return std::atof(o->str("value").c_str());
    if (c == "NotData") return num(o->obj("data"), depth + 1) == 0;
    if (c == "BfLocaleData") return num(o->obj("valid"), depth + 1);
    const MemeObject *a = o->obj("data_1"), *b = o->obj("data_2");
    if (c == "EqualData" || c == "NotEqualData") {
        bool eq = is_string(a) && is_string(b) ? a->str("value") == b->str("value") : num(a, depth + 1) == num(b, depth + 1);
        return eq == (c == "EqualData");
    }
    double x = num(a, depth + 1), y = num(b, depth + 1);
    if (c == "LessData") return x < y;
    if (c == "LessEqualData") return x <= y;
    if (c == "AndData") return x != 0 && y != 0;
    if (c == "OrData") return x != 0 || y != 0;
    if (c == "AddData") return x + y;
    if (c == "SubData") return x - y;
    if (c == "MulData") return x * y;
    if (c == "DivData") return y != 0 ? x / y : 0;
    if (c == "IndexDataData") {
        const MemeObject* list = o->obj("data");
        double i = num(o->obj("index"), depth + 1);
        if (list && list->fields.count("data_list") && i >= 0 && i < static_cast<double>(list->fields.at("data_list").list.size()))
            return num(list->fields.at("data_list").list[static_cast<size_t>(i)], depth + 1);
    }
    return 0;  // PointerXData, edit and list data, ...: the game's side
}

float numf(const MemeObject* o) { return static_cast<float>(num(o)); }

struct Painter {
    MenuInput& in;
    float sx, sy;  // menu units -> window pixels
    MenuFrame out;
    std::vector<MemeObject*> due;  // actions to run after the walk
    int visits = 0;
    float dt = 0;             // seconds since the last frame
    bool focus_seen = false;  // the focused edit box was drawn

    struct State {
        float x = 0, y = 0, w = kMenuW, h = kMenuH;  // the rectangle of the enclosing transform, menu units
        float rgba[4] = {1, 1, 1, 1};
    };

    void picture(const std::string& path, const State& s) {
        HudQuad q{s.x * sx, s.y * sy, s.w * sx, s.h * sy, 0, 0, 1, 1, {s.rgba[0], s.rgba[1], s.rgba[2], s.rgba[3]}};
        if (path.empty()) q.u0 = -1;  // no picture: the rectangle in the current colour
        else q.tex = menu_texture(path);
        out.quads.push_back(q);
    }

    const DifFont* font(std::string name) const {
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        auto it = in.fonts.find(name);
        return it == in.fonts.end() ? nullptr : &it->second;
    }

    static float width(const std::string& str, const DifFont& f) {
        float w = 0;
        for (unsigned char c : str) w += static_cast<float>(f.glyphs[c].left + f.glyphs[c].width + f.glyphs[c].right);
        return w;
    }

    // str in a .dif font at the top of the rectangle; align: the style's class (left for others); room: the letter that
    // crosses it is the last
    void label(const std::string& str, const std::string& name, const std::string& align, const State& s, float room = 1e6f) {
        const DifFont* fp = font(name);
        if (str.empty() || !fp) return;
        const DifFont& f = *fp;
        const float w = width(str, f);
        float x = s.x;
        if (align == "CenterAlignedStyle" || align == "BfCenterStyle") x += (s.w - w) / 2;
        else if (align == "RightAlignedStyle") x += s.w - w;
        const float tw = static_cast<float>(f.tex_w), th = static_cast<float>(f.tex_h);
        const float end = x + room;
        for (unsigned char ch : str) {
            if (x > end) break;
            const DifFont::Glyph& g = f.glyphs[ch];
            if (ch != ' ' && g.x1 > g.x0 && g.y1 > g.y0) {  // the space's glyph is a texel of the image's corner
                float gx = x + static_cast<float>(g.left), gy = s.y + static_cast<float>(f.ascent - g.top);
                // on whole pixels, or the filter blurs it (Mac client Style::offsetRect)
                out.quads.push_back({std::floor(gx * sx + 0.5f), std::floor(gy * sy + 0.5f), static_cast<float>(g.x1 - g.x0) * sx, static_cast<float>(g.y1 - g.y0) * sy,
                                     static_cast<float>(g.x0) / tw, static_cast<float>(g.y0) / th, static_cast<float>(g.x1) / tw,
                                     static_cast<float>(g.y1) / th, {s.rgba[0], s.rgba[1], s.rgba[2], s.rgba[3]}, f.texture});
            }
            x += static_cast<float>(g.left + g.width + g.right);
        }
    }

    // A text broken at its blanks and line ends to fit the rectangle's width, as far as its height goes (Mac client
    // BfStyle, BfStyle2 and BfCenterStyle ::onPaint: lines 1.5, 1.25 and 1.5 font heights apart).
    void paragraph(const std::string& str, const std::string& name, const std::string& style, State s) {
        const DifFont* f = font(name);
        if (!f) return;
        const float step = static_cast<float>(f->ascent) * (style == "BfStyle2" ? 1.25f : 1.5f), bottom = s.y + s.h;
        std::string line;
        const auto put = [&] { label(line, name, style, s), line.clear(), s.y += step; };
        for (size_t at = 0; at < str.size() && s.y + static_cast<float>(f->ascent) < bottom;) {
            if (str[at] == '\n' || str[at] == '\r') {
                at += str[at] == '\r' && at + 1 < str.size() && str[at + 1] == '\n' ? 2 : 1, put();
                continue;
            }
            const size_t end = std::min(str.find_first_of(" \r\n", at + 1), str.size());  // a word, with the blank before it
            std::string word = str.substr(at, end - at);
            if (!line.empty() && width(line + word, *f) >= s.w) put(), word.erase(0, word[0] == ' ' ? 1 : 0);
            line += word, at = end;
        }
        if (!line.empty() && s.y + static_cast<float>(f->ascent) < bottom) put();
    }

    void effect(const MemeObject* e, State& s) {
        if (!e) return;
        float m[4] = {1, 1, 1, 1};
        if (e->cls == "ColorEffect") {
            const char* k[4] = {"red", "green", "blue", "alpha"};
            for (int i = 0; i < 4; ++i) m[i] = static_cast<float>(e->num(k[i]));
        } else if (e->cls == "VariableColorEffect") {
            const char* k[4] = {"red", "green", "blue", "alpha"};
            for (int i = 0; i < 4; ++i) m[i] = numf(e->obj(k[i]));
        } else if (e->cls == "BfMultiplyColorEffect2") {
            m[3] = numf(e->obj("alpha"));
        }  // shortcut: rotation, alpha fade and blend effects are not applied
        for (int i = 0; i < 4; ++i) s.rgba[i] *= m[i];
    }

    bool hover(const State& s, float w, float h) const {
        return in.mouse_x >= s.x && in.mouse_x < s.x + w && in.mouse_y >= s.y && in.mouse_y < s.y + h;
    }

    // The game's list in the rectangle (Mac client BfNewListBoxNode::onPaint, onButtonPress; the numbers are the
    // executable's): the ground, a frame under a heading's height, the rows from there on with the selected one on
    // select_color, and the scroll bar, 25 down from the top.
    void list_box(const MemeObject* n, const State& s) {
        const auto f = [&](const char* k) { return static_cast<float>(n->num(k)); };
        const auto bar = [&](float x, float y, float w, float h, const std::string& colour) {
            State b = s;
            b.x = s.x + x, b.y = s.y + y, b.w = w, b.h = h;
            const char* k[4] = {"_red", "_green", "_blue", "_alpha"};
            if (!colour.empty())
                for (int c = 0; c < 4; ++c) b.rgba[c] *= f((colour + k[c]).c_str());
            if (b.rgba[3] > 0) picture("", b);
        };
        const float rh = f("row_height"), sw = f("scrollbar_width"), off = f("scrollbar_offset_from_border");
        bar(0, 0, s.w, s.h, "background_color");
        if (n->num("border_or_not") != 0) {
            bar(0, rh, s.w, 2, "frame_color"), bar(0, s.h - rh, s.w, 2, "frame_color");
            bar(0, rh + 2, 2, s.h - 2 * rh - 2, "frame_color"), bar(s.w - 2, rh + 2, 2, s.h - 2 * rh - 2, "frame_color");
        }
        const MemeObject* data = n->obj("listbox_data");
        auto it = data ? in.lists.find(data->name) : in.lists.end();
        if (it == in.lists.end() || rh <= 0) return;
        MenuInput::List& l = it->second;
        const int total = static_cast<int>(l.rows.size());
        l.visible = std::max(0, static_cast<int>(s.h / rh) - 2);
        const float mx = in.mouse_x - s.x, my = in.mouse_y - s.y;  // the mouse in the box
        const bool inside = mx >= 0 && mx < s.w && my >= 0 && my < s.h;
        if (inside) l.first -= in.wheel;
        const int more = std::max(0, total - l.visible);
        const float bar_x = s.w - off - sw, top = 25, room = s.h - top;
        const float bar_h = more ? std::max(4.0f, (room - 2 * rh) * static_cast<float>(l.visible) / static_cast<float>(total)) : room - 1.5f * rh - 5;
        const float track = s.h - bar_h - 52;
        const auto bar_y = [&] { return top + (more ? track * static_cast<float>(l.first) / static_cast<float>(more) : 0); };
        l.first = std::clamp(l.first, 0, more);
        if (in.click && inside && my >= 2 * rh - 2 && my <= s.h - 2 * rh + 2 && mx >= bar_x - 4 && mx <= s.w - off + 4) {
            if (my < bar_y()) l.first -= l.visible;
            else if (my > bar_y() + bar_h) l.first += l.visible;
            else in.drag = n, in.grab = my - bar_y();
        } else if (in.click && inside && total && n->num("isselectable") != 0 && mx < bar_x - 4 - off && my > 2 * rh - 12 && my < s.h - 2 * rh + 12) {
            const int row = std::clamp(l.first + static_cast<int>((my - rh) / rh), 0, total - 1);  // under the last row: the last
            const bool twice = row == l.selected && in.now - l.clicked < 0.5f;  // half a second: ours
            in.list = data->name;
            l.selected = row, l.clicked = twice ? -10 : in.now;
            if (const char* what = twice ? "select_action" : "focus_action"; n->obj(what)) due.push_back(n->obj(what));
        }
        if (in.drag == n && track > 0) l.first = static_cast<int>(std::lround((my - in.grab - top) / track * static_cast<float>(more)));
        l.first = std::clamp(l.first, 0, more);
        if (l.bar && total) bar(bar_x, bar_y(), sw, bar_h, "");
        State r = s;
        r.h = rh;
        for (int i = 0; i < l.visible && l.first + i < total; ++i) {
            r.y = s.y + static_cast<float>(i + 1) * rh;
            if (l.first + i == l.selected && n->num("isselectable") != 0) bar(2, static_cast<float>(i + 1) * rh + 2, s.w - 6 - sw - 2 * off, rh, "select_color");
            // Cells start 10 in, on a baseline two rows down for the first; each ends 20 before the next, the last 50
            // before the right side, or with the letter that crosses that
            State t = r;
            t.x += 10, t.y += rh;
            if (const size_t at = static_cast<size_t>(l.first + i); at < l.looks.size()) {
                const MenuInput::List::Look& look = l.looks[at];
                State p = t;
                p.y -= 11, p.w = s.w - 20, p.h = 16;
                p.rgba[0] = p.rgba[1] = p.rgba[2] = 0, p.rgba[3] = look.back;
                if (look.back > 0) picture("", p);
                p.rgba[0] = p.rgba[1] = p.rgba[2] = p.rgba[3] = 1, p.w = 16;
                p.x += look.icon_x, p.y += 11 - look.icon_y;
                if (!look.icon.empty()) picture(look.icon, p);
                std::copy(look.text, look.text + 3, t.rgba);
            }
            if (const DifFont* face = font(n->str("font"))) t.y -= static_cast<float>(face->ascent);
            std::istringstream row(l.rows[static_cast<size_t>(l.first + i)]);
            const float left = t.x;  // columns are offsets from it (Mac client: addColumn(250) for the profile list's second)
            std::string cell;
            for (size_t c = 0; std::getline(row, cell, '\t') && c <= l.columns.size(); ++c) {
                const float x = c ? l.columns[c - 1] : 0, end = c < l.columns.size() ? l.columns[c] : s.w - 30;
                t.x = left + x;
                label(cell, n->str("font"), "", t, end - x - 20);
            }
        }
    }

    // A chain of nodes: each changes the state for the rest of the chain (cull, colour, translation) or draws and
    // goes on; transforms and splits paint their own subtree with a copy of the state.
    void paint(const MemeObject* n, State s, int depth = 0) {
        if (depth > kMaxNest) return;
        for (; n && !n->cls.empty(); n = n->obj("next_node")) {
            if (++visits > kMaxVisits) return;
            const std::string& c = n->cls;
            if (c == "TransformNode" || c == "BfTransformNode" || c == "BfTransformNodeSize") {
                State t = s;
                bool fx = c == "TransformNode" || c == "BfTransformNodeSize", fw = c != "BfTransformNodeSize";
                t.x += fx ? static_cast<float>(n->num("x")) : numf(n->obj("x"));
                t.y += fx ? static_cast<float>(n->num("y")) : numf(n->obj("y"));
                t.w = fw ? static_cast<float>(n->num("width")) : numf(n->obj("width"));
                t.h = fw ? static_cast<float>(n->num("height")) : numf(n->obj("height"));
                paint(n->obj("transformed_node"), t, depth + 1);
            } else if (c == "PathNode") {  // its next node is its screen
                path(n, s, depth);
                return;
            } else if (c == "CullEventActionNode" || c == "CullVariableAndEventActionNode") {
                pointer(n, s);
            } else if (c == "SplitNode") {
                paint(n->obj("split_node"), s, depth + 1);
            } else if (c == "TranslateNode") {
                s.x += numf(n->obj("x")), s.y += numf(n->obj("y"));
            } else if (c == "CullNode") {
                if (n->obj("data") && num(n->obj("data")) == 0) return;
            } else if (c == "EffectNode" || c == "VariableEffectNode") {
                effect(n->obj("effect"), s);
            } else if (c == "PictureNode") {
                picture(n->str("picture"), s);
            } else if (c == "VariablePictureNode") {
                picture(text(n->obj("first_part"), in) + text(n->obj("middle_part"), in) + text(n->obj("last_part"), in), s);
            } else if (c == "BfVariablePictureFillNode") {  // the second picture over the first, as far as the data goes
                const double most = num(n->obj("maximum_value"));
                if (most <= 0) continue;
                picture(n->str("picture"), s);
                picture(n->str("fill_picture"), s);
                HudQuad& q = out.quads.back();
                const float part = std::clamp(static_cast<float>(num(n->obj("data")) / most), 0.0f, 1.0f);
                if (n->num("horizontal_align") != 0) q.w *= part, q.u1 = part;  // shortcut: from the left only, all the menus' own bars need
                else q.y += q.h * (1 - part), q.h *= part, q.v0 = 1 - part;
            } else if (c == "BfBinkNode") {  // its still while it does not play (Mac client onPaint)
                if (num(n->obj("play")) != 0) out.movie = text(n->obj("bink_filename"), in);
                picture(text(n->obj("background_picture"), in), s);
                if (!out.movie.empty() && in.movie) out.quads.back().tex = "@movie", out.quads.back().u0 = 0;
            } else if (c == "TextNode" || c == "BfTextNode") {
                if (const MemeObject* style = n->obj("style")) {
                    const std::string str = text(n->obj("string"), in), &how = style->cls;
                    if (how == "BfStyle" || how == "BfStyle2" || how == "BfCenterStyle") paragraph(str, style->str("font_handle"), how, s);
                    else label(str, style->str("font_handle"), how, s);
                }
            } else if (c == "BfEditNode" || c == "BfEditNodeInt") {
                edit_box(n, s);
            } else if (c == "BfButtonNode" || c == "BfNavigationButtonNode") {
                bool over = hover(s, static_cast<float>(n->num("width")), static_cast<float>(n->num("height")));
                std::string pic = n->str("picture");
                if (c == "BfNavigationButtonNode" && n->obj("current_clicked_index") && num(n->obj("current_clicked_index")) == n->num("index") &&
                    !n->str("clicked_picture").empty())
                    pic = n->str("clicked_picture");
                MemeObject* lit = c == "BfNavigationButtonNode" ? n->obj("current_mouseover_index") : nullptr;  // the arrow keys move it too
                if (lit && lit->fields.count("value")) {
                    float& was = in.started.emplace(n, 0.0f).first->second;
                    double& at = lit->fields["value"].num;
                    if (over && was == 0) at = n->num("index");
                    else if (!over && was != 0 && at == n->num("index")) at = 0;
                    was = over ? 1.0f : 0.0f;
                    if (at == n->num("index")) pic = n->str("mouse_over_picture").empty() ? pic : n->str("mouse_over_picture");
                }
                if (over && !n->str("mouse_over_picture").empty()) pic = n->str("mouse_over_picture");
                picture(pic, s);
                if (over && in.click) {
                    if (MemeObject* i = n->obj("current_clicked_index"); i && i->fields.count("value")) i->fields["value"].num = n->num("index");
                    if (n->obj("action")) due.push_back(n->obj("action"));
                }
            } else if (c == "CullVariableActionNode") {  // its action when the variable turns true (edge: our reading)
                bool on = num(n->obj("variable")) != 0;
                float& was = in.started.emplace(n, 0.0f).first->second;
                if (on && was == 0) due.push_back(n->obj("action"));
                was = on ? 1.0f : 0.0f;
            } else if (c == "TimeoutActionNode") {  // its action once, timeout_time seconds after it is first reached
                auto [it, fresh] = in.started.emplace(n, in.now);
                if (!fresh && it->second >= 0 && in.now - it->second >= static_cast<float>(n->num("timeout_time")))
                    due.push_back(n->obj("action")), it->second = -1;
            } else if (c == "BfAddSubEffectNode" || c == "BfAddSubNextEffectNode") {
                animate(n);
            } else if (c == "BfNewListBoxNode") {
                list_box(n, s);
            } else if (c == "BfSliderNode" || c == "BfFixedSliderNode") {
                slider(n, s, depth);
            }  // other nodes draw nothing here and go on
        }
    }

    // A slider's cursor over the rectangle, number_visible units of its range wide. A press beside it moves it towards
    // the mouse a width at a time, then it follows until the button is up; the value is rounded for whole numbers
    // (IntData::set), up to the next interval in a fixed slider, and kept in the range. (The Mac client's
    // BfSliderNode::onButtonPress, onUpdate, alignValue; BfFixedSliderNode::onUpdate.)
    void slider(const MemeObject* n, const State& s, int depth) {
        MemeObject* data = n->obj("data");
        const float lo = static_cast<float>(n->num("minimum_value")), hi = static_cast<float>(n->num("maximum_value"));
        if (!data || !data->fields.count("value") || hi <= lo) return;
        double& v = data->fields["value"].num;
        const float cw = static_cast<float>(n->num("number_visible")) * s.w / (hi - lo), room = s.w - cw;
        if (cw <= 0 || room <= 0) return;
        v = std::clamp(v, static_cast<double>(lo), static_cast<double>(hi));
        float at = room * (static_cast<float>(v) - lo) / (hi - lo);
        const float mouse = std::clamp(in.mouse_x - s.x, 0.0f, s.w);
        if (in.click && hover(s, s.w, s.h)) {
            while (mouse < at) at = std::max(0.0f, at - cw);
            while (mouse > at + cw && at < room) at = std::min(room, at + cw);
            in.drag = n, in.grab = mouse - at;
        }
        if (in.drag == n) {
            at = std::clamp(mouse - in.grab, 0.0f, room);
            v = lo + at / room * (hi - lo);
            if (data->cls == "IntData") v = std::round(v);
            if (double step = n->num("interval"); step > 0) v = std::ceil(v / step) * step;
            v = std::clamp(v, static_cast<double>(lo), static_cast<double>(hi));
        }
        State c = s;
        c.x += at, c.w = cw;
        paint(n->obj("cursor_node"), c, depth + 1);
    }

    // An edit box shows its string. A click in the enclosing rectangle focuses a BfEditNode, one outside ends it; while
    // focused it takes the typed text (up to max_characters, 0: no limit) and the edit keys at its caret, Enter runs
    // select_action and ends, Esc ends, and a caret blinks (0.4 s on, 0.4 off). Mac client BfEditNode::onButtonPress,
    // onUnicodePress, onUpdate. A BfEditNodeInt takes digits, its number held within min_value and max_value.
    // shortcut: the caret goes to the end on a click, not under the pointer.
    void edit_box(const MemeObject* n, const State& s) {
        const bool whole = n->cls == "BfEditNodeInt";
        MemeObject* data = n->obj(whole ? "int" : "string");
        if (whole ? data && data->fields.count("value") : is_string(data)) {
            std::string& v = whole ? in.number : data->fields["value"].str;
            if (in.click && hover(s, s.w, s.h)) {
                if (in.focus != n) {
                    if (whole) v = std::to_string(static_cast<long>(num(data)));
                    in.focus = n, in.caret = v.size();
                }
            } else if (in.click && in.focus == n) in.focus = nullptr;
            if (in.focus == n) {
                focus_seen = true;
                in.caret = std::min(in.caret, v.size());
                const double max = whole ? static_cast<double>(std::to_string(static_cast<long>(n->num("max_value"))).size()) : n->num("max_characters");
                for (unsigned char ch : in.typed)
                    if ((whole ? ch >= '0' && ch <= '9' : ch >= ' ' && ch != 127) && (max <= 0 || static_cast<double>(v.size()) < max)) v.insert(in.caret++, 1, static_cast<char>(ch));
                for (int k : in.keys) {
                    if (k == 15 && in.caret > 0) v.erase(--in.caret, 1);
                    else if (k == 14 && in.caret < v.size()) v.erase(in.caret, 1);
                    else if (k == 5 && in.caret > 0) --in.caret;
                    else if (k == 7 && in.caret < v.size()) ++in.caret;
                    else if (k == 9) in.caret = 0;
                    else if (k == 10) in.caret = v.size();
                    else if (k == 18 || k == 2) {
                        if (k == 18 && n->obj("select_action")) due.push_back(n->obj("select_action"));
                        in.focus = nullptr;
                        break;
                    }
                }
                if (whole) {
                    MemeObject::Value& to = data->fields["value"];
                    to.num = std::clamp(std::atof(v.c_str()), std::min(n->num("min_value"), n->num("max_value")), n->num("max_value"));
                    if (data->cls == "StringData") to.str = std::to_string(static_cast<long>(to.num));  // CREATE GAME's start delay
                }
            }
        }
        label(whole && in.focus == n ? in.number : whole ? std::to_string(static_cast<long>(num(data))) : text(data, in), n->str("font"), "", s);
        const DifFont* f = font(n->str("font"));
        if (in.focus == n && f && std::fmod(in.now, 0.8f) < 0.4f) {
            State c = s;
            c.x += width((whole ? in.number : data->str("value")).substr(0, in.caret), *f), c.w = 1, c.h = static_cast<float>(f->line > 0 ? f->line : f->ascent);
            picture("", c);
        }
    }

    static bool matches(const MemeObject* e, int type, int button) {
        if (!e) return false;
        if (e->cls == "TypeEvent") return e->num("event_type") == type;  // any button
        if (e->cls == "ButtonEvent" || e->cls == "ExtendedButtonEvent") return e->num("event_type") == type && e->num("button_type") == button;
        return false;
    }

    // An event action node runs its action on a matching event (and, with a variable, while it is true).
    void fire(const MemeObject* n, int type, int button) {
        if (!matches(n->obj("event"), type, button)) return;
        if (n->cls == "CullVariableAndEventActionNode" && n->obj("variable") && num(n->obj("variable")) == 0) return;
        if (MemeObject* a = n->obj("action")) due.push_back(a);
    }

    // Pointer events in the rectangle of the enclosing transform (our reading): in, out, and a left click as a press
    // of Select.
    void pointer(const MemeObject* n, const State& s) {
        bool inside = hover(s, s.w, s.h);
        float& was = in.started.emplace(n, 0.0f).first->second;
        if (inside != (was != 0)) fire(n, inside ? kPointerIn : kPointerOut, 0);
        was = inside ? 1.0f : 0.0f;
        if (inside && in.click) fire(n, kButtonPress, kSelect);
    }

    // An event to a screen: every event action node of its tree that the event matches (culled parts left out).
    void send(const MemeObject* n, int type, int depth = 0) {
        if (depth > kMaxNest) return;
        for (; n && !n->cls.empty(); n = n->obj("next_node")) {
            if (++visits > kMaxVisits) return;
            if (n->cls == "CullNode" && n->obj("data") && num(n->obj("data")) == 0) return;
            if (n->cls == "CullEventActionNode" || n->cls == "CullVariableAndEventActionNode") fire(n, type, 0);
            send(n->obj("transformed_node"), type, depth + 1);
            send(n->obj("split_node"), type, depth + 1);
        }
    }

    // A key: the first node that takes it keeps it from the rest, what is drawn last asked first. So a question's
    // AnyKeyEvent with its RemoveEventAction holds the keys back from the screen under it. (The Mac client's
    // ButtonPressIterator; it goes in the drawing order, by what was read of it, and the questions would hold nothing back.)
    // TypeEvents, the buttons' sounds, are the pointer's alone: ours.
    std::vector<const MemeObject*> boxes = {};  // the lists met, last drawn first
    bool press(const MemeObject* n, int button, int depth = 0) {
        if (!n || n->cls.empty() || depth > kMaxNest || ++visits > kMaxVisits) return false;
        if (n->cls == "CullNode" && n->obj("data") && num(n->obj("data")) == 0) return false;
        if (press(n->obj("next_node"), button, depth + 1) || press(n->obj("transformed_node"), button, depth + 1) || press(n->obj("split_node"), button, depth + 1)) return true;
        if (n->cls == "BfNewListBoxNode" && n->num("isselectable") != 0) boxes.push_back(n);
        const MemeObject* e = n->cls == "CullEventActionNode" || n->cls == "CullVariableAndEventActionNode" ? n->obj("event") : nullptr;
        if (!e || e->num("event_type") != kButtonPress || e->cls == "TypeEvent" || !(e->cls == "AnyKeyEvent" || matches(e, kButtonPress, button))) return false;
        if (n->obj("variable") && num(n->obj("variable")) == 0) return false;
        if (n->obj("action")) due.push_back(n->obj("action"));
        return true;
    }

    // A key no screen wanted: the arrows and page keys go through a list's rows.
    void move_list(int button) {
        const int by = button == 6 ? -1 : button == 8 ? 1 : button == 11 ? -10000 : button == 12 ? 10000 : 0;  // a page, below
        const MemeObject* box = nullptr;
        for (const MemeObject* n : boxes)
            if (const MemeObject* data = n->obj("listbox_data"); data && in.lists.count(data->name) && !(box && box->obj("listbox_data")->name == in.list)) box = n;
        if (!by || !box) return;
        MenuInput::List& l = in.lists[box->obj("listbox_data")->name];
        const int to = std::clamp(l.selected + std::clamp(by, -std::max(1, l.visible), std::max(1, l.visible)), 0, static_cast<int>(l.rows.size()) - 1);
        if (l.rows.empty() || to == l.selected) return;
        l.selected = to, l.first = std::clamp(l.first, to - std::max(1, l.visible) + 1, to);
        if (box->obj("focus_action")) due.push_back(box->obj("focus_action"));
    }

    // A screen's way in (show events) or out (hide events). Phase -2: not begun; -1 .. 0: waiting; 0 .. 1: fading;
    // 1: done. Returns true when it ends this frame. (The Mac client's PathNode::iterateUpdate.)
    bool advance(float& ph, float wait, float rate, const MemeObject* screen, int e_wait, int e_pre, int e_post) {
        if (ph >= 1) return false;
        if (ph < 0) {
            if (ph < -1) ph = -1, send(screen, e_wait);
            ph = wait > 0 ? ph + dt * wait : 0;
            if (ph >= 0) send(screen, e_pre);
            if (wait > 0) return false;  // a timed wait: the fade begins on the next frame
        }
        ph = rate > 0 ? ph + dt * rate : 1;
        if (ph < 1) return false;
        send(screen, e_post);
        return true;
    }

    // The events a screen has not had yet, when a new switch cuts its way in or out short.
    void flush(const MemeObject* screen, float& ph, int e_wait, int e_pre, int e_post) {
        if (!screen) return;
        if (ph < -1) send(screen, e_wait);
        if (ph < 0) send(screen, e_pre);
        if (ph < 1) send(screen, e_post);
        ph = 1;
    }

    // A layer (PathNode) draws its screen. After a SetPathAction switched it, the old screen fades out and the new one
    // in over the action's times, each after its wait, with their hide and show events.
    void path(const MemeObject* n, const State& s, int depth) {
        const MemeObject* cur = n->obj("next_node");
        auto [it, fresh] = in.paths.try_emplace(n);
        MenuInput::PathState& p = it->second;
        if (fresh) p.shown = cur;  // the screen it was loaded with: no events
        if (p.shown != cur) {
            flush(p.old, p.out, kPreWaitHide, kPreHide, kPostHide);
            flush(p.shown, p.in, kPreWaitShow, kPreShow, kPostShow);
            p.old = p.shown, p.out = -2, p.in = cur ? -2.0f : 1.0f, p.shown = cur;
            const MemeObject* a = n->obj("set_by");  // the SetPathAction (run() records it)
            auto rate = [&](const char* f) {
                float t = a ? std::fabs(static_cast<float>(a->num(f))) : 0.0f;
                return t > 0 ? 1 / t : 0.0f;
            };
            p.in_wait = rate("in_wait_time"), p.in_rate = rate("in_time"), p.out_wait = rate("out_wait_time"), p.out_rate = rate("out_time");
            p.old_over = a && a->num("paint_outnode_over_innode") != 0;
        }
        if (p.old && advance(p.out, p.out_wait, p.out_rate, p.old, kPreWaitHide, kPreHide, kPostHide)) p.old = nullptr;
        if (p.shown) advance(p.in, p.in_wait, p.in_rate, p.shown, kPreWaitShow, kPreShow, kPostShow);
        State o = s, i = s;  // the fades multiply the alpha (unverified: the Mac client scales an effect value by the phase)
        o.rgba[3] *= 1 - std::clamp(p.out, 0.0f, 1.0f);
        i.rgba[3] *= std::clamp(p.in, 0.0f, 1.0f);
        if (p.old && !p.old_over) paint(p.old, o, depth + 1);
        if (p.in > 0) paint(cur, i, depth + 1);
        if (p.old && p.old_over) paint(p.old, o, depth + 1);
    }

    // BfAddSubEffectNode / BfAddSubNextEffectNode, while go is true: after delay seconds, moves value to end_value,
    // start_percentage of the way at an even speed over start_time and the rest over end_time; then sets go false and
    // runs next_action. (The Mac client's onUpdate.)
    void animate(const MemeObject* n) {
        MemeObject *v = n->obj("value"), *go = n->obj("go");
        const MemeObject *end = n->obj("end_value"), *t0 = n->obj("start_time"), *t1 = n->obj("end_time");
        if (!v || !go || !end || !t0 || !t1 || !v->fields.count("value")) return;
        MenuInput::Anim& a = in.anims[n];
        if (num(go) == 0) {
            a = {};
            return;
        }
        if (a.fresh) {
            float d = numf(end) - numf(v), d0 = d * numf(n->obj("start_percentage"));
            a.rate0 = numf(t0) > 0 ? d0 / numf(t0) : 0, a.rate1 = numf(t1) > 0 ? (d - d0) / numf(t1) : 0;
            a.delay = numf(n->obj("delay")), a.elapsed = 0, a.fresh = false;
        }
        if (a.delay > 0.01f) {
            a.delay -= dt;
            return;
        }
        a.elapsed += dt;
        float rate = a.rate0;
        if (a.elapsed >= numf(t0)) {
            if (a.elapsed >= numf(t0) + numf(t1)) {
                v->fields["value"].num = num(end);
                if (go->fields.count("value")) go->fields["value"].num = 0;
                if (MemeObject* next = n->obj("next_action")) due.push_back(next);
                return;
            }
            rate = a.rate1;
        }
        v->fields["value"].num += static_cast<double>(dt * rate);
    }
};

void run(MemeObject* a, const MenuInput& in, std::vector<std::string>& calls, int depth = 0) {
    if (!a || depth > kMaxEval) return;
    const std::string& c = a->cls;
    if (c == "ActionListAction") {
        for (MemeObject* k : a->fields["action_list"].list) run(k, in, calls, depth + 1);
    } else if (c == "SplitAction") {
        run(a->obj("action_1"), in, calls, depth + 1), run(a->obj("action_2"), in, calls, depth + 1);
    } else if (c == "SetPathAction") {  // the layer (a PathNode) shows the destination screen
        if (MemeObject* path = a->obj("path_node"); path && !path->cls.empty())
            path->fields["next_node"].obj = a->obj("destination_node"), path->fields["set_by"].obj = a;  // set_by: its times
    } else if (c == "SetVariableAction" || c == "SetStringAction") {
        MemeObject *var = a->obj("variable"), *data = a->obj("data");
        if (var && data && var->fields.count("value")) {
            MemeObject::Value& v = var->fields["value"];
            if (is_string(var)) v.str = data->str("value");
            else if (data->cls == "PointerXData") v.num = std::floor(in.mouse_x - kMenuW / 2);  // from the middle: unverified, by where the menus put things
            else if (data->cls == "PointerYData") v.num = std::floor(in.mouse_y - kMenuH / 2);
            else v.num = num(data);
        }
    } else if (c == "ToggleVariableAction") {
        if (MemeObject* var = a->obj("variable"); var && var->fields.count("value")) var->fields["value"].num = var->num("value") == 0;
    } else if (c == "CallFunctionAction") {
        if (MemeObject* f = a->obj("function")) calls.push_back(f->name);
    }
}

}  // namespace

MenuFrame menu_layout(MemeObject* root, MenuInput& in, int w, int h) {
    float dt = in.prev_now < 0 ? 0.0f : std::max(0.0f, in.now - in.prev_now);
    in.prev_now = in.now;
    Painter p{in, static_cast<float>(w) / kMenuW, static_cast<float>(h) / kMenuH, {}, {}, 0, dt};
    if (!in.down && !in.click) in.drag = nullptr;
    const bool typing = in.focus != nullptr;
    p.paint(root, {});
    p.label(in.version, "trebuchet ms8.dif", "RightAlignedStyle", {0, kMenuH - 14, kMenuW - 6, 14});
    if (!typing)
        for (int key : in.keys) {
            p.boxes.clear(), p.visits = 0;
            if (!p.press(root, key)) p.move_list(key);
        }
    if (!p.focus_seen) in.focus = nullptr;  // hidden or gone: typing ends
    for (MemeObject* a : p.due) run(a, in, p.out.calls);
    return std::move(p.out);
}

int menu_sound_patch(const std::string& call) {
    static const std::map<std::string, int> patch = {
        {"Sound/PlayMenuOk", 5},        {"Sound/PlayMenuCancel", 6},     {"Sound/PlayMenuCheck", 7},
        {"Sound/PlayMenuHighLight", 8}, {"Sound/PlayMenuInvalid", 9},    {"Sound/PlayMenuUnCheck", 10},
        {"Sound/PlayMenuStartGame", 11}, {"Sound/PlayLoadMenuOk", 5},    {"Sound/PlayLoadMenuCancel", 6},
        {"Sound/PlayLoadMenuHighLight", 8}, {"Sound/PlayLoadMenuStartGame", 11}};
    auto it = patch.find(call);
    return it == patch.end() ? -1 : it->second;
}

DifFont dif_parse(const std::string& text, const std::string& texture) {
    std::istringstream in(text);
    std::string line;
    std::vector<std::string> head;
    while (head.size() < 8 && std::getline(in, line)) {  // lines padded with tabs; the face name has spaces
        size_t a = line.find_first_not_of(" \t\r"), b = line.find_last_not_of(" \t\r");
        if (a != std::string::npos) head.push_back(line.substr(a, b + 1 - a));
    }
    if (head.size() < 8 || head[0] != "header" || head[6] != "glyphs") throw std::runtime_error("dif: no header");
    DifFont f;
    f.texture = texture;
    f.tex_w = std::atoi(head[3].c_str()), f.tex_h = std::atoi(head[4].c_str()), f.line = std::atoi(head[5].c_str());
    if (f.tex_w <= 0 || f.tex_h <= 0) throw std::runtime_error("dif: bad texture size");
    for (int n = std::atoi(head[7].c_str()); n > 0 && std::getline(in, line); --n) {
        std::istringstream ls(line);
        int code;
        DifFont::Glyph g;
        if (!(ls >> code >> g.left >> g.width >> g.right >> g.top >> g.x0 >> g.y0 >> g.x1 >> g.y1)) continue;
        if (code < 0 || code > 255 || g.x0 < 0 || g.y0 < 0 || g.x1 > f.tex_w || g.y1 > f.tex_h) continue;
        f.glyphs[static_cast<size_t>(code)] = g;
        f.ascent = std::max(f.ascent, g.top);
    }
    return f;
}

}  // namespace obf
