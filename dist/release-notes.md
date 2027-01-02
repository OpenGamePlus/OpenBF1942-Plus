**Alpha of OpenBF1942-Plus for Windows and Linux (64-bit), and an experimental version for Android.** No longer an early prototype: it can be played from start to finish, but few levels have been tried by hand. An independent reimplementation of the Battlefield 1942 engine: it contains no game files and needs a copy of Battlefield 1942 that you own.

**Please update if you have v0.3.0 to v0.6.0:** over a slow connection, those versions could crash an original Battlefield 1942 server they joined. Since v0.6.1 the game does not send what caused it.

**New in v0.8.1:**
- Landing by parachute no longer kills you.
- On Windows `obf_mapview.exe` opens the game too, not only `play.bat`; and the game finds your Battlefield 1942 by itself when you unpack it straight into that folder, not only into one inside it.

What earlier versions brought is on [their own pages](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases).

**Play on Windows:** unzip, run `play.bat`: SINGLEPLAY → INSTANT BATTLE → a level → START. The first start can take a minute or two with nothing on screen: the programs are not signed, and some antivirus programs check them first.

**Play on Linux** (Ubuntu 22.04, Debian 12 or newer, with SDL2 and libepoxy installed): unpack, run `./play.sh`. It asks for your Battlefield 1942 folder. New and tried by nobody on a Linux desktop yet: tell us how it goes.

**Play on Android** (experimental; 64-bit ARM, Android 8 or newer): copy your Battlefield 1942 folder to the phone, install the `.apk` (Android asks you to allow apps from outside its store) and, the first time, choose that folder. The app makes its own copy of `Mods`, so it needs as much room again; afterwards you can delete yours. SPAWN and SCORES are at the top, EDIT moves the buttons, the phone's Back pauses. Tried on one phone of 2019, on Berlin and El Alamein: about 45 to 55 frames a second playing alone. It cannot open a server, nor enter the internet's (there is no place for the CD key yet); joining one on your network works (tried on Berlin, next to a PC). Tell us your phone's model and how it goes, with the file `Android/data/io.github.opengameplus.openbf1942/files/play.log`.

`README.txt` in the Windows and Linux packages has the controls.

**Servers:** `server.bat Kursk --maplist maplist.con` (or `./server.sh`) plays through a map list, `--rounds` times each level, and whoever is playing goes along. The original's own `maplist.con` works. On your local network the server shows in the original game's LAN list. At each new level the original closes its window and opens another; that is how it does it.

To try the original game on our server: run `server.bat` or `./server.sh` (Berlin with bots), then in a command prompt in your Battlefield 1942 folder:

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
