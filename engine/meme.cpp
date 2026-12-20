#include "meme.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <stdexcept>

namespace obf {

namespace {

const char* const kVersion = "MemeFile 2.0";
const char* const kPrefix = "dice::meme::";
constexpr int kMaxDepth = 1000;  // nested records and files: retail files nest records up to 123 deep

// Each class's onStream fields after its base's, as tools/meme.py LAYOUTS (which says what the types are and which
// layouts are verified): {class, base, "name:type ..."}; an empty base ends the chain.
const char* const kLayouts[][3] = {
    {"Action", "Object", ""},
    {"ActionFunction", "Object", "action:o"},
    {"ActionListAction", "Object", "action_list:L"},
    {"ActionNode", "Node", "action:o"},
    {"AddData", "OperatorData", ""},
    {"AlphaFadeEffect", "Effect", ""},
    {"AndData", "LogicalData", ""},
    {"AnyKeyEvent", "Event", "event_type:i"},
    {"BfAddSubEffectNode", "Node", "value:o end_value:o start_time:o start_percentage:o end_time:o delay:o up:o go:o"},
    {"BfAddSubNextEffectNode", "Node", "value:o end_value:o start_time:o start_percentage:o end_time:o delay:o up:o next_action:o go:o"},
    {"BfAnimationNode", "Node", "picture_name:o frames:i start:b looping:b"},
    {"BfBinkNode", "Node", "bink_filename:o background_picture:o fade_time:f play:o"},
    {"BfButtonNode", "Node", "picture:p mouse_over_picture:p action:o width:f height:f"},
    {"BfCenterStyle", "Style", ""},
    {"BfColorData", "Object", "red:f green:f blue:f alpha:f"},
    {"BfColorFillNode", "Node", "picture:p data:o maximum_value:o horizontal_align:b fill_order:b color:o fill_color:o"},
    {"BfCreditsNode", "Node", "value:o end_value:f reset_value:f time:f go:o"},
    {"BfCrosshairNode", "Node", "radius:o thickness:o outline_thickness:o deviation:o color:o outline:o"},
    {"BfEditData", "Data", ""},
    {"BfEditNode", "Node", "font:p string:o max_characters:i select_action:o editbox_data:o focus:b"},
    {"BfEditNodeInt", "Node", "font:p int:o string:o min_value:i max_value:i select_action:o editbox_data:o focus:b"},
    {"BfEditNodeNew", "Node", "font:p string:o max_characters:i index:i max_index:i current_index:o"},
    {"BfFixedSliderNode", "Node", "cursor_node:o data:o minimum_value:f maximum_value:f number_visible:f interval:f"},
    {"BfGaugeNode", "", "color:o background_color:o data:o maximum_value:o horizontal_align:b"},
    {"BfLeftOutlineStyle", "Style", ""},
    {"BfListBoxData", "Object", "create_new_action:o create_new_string:o profile_name:o"},
    {"BfLocaleData", "Object", "valid:o"},
    {"BfLocaleNode", "Node", "locale:o"},
    {"BfLocaleStringData", "Object", "locale:o valid:o string_id:o"},
    {"BfMultiplyColorEffect", "Object", "red:o green:o blue:o alpha:o"},
    {"BfMultiplyColorEffect2", "Object", "alpha:o"},
    {"BfNavigationButtonNode", "Node", "picture:p mouse_over_picture:p clicked_picture:p action:o mouseover_button:b index:i current_mouseover_index:o current_clicked_index:o mouseover_active:o width:f height:f"},
    {"BfNewListBoxNode", "Node", "listbox_data:o font:p select_action:o focus_action:o step_sound:p select_sound:p failed_select_sound:p row_height:f isselectable:b border_or_not:b background_color_red:f background_color_green:f background_color_blue:f background_color_alpha:f scrollbar_width:f frame_color_red:f frame_color_green:f frame_color_blue:f frame_color_alpha:f select_color_red:f select_color_green:f select_color_blue:f select_color_alpha:f show_tooltip:b scrollbar_offset_from_border:f"},
    {"BfOccupiedVehicleData", "Object", ""},
    {"BfOccupiedVehicleNode", "Node", "position:i draw_debug_pic:b bfoccupiedvehicledata:o"},
    {"BfOutlineStyle", "Style", ""},
    {"BfPictureFillNode", "Node", "picture:p fill_picture:p data:o maximum_value:o horizontal_align:b fill_order:b"},
    {"BfPlayerInfoData", "Object", ""},
    {"BfPlayerInfoNode", "Node", "playerinfo:o"},
    {"BfPlayerInfoStringData", "Object", "row:i col:i playerinfo:o"},
    {"BfPlayerInfoStringTeamData", "Object", "row:i col:i team:i playerinfo:o"},
    {"BfRectangle", "Node", "thickness:f"},
    {"BfScrollPictureNode", "Node", "scroll_picture:p data:o maximum_value:o y_offset:i size:i var_size:o maintain_value:o from_bottom:b"},
    {"BfSelectButtonNode", "Node", "picture:p mouse_over_picture:p clicked_picture:p action:o index:i current_clicked_index:o width:f height:f"},
    {"BfSliderNode", "Node", "cursor_node:o data:o minimum_value:f maximum_value:f number_visible:f"},
    {"BfStyle", "Style", ""},
    {"BfStyle2", "Style", ""},
    {"BfTextNode", "Node", "string:o style:o type:o"},
    {"BfTransformNode", "Node", "x:o y:o width:f height:f transformed_node:o"},
    {"BfTransformNodeSize", "Node", "x:f y:f width:o height:o transformed_node:o"},
    {"BfVariablePictureFillNode", "Node", "picture:p fill_picture:p data:o maximum_value:o size:i horizontal_align:b fill_order:b"},
    {"BfVariablePictureFillNode2", "Node", "picture:o fill_picture:o data:o maximum_value:o size:o horizontal_align:b fill_order:b"},
    {"BfVariablePictureNode", "Node", "picture_str:o redraw:o"},
    {"BfVariableTimeoutActionNode", "ActionNode", "timeout_time:o"},
    {"BfVariableTimeoutActionNode2", "ActionNode", "current_time:o timeout_time:o"},
    {"BfVerticalScrollExNode", "Node", "version:i text:o style:o scroll_speed:f scroll_speed_multiplier:o restart_toggle:o"},
    {"BfVerticalScrollNode", "Node", "text:o font:p scroll_speed:f scroll_speed_multiplier:o restart_toggle:o"},
    {"BlendFuncEffect", "Object", "source_blend_func:i destination_blend_func:i"},
    {"BoolData", "Object", "value:b"},
    {"ButtonEvent", "Event", "event_type:i button_type:i"},
    {"CallFunctionAction", "Object", "function:o"},
    {"CallFunctionVariableAction", "CallFunctionAction", "result_data:o"},
    {"CenterAlignedStyle", "Style", ""},
    {"ClipEffect", "Object", "x:f y:f width:f height:f"},
    {"ClipNode", "Node", ""},
    {"ColorEffect", "Object", "red:f green:f blue:f alpha:f"},
    {"ConcatenateListData", "Object", "data_list:L"},
    {"CullActionNode", "ActionNode", "event_type:B event_data:i"},
    {"CullEventActionNode", "ActionNode", "event:o"},
    {"CullEventTimeoutActionNode", "CullEventActionNode", "timeout_time:f"},
    {"CullNode", "Node", "data:o in_time:f out_time:f"},
    {"CullVariableActionNode", "ActionNode", "variable:o"},
    {"CullVariableAndEventActionNode", "ActionNode", "variable:o event:o"},
    {"CullVariableNode", "Node", "variable:o data:o"},
    {"CurserNode", "Node", "width:o height:o x:o y:o"},
    {"Data", "Object", ""},
    {"DataListData", "Object", "data_list:L"},
    {"DisableNode", "Node", "disable_data:o"},
    {"DivData", "OperatorData", ""},
    {"EditNode", "Node", "font:p string:o max_characters:i"},
    {"Effect", "Object", ""},
    {"EffectNode", "Node", "effect:o"},
    {"EqualData", "LogicalData", ""},
    {"Event", "Object", "input_index:B"},
    {"ExtendedButtonEvent", "ButtonEvent", "repeat_count:i"},
    {"ExtendedFocusToPressedEffectNode", "EffectNode", "min_value:f max_value:f"},
    {"ExtendedNormalToFocusEffectNode", "EffectNode", "min_value:f max_value:f"},
    {"ExtendedRememberingTabstopManagerNode", "Node", "index:o"},
    {"ExtendedUnicodeEvent", "UnicodeEvent", "repeat_count:i"},
    {"FloatData", "Object", "value:f"},
    {"FloatRefData", "Data", ""},
    {"FocusNode", "Node", "focus_x:o focus_y:o"},
    {"Function", "Object", ""},
    {"IfElseEventActionNode", "ActionNode", "variable:o else_action:o event:o"},
    {"IndexCountData", "Object", "data:o"},
    {"IndexDataData", "Object", "data:o index:o"},
    {"IntData", "Object", "value:i"},
    {"LastInputIndexAction", "Object", "last_input_index:o"},
    {"LessData", "LogicalData", ""},
    {"LessEqualData", "LogicalData", ""},
    {"LocaleStringData", "Object", "int:i"},
    {"LockPointerAction", "Object", "input_index_data:o"},
    {"LogicalData", "Object", "data_1:o data_2:o"},
    {"ModifyVariableAction", "Object", "variable:o modify_value:f limit_value:f"},
    {"MoveClipEffect", "ClipEffect", "move_length:f move_direction:f"},
    {"MoveEffect", "Object", "move_length:o move_direction:o"},
    {"MulData", "OperatorData", ""},
    {"NameNode", "Node", ""},
    {"NavigateAction", "Object", "action_tree:o"},
    {"NavigateSiblingIndexAction", "NavigateAction", "index:i"},
    {"NavigateViewNode", "Node", "navigate_tree:o font:p"},
    {"Node", "Object", "next_node:o"},
    {"NodeListNode", "Node", "node_list:L index:o item_height:f select_sound:p up_down_sound:p"},
    {"NotData", "Object", "data:o"},
    {"NotEqualData", "LogicalData", ""},
    {"Object", "", ""},
    {"OperatorData", "Object", "data_1:o data_2:o"},
    {"OrData", "LogicalData", ""},
    {"PathNode", "NameNode", ""},
    {"PictureNode", "Node", "picture:p"},
    {"PointerXData", "Data", ""},
    {"PointerYData", "Data", ""},
    {"PopPathAction", "Object", "stack_path_node:o in_time:f out_time:f in_wait_time:f out_wait_time:f paint_outnode_over_innode:b"},
    {"PushPathAction", "Object", "stack_path_node:o destination_node:o in_time:f out_time:f in_wait_time:f out_wait_time:f paint_outnode_over_innode:b"},
    {"RemoveEventAction", "Action", ""},
    {"RightAlignedStyle", "Style", ""},
    {"RotateAroundCoordinateEffect", "RotateEffect", "x:o y:o"},
    {"RotateEffect", "Object", "start_angle:o angle_multiplyer:o"},
    {"RowDistanceStyle", "Style", "row_distance:f"},
    {"ScaleNode", "Node", "width_scale:o height_scale:o"},
    {"SetFocusAction", "Object", "x:o y:o"},
    {"SetPathAction", "Object", "path_node:o destination_node:o in_time:f out_time:f in_wait_time:f out_wait_time:f paint_outnode_over_innode:b"},
    {"SetStringAction", "Object", "variable:o data:o"},
    {"SetTabstopAction", "Object", "tabstop_index:o"},
    {"SetVariableAction", "Object", "variable:o data:o"},
    {"SetVariableArrayAction", "SetVariableAction", "index:o"},
    {"SetVariableSineAction", "SetVariableSoftAction", "braking_distance:f"},
    {"SetVariableSoftAction", "SetVariableAction", "speed:f"},
    {"SizeStyle", "Style", "size_constant:f"},
    {"SliderNode", "Node", "cursor_node:o data:o minimum_value:f maximum_value:f number_visible:f"},
    {"SoundAction", "Object", "sound:p"},
    {"SplitAction", "Object", "action_1:o action_2:o"},
    {"SplitEffect", "Object", "effect_1:o effect_2:o"},
    {"SplitNode", "Node", "split_node:o"},
    {"StickyNode", "Node", "variable:o data:o"},
    {"StringData", "Object", "value:s"},
    {"Style", "Object", "font_handle:p"},
    {"SubData", "OperatorData", ""},
    {"TextNode", "Node", "string:o style:o"},
    {"TimeoutActionNode", "ActionNode", "timeout_time:f"},
    {"ToggleData", "Object", "toggle_data:o data_1:o data_2:o"},
    {"ToggleVariableAction", "Object", "variable:o"},
    {"TransformNode", "Node", "x:f y:f width:f height:f transformed_node:o"},
    {"TranslateNode", "Node", "x:o y:o"},
    {"TypeEvent", "Event", "event_type:i"},
    {"UnicodeEvent", "Event", "event_type:i unicode:c"},
    {"VariableColorEffect", "Object", "red:o green:o blue:o alpha:o"},
    {"VariableEffectNode", "EffectNode", "effect_level:o"},
    {"VariablePictureNode", "Node", "first_part:o middle_part:o last_part:o"},
    {"VariableTabstopNode", "Node", "variable:o"},
    {"VertexColorEffect", "Object", "top_left_red:f top_left_green:f top_left_blue:f top_left_alpha:f top_right_red:f top_right_green:f top_right_blue:f top_right_alpha:f bottom_right_red:f bottom_right_green:f bottom_right_blue:f bottom_right_alpha:f bottom_left_red:f bottom_left_green:f bottom_left_blue:f bottom_left_alpha:f"},
    {"VolumedSoundAction", "SoundAction", "volume:f"},
    {"WstringData", "Object", "value:w"},
    {"ZoomNode", "Node", "z:o"},
};

using Layout = std::vector<std::pair<std::string, char>>;

// The class's fields with its bases', or nullptr when some class of the chain is unknown.
const Layout* layout(const std::string& cls) {
    static const std::map<std::string, Layout> all = [] {
        std::map<std::string, std::pair<std::string, Layout>> own;
        for (auto& l : kLayouts) {
            Layout f;
            std::istringstream in(l[2]);
            for (std::string w; in >> w;) f.emplace_back(w.substr(0, w.find(':')), w.back());
            own[l[0]] = {l[1], f};
        }
        std::map<std::string, Layout> out;
        for (auto& [cls, ignored] : own) {
            Layout f;
            bool ok = true;
            for (std::string c = cls; !c.empty();) {
                auto it = own.find(c);
                if (it == own.end()) {
                    ok = false;
                    break;
                }
                f.insert(f.begin(), it->second.second.begin(), it->second.second.end());
                c = it->second.first;
            }
            if (ok) out[cls] = f;
        }
        return out;
    }();
    auto it = all.find(cls);
    return it == all.end() ? nullptr : &it->second;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

MemeObject* MemeObject::obj(const std::string& f) const {
    auto it = fields.find(f);
    return it == fields.end() ? nullptr : it->second.obj;
}

double MemeObject::num(const std::string& f) const {
    auto it = fields.find(f);
    return it == fields.end() ? 0 : it->second.num;
}

const std::string& MemeObject::str(const std::string& f) const {
    static const std::string none;
    auto it = fields.find(f);
    return it == fields.end() ? none : it->second.str;
}

MemeObject* Meme::named(const std::string& name) const {
    auto it = names_.find(lower(name));
    return it == names_.end() ? nullptr : it->second;
}

MemeObject* Meme::file(const std::string& name) {
    if (MemeObject* o = named(name)) return o;
    return parse(load_(name), name);
}

MemeObject* Meme::parse(const std::vector<uint8_t>& d, const std::string& file_name) {
    struct Leave {
        int& d;
        ~Leave() { --d; }
    } leave{++depth_};
    if (depth_ > kMaxDepth) throw std::runtime_error("meme: objects nested too deep");
    const size_t n = d.size();
    auto u16 = [&](size_t at) { return static_cast<unsigned>(d[at] | d[at + 1] << 8); };
    auto u32 = [&](size_t at) { return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16) | static_cast<uint32_t>(d[at + 3]) << 24; };
    size_t p = 0;
    auto sstr = [&] {
        if (p >= n || p + 1 + d[p] > n) throw std::runtime_error("meme: truncated string table");
        std::string s(reinterpret_cast<const char*>(&d[p + 1]), d[p]);
        p += 1 + d[p];
        return s;
    };
    if (sstr() != kVersion) throw std::runtime_error("meme: " + file_name + " is not a MemeFile 2.0");
    std::vector<std::string> table{""};
    std::vector<bool> is_class{false};
    for (std::string s; !(s = sstr()).empty();) {
        is_class.push_back(s.rfind(kPrefix, 0) == 0);
        table.push_back(is_class.back() ? s.substr(std::strlen(kPrefix)) : s);
    }
    if (p + 2 > n) throw std::runtime_error("meme: no root object");
    unsigned rc = u16(p);
    if (rc >= table.size() || !is_class[rc]) throw std::runtime_error("meme: root class index out of the table");

    auto make = [&](const std::string& cls, const std::string& name) {
        store_.push_back(std::make_unique<MemeObject>());
        MemeObject* o = store_.back().get();
        o->cls = cls, o->name = name;
        ++records[cls];
        return o;
    };
    std::function<void(MemeObject*, size_t, size_t)> body;
    // The object record at q (bounds [q, end)); *size gets its size. nullptr for a null record.
    auto record = [&](size_t q, size_t end, size_t* size) -> MemeObject* {
        if (q + 8 > end) throw std::runtime_error("meme: truncated record");
        uint32_t sz = u32(q);
        unsigned name = u16(q + 4), cls = u16(q + 6);
        if (name >= table.size() || sz < 8 || sz > end - q) throw std::runtime_error("meme: bad record header");
        if (cls >= table.size() || (cls ? !is_class[cls] : sz != 8)) throw std::runtime_error("meme: bad record class");
        *size = sz;
        if (!cls) {
            ++records[""];
            if (!name) return nullptr;
            if (MemeObject* o = named(table[name])) return o;
            std::vector<uint8_t> sub;
            try {
                sub = load_(table[name]);
            } catch (const std::exception&) {  // a name that is neither an object nor a file: kept as a stub
                ++unresolved, --records[""];  // make() counts it again
                return names_[lower(table[name])] = make("", table[name]);
            }
            return parse(sub, table[name]);
        }
        MemeObject* o = make(table[cls], table[name]);
        MemeObject* shared = name ? named(table[name]) : nullptr;  // a named object is shared: the first one wins
        if (name && !shared) names_[lower(table[name])] = o;
        Leave l{++depth_};
        if (depth_ > kMaxDepth) throw std::runtime_error("meme: objects nested too deep");
        body(o, q + 8, q + sz);
        if (shared && shared->cls.empty()) *shared = std::move(*o), --unresolved;  // defined after a reference to it
        return shared ? shared : o;
    };
    body = [&](MemeObject* o, size_t r, size_t end) {
        const Layout* lay = layout(o->cls);
        if (!lay) return;  // shortcut: a class without a layout is skipped whole (meme.py scans it); none in retail
        for (auto& [f, t] : *lay) {
            MemeObject::Value& v = o->fields[f];
            size_t sz = 0;
            switch (t) {
            case 'o':
                v.obj = record(r, end, &sz), r += sz;
                break;
            case 'L':
                for (;;) {
                    MemeObject* k = record(r, end, &sz);
                    r += sz;
                    if (!k) break;  // the null record ending the list
                    v.list.push_back(k);
                }
                break;
            case 'f': {
                if (end - r < 4) throw std::runtime_error("meme: truncated field");
                uint32_t b = u32(r);
                float x;
                std::memcpy(&x, &b, 4);
                v.num = x, r += 4;
                break;
            }
            case 'i':
            case 'c':
                if (end - r < 4) throw std::runtime_error("meme: truncated field");
                v.num = t == 'i' ? static_cast<double>(static_cast<int32_t>(u32(r))) : u32(r), r += 4;
                break;
            case 'B':
            case 'b':
                if (end - r < 1) throw std::runtime_error("meme: truncated field");
                v.num = t == 'b' ? d[r] != 0 : d[r], r += 1;
                break;
            default: {  // s, w, p: a length, then bytes or u16 characters
                size_t lf = t == 'p' ? 1 : 4, unit = t == 'w' ? 2 : 1;
                if (end - r < lf) throw std::runtime_error("meme: truncated field");
                size_t len = t == 'p' ? d[r] : u32(r);
                r += lf;
                if (len > (end - r) / unit) throw std::runtime_error("meme: truncated string");
                for (size_t i = 0; i < len; ++i) {
                    unsigned c = unit == 2 ? u16(r + 2 * i) : d[r + i];
                    v.str += c < 256 ? static_cast<char>(c) : '?';
                }
                r += len * unit;
            }
            }
        }
        if (r != end) throw std::runtime_error("meme: " + o->cls + " does not fill its record");
    };

    MemeObject* root = make(table[rc], "");
    names_[lower(file_name)] = root;  // before the body: a file may refer back to itself
    body(root, p + 2, n);
    return root;
}

}  // namespace obf
