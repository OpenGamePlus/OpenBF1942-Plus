# Player profiles (Settings)

Status: **the files: read from a retail install (bf1942); the menu's handling: read from the Mac client decompilation** (`dice::bf::menu::Profile::initProfile`, `useProfile`, `saveProfile`, `deleteProfile`, `newProfile`, `selectProfile`, `getPlayerName`, `getValidSaveProfileName`, `getValidLoadProfileName`, `registerMenuData`, the `Profile` constructor; read for facts, not copied). What is marked unverified was not checked against the Windows game. Example values below are made up.

Profiles live outside the archives, in the install: `<BF1942_DIR>/Mods/<mod>/Settings/`. In retail only bf1942's `Settings` holds them; the xpack mods' hold only `Profiles/*/Controls` (which `Settings` a mod uses is **unverified**; the engine takes the mod's when it has `Profile.con`, else bf1942's).

## Files

All are console scripts ([conscript.md](conscript.md)) in plain text with `\n` line ends.

| File | Contents |
|---|---|
| `Profile.con` | the current profile: `rem ** Ann_Example **`, then `game.setProfile "Ann_Example"` (no line end after it) |
| `Controls.con` | the `rem` line, then `run Profiles/<p>/Controls/Common.con`, `…/Infantry.con`, `…/Land.con`, `…/Air.con` |
| `Sound.con`, `Video.con`, `GeneralOptions.con` | the `rem` line, then `run Profiles/<p>/<the same file name>` |
| `Profiles/<p>/` | one folder per profile: `GeneralOptions.con` (player name and options, headed `rem *** Generated ***`), `Sound.con`, `Video.con`, `VideoCustom.con`, `SinglePlayerSettings.con`, `Controls/` (the four control scripts), and the server browser's files (`Filter.con`, `ServerList.dat`, `ServerListFavorites.dat`) |
| `Profiles/Default/` | the template; never listed in the menu. Its `GeneralOptions.con` has an empty `PlayerName=` line |
| `Profiles/Custom/` | the profile the game ships with; shown under the lexicon's text for `Custom` (the engine shows `Custom`); cannot be deleted |
| `Default/` | default copies of the files above (its `Profile.con` names `Custom`); probably restored by `Setup::checkDefaultProfile` (**unverified**) |

The player name is the `game.setPlayerName "<name>"` line of the profile's `GeneralOptions.con` (or a `PlayerName=<name>` line, as in `Default`). A folder name has `_` where the menu shows a space (`Ann_Example` is shown `Ann Example`).

## The menu's profile panel

`menu/MainMenu` is the profile panel, culled by `Profile/ShowMainProfile` ([meme.md](meme.md)); `menu/ConfirmationMenu` holds a second panel (`Profile/ShowProfile`), the delete confirmation (`Profile/ShowDeleteProfile`, set by DELETE) and the name error (`Profile/ShowProfileError`). The game registers:

| Data | Meaning |
|---|---|
| `Profile/ProfileName` | the profile name edit box (16 characters) |
| `Options/General/PlayerName` | the player name edit box (23 characters) |
| `Profile/ProfileList` | the list: two columns, player name and profile name (`addColumn` 250 and 400; the engine starts the second column 250 units in, **unverified** as an offset) |
| `Profile/ShowMainProfile` | 1 from the start (the `Profile` constructor), 0 once a profile is used |
| `Profile/ShowProfile`, `Profile/ShowProfileError` | the second panel; the error dialog |

| Function | What it does |
|---|---|
| `Profile/InitProfile` | fills the list from the folders under `Profiles/` but `Default`, selects the current profile's row and puts its names in the edit boxes. The game also runs it at the start (`MenuManager::initProfile` → `loadProfile`, which reads `Profile.con` and quits with "Failed to load profile" without it) |
| `Profile/SelectProfile` | a click on a row: its names go to the edit boxes; the original also makes it the current profile at once (writes as below) |
| `Profile/NewProfile` | empties both edit boxes |
| `Profile/UseProfile` | a name that is empty or has any of `/ \ . * ? " : < > \| ' ; !` sets `ShowProfileError`. Else the folder (spaces as `_`; `Custom` and `Default` matched with case ignored) is created, when missing, as a copy of the current profile's folder; the player name is saved in it; `Profile.con`, `Controls.con`, `Sound.con`, `Video.con` and `GeneralOptions.con` are rewritten to point at it; `ShowMainProfile` and `ShowProfile` go to 0 and the list is filled again. The original then also saves the sound and video options and reloads the campaign list |
| `Profile/DeleteProfile` | deletes the selected row's folder; `Custom` is refused with the `ERROR_DELETE_CUSTOM_PROFILE` dialog |
| `Profile/ScrollUpProfileList`, `ScrollDownProfileList` | scroll the list |

## The start screen

The original opens on the profile panel whether a profile exists or not: the `Profile` constructor sets `ShowMainProfile` to 1 and only `UseProfile` sets it to 0 (**verified** in the decompiled code, not on the Windows game). The panel goes when USE is clicked.

`PostShowEvent` (called with the navigation's `PostShow`): when `IsMainMenu` is false it starts a 2 s timer, which `BfMenu::updateMainMenu` counts down by the frame time to below 1 and then sets `IsMainMenu`.

## Skirmish settings

`Profiles/<p>/SinglePlayerSettings.con` holds `Game.setSkirmishAiSkill`, `…BotRatio`, `…NrOfLives` (1–4), `…Team` (1 axis, 2 allies), `…Difficulty` (1 custom, 2 easy, …) and `Game.setSavedSkirmishMap <level>`; `GeneralOptions.con` holds `game.setSkirmishPercentageOfBots` and `…PercentageOfCpu`. The game reads them when the skirmish screen opens and writes them when a skirmish starts. The engine does the same, in the current profile only when it is listed; it replaces those lines and keeps the rest of the file. A newly chosen level is saved in lower case.

## Options

`Profiles/<p>/Sound.con` holds `game.setDisableSound`, `game.setMasterVolume` and `game.setMenuMusicVolume` (0–100), `game.setMusicOnOff`, `game.setQuality` and `game.setSoundDetail`: the menu's `Options/Sound/…` variables, loaded and saved by `Options/Sound/LoadSoundOptions` and `SaveSoundOptions`. `Controls/Infantry.con`, `Land.con` and `Air.con` hold `game.set<Inf|LandSea|Air>MouseSensitivity` (0–1) and `…MouseInvert`, saved with the key bindings by `Options/Controls/SaveAllControls`.

The engine (`options_call`) loads and saves these; of them the master and music volumes, both switches and the mouse take effect. That the volume is linear is **unverified**. The key boxes stay empty: keys are changed in the original game or in the files.

General (`GeneralOptions.con`, `Options/General/…` and `CrossHair/…`; names and ranges from the Mac client's `GeneralOptions` and the retail files):

| Command | Meaning | In the engine |
|---|---|---|
| `game.setPlayerName "<name>"` | the player's name | yes |
| `game.setCrossHairColor <r> <g> <b>` | 0–255 each | yes |
| `game.setStaticMinimap` | 1: north is up; 0: the small map turns with the player | yes; the large map never turns |
| `game.setMinimapTransparency` | 0–100: the map picture's alpha is 1 − v / 100 | yes |
| `game.setToolTip`, `game.setRadioToolTip` | hints on screen | kept only |

Video (`Video.con`, `Options/Video/…`; Mac client `VideoOptions`, `RenderSetup`):

| Command | Meaning | In the engine |
|---|---|---|
| `game.setGameDisplayMode <w> <h> <bits> [<hz>]` | display mode; the menu lists the screen's from 640 × 480 as `<w>x<h>x<bits>` | a window of that size, or the whole screen without borders from the desktop's size up |
| `game.setMenuViewdistance` | 1–100: per cent of the level's view distance; fog start and end follow from it | yes |
| `game.setShadows`, `game.setLightmaps`, `game.setEnvironmentMapping` | 0 / 1 | yes |
| `game.setEffectsQuality` | 1–3: particles a second × 0.3, 0.5, 1 | yes |
| `game.setRenderWhenSpawnMenu` | 0: no world behind the spawn screen (the menu's ALTERNATIVE SPAWN INTERFACE) | yes |
| `game.setGraphicsQuality` 1–3, `game.setDetailTexture` 1–5 | distance of the detailed models; texture detail (20–100 %) | kept only: the engine always draws the best |
| `game.setPerformance` | 0 custom, 1 low, 2 medium, 3 high | yes |

`Options/Video/ChangeVideoPerformance` runs `Settings/Default/Video{Low,Medium,High}.con`; leaving "custom" first writes its values to the profile's `VideoCustom.con`, read again when it is chosen. Every page's `Default…` call takes the values of `Profiles/Default` and saves them. Unlike the original, neither changes the display mode (those files say 800 × 600).

## In the engine

`engine/profile.*`: `Profiles::load`, `use`, `remove` and `profile_call` (the functions above). `obf_mapview <BF1942_DIR> <mod> --menu` reads the profiles at the start and writes to the install as the original does; `--profiles <Settings dir>` points it at another folder (a copy, for tests). How the writes are kept safe:

- an options file that is there and cannot be read is not written: `use` and `set_options` report the failure;
- every file is written to `<file>.obf-tmp` and renamed over the old one, so a failed write leaves the old file whole;
- a new profile is only created under `Profiles/`, from a name without path characters;
- a delete takes only a folder from the list, never `Custom`, `Default` or the current profile (the last two are ours), not through a link, and only when its real parent is `Profiles/`.

Differences: selecting a row only fills the edit boxes (USE makes it current); the player name loses `"` and control characters (the original's `GeneralOptions::makeValidPlayerName` is unread); of the profile's other options only the skirmish settings are written; `Custom` is not looked up in the lexicon.
