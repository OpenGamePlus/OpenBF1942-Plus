**Alpha of OpenBF1942-Plus for Windows and Linux (64-bit), and an experimental version for Android.** No longer an early prototype: it can be played from start to finish, but few levels have been tried by hand. An independent reimplementation of the Battlefield 1942 engine: it contains no game files and needs a copy of Battlefield 1942 that you own.

**Please update if you have v0.3.0 to v0.6.0:** over a slow connection, those versions could crash an original Battlefield 1942 server they joined. Since v0.6.1 the game does not send what caused it.

**New in v0.8:**
- Aircraft fly more smoothly with the mouse: a quick pull is no longer cut short, it holds the elevator as in the original.
- Weapons kick: each shot of a rifle, pistol or machine gun moves your aim as in the original. Automatic rifles and light machine guns climb while you hold the trigger.
- Anti-aircraft shells burst when they pass near a moving aircraft. They needed a direct hit before.
- Tank turrets and mounted guns follow a quick mouse, and heavy guns gather speed slowly, as in the original.
- After your last grenade or mine the next weapon comes to hand by itself. The M1 Garand reloads only once it is empty.
- On foot you see through your soldier's eyes only; the view from outside is for vehicles. When you die the camera rises over the body and turns to who killed you, as in the original.
- On Windows and Linux the game updates itself: when a newer version is out the menu asks, and on YES it downloads it, checks it and starts it. This begins with v0.8: get this one by hand. On Android the menu only tells you.
- The coastal gun and the Yamato's medium guns can be aimed from inside: the turret's walls no longer cover the sight.
- From outside, vehicles and guns are seen from behind their hull or base, as in the original: the picture no longer swings with the barrel, and there is no crosshair.
- The large map lets the world show through, as in the original.
- The menu shows the version and the commit it was built from, bottom right: name them in a report.
- Leaving a machine gun in a bunker no longer puts you on its roof.
- Android runs more smoothly: on the phone we try it on, about 45 to 55 frames a second where it was 25 to 40, with the same picture. It keeps that pace after you go to another app and back.
- Android: if you leave the app while it copies the game's files and come back, it no longer waits for ever.
- Vehicles that stand still cost the processor nothing until something moves them, on every system and on our server.
- Our server can stay open for days: junk sent to it no longer fills its log nor keeps people out for half a minute, and it tells players when it closes.

**New in v0.7.0:**
- Android, experimental: the same game and menu on a phone, with buttons on the screen. See below.
- Nothing is drawn beyond the level's view distance, as in the original: faster, above all in cities, and the sea's horizon is straight.
- The bots look for their way without stopping the game.
- Soldiers work the bolt of the No. 4 and K98 rifles after each shot, as in the original. By 6700XT_Dude, the project's first outside contribution.
- A new icon.

**New in v0.6.2:**
- The menu tells you when a newer version is out. It asks GitHub once each time the game starts, and downloads nothing; `README.txt` says how to turn it off. Earlier versions cannot tell you, so this is the one to have.

**New in v0.6.1:**
- MULTIPLAY → INTERNET lists the players' own servers, with sorting and filters. Joining uses the CD key of your installed game, as the original does (on Linux, put it in the environment variable `BF1942_CDKEY`). Entry was tried on one server, without the window: tell us how it goes. If the list looks short, above all the first time, press UPDATE. Servers of the expansions, and those that check the game's files, will probably turn you away.
- On Windows, the game or our server could close with a network error after someone it was talking to went away. Fixed.
- The game draws much less to show the same picture, so it runs faster, and bots no longer stall the start of a round.

**The news of v0.6: the original's menu works.** Create a game and play it with friends on your network, change keys, video and mods, all by mouse or keyboard. In battle, tanks can be aimed from inside and their shells are seen in flight.

**Play on Windows:** unzip, run `play.bat`: SINGLEPLAY → INSTANT BATTLE → a level → START. The first start can take a minute or two with nothing on screen: the programs are not signed, and some antivirus programs check them first.

**Play on Linux** (Ubuntu 22.04, Debian 12 or newer, with SDL2 and libepoxy installed): unpack, run `./play.sh`. It asks for your Battlefield 1942 folder. New and tried by nobody on a Linux desktop yet: tell us how it goes.

**Play on Android** (experimental; 64-bit ARM, Android 8 or newer): copy your Battlefield 1942 folder to the phone, install the `.apk` (Android asks you to allow apps from outside its store) and, the first time, choose that folder. The app makes its own copy of `Mods`, so it needs as much room again; afterwards you can delete yours. SPAWN and SCORES are at the top, EDIT moves the buttons, the phone's Back pauses. Tried on one phone of 2019, on Berlin and El Alamein: about 45 to 55 frames a second playing alone. It cannot open a server, nor enter the internet's (there is no place for the CD key yet); joining one on your network works (tried on Berlin, next to a PC). Tell us your phone's model and how it goes, with the file `Android/data/io.github.opengameplus.openbf1942/files/play.log`.

`README.txt` in the Windows and Linux packages has the controls.

**New since v0.5.1:**
- MULTIPLAY → CREATE GAME works: choose a game type, levels and settings, and START LOCAL opens a server and joins it; friends on the network see it under LOCAL. Bots play in CO-OP, as in the original.
- On a server you can change sides: the AXIS and ALLIED tabs of the spawn screen (Enter). From the original game too, whose menu allows it once.
- The scoreboard counts the rounds each side has won on a server.
- The menu works with the keyboard: left and right along the buttons, down to open, Backspace to go back, up and down in the lists, Enter to start or join.
- Inside a vehicle the view leans with it, so the sight of a tank on a slope is straight and can be aimed; in aircraft too.
- Tank shells, rockets, bombs and torpedoes are seen in flight, with their trails.
- The program has an icon.
- CUSTOM GAME lists the mods installed and switches between them.
- Esc in a game on a server shows the menu, with DISCONNECT, while the game goes on; Esc again goes back.
- Keys can be changed: OPTIONS → CONTROLS, click a box and press the key (Escape empties it).
- OPTIONS works: CUSTOMIZE (name, crosshair colour, minimap) and VIDEO (screen size, view distance, shadows, reflections, effects, presets), with DEFAULT and SAVE. The game opens in the size your profile says: the whole screen if that is your desktop's.
- The menu's lists look and scroll like the original's (bar, wheel), and levels have their proper names.
- The menu's background moves, and the opening movies play as in the original: a key skips each, Escape skips them all. INTRO plays the intro.
- Grenades go as far as you want: the left button throws at full strength, the right one the harder the longer you hold it. The bar beside the ammunition shows how hard. They leave the hand when the arm has swung, not at the click.
- Tanks and cars pull away briskly and jump at each gear change, as the original's; jeeps are faster and roll on when you let go.
- Pilots and rear gunners sit in their cockpit; their feet no longer stick out below the aircraft.
- The view shakes when you are hit, near explosions, when a machine gun fires and with each step.
- A round ends with the original's music for the side that won and the one that lost.
- Bots at the wheel with no flag to take drive to a post and guard it instead of standing where they got in, and give up on a vehicle that is caught on something.

**New since v0.4.0, on screen:**
- Light, fog, ground and water drawn as the original does; buildings in the level's own colours.
- Vehicles and soldiers cast shadows; metal and glass mirror the sky; doorways are dark from afar.
- Gunners on tanks and half-tracks stand in their hatch and turn with the turret, and see over their gun.
- Hands stay on the gun, and soldiers go smoothly from one movement to the next.
- The original's loading screen, and the levels' pictures and maps in the menu.

**In battle:**
- Tank shells explode and hurt soldiers nearby. Cover and lying down shelter you.
- Shots that hit armour at an angle do less; pistols and submachine guns lose power with distance.
- Explosions throw vehicles, vehicles that collide are damaged, and running someone over takes speed.
- The dead fall as they should: thrown by explosions, down from the air, and in different ways depending on where they were hit.
- Grenades, mines and explosive packs can be seen, also those of others on a server.
- The wounded flinch, and whoever an explosion throws has to get up again.
- Falls hurt as in the original (8 m kill), machine guns overheat, and the parachute opens with 9.
- Jeep drivers and the gunners on top of tanks can be shot: they are no longer safe in their seats.
- The engineer's wrench and repair points mend vehicles; mines can be taken up again; medics heal.
- Bots man machine gun nests and AA guns, and their aim settles the longer they keep a target. The skirmish screen's AI skill and CPU sliders both count.
- Vehicles burn down, break up on their backs and drown. Those left alone go back to their base.

**Servers:** `server.bat Kursk --maplist maplist.con` (or `./server.sh`) plays through a map list, `--rounds` times each level, and whoever is playing goes along. The original's own `maplist.con` works. On your local network the server shows in the original game's LAN list. At each new level the original closes its window and opens another; that is how it does it.

**In the menu:** sound volume and mouse sensitivity can be set (they are the original's own settings, kept in your profile). MULTIPLAY → LOCAL lists the servers on your network, and INTERNET → ADD SERVER joins one by its address, with its password if it has one.

**In sound:** the original's theme plays in the menu, and its music while a level loads (OPTIONS → SOUND sets it). Steps, ricochets and explosions vary instead of repeating or piling up, and engines and shells passing by change pitch. Engines sound by their revolutions: you hear the gears change, and aircraft whine only when they dive.

**On the server:** a sniper's scope works, and deaths and captured flags are told in the original's words.

To try it: run `server.bat` or `./server.sh` (Berlin with bots), then in a command prompt in your Battlefield 1942 folder:

```
BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0
```

From another PC, use the server PC's address.

**We need your reports.** One person has played this: skirmishes, and the original game on our server on Berlin, El Alamein, Midway and Kursk. What we most want to know:
- Other levels, and two or more people on the same server.
- Any crash: what you were doing just before.

Open an [issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) with the level, what happened, what the original does, and `play.log` or `server.log` (they show player names, and `server.log` IP addresses: edit them out if you prefer).

**Known gaps:** our server shows in the original game's LAN list but not in its internet list; in our menu the campaign does nothing yet, nor do the internet list's favourites and its panel of players; cars are not calibrated; bots still get stuck in a few places. It is a test server: use it at home or with people you trust, not as a public one on the internet.

Not affiliated with Electronic Arts or DICE. Licence: AGPL-3.0; SDL2 (zlib), libepoxy (MIT) and Jolt Physics (MIT) under their own licences, included in the Windows zip and the Android app; on Linux, SDL2 and libepoxy come from your distribution.
