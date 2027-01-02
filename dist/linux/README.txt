OpenBF1942-Plus - test build for Linux (x86-64)
================================================

An independent reimplementation of the Battlefield 1942 engine. It contains no
game files: it runs the data of a copy of Battlefield 1942 that you own.
Not affiliated with Electronic Arts or DICE.

Source code, documentation and bug reports:
https://github.com/OpenGamePlus/OpenBF1942-Plus

Playing
-------
1. Unpack anywhere (or into your Battlefield 1942 folder):
     tar xzf OpenBF1942-Plus-*-linux-x86_64.tar.gz
   It needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36...),
   OpenGL 3.3, and SDL2 and libepoxy from your distribution:
     Debian, Ubuntu, Mint:  sudo apt install libsdl2-2.0-0 libepoxy0
     Fedora:                sudo dnf install SDL2 libepoxy
     Arch, Manjaro:         sudo pacman -S sdl2-compat libepoxy
   The server needs neither.
2. Run ./play.sh in a terminal. Inside your Battlefield 1942 folder it finds
   the game by itself; elsewhere it asks the first time for that folder, the
   one that holds Mods/: an installed copy, for example
   under Wine's drive_c, or copied from a Windows PC.
3. With no arguments it opens the original main menu. Choose SINGLEPLAY,
   INSTANT BATTLE, a level and a team, then START: conquest against bots.
   The profile panel (USE, NEW, DELETE) saves to your game's
   Mods/bf1942/Settings, as the original does. Esc in the game pauses
   it and shows the menu; Esc again goes on, END CURRENT GAME leaves it.
   A game on a server goes on behind the menu; DISCONNECT leaves it.
   To start a level directly:

     ./play.sh Wake --play 1
     ./play.sh Omaha_Beach --play 2 --mode coop
     ./play.sh Market_Garden --play 2 --drive Sherman
     ./play.sh Berlin --play 2 --max-players 16

   Level names are the .rfa names in Mods/bf1942/Archives/bf1942/levels
   (without the _000 / _003 patch suffix).
   ./obf_mapview with no arguments lists every option.

Joining our server with the original game (please test)
   1. Close any original Battlefield 1942 server on this PC.
   2. Run ./server.sh (Berlin with bots) or ./server.sh El_Alamein. A firewall
      must let UDP port 14567 in.
   3. In your Battlefield 1942 folder (under Wine: wine BF1942.exe ...):

        BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0

      From another PC, put the server PC's address instead of 127.0.0.1.
   On your local network it also shows in the game's own list
   (MULTIPLAYER, LAN), with your player names in it, as any
   server's. Not in the internet list. Played by one person, on
   Berlin, El Alamein, Midway and Kursk: on foot, tanks, aircraft, ships.
   Other levels and several people at once are what we most need tried.
   It is a test server: use it at home or with people you trust, not as a
   public server on the internet.

Playing together with our own window
   In the menu: MULTIPLAY, CREATE GAME opens a server and joins it; the others
   find it under MULTIPLAY, LOCAL. Or, without the menu:
   ./server.sh Berlin
   ./obf_mapview "<game folder>" bf1942 --connect <server's IP>:14567
   Both need the game installed. --team 1 or 2 picks a side, --name yours;
   where and as what you appear is chosen as in a skirmish.

Controls (your game profile's keys are used when it has them)
  WASD move, mouse look and aim, left mouse fire, right mouse zoom,
  R reload, 1-9 weapons, or the wheel and left mouse to take the one lit in the bar,
  explosive packs: right mouse takes the detonator, left sets them off, grenades: left throws
  at full strength, right the harder the longer it is held, shift walk,
  M large map, Tab (held) the scoreboard, Enter the screen to choose where to appear and the kit
  (mouse or 1-5, then DONE), E get in / out of a vehicle, 1-8 change seat, left ctrl crouch, Z prone,
  space jump, 9 parachute (falling), C or V (in a vehicle) from inside or outside,
  F1-F7 radio,
  F10 frees the mouse, Esc pauses and shows the menu
  (or quits, when started without it). Aircraft: W / S throttle, the mouse or
  the arrows pitch and roll, A / D rudder.

What to expect
  An alpha: it can be played from start to finish, but one person has tried it,
  on a few levels. In the menu, the campaign does nothing yet.
  MULTIPLAY - INTERNET lists the players' servers; ADD SERVER joins one by its
  address.
  Most ask for your game's CD key: put it in the environment variable
  BF1942_CDKEY before you start.
  Online play is new: expect crashes and odd things. Tanks and soldiers move at the original's speeds; cars are
  not yet calibrated. Bots still get stuck in places.

New versions
------------
  When it starts, the menu asks GitHub whether a newer version is out. If there
  is one it asks you: on YES the game closes, play.sh downloads the new version
  from our releases page, checks it against the SHA-256 GitHub states, replaces
  the program's files and starts it again. Your own files stay, and the version
  before goes to the folder previous (to go back, copy its files over these).
  On NO nothing is downloaded. GitHub sees your address, as when you visit its
  page. To turn it off, before you start: export OBF_NO_UPDATE_CHECK=1

Reporting a problem
-------------------
Open an issue at https://github.com/OpenGamePlus/OpenBF1942-Plus/issues
with the level, what you did, what happened and what you expected, and
attach play.log or server.log (written next to play.sh; they show player
names, and server.log IP addresses: edit them out if you prefer). A screenshot
helps. If the original game crashed, say what you were doing just before.
Do not attach files from your Battlefield 1942 folder or anything that shows
your CD key.

Licences
--------
OpenBF1942-Plus: GNU AGPL v3 (LICENSE.txt); the source of this exact build is
the tag of the same name in the repository above.
Built in: Jolt Physics (MIT, licenses/). SDL2 (zlib) and libepoxy (MIT) are
your distribution's.
