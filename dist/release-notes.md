**Test build of OpenBF1942-Plus for Windows (64-bit).** An independent reimplementation of the Battlefield 1942 engine: it contains no game files and needs a copy of Battlefield 1942 that you own.

**Playing:** download the zip, unzip it, run `play.bat` and give it your Battlefield 1942 folder (the one with `Mods`). It opens the original main menu: SINGLEPLAY → INSTANT BATTLE → a level → START plays conquest against bots. `README.txt` lists how to start a level directly, the options and the controls.

**New since v0.1.0:**
- The original main menu, drawn from the game's own menu files: fades, animations, sounds, the profile panel (it saves to your game's settings, as the original does) and the instant battle screen.
- Tanks and soldiers calibrated on a network recording of the original: top speeds, a gearbox, tank turning; the soldier runs at the original's 6.1 m/s.
- Bots: they leave ship decks for the shore, plan routes on the fine infantry map, and get a generated navigation grid on the 13 levels that have none. Vehicles no longer fall through bridges.
- Fixes: tinted skies on some levels, a plane started inside a bunker.

**What to expect:** an early prototype. Campaign, multiplayer and the options screens do nothing yet; Esc in the game quits instead of returning to the menu; cars are not calibrated; bots still get stuck in places.

**Please report what goes wrong** as an [issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose): the level, what you did, what happened, and the `play.log` written next to `play.bat`. Comparisons with the original game (a screenshot of each at the same spot) are especially useful.

Not affiliated with Electronic Arts or DICE. Licence: AGPL-3.0; SDL2 (zlib), libepoxy (MIT) and Jolt Physics (MIT) under their own licences, included in the zip.
