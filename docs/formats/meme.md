# Menus (MemeFile 2.0)

Status: **verified: every object of the 94 menu files of the three mods decodes field by field to its exact record size (63,730 objects of 96 classes, plus 7,710 null records and 552 references by name).** Readers: `tools/meme.py`, and in C++ `engine/meme.*` (same layouts; per-class record counts equal to `meme.py stats` on every menu file of bf1942, xpack1 and xpack2, checked by hand 2026-12-20). `engine/menu.*` draws and runs the front end ([Drawing the menus](#drawing-the-menus-c-engine)). Source: the Mac client decompilation (`dice::meme::ClassIStream::streamStart`, `Object::load`, `IStream::stream*`, `List::onLoad`, the classes' `onStream`), checked against the files.

Menu files sit in `menu.rfa` as `menu/<name>` with no extension (`menu/InGame`, `menu/RadioMenu`, `menu/MainMenu`, …). Each holds one tree of `dice::meme` objects: nodes (layout, pictures, text, buttons), effects (colour, alpha), actions and data (variables the game sets, such as `Radio/RadioGameMode`).

## Container

All numbers are little-endian.

| Part | Contents |
|---|---|
| version | a short string (u8 length, bytes): `MemeFile 2.0` |
| string table | short strings until an empty one; entry 1 is the first. Holds class names (`dice::meme::TransformNode`) and object names (`Radio/RadioAlpha`) |
| root | u16 class index, then the root object's payload, without a record header (`Object::loadNew`) |

In the body, an object's name and class are u16 indices into the string table, 0 for none.

## Object record

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | size of the record, counted from this field |
| 4 | u16 | object name (0: anonymous) |
| 6 | u16 | class name |
| 8 | … | the class's `onStream` fields, base class first |

- **Named objects:** a named object is shared. A later record with only its name refers back to it, and a name with no class loads `menu/<name>` as a separate file (`Object::loadNewStream`; for example `SplashScreenLayer`).
- **Null records:** a record with neither name nor class (size 8) is a null pointer, such as a node without a next node.
- **Sizes:** the loader checks each record's size after reading it, so a reader can skip classes it does not know.
- **Class 0:** every class-0 record in the files has size 8: 7,710 null records and 552 references by name.

Field types (`IStream`; the letter is the one `tools/meme.py` and the tables below use):

| Type | Bytes | Read by |
|---|---|---|
| `o` object | an object record (above); a null record for none | `streamObject` and the typed variants (action, data, effect, event, function, node, style, tree) |
| `L` list | object records up to a null record | `streamList`, `List::onLoad` |
| `f` float | 4 | `streamFloat` |
| `i` int | 4, signed; also index fields (`Event type`), whose names come from a table in the executable | `streamInt`, `streamIndex` |
| `B` ubyte | 1 | `streamUbyte` |
| `b` bool | 1, non-zero is true | `streamBool` |
| `c` wide char | 4 | `streamWchar` |
| `s` string | u32 length, bytes | `streamString` |
| `w` wide string | u32 count, then u16 characters | `streamWstring` |
| `p` path | u8 length, bytes: a picture (`Menu/menu_profile_512x256.tga`), font (`standard6.dif`) or sound | `streamPicture`, `streamFont`, `streamSound` |

`Coordinate2` is two floats, `Color` and `Rectangle` four.

## Class layouts

Each class streams its base class's fields first, then its own. `Object`, `Data`, `Action` and `Effect` stream nothing, and classes without an `onStream` of their own (`NameNode`, `Function`, the comparison data, most styles) stream just their base's. `BfGaugeNode` is the odd one out: its `onStream` does not call `Node`'s, so it has no next node (no objects in the files).

The field names are ours, from the labels the decompiled code passes to each stream call. **Objects** counts the objects of the class in the 94 files; **Decoded** those whose layout reads the record to its exact size. Every class in the files decodes all its objects.

### Nodes: layout and tree

| Class | Base | Fields after the base's | Objects | Decoded |
|---|---|---|---|---|
| `TransformNode` | `Node` | x f, y f, width f, height f, transformed_node o | 4,769 | 4,769 |
| `EffectNode` | `Node` | effect o | 1,439 | 1,439 |
| `SplitNode` | `Node` | split_node o | 952 | 952 |
| `CullNode` | `Node` | data o, in_time f, out_time f | 916 | 916 |
| `TranslateNode` | `Node` | x o, y o | 109 | 109 |
| `NameNode` | `Node` | — | 74 | 74 |
| `BfTransformNode` | `Node` | x o, y o, width f, height f, transformed_node o | 43 | 43 |
| `PathNode` | `NameNode` | — | 21 | 21 |
| `DisableNode` | `Node` | disable_data o | 11 | 11 |
| `BfTransformNodeSize` | `Node` | x f, y f, width o, height o, transformed_node o | 7 | 7 |
| `ClipNode` | `Node` | — | 7 | 7 |
| `VariableEffectNode` | `EffectNode` | effect_level o | 2 | 2 |
| `Node` | `Object` | next_node o | base only | — |

### Actions and events

| Class | Base | Fields after the base's | Objects | Decoded |
|---|---|---|---|---|
| `SetVariableAction` | `Object` | variable o, data o | 2,293 | 2,293 |
| `ActionListAction` | `Object` | action_list L | 1,185 | 1,185 |
| `CullEventActionNode` | `ActionNode` | event o | 914 | 914 |
| `CallFunctionAction` | `Object` | function o | 799 | 799 |
| `Function` | `Object` | — | 797 | 797 |
| `TypeEvent` | `Event` | event_type i | 731 | 731 |
| `ButtonEvent` | `Event` | event_type i, button_type i | 358 | 358 |
| `CullVariableAndEventActionNode` | `ActionNode` | variable o, event o | 256 | 256 |
| `SetPathAction` | `Object` | path_node o, destination_node o, in_time f, out_time f, in_wait_time f, out_wait_time f, paint_outnode_over_innode b | 253 | 253 |
| `RemoveEventAction` | `Action` | — | 57 | 57 |
| `ExtendedButtonEvent` | `ButtonEvent` | repeat_count i | 54 | 54 |
| `TimeoutActionNode` | `ActionNode` | timeout_time f | 29 | 29 |
| `AnyKeyEvent` | `Event` | event_type i | 27 | 27 |
| `ToggleVariableAction` | `Object` | variable o | 27 | 27 |
| `CullVariableActionNode` | `ActionNode` | variable o | 26 | 26 |
| `ActionNode` | `Node` | action o | 13 | 13 |
| `BfVariableTimeoutActionNode2` | `ActionNode` | current_time o, timeout_time o | 11 | 11 |
| `SplitAction` | `Object` | action_1 o, action_2 o | 6 | 6 |
| `SetStringAction` | `Object` | variable o, data o | 5 | 5 |
| `BfVariableTimeoutActionNode` | `ActionNode` | timeout_time o | 3 | 3 |
| `ActionFunction` | `Object` | action o | 2 | 2 |
| `Event` | `Object` | input_index B | base only | — |

### Event and button indices

`event_type` and `button_type` are indices whose names are tables in the executable (Mac client `dice::meme::Event::name`, `Button::buttonName`): **verified names**. The use column is what the bf1942 menus hang on them (`input_index` is 0 everywhere).

| Event type | Name | Use in the files |
|---|---|---|
| 0 | No event | — |
| 1 | ButtonPress | `TypeEvent` 121: select sounds (`Sound/PlayMenuOk`) in buttons; with a button, `ButtonEvent` (below) |
| 2, 3 | ButtonRelease, ButtonReleaseOutside | — |
| 4–6 | UnicodePress, UnicodeRelease, UnicodeReleaseOutside | — |
| 7, 8 | GainFocus, LostFocus | — |
| 9 | PointerIn | 351: highlight sounds (`Sound/PlayMenuHighLight`), mouse-over variables |
| 10 | PointerOut | 168: mouse-over variables cleared |
| 11, 12 | PointerMove, PointerMoveOut | — |
| 13 | PreShow | 39: loading options, starting a campaign, focus effects |
| 14 | PostShow | 12: `PostShowEvent`, `IsMainMenu` |
| 15 | PreHide | 19: fade-outs, `Profile/ShowMainProfile` |
| 16 | PostHide | 2: leaving the server lists |
| 17 | PreWaitShow | 17: the navigation's move between rows, second rows, fade-ins |
| 18 | PreWaitHide | — |
| 19–22 | Quit, Disable, Enable, Update | — |

| Button type | Name | Use in the files (all with event type 1) |
|---|---|---|
| 0 | No button | — |
| 1 | Select | 315: check boxes, key binding, the load menu's cancel |
| 2–4 | Cancel, Back, Edit | 3 is `Back` (3: back to the main navigation) |
| 5–8 | Leftwards, Upwards, Rightwards, Downwards | 5 and 7: the navigation's previous and next button; 8: open the row below |
| 9–13 | Home, End, PageUp, PageDown, Insert | — |
| 14 | Delete | 1: remove a level from a custom game |
| 15, 16 | Backspace, Tab | 16: 1, focus to the other level list |
| 17, 18 | Start, Enter | 18: 13, start a campaign, confirm dialogs |
| 19, 20 | Scroll up, Scroll down | — |

### Nodes: pictures, text, controls

| Class | Base | Fields after the base's | Objects | Decoded |
|---|---|---|---|---|
| `TextNode` | `Node` | string o, style o | 1,823 | 1,823 |
| `PictureNode` | `Node` | picture p | 1,243 | 1,243 |
| `BfNavigationButtonNode` | `Node` | picture p, mouse_over_picture p, clicked_picture p, action o, mouseover_button b, index i, current_mouseover_index o, current_clicked_index o, mouseover_active o, width f, height f | 246 | 246 |
| `BfButtonNode` | `Node` | picture p, mouse_over_picture p, action o, width f, height f | 161 | 161 |
| `BfAddSubNextEffectNode` | `Node` | value o, end_value o, start_time o, start_percentage o, end_time o, delay o, up o, next_action o, go o | 123 | 123 |
| `BfTextNode` | `Node` | string o, style o, type o | 71 | 71 |
| `BfAddSubEffectNode` | `Node` | value o, end_value o, start_time o, start_percentage o, end_time o, delay o, up o, go o | 43 | 43 |
| `VariablePictureNode` | `Node` | first_part o, middle_part o, last_part o | 37 | 37 |
| `BfVariablePictureFillNode` | `Node` | picture p, fill_picture p, data o, maximum_value o, size i, horizontal_align b, fill_order b | 35 | 35 |
| `BfSliderNode` | `Node` | cursor_node o, data o, minimum_value f, maximum_value f, number_visible f | 30 | 30 |
| `BfNewListBoxNode` | `Node` | listbox_data o, font p, select_action o, focus_action o, step_sound p, select_sound p, failed_select_sound p, row_height f, isselectable b, border_or_not b, background_color_red f, background_color_green f, background_color_blue f, background_color_alpha f, scrollbar_width f, frame_color_red f, frame_color_green f, frame_color_blue f, frame_color_alpha f, select_color_red f, select_color_green f, select_color_blue f, select_color_alpha f, show_tooltip b, scrollbar_offset_from_border f | 26 | 26 |
| `BfEditNode` | `Node` | font p, string o, max_characters i, select_action o, editbox_data o, focus b | 16 | 16 |
| `BfEditNodeInt` | `Node` | font p, int o, string o, min_value i, max_value i, select_action o, editbox_data o, focus b | 22 | 22 |
| `BfCreditsNode` | `Node` | value o, end_value f, reset_value f, time f, go o | 6 | 6 |
| `BfOccupiedVehicleNode` | `Node` | position i, draw_debug_pic b, bfoccupiedvehicledata o | 6 | 6 |
| `BfScrollPictureNode` | `Node` | scroll_picture p, data o, maximum_value o, y_offset i, size i, var_size o, maintain_value o, from_bottom b | 6 | 6 |
| `BfVariablePictureNode` | `Node` | picture_str o, redraw o | 4 | 4 |
| `BfLocaleNode` | `Node` | locale o | 3 | 3 |
| `BfCrosshairNode` | `Node` | radius o, thickness o, outline_thickness o, deviation o, color o, outline o | 2 | 2 |
| `BfFixedSliderNode` | `Node` | cursor_node o, data o, minimum_value f, maximum_value f, number_visible f, interval f | 2 | 2 |
| `BfVariablePictureFillNode2` | `Node` | picture o, fill_picture o, data o, maximum_value o, size o, horizontal_align b, fill_order b | 2 | 2 |
| `BfBinkNode` | `Node` | bink_filename o, background_picture o, fade_time f, play o | 1 | 1 |

### Effects

| Class | Base | Fields after the base's | Objects | Decoded |
|---|---|---|---|---|
| `ColorEffect` | `Object` | red f, green f, blue f, alpha f | 1,054 | 1,054 |
| `VariableColorEffect` | `Object` | red o, green o, blue o, alpha o | 292 | 292 |
| `BfMultiplyColorEffect2` | `Object` | alpha o | 74 | 74 |
| `RotateEffect` | `Object` | start_angle o, angle_multiplyer o | 18 | 18 |
| `AlphaFadeEffect` | `Effect` | — | 2 | 2 |
| `RotateAroundCoordinateEffect` | `RotateEffect` | x o, y o | 1 | 1 |

### Styles

| Class | Base | Fields after the base's | Objects | Decoded |
|---|---|---|---|---|
| `Style` | `Object` | font_handle p | 807 | 807 |
| `CenterAlignedStyle` | `Style` | — | 504 | 504 |
| `RightAlignedStyle` | `Style` | — | 420 | 420 |
| `BfOutlineStyle` | `Style` | — | 66 | 66 |
| `BfStyle` | `Style` | — | 53 | 53 |
| `BfCenterStyle` | `Style` | — | 26 | 26 |
| `BfStyle2` | `Style` | — | 13 | 13 |
| `BfLeftOutlineStyle` | `Style` | — | 5 | 5 |

### Data

| Class | Base | Fields after the base's | Objects | Decoded |
|---|---|---|---|---|
| `WstringData` | `Object` | value w | 12,967 | 12,967 |
| `IntData` | `Object` | value i | 5,154 | 5,154 |
| `BoolData` | `Object` | value b | 4,823 | 4,823 |
| `FloatData` | `Object` | value f | 2,849 | 2,849 |
| `StringData` | `Object` | value s | 1,630 | 1,630 |
| `BfLocaleData` | `Object` | valid o | 1,096 | 1,096 |
| `BfLocaleStringData` | `Object` | locale o, valid o, string_id o | 1,093 | 1,093 |
| `EqualData` | `LogicalData` | — | 526 | 526 |
| `PointerYData` | `Data` | — | 316 | 316 |
| `PointerXData` | `Data` | — | 315 | 315 |
| `NotEqualData` | `LogicalData` | — | 251 | 251 |
| `AndData` | `LogicalData` | — | 179 | 179 |
| `DataListData` | `Object` | data_list L | 160 | 160 |
| `IndexDataData` | `Object` | data o, index o | 160 | 160 |
| `NotData` | `Object` | data o | 135 | 135 |
| `LessData` | `LogicalData` | — | 129 | 129 |
| `OrData` | `LogicalData` | — | 122 | 122 |
| `BfEditData` | `Data` | — | 31 | 31 |
| `BfListBoxData` | `Object` | create_new_action o, create_new_string o, profile_name o | 26 | 26 |
| `LessEqualData` | `LogicalData` | — | 16 | 16 |
| `AddData` | `OperatorData` | — | 14 | 14 |
| `DivData` | `OperatorData` | — | 14 | 14 |
| `SubData` | `OperatorData` | — | 9 | 9 |
| `BfOccupiedVehicleData` | `Object` | — | 6 | 6 |
| `BfColorData` | `Object` | red f, green f, blue f, alpha f | 4 | 4 |
| `MulData` | `OperatorData` | — | 3 | 3 |
| `FloatRefData` | `Data` | — | 1 | 1 |
| `LogicalData` | `Object` | data_1 o, data_2 o | base only | — |
| `OperatorData` | `Object` | data_1 o, data_2 o | base only | — |

The 60 classes with an `onStream` but no objects in the files (`BfAnimationNode`, `BfPictureFillNode`, `BfSelectButtonNode`, `SliderNode`, `PushPathAction`, `PopPathAction`, `VertexColorEffect`, …) have their layouts in `tools/meme.py` too; they are **unverified**. `Tree` and `NavigateTreeObject` are left out: `Tree` streams a linked structure of its own (`TreeObject::stream`).

**Fallback:** an object of a class without a layout, or whose layout does not fill its record, is scanned for records whose class index names a `dice::meme::` class. No object in the files needs it now. The scan found 31 records that were not there (floats that looked like a header), which is why the count was once 63,761.

## How the menus fit together

Described from `bf1942` (`tools/meme.py tree <BF1942_DIR> bf1942 menu/<name>` prints any file):

- **Paths and layers.** `menu/Battlefield` holds a reference to `Path`, a `PathNode` whose next node is `BattlefieldMenu`, the root of the front end. `BattlefieldMenu` stacks the layers: background, logo, menu, main navigation, second navigation, button navigation, keyboard navigation, chat, profile, confirmation, exit, help, splash screen. Each `…Layer` file is a `PathNode` whose next node is a reference by name to the screen shown in it (`MenuLayer` → `MainMenu`, `MainNavigationLayer` → `MainMenuNavigation`).
- **Navigation.** Buttons switch screens with `SetPathAction` (path node: a layer; destination node: a screen file; in and out times). The main navigation (`MainMenuNavigation`, `MainNavigation<Section>`) leads to single player (campaign, skirmish), multiplayer (internet, LAN, create game, custom game), options (general, video, sound, controls), intro and credits. `menu/MainMenu` itself is only the profile panel.
- **Buttons.** A `TransformNode` places a `BfButtonNode` (or `BfNavigationButtonNode`) with its picture, mouse-over picture and size; its action is usually an `ActionListAction` of `SetVariableAction`, `SetPathAction` and `CallFunctionAction`. Inside, `CullEventActionNode`s play sounds on events (`TypeEvent` 9 and 1 around the highlight and select sounds), and a `TextNode` draws a `BfLocaleStringData` (a lexicon key such as `PROFILE_USE`) in a `Style` with a font.
- **CUSTOM GAME** lists the folders of `Mods/` whose `init.con` names a mod: `game.CustomGameName`, `…Version`, `…Url`, `…Info` (after `setCustomGame` or `customGame`, both in the retail files; names and infos are lexicon keys). ACTIVATE restarts the original with that mod; ours opens its menu. Mods but the current one are at 80 % white.
- A double click on a list's row runs its `select_action` (within 0.5 s: ours), the first click `focus_action`.
- **Game calls.** `Function` objects are named entry points into the game, 37 groups in `bf1942` (front end and HUD): `Skirmish/StartSkirmish`, `Campaign/StartCampaign`, `Host/Lan/HostLanGame`, `Host/Internet/HostInternetGame`, `Join/Lan/JoinLanGame`, `Join/Internet/JoinInternetGame`, `Profile/UseProfile`, `Options/Video/SaveVideoOptions`, `Exit/Exit`, the scoreboard and kit selection. The engine binds the `Skirmish`, `Profile`, `Sound` and `Exit` groups (below); `Host`, `Join` and `Campaign` remain.
- **Variables.** Named data objects (`Radio/…`, `Profile/ShowMainProfile`, `Options/…`, `Kit/…`) are the variables the game and the menus share; `CullNode`, `CullVariableAndEventActionNode` and the comparison data (`EqualData`, `AndData`, …) show or hide parts of the tree from them.

## Coordinates

Positions are in an 800 × 600 screen and nest: a `TransformNode` places its transformed node relative to its own position.

The soldier's health icon (`Soldier/SoldierHealthBarIcon` in `menu/InGame`) sits under a `TransformNode` at (90, 525), 64 × 64, and an inner one at (−43, 0). That gives (47, 525), which matches the (47.5, 525) measured on captures of the original ([hud.md](hud.md)).

## Drawing the menus (C++ engine)

`obf_mapview <BF1942_DIR> <mod> --menu` draws the front end from `menu/Battlefield` (`engine/menu.*`), in the 800 × 600 space stretched per axis to the window. The rules below are **our reading of the files, checked only by eye** (the main menu, its quit dialog, and the bf1942 and xpack2 backgrounds come out whole and in place); those that name a Mac client function follow the decompiled code (read for facts), the others are not checked against the original's code.

- **Chains.** A node's next node is the rest of its chain and inherits the state the node leaves: `CullNode` stops the chain when its data is false (a node without data is kept), `EffectNode` multiplies the colour (`ColorEffect` values, `VariableColorEffect` from its data, `BfMultiplyColorEffect2` the alpha), `TranslateNode` moves it by its data.
- **Transforms.** `TransformNode` (and `BfTransformNode`, `BfTransformNodeSize` with data for position or size) draws its transformed node in the rectangle x, y, width, height, relative to the enclosing one; its next node goes on in the enclosing rectangle. Rows such as (6, 10), (6, 26), (6, 42) in a list only make sense that way.
- **Splits.** `SplitNode` draws its split node first, then its next node: `BattlefieldMenu`'s outermost split holds the background, the innermost the splash screen.
- **Pictures.** `PictureNode` fills the rectangle with `menu/texture/<picture>` (`Menu/Background.tga` is `menu/texture/menu/background.tga`, others `.dds`); the textures are the size of their rectangles (`menu_addserver_512x128` in 512 × 128). `VariablePictureNode` joins its three parts' strings into the picture's name (`Kit/Icons/KitIcon1`, set by the game). A name that starts with `../` is a level's own picture, from the root: `../Bf1942/Levels/Wake/Menu/thumbnail.tga`; retail files write one `../` or two for the same place. An empty picture fills it with the current colour (the black behind the background, dimmed dialogs). `BfBinkNode` plays `<bink_filename>.bik` from the mod's folder, over and over, while `play` is true, else shows its `background_picture` ([bink.md](bink.md)); `menu/Background` turns `PlayBink` off over a game.
- **Text.** `TextNode` / `BfTextNode` write their string in the style's `.dif` font ([hud.md](hud.md); the English ones, directly under `font/`) at the top of the rectangle, centred for `CenterAlignedStyle` and `BfCenterStyle`, right-aligned for `RightAlignedStyle`, else left. `WstringData` and `StringData` are the text; `BfLocaleStringData` looks its `string_id` up in `lexiconAll.dat` (the mod's, then bf1942's: xpack2's has few menu keys). `BfStyle`, `BfStyle2` and `BfCenterStyle` break it at blanks and line ends to fit the rectangle, 1.5 font heights a line (`BfStyle2`: 1.25), down to its bottom (Mac client `BfStyle::onPaint`).
- **Buttons.** `BfButtonNode` and `BfNavigationButtonNode` draw their picture in the rectangle, the mouse-over picture when the mouse is in their width × height; a `BfNavigationButtonNode` shows its clicked picture while `current_clicked_index` equals its index. A click runs their action and sets `current_clicked_index` to their index.
- **Edit boxes.** `BfEditNode` and `BfEditNodeInt` show their string in their `font`. A click in the rectangle of a `BfEditNode`'s enclosing transform focuses it, a click outside (or the box no longer drawn) ends it. While focused it takes the typed text at its caret, up to `max_characters` (0: no limit), and the keys Left, Right, Home, End, Delete and Backspace; Enter runs `select_action` and ends the typing, Esc ends it (without leaving the menu). A caret one unit wide blinks 0.4 s on, 0.4 s off (Mac client `BfEditNode::onButtonPress`, `onUnicodePress`, `onUpdate`). Ours puts the caret at the end on a click, not under the pointer; `BfEditNodeInt` is not typed in.
- **Sliders.** `BfSliderNode` and `BfFixedSliderNode` draw their `cursor_node` in a rectangle `number_visible` × width / (maximum − minimum) wide, placed by `data`'s value. A press beside the cursor moves it by its own width until it is under the mouse, then it follows the mouse until the button is up. Whole-number data are rounded, the fixed one goes up to the next multiple of `interval`, and the value is kept in the range (Mac client `onButtonPress`, `onUpdate`, `alignValue`, `IntData::set`).
- **List boxes.** `BfNewListBoxNode` draws the rows the game gives its `listbox_data` (by that `BfListBoxData`'s name) in the `font`. The rules are the Mac client's (`BfNewListBoxNode::onPaint`, `onButtonPress`, `BfListBoxData`), their numbers the Windows executable's, and the rows land in the files' frames (**verified** on our screenshots of the profile and level lists; no picture of the original's compared). With H the height, R `row_height`:
  - the ground over the whole rectangle; with `border_or_not`, a frame 2 thick from R to H − R in the `frame_color`.
  - Rows shown: H / R − 2. The first one's text line is 2R down, the text 10 in; the selected row is a bar from 2 to 4 + `scrollbar_width` + 2 × (`scrollbar_offset_from_border` + 1) short of the right side, R + 2 down and R high. A picture cell's top is its own offset above the text line (11 on the scoreboard, 14 with x − 5 for a mod's mark in a level list).
  - Columns are offsets from the text's start (`addColumn`). A text stops with the letter that crosses 20 before the next column, or 50 before the right side in the last.
  - Scroll bar: `scrollbar_width` wide, `scrollbar_offset_from_border` from the right, 25 down, white; height (H − 25 − 2R) × shown / all, 4 at least, over a track of H − height − 52; with all rows shown H − 25 − 1.5R − 5. Pages beside it, drags on it; the wheel moves a row. The scoreboard's lists have none.
  - A click (R × 2 − 12 to H − R × 2 + 12) selects the row, the last one if below it, and runs `focus_action`.
- **Actions.** `SetPathAction` makes its path node (a layer's `PathNode`) lead to the destination screen; `SetVariableAction`, `SetStringAction` and `ToggleVariableAction` set a named data object (shared by name across files, the first definition giving the start value); `CallFunctionAction` names a game call (printed, not run, but for the bound ones below; `Exit/Exit` closes the window; `Sound/…` plays a menu sound, below). `TimeoutActionNode` runs its action once, `timeout_time` seconds after it is first drawn; `CullVariableActionNode` when its variable turns true.
- **Events.** `CullEventActionNode` runs its action when its event matches; `CullVariableAndEventActionNode` also needs its variable true (none: always). `TypeEvent` matches on its event type (a press of any button), `ButtonEvent` and `ExtendedButtonEvent` on type and button (Mac client: `TypeEvent::onCheck`, `ButtonEvent::onCheck`, `Cull…ActionNode::onEvent`; numbers in [Event and button indices](#event-and-button-indices)). Pointer events go to each event action node from the rectangle of its enclosing transform: `PointerIn` when the mouse enters it, `PointerOut` when it leaves, and a left click in it is a `ButtonPress` of `Select` (**our reading**). Show and hide events go to every event action node of a screen's tree, culled parts left out.
- **Keys.** A key is a `ButtonPress` of its button (Mac client `Ref2System::onPreUpdate`, keys of the retail `Controls.con`): the arrows 5 to 8, Backspace `Back`, Enter, Tab, Delete, Page Up and Down. It goes through the tree until a node takes it (`ButtonPressIterator`): an action node whose event and variable match; `AnyKeyEvent` matches any key, and with a `RemoveEventAction` keeps it from the rest, as the questions do. **Ours:** what is drawn last is asked first (the client's code, as read, asks in drawing order, which would let the screen under a question have its Enter), `TypeEvent`s take no keys, and the list the arrows move is the one last clicked, else the first drawn. So the arrows go along the navigation (`KeyboardNavigationMenu`; `current_mouseover_index` is the lit button), Down opens, Backspace goes back to the main row and Enter starts the screen's game. `CreateGameMenu` turns its Tab off.
- **Screen switches.** A `SetPathAction` that changes a layer's screen (Mac client: `PathNode::setPath`, `iterateUpdate`, `iteratePaint`): the old screen gets `PreWaitHide`, waits `out_wait_time`, gets `PreHide`, fades out over `out_time`, gets `PostHide` and goes; the new one gets `PreWaitShow`, waits `in_wait_time`, gets `PreShow`, fades in over `in_time` and gets `PostShow`. A time of 0 is at once; a timed wait starts its fade on the next frame. A switch during a switch first sends both screens the events they have not had. The screen a layer is loaded with gets none. The fade multiplies the alpha (**unverified**: the client scales a value of its effect pipe by the phase). `paint_outnode_over_innode` set draws the old screen over the new one, as its name says (**unverified**: the decompiled branch reads the other way; the switches checked leave it clear). Clicking SINGLEPLAY: the main navigation switches over 1 s; at once its `PreWaitShow` (17) starts the move of `Navigation/NavigationY` from 85 to 58 (0.1 s) and puts `SingleplayerNavigation` (CAMPAIGN, INSTANT BATTLE) in the second navigation layer; `PostShow` (14) after 1 s sets `IsMainMenu` and calls `PostShowEvent`.
- **Animations.** `BfAddSubEffectNode` and `BfAddSubNextEffectNode`, while `go` is true: after `delay` seconds they move `value` towards `end_value`, `start_percentage` of the way at an even speed over `start_time` and the rest over `end_time`; at the end they set `value` to `end_value` and `go` to false, and the Next one runs `next_action` (Mac client `onUpdate`; `up` is read but unused). `go` false resets them. The time step is the frame's. The opening's buttons and the profile panel come in one after the other, done about 2 s after the background.
- **Sounds.** The buttons' sounds are game calls (`Sound/PlayMenuHighLight` on `PointerIn`, `Sound/PlayMenuOk` on a press, …), each a patch of `Menu/MenuSound.ssc` (Mac client `BfMenu::initSound`, `playMenu…`): `PlayMenuOk` and `PlayLoadMenuOk` 5, `…Cancel` 6, `PlayMenuCheck` 7, `…HighLight` 8, `PlayMenuInvalid` 9, `PlayMenuUnCheck` 10, `…StartGame` 11. The script heads its patches with comments (5 `Ok`: `menuback.wav`; 8 `HighLight`: `menuchange.wav`). `obf_mapview` plays them through the engine's mixer ([sound.md](sound.md)), or prints them without a device (`--shot`).
- **Opening.** No menu file sets `InitEffect` to 0; at 2 (its value in the files) `BattlefieldMenu` shows everything but `menu/Background` waits, so the game must set it. We set it to 0: the background's `TimeoutActionNode` then, after 2 s, sets it to 1, shows the background and starts the fade-ins, and the main menu (`MainMenu`: the profile panel) appears.
- **Skirmish (bound game calls).** The `SkirmishMenu` screen (instant battle) holds the level list `Skirmish/SkirmishLevelsList`, the team list setting `Campaign/Team` (1 axis, 2 allies), and sliders and edit boxes for `Skirmish/SkirmishAiSkill`, `Skirmish/SkirmishBotRatio`, `Skirmish/SkirmishNrOfLives`, `Options/General/SkirmishPercentageOfCpu`; `SkirmishNavigation`'s START button calls `Skirmish/StartSkirmish`. The engine fills the list with the levels of the mod stack that have single player scripts (sorted, `_` shown as a space; the original's own filter is unread). `Skirmish/InitSkirmish` takes the settings and the last level from the current profile ([profiles.md](profiles.md)); `Skirmish/StartSkirmish` saves them there and plays the selected level with them ([weapons.md](weapons.md#skirmish-single-player)). `Skirmish/SkirmishOverallDifficulty` is the three sliders' mean × 25 (Mac client `SkirmishMenu::update`). 10 s after the round ends the menu comes back without the profile panel; closing the window quits. Esc in the game opens the menu over it (next item). The way there: SINGLEPLAY shows the second row (`SingleplayerNavigation`) on a show event, its SKIRMISH button puts `SkirmishNavigation` in `ButtonNavigationLayer`, whose event 13 puts `SkirmishMenu` in `MenuLayer`. The clicks SINGLEPLAY → INSTANT BATTLE → a level → START reach the game (checked: `--click 78 100 --click 185 98 --click 470 367 --click 725 549` starts El Alamein); `--path MenuLayer SkirmishMenu --path ButtonNavigationLayer SkirmishNavigation` sets those two layers at the start instead.
- **Level pictures.** The game sets `Skirmish/SkirmishMap` to the chosen level's `menu/thumbnail.dds` (Mac client `SkirmishMenu::selectSkirmishLevel`; every level with single player scripts has one). While a level loads the original shows `menu/LoadMenu` (`StartingGame` 3, `Load/LoadState` 2 for a skirmish, `SkirmishMenu::restartStartSkirmish`): `Load/LoadPicture`, the picture the level's `menu/init.con` names with `game.setLoadPicture` (`Load/Eastern2.tga`, or a level's own with `../`), `Load/LevelName` (`BRIEFING_LOADING` and the level's name) and `Load/LoadPercent`, a `BfVariablePictureFillNode`: `picture` whole, `fill_picture` over it as wide as data / maximum_value. The briefing texts of that menu are the campaign's. The original's percentage is the kilobytes read over those of the last time, kept in a file for each level (`RenderSetup::enableLoadScreen`), redrawn 30 times a second. **Ours** draws the same menu and counts files read against 5,000 (retail levels read 4,400 to 5,900); Escape gives up and goes back to the menu.
- **Over a game.** The menu key shows the menu and, in a single player game, pauses it and turns its sound off; the same key goes back and lets it run again (Mac client `Setup::processGameInput`, `toggleGamePause`; on a server the game goes on). `Join/Disconnect/ShowDisconnect` is then 2 for a single player game (by its use in `ExitMenu`: END CURRENT GAME) or 1 (DISCONNECT); its question calls `Join/Disconnect/Disconnect`. `StartingGame` is the game running, −1 none, 0 a skirmish; the questions take their text by it (0, 1, 4 single player, 2, 3 on a server). `Skirmish/StartSkirmish` over a game sets `Skirmish/ShowSkirmishDisconnectConfirm` to 1, which asks; yes sets 2 and calls it again (Mac client `SkirmishMenu::startSkirmish`). Ours does this for a game started from the menu, on a server too (sound off there as well); it loads the menu anew each time (0.1 s), so it always opens on its first screen, and sets `FocusEffect/Init/ShowBackground` and `AlphaRight` itself, as the opening leaves them. After END CURRENT GAME the original starts its program again; ours shows the menu.
- **Profiles (bound game calls).** The profile panel (`MainMenu`) shows the install's profiles, and NEW, USE and DELETE create, use and delete them on disk ([profiles.md](profiles.md)); it is shown at the start and goes once a profile is used, as in the original. `PostShowEvent` sets `IsMainMenu` about a second later, as the Mac client's `BfMenu::postShowEvent` and `updateMainMenu` do.
- **Multiplayer (bound game calls).** `LocalMenu` calls `Join/Lan/StartLanJoin` when shown and fills the list `BfLanServerList`: five columns (server with a padlock for a password, players, ping, game type, map; positions ours, from the headings) from the answers to a broadcast query ([network.md](network.md#third-attempt-2026-11-10-maintainer-present)). `Join/JoinAddServer` joins `IP1` : `Port`; the box holds the files' example address until typed in. Over a game the menu asks first (`Show…DisconnectConfirm`). A failed join comes back to `LoadMenu` with `Join/ShowFailedToJoin` (1 no connection, 2 version, 4 full, 5 banned) or `Password/ShowPassword` (2 asks, 1 the password was wrong; `Password/JoinPassword` tries again). The original gives up at the third wrong password, ours does not.
- **Internet list (bound game calls).** `InternetMenu` has the same columns (`InternetMenu::registerMenuData`) in `Join/Internet/InternetServerList`. `StartInternetJoin` on showing, UPDATE (`UpdateInternetServers`) and STOP (`PostHideInternetServers`, while `Join/Internet/Updating`); REFRESH asks the listed ones again. `Headings/Sort<column><Asc or Desc>` sort. `Filter/<column>Filter` are the texts over the list: part of a name, or `<100`, `>=4`, `8` for numbers; the boxes are `Filter/NonPasswordFilter`, `DedicatedOnlyFilter`, `NonEmptyOnlyFilter`, `PureOnlyFilter` (**unverified**: `content_check`), `PunkbusterOnlyFilter`. **Ours:** the list is fetched when the screen opens, most players first, and the filters' texts match anywhere.
- **Options (bound game calls).** Sound, mouse, general and video, see [profiles.md](profiles.md#options).
- **Text sits on whole pixels.** `Style::offsetRect` (Mac client) rounds where a text starts, or the filter blurs centred ones; ours rounds each letter.
- **Not done.** Tab stops and focus outside edit boxes, `CullNode` in and out times, rotation and blend effects (`RotateEffect` turns a picture about its centre by `start_angle` + `angle_multiplyer` × a value of the effect pipe; units unknown), scroll and fill pictures, and the game calls but the skirmish, profile, `PostShowEvent`, sound and `Exit/Exit` ones.

## Open

- The names behind the blend functions' index fields.
- How the original binds data and function names (`Radio/RadioAlpha`, `Host/Lan/HostLanGame`) to its state and code; ours looks the bound ones up by name.
- What `Wstring` data hold (12,967 objects). `BfLocaleStringData` gives its `string_id` (a `StringData` key such as `MENU_SINGLEPLAY`) to the lexicon in our engine, which draws the right words; how `locale` and `valid` take part is not known.
- The `Width` / `Height` meaning when a node is not a picture.
