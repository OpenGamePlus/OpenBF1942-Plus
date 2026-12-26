**Test build of OpenBF1942-Plus for Windows (64-bit).** An independent reimplementation of the Battlefield 1942 engine: it contains no game files and needs a copy of Battlefield 1942 that you own.

**The news: the original game can play on our server.** An unmodified `BF1942.exe` joins `obf_server`, spawns, fights bots, drives tanks and goes on to the next round.

**Try it:** unzip, run `server.bat` (Berlin with bots), then in a command prompt in your Battlefield 1942 folder:

```
BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0
```

The first start can take a minute or two with nothing on screen: the programs are not signed, and some antivirus programs check them first. From another PC, use the server PC's address. `README.txt` has the details.

**We need your reports.** One person has played this, on Berlin only. What we most want to know:
- Aircraft, ships and landing craft: do they fly, steer and shoot as they should?
- Other levels: `server.bat El_Alamein`, `server.bat Wake`, …
- Two or more people on the same server.
- Any crash of the original game: what you were doing just before.

Open an [issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) with the level, what happened, what the original does, and `server.log` or `play.log` (they show player names, and `server.log` IP addresses: edit them out if you prefer).

**Also new since v0.2.0:**
- Our own window joins the server too (`--connect`).
- The menu's skirmish follows the original's rules, and Esc returns to the menu.
- Soldiers and tanks move at speeds recorded from the original; number keys pick the weapons the original's do.
- Stationary machine guns turn.

**Known gaps:** the server does not show in the game's server list; the scout's binoculars do nothing on it; no hit notice for falls and crashes; the menu's campaign, multiplayer and options screens do nothing yet; cars are not calibrated; bots get stuck in places. It is a test server: use it at home or with people you trust, not as a public one on the internet.

**Playing alone:** run `play.bat`: SINGLEPLAY → INSTANT BATTLE → a level → START.

Not affiliated with Electronic Arts or DICE. Licence: AGPL-3.0; SDL2 (zlib), libepoxy (MIT) and Jolt Physics (MIT) under their own licences, included in the zip.
