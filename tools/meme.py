#!/usr/bin/env python3
"""Reader for MemeFile 2.0 menus (menu/<name> in menu.rfa, no extension). Stdlib only.

Spec: docs/formats/meme.md

Usage: meme.py tree <BF1942_DIR> <mod> <file> [name filter]   print the object tree with its fields (or the paths to matching names)
       meme.py stats <BF1942_DIR> <mod>...                    objects and fully decoded objects per class, over the mods' menus
"""
import collections
import struct
import sys

from conscript import load_mod

VERSION = "MemeFile 2.0"
CLASS_PREFIX = "dice::meme::"
# Each class's onStream fields, after its base class's: class -> (base, "name:type ..."); a base of "" ends the chain.
# Types: o object record; L object records up to a null one; f float; i int32; B ubyte; b bool (1 byte);
# c wide char (u32); s string (u32 length, bytes); w wide string (u32 count, u16 each); p picture, font or sound
# (u8 length, path). Read from the Mac client's onStream functions; docs/formats/meme.md says which are verified.
LAYOUTS = {
    "Action": ("Object", ""),
    "ActionFunction": ("Object", "action:o"),
    "ActionListAction": ("Object", "action_list:L"),
    "ActionNode": ("Node", "action:o"),
    "AddData": ("OperatorData", ""),
    "AlphaFadeEffect": ("Effect", ""),
    "AndData": ("LogicalData", ""),
    "AnyKeyEvent": ("Event", "event_type:i"),
    "BfAddSubEffectNode": ("Node", "value:o end_value:o start_time:o start_percentage:o end_time:o delay:o up:o go:o"),
    "BfAddSubNextEffectNode": ("Node", "value:o end_value:o start_time:o start_percentage:o end_time:o delay:o up:o next_action:o go:o"),
    "BfAnimationNode": ("Node", "picture_name:o frames:i start:b looping:b"),
    "BfBinkNode": ("Node", "bink_filename:o background_picture:o fade_time:f play:o"),
    "BfButtonNode": ("Node", "picture:p mouse_over_picture:p action:o width:f height:f"),
    "BfCenterStyle": ("Style", ""),
    "BfColorData": ("Object", "red:f green:f blue:f alpha:f"),
    "BfColorFillNode": ("Node", "picture:p data:o maximum_value:o horizontal_align:b fill_order:b color:o fill_color:o"),
    "BfCreditsNode": ("Node", "value:o end_value:f reset_value:f time:f go:o"),
    "BfCrosshairNode": ("Node", "radius:o thickness:o outline_thickness:o deviation:o color:o outline:o"),
    "BfEditData": ("Data", ""),
    "BfEditNode": ("Node", "font:p string:o max_characters:i select_action:o editbox_data:o focus:b"),
    "BfEditNodeInt": ("Node", "font:p int:o string:o min_value:i max_value:i select_action:o editbox_data:o focus:b"),
    "BfEditNodeNew": ("Node", "font:p string:o max_characters:i index:i max_index:i current_index:o"),
    "BfFixedSliderNode": ("Node", "cursor_node:o data:o minimum_value:f maximum_value:f number_visible:f interval:f"),
    "BfGaugeNode": ("", "color:o background_color:o data:o maximum_value:o horizontal_align:b"),
    "BfLeftOutlineStyle": ("Style", ""),
    "BfListBoxData": ("Object", "create_new_action:o create_new_string:o profile_name:o"),
    "BfLocaleData": ("Object", "valid:o"),
    "BfLocaleNode": ("Node", "locale:o"),
    "BfLocaleStringData": ("Object", "locale:o valid:o string_id:o"),
    "BfMultiplyColorEffect": ("Object", "red:o green:o blue:o alpha:o"),
    "BfMultiplyColorEffect2": ("Object", "alpha:o"),
    "BfNavigationButtonNode": ("Node", "picture:p mouse_over_picture:p clicked_picture:p action:o mouseover_button:b index:i current_mouseover_index:o current_clicked_index:o mouseover_active:o width:f height:f"),
    "BfNewListBoxNode": ("Node", "listbox_data:o font:p select_action:o focus_action:o step_sound:p select_sound:p failed_select_sound:p row_height:f isselectable:b border_or_not:b background_color_red:f background_color_green:f background_color_blue:f background_color_alpha:f scrollbar_width:f frame_color_red:f frame_color_green:f frame_color_blue:f frame_color_alpha:f select_color_red:f select_color_green:f select_color_blue:f select_color_alpha:f show_tooltip:b scrollbar_offset_from_border:f"),
    "BfOccupiedVehicleData": ("Object", ""),
    "BfOccupiedVehicleNode": ("Node", "position:i draw_debug_pic:b bfoccupiedvehicledata:o"),
    "BfOutlineStyle": ("Style", ""),
    "BfPictureFillNode": ("Node", "picture:p fill_picture:p data:o maximum_value:o horizontal_align:b fill_order:b"),
    "BfPlayerInfoData": ("Object", ""),
    "BfPlayerInfoNode": ("Node", "playerinfo:o"),
    "BfPlayerInfoStringData": ("Object", "row:i col:i playerinfo:o"),
    "BfPlayerInfoStringTeamData": ("Object", "row:i col:i team:i playerinfo:o"),
    "BfRectangle": ("Node", "thickness:f"),
    "BfScrollPictureNode": ("Node", "scroll_picture:p data:o maximum_value:o y_offset:i size:i var_size:o maintain_value:o from_bottom:b"),
    "BfSelectButtonNode": ("Node", "picture:p mouse_over_picture:p clicked_picture:p action:o index:i current_clicked_index:o width:f height:f"),
    "BfSliderNode": ("Node", "cursor_node:o data:o minimum_value:f maximum_value:f number_visible:f"),
    "BfStyle": ("Style", ""),
    "BfStyle2": ("Style", ""),
    "BfTextNode": ("Node", "string:o style:o type:o"),
    "BfTransformNode": ("Node", "x:o y:o width:f height:f transformed_node:o"),
    "BfTransformNodeSize": ("Node", "x:f y:f width:o height:o transformed_node:o"),
    "BfVariablePictureFillNode": ("Node", "picture:p fill_picture:p data:o maximum_value:o size:i horizontal_align:b fill_order:b"),
    "BfVariablePictureFillNode2": ("Node", "picture:o fill_picture:o data:o maximum_value:o size:o horizontal_align:b fill_order:b"),
    "BfVariablePictureNode": ("Node", "picture_str:o redraw:o"),
    "BfVariableTimeoutActionNode": ("ActionNode", "timeout_time:o"),
    "BfVariableTimeoutActionNode2": ("ActionNode", "current_time:o timeout_time:o"),
    "BfVerticalScrollExNode": ("Node", "version:i text:o style:o scroll_speed:f scroll_speed_multiplier:o restart_toggle:o"),
    "BfVerticalScrollNode": ("Node", "text:o font:p scroll_speed:f scroll_speed_multiplier:o restart_toggle:o"),
    "BlendFuncEffect": ("Object", "source_blend_func:i destination_blend_func:i"),
    "BoolData": ("Object", "value:b"),
    "ButtonEvent": ("Event", "event_type:i button_type:i"),
    "CallFunctionAction": ("Object", "function:o"),
    "CallFunctionVariableAction": ("CallFunctionAction", "result_data:o"),
    "CenterAlignedStyle": ("Style", ""),
    "ClipEffect": ("Object", "x:f y:f width:f height:f"),
    "ClipNode": ("Node", ""),
    "ColorEffect": ("Object", "red:f green:f blue:f alpha:f"),
    "ConcatenateListData": ("Object", "data_list:L"),
    "CullActionNode": ("ActionNode", "event_type:B event_data:i"),
    "CullEventActionNode": ("ActionNode", "event:o"),
    "CullEventTimeoutActionNode": ("CullEventActionNode", "timeout_time:f"),
    "CullNode": ("Node", "data:o in_time:f out_time:f"),
    "CullVariableActionNode": ("ActionNode", "variable:o"),
    "CullVariableAndEventActionNode": ("ActionNode", "variable:o event:o"),
    "CullVariableNode": ("Node", "variable:o data:o"),
    "CurserNode": ("Node", "width:o height:o x:o y:o"),
    "Data": ("Object", ""),
    "DataListData": ("Object", "data_list:L"),
    "DisableNode": ("Node", "disable_data:o"),
    "DivData": ("OperatorData", ""),
    "EditNode": ("Node", "font:p string:o max_characters:i"),
    "Effect": ("Object", ""),
    "EffectNode": ("Node", "effect:o"),
    "EqualData": ("LogicalData", ""),
    "Event": ("Object", "input_index:B"),
    "ExtendedButtonEvent": ("ButtonEvent", "repeat_count:i"),
    "ExtendedFocusToPressedEffectNode": ("EffectNode", "min_value:f max_value:f"),
    "ExtendedNormalToFocusEffectNode": ("EffectNode", "min_value:f max_value:f"),
    "ExtendedRememberingTabstopManagerNode": ("Node", "index:o"),
    "ExtendedUnicodeEvent": ("UnicodeEvent", "repeat_count:i"),
    "FloatData": ("Object", "value:f"),
    "FloatRefData": ("Data", ""),
    "FocusNode": ("Node", "focus_x:o focus_y:o"),
    "Function": ("Object", ""),
    "IfElseEventActionNode": ("ActionNode", "variable:o else_action:o event:o"),
    "IndexCountData": ("Object", "data:o"),
    "IndexDataData": ("Object", "data:o index:o"),
    "IntData": ("Object", "value:i"),
    "LastInputIndexAction": ("Object", "last_input_index:o"),
    "LessData": ("LogicalData", ""),
    "LessEqualData": ("LogicalData", ""),
    "LocaleStringData": ("Object", "int:i"),
    "LockPointerAction": ("Object", "input_index_data:o"),
    "LogicalData": ("Object", "data_1:o data_2:o"),
    "ModifyVariableAction": ("Object", "variable:o modify_value:f limit_value:f"),
    "MoveClipEffect": ("ClipEffect", "move_length:f move_direction:f"),
    "MoveEffect": ("Object", "move_length:o move_direction:o"),
    "MulData": ("OperatorData", ""),
    "NameNode": ("Node", ""),
    "NavigateAction": ("Object", "action_tree:o"),
    "NavigateSiblingIndexAction": ("NavigateAction", "index:i"),
    "NavigateViewNode": ("Node", "navigate_tree:o font:p"),
    "Node": ("Object", "next_node:o"),
    "NodeListNode": ("Node", "node_list:L index:o item_height:f select_sound:p up_down_sound:p"),
    "NotData": ("Object", "data:o"),
    "NotEqualData": ("LogicalData", ""),
    "Object": ("", ""),
    "OperatorData": ("Object", "data_1:o data_2:o"),
    "OrData": ("LogicalData", ""),
    "PathNode": ("NameNode", ""),
    "PictureNode": ("Node", "picture:p"),
    "PointerXData": ("Data", ""),
    "PointerYData": ("Data", ""),
    "PopPathAction": ("Object", "stack_path_node:o in_time:f out_time:f in_wait_time:f out_wait_time:f paint_outnode_over_innode:b"),
    "PushPathAction": ("Object", "stack_path_node:o destination_node:o in_time:f out_time:f in_wait_time:f out_wait_time:f paint_outnode_over_innode:b"),
    "RemoveEventAction": ("Action", ""),
    "RightAlignedStyle": ("Style", ""),
    "RotateAroundCoordinateEffect": ("RotateEffect", "x:o y:o"),
    "RotateEffect": ("Object", "start_angle:o angle_multiplyer:o"),
    "RowDistanceStyle": ("Style", "row_distance:f"),
    "ScaleNode": ("Node", "width_scale:o height_scale:o"),
    "SetFocusAction": ("Object", "x:o y:o"),
    "SetPathAction": ("Object", "path_node:o destination_node:o in_time:f out_time:f in_wait_time:f out_wait_time:f paint_outnode_over_innode:b"),
    "SetStringAction": ("Object", "variable:o data:o"),
    "SetTabstopAction": ("Object", "tabstop_index:o"),
    "SetVariableAction": ("Object", "variable:o data:o"),
    "SetVariableArrayAction": ("SetVariableAction", "index:o"),
    "SetVariableSineAction": ("SetVariableSoftAction", "braking_distance:f"),
    "SetVariableSoftAction": ("SetVariableAction", "speed:f"),
    "SizeStyle": ("Style", "size_constant:f"),
    "SliderNode": ("Node", "cursor_node:o data:o minimum_value:f maximum_value:f number_visible:f"),
    "SoundAction": ("Object", "sound:p"),
    "SplitAction": ("Object", "action_1:o action_2:o"),
    "SplitEffect": ("Object", "effect_1:o effect_2:o"),
    "SplitNode": ("Node", "split_node:o"),
    "StickyNode": ("Node", "variable:o data:o"),
    "StringData": ("Object", "value:s"),
    "Style": ("Object", "font_handle:p"),
    "SubData": ("OperatorData", ""),
    "TextNode": ("Node", "string:o style:o"),
    "TimeoutActionNode": ("ActionNode", "timeout_time:f"),
    "ToggleData": ("Object", "toggle_data:o data_1:o data_2:o"),
    "ToggleVariableAction": ("Object", "variable:o"),
    "TransformNode": ("Node", "x:f y:f width:f height:f transformed_node:o"),
    "TranslateNode": ("Node", "x:o y:o"),
    "TypeEvent": ("Event", "event_type:i"),
    "UnicodeEvent": ("Event", "event_type:i unicode:c"),
    "VariableColorEffect": ("Object", "red:o green:o blue:o alpha:o"),
    "VariableEffectNode": ("EffectNode", "effect_level:o"),
    "VariablePictureNode": ("Node", "first_part:o middle_part:o last_part:o"),
    "VariableTabstopNode": ("Node", "variable:o"),
    "VertexColorEffect": ("Object", "top_left_red:f top_left_green:f top_left_blue:f top_left_alpha:f top_right_red:f top_right_green:f top_right_blue:f top_right_alpha:f bottom_right_red:f bottom_right_green:f bottom_right_blue:f bottom_right_alpha:f bottom_left_red:f bottom_left_green:f bottom_left_blue:f bottom_left_alpha:f"),
    "VolumedSoundAction": ("SoundAction", "volume:f"),
    "WstringData": ("Object", "value:w"),
    "ZoomNode": ("Node", "z:o"),
}
SCALARS = {"f": "<f", "i": "<i", "B": "<B", "b": "<?", "c": "<I"}


def layout(cls):
    """[(field, type)] of a class with its bases', or None if some class in the chain is unknown."""
    out = []
    while cls:
        if cls not in LAYOUTS:
            return None
        cls, spec = LAYOUTS[cls]
        out[:0] = [tuple(f.split(":")) for f in spec.split()]
    return out


class Node:
    def __init__(self, cls, name, at, size):
        self.cls, self.name, self.at, self.size = cls, name, at, size  # cls without the dice::meme:: prefix
        self.kids, self.own = [], b""  # own: the payload bytes outside the children (only when not decoded)
        self.fields = {}  # field -> value, child Node (object) or list of Nodes
        self.decoded = False  # True when the class layout read the record to its exact size
        self.role = ""  # the parent's field holding this object

    def walk(self, depth=0):
        yield depth, self
        for k in self.kids:
            yield from k.walk(depth + 1)

    def as_dict(self):
        """Fields as nested dicts; a null object is None and a reference by name is {"ref": name}."""
        if not self.cls:
            return {"ref": self.name} if self.name else None
        out = {"class": self.cls, **({"name": self.name} if self.name else {})}
        for k, v in self.fields.items():
            out[k] = v.as_dict() if isinstance(v, Node) else [x.as_dict() for x in v] if isinstance(v, list) else v
        return out


def _sstr(d, p):
    if p >= len(d):
        raise ValueError("meme: truncated string table")
    n = d[p]
    if p + 1 + n > len(d):
        raise ValueError("meme: truncated string table")
    return d[p + 1:p + 1 + n].decode("latin-1"), p + 1 + n


def parse(d):
    """MemeFile bytes -> (string table, root Node). Objects are framed by their size and read by their class layout;
    a class without one, or whose layout does not fill the record, is scanned for records whose class index names a
    dice::meme:: class (a heuristic, see the spec)."""
    s, p = _sstr(d, 0)
    if s != VERSION:
        raise ValueError(f"meme: not a {VERSION} file ({s!r})")
    table = [""]
    while True:
        s, p = _sstr(d, p)
        if not s:
            break
        table.append(s)
    classes = {i for i, t in enumerate(table) if t.startswith(CLASS_PREFIX)}
    if p + 2 > len(d):
        raise ValueError("meme: no root object")
    (rc,) = struct.unpack_from("<H", d, p)
    if rc not in classes:
        raise ValueError("meme: root class index out of the table")

    def record(q, end):  # (size, name, class) of an object record at q, else None
        if q + 8 > end:
            return None
        size, name, cls = struct.unpack_from("<IHH", d, q)
        if name >= len(table) or size < 8 or q + size > end:
            return None
        if cls not in classes and not (cls == 0 and size == 8):  # class 0: a null object or a reference by name
            return None
        return size, name, cls

    def child(r, end):
        size, name, cls = record(r, end)
        c = Node(table[cls][len(CLASS_PREFIX):] if cls else "", table[name], r, size)
        if cls:
            body(c, r + 8, r + size)
        else:
            c.decoded = True  # null or reference: nothing to read
        return c

    def read(n, lay, r, end):  # (children, fields) if the layout reads [r, end) exactly, else None
        kids, f = [], {}
        for name, t in lay:
            if t in "oL":
                items = []
                while True:
                    if not record(r, end):
                        return None
                    k = child(r, end)
                    r += k.size
                    k.role = name if t == "o" else f"{name}[{len(items)}]"
                    kids.append(k)
                    if t == "o":
                        f[name] = k
                        break
                    if not k.cls and not k.name:  # the null record ending a list
                        break
                    items.append(k)
                if t == "L":
                    f[name] = items
            elif t in SCALARS:
                fmt = SCALARS[t]
                if r + struct.calcsize(fmt) > end:
                    return None
                (v,) = struct.unpack_from(fmt, d, r)
                r += struct.calcsize(fmt)
                f[name] = chr(v) if t == "c" and v < 0x110000 else v
            else:  # s, w, p: a length, then bytes or u16 characters
                lf, unit = ("<B", 1) if t == "p" else ("<I", 2 if t == "w" else 1)
                if r + struct.calcsize(lf) > end:
                    return None
                (ln,) = struct.unpack_from(lf, d, r)
                r += struct.calcsize(lf)
                if r + ln * unit > end:
                    return None
                raw = d[r:r + ln * unit]
                r += ln * unit
                f[name] = raw.decode("utf-16-le", "replace") if t == "w" else raw.decode("latin-1")
        return (kids, f) if r == end else None

    def body(n, start, end):
        lay = layout(n.cls)
        got = read(n, lay, start, end) if lay is not None else None
        if got:
            n.kids, n.fields = got
            n.decoded = True
            return
        r, own = start, bytearray()
        while r < end:
            k = record(r, end)
            if k:
                n.kids.append(child(r, end))
                r += k[0]
            else:
                own.append(d[r])
                r += 1
        n.own = bytes(own)

    root = Node(table[rc][len(CLASS_PREFIX):], "", p, len(d) - p)
    body(root, p + 2, len(d))
    return table, root


def _line(n):
    head = (n.role + ": " if n.role else "") + (n.cls or "->") + (f" {n.name!r}" if n.name else "")
    scal = {k: v for k, v in n.fields.items() if not isinstance(v, (Node, list))}
    return head + (f" {scal}" if scal else "") + ("" if n.decoded else f" [not decoded: {len(n.own)} own bytes]")


def menu_files(vm):
    """(path, bytes) of each menu file of a loaded mod: menu/<name>, no extension."""
    for path in sorted(vm.vfs.files):
        if path.startswith("menu/") and "." not in path.rsplit("/", 1)[1]:
            yield path, vm.vfs.read(path)


def main(argv):
    if len(argv) >= 5 and argv[1] == "tree":
        _, root = parse(load_mod(argv[2], argv[3]).vfs.read(argv[4].lower()))
        pat = argv[5].lower() if len(argv) > 5 else None
        path = []
        for depth, n in root.walk():
            del path[depth:]
            path.append(n)
            if not n.cls and not n.name:  # null objects (no next node, ...) are noise
                continue
            if not pat:
                print("  " * depth + _line(n))
            elif pat in n.name.lower():
                for i, a in enumerate(path):
                    print("  " * i + _line(a))
                print()
        return 0
    if len(argv) >= 4 and argv[1] == "stats":
        seen, count, ok = set(), collections.Counter(), collections.Counter()
        for mod in argv[3:]:
            vm = load_mod(argv[2], mod)
            for path, data in menu_files(vm):
                src = vm.vfs.files[path]
                key = src if isinstance(src, bytes) else (src[0], src[4])  # a file shared by mods counts once
                if key in seen:
                    continue
                seen.add(key)
                for _, n in parse(data)[1].walk():
                    count[n.cls] += 1
                    ok[n.cls] += n.decoded
        for cls, c in count.most_common():
            print(f"{c:7} {ok[cls]:7} {cls or '(null or reference)'}")
        print(f"{len(seen)} files, {sum(count.values())} objects, {sum(ok.values())} decoded")
        return 0
    print("\n".join(__doc__.strip().splitlines()[-2:]), file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
