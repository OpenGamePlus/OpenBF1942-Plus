OpenBF1942-Plus - test build for Windows (64-bit)
==================================================

An independent reimplementation of the Battlefield 1942 engine. It contains no
game files: it runs the data of a copy of Battlefield 1942 that you own.
Not affiliated with Electronic Arts or DICE.

Source code, documentation and bug reports:
https://github.com/OpenGamePlus/OpenBF1942-Plus

Playing
-------
1. Unzip anywhere (or into your Battlefield 1942 folder).
2. Run play.bat. The first time it asks for your Battlefield 1942 folder,
   the one that holds Mods\.
3. With no arguments it opens the original main menu. Choose SINGLEPLAY,
   INSTANT BATTLE, a level and a team, then START: conquest against bots.
   The profile panel (USE, NEW, DELETE) saves to your game's
   Mods\bf1942\Settings, as the original does. Esc in the game quits (it does
   not go back to the menu yet).
   To start a level directly, from a command prompt in this folder:

     play.bat Wake --play 1
     play.bat Omaha_Beach --play 2 --mode coop
     play.bat Market_Garden --play 2 --drive Sherman
     play.bat Berlin --play 2 --max-players 16

   Level names are the .rfa names in Mods\bf1942\Archives\bf1942\levels
   (without the _000 / _003 patch suffix).
   obf_mapview.exe with no arguments lists every option.

Playing together (two windows or two PCs on the same network)
   obf_server.exe "<game folder>" bf1942 Berlin
   obf_mapview.exe "<game folder>" bf1942 --connect <server's IP>:14567
   Both need the game installed. --team 1 or 2 picks a side, --name yours;
   while dead, 1-5 choose the kit.

Controls (your game profile's keys are used when it has them)
  WASD move, mouse look and aim, left mouse fire, right mouse zoom,
  R reload, 1-9 weapons, G detonate explosive packs, shift walk,
  E get in / out of a vehicle, 1-8 change seat, left ctrl crouch, Z prone,
  space jump (falling: parachute), V first / third person, F1-F7 radio,
  F10 frees the mouse, Esc returns to the menu (or
  quits, without one). Aircraft: W / S throttle, the mouse or
  the arrows pitch and roll, A / D rudder.

What to expect
  An early prototype. The menu reaches a skirmish; campaign, multiplayer and
  the options screens do nothing yet. Online play is new
  and only between our own programs. Tanks and soldiers move at the original's speeds; cars are
  not yet calibrated. Bots still get stuck in places.

Reporting a problem
-------------------
Open an issue at https://github.com/OpenGamePlus/OpenBF1942-Plus/issues
with the level, what you did, what happened and what you expected, and
attach play.log (written next to play.bat; it shows your player name). A
screenshot helps.
Do not attach files from your Battlefield 1942 folder or anything that shows
your CD key.

Licences
--------
OpenBF1942-Plus: GNU AGPL v3 (LICENSE.txt); the source of this exact build is
the tag of the same name in the repository above.
Third-party libraries, under their own licences (licenses\): SDL2 (zlib),
libepoxy (MIT), Jolt Physics (MIT).
