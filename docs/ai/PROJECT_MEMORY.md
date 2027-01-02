# PROJECT_MEMORY

Append-only. Newest first. At most 3 bullets per stage.

## 2027-01-02 — Bots use their vehicles

- On Omaha Beach every tank was given up in its first minute: our 4 m cells closed the narrow ways the level's own tank map has between the flags, there and in 8 levels more. Now at 2 m ([pathfinding.md](../formats/pathfinding.md)).
- They walk to an empty vehicle within 50 m, as the original's look for one, not 10 ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)). Time in vehicles 10 → 24 % on Omaha Beach, 26 → 41 Kursk; 36 levels: captures 78 → 80, stuck sidesteps 381 → 542.
- Two people in one game, simulated on El Alamein: they hit, kill and score on each other, and share a tank as driver and gunner, each seeing the other within 15 cm. Not played by two people yet.

## 2027-01-02 — Names, radio labels and rounds easier to read

- Larger, by the maintainer's choice; teammates' names no longer pile up: the nearest is drawn, one that would lie over it is not, large within 25 m, in the feed's colours ([hud.md](../formats/hud.md#use-in-the-engine)). Seen at 1280 x 720 on foot and in a tank.

## 2027-01-02 — Larger respawn panel text

- "TIME TO SPAWN", its seconds and the spawn point's text went from 11 to 22 pixels in a 720-line window, by the maintainer's choice; the box grows with a second line ([hud.md](../formats/hud.md#use-in-the-engine)).

## 2027-01-02 — Larger tickets and kill feed

- The pixel font grows by whole steps, and rounding left both at 11 pixels in a 720-line window, below the original's size. Now 22 there, by the maintainer's choice larger than the original's ([hud.md](../formats/hud.md#use-in-the-engine)).
- Freezes of up to 10 s seen in a test on Windows were the log, written by the game's own thread to a slow hard disk (a stack taken during one: `printf` → `WriteFile`), not the game: gone with the log elsewhere. `play.bat` writes it from another program. The timing line blames `sound` for it, as it is printed there.

## 2027-01-02 — Bots take cover

- After a burst, by the original's curve of the distance, a bot runs behind the sandbags, crates or ruins the AI templates call cover, as low as it takes, 2 to 8 s ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)). Retail's `AIbehaviours.con` is the one in `Game.rfa`; the one in `ai.rfa` is older and has no cover.
- Found on the way: going on under fire, they drew their pose every tick until they lay down, so few would have got there. Mended, they stand still and bunch up about as little as the original's, and grenades kill as often: 22 and 11 % of the time still with an enemy near in Berlin and Stalingrad (46 and 41 % before; 20 and 6 % there).
- Open: lying 11 and 6 % of the time (39 and 34 % there), captures 3.3 and 5.5 (1 and 3.1), deaths 0.53 and 0.29 (0.61 and 0.42), healing. 36 levels: deaths 1,159 → 1,002, captures 81 → 78, stuck sidesteps 461 → 381.

## 2027-01-02 — Bots come back where the original's do

- They took any point of their team; the original's take the highest-numbered spawn group half the time, by a slip in its search for the nearest, and else weigh the areas ([ai.md](../formats/ai.md#rules)). Ours pressed the Russians of Berlin into their base; now these take the first base and come back there nearly as often as on 9 retail rounds (38 % in the fifth minute, 45 % there, 7 % before).
- 20 games each: captures in Berlin 1.6 (1 there), Stalingrad 3.4 (3.1), deaths 0.62 and 0.41 (0.61, 0.42). 36 levels: captures 73 → 81, deaths 1,169 → 1,159.

## 2027-01-02 — Bots' shots stray by metres

- The spread of two stages below was an angle; by distance, the original's shots stray as far at 50 m as at 15, as they would aiming at a random bone. Ours now do so: deaths a bot and minute 0.61 and 0.40 in Berlin and Stalingrad (0.61 and 0.42 there), captures 0.9 and 4.4 (1 and 3.1). 36 levels: deaths 1,039 → 1,169, captures 82 → 73 ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).
- Hearing tried, with little effect. Open: the original's fights start farther off.

## 2027-01-02 — Bots mend with the pack in their hands

- Medics and engineers healed with the rifle shown; they now hold the pack or wrench, in the picture and to clients of a server (`Game::in_hand`). Seen in Berlin and Stalingrad; `obf_sim --net` on six levels without differences ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).

## 2027-01-02 — Tanks use the coaxial gun on soldiers

- The original's drivers fired 3 shells in some 20 minutes; its AI rates the coaxial gun above the cannon against infantry. Ours now do so too, with the stray its code gives a weapon fired on and on: machines do 25 % → 13 % of the killing in Berlin (13 % there). 36 levels: deaths 1,132 → 1,039, captures 76 → 82 ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).

## 2027-01-02 — Bots' shots stray as the original's

- Ours hit 98 % of those who stood and 3 % of those who lay; the original's 40 % and 30 %, others' fire included. Aiming 1 m over the feet whatever the pose, three stages below, was a misreading: that is where it looks, its shots spread round 0.6 to 1.2 m. With the measured spread rifles do 40 and 43 % of the killing in Berlin and Stalingrad (42 and 44 % there; 25 and 36 % before) without having been fitted to it ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).
- The original's kills by weapon now come from 14 rounds, not one. Deaths a bot and minute 0.70 and 0.37 (0.61 and 0.42); 36 levels: 1,224 → 1,132, captures 84 → 76.

## 2027-01-02 — A weapon put away empty stays empty

- Changing weapon during a reload and back gave the player a loaded magazine at once: the weapon was put away with its reload still running. Alone it was a free reload; on a server the client opened the sniper's scope while the server still reloaded, which was the 18° of `obf_sim --net` two stages below, not the scope's own time as written there. 32 runs: 7 differences → 1 (6° getting off a vehicle with 10 % lost).

## 2027-01-02 — Gunners fire in bursts

- On the original server bots at mounted weapons pull the trigger for a few ticks and rest for seconds; ours never let go, and a fixed MG42 killed 16 to 23 times as much a minute manned. With bursts it does 23 % → 5 % of the killing in Stalingrad; 36 levels: captures 72 → 84, deaths 1,243 → 1,224 ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).

## 2027-01-02 — Bots die as often as the original's

- Bots aim at a soldier's own place, 1 m over its feet even when it lies, throw a grenade in one fight of eight and rest longer between bursts, all measured on the original server. Deaths a bot and minute: Berlin 1.00 → 0.60 (the original 0.61), Stalingrad 0.66 → 0.39 (0.42); 36 levels 1,697 → 1,243, captures 80 → 72 ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).
- Rejected: choosing the pose once per enemy instead of whenever one comes into view (more deaths and captures than there). Open: tanks and fixed machine guns kill far more than there, rifles half as much.

## 2027-01-02 — The view of someone who stands and turns

- On the original server a soldier standing still turns half as far per unit of mouse, spine first, then body. Our client knew neither and its view there was off by up to 60°; now a client that turned 320° in all ended 4° short of it ([network.md](../formats/network.md)). A v0.8.1 client and a newer server disagree here: both sides need the update.
- `obf_sim --net` sometimes reports "view off the server's" by 18° (8 of 32 runs before this work, 7 of 32 after): a sniper's scope reopening, a tick or two apart on the two sides, put right in a quarter of a second ([debt.md](../roadmap/debt.md)).

## 2027-01-02 — Bots lie down under fire

- A client of ours on the original server wrote down what its bots do: they lie 34–39 % of the time, ours 4–6 %. Ours now pick their pose by the fire they are under, as the original's code does, fire one or two rounds at a time, run at a speed of their own, and prefer the pistol to a rocket half the time ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).
- Deaths a bot and minute: Stalingrad 0.99 → 0.66 (the original 0.42), Berlin 1.09 → 1.00 (0.61), 36 levels −13 %. Rifles now do most of the killing, as there. What is left of the difference is unexplained.

## 2027-01-02 — Flags on another floor

- Bots under or over a flag's reach now feel for the way to the flag itself; time lost there over 36 levels halves ([pathfinding.md](../formats/pathfinding.md#use-in-the-engine)). Fewer levels have the problem than assumed: Stalingrad's and Cassino's flags do not.

## 2027-01-02 — Spawn waves every 25 s

- The original's event logs show waves every 25 s, not 20: a wave lasts 5 s and the 20 s of `serverSpawnTime` start when it ends. Who died less than 5 s before one waits for the next. 164 of 166 returns in three logs fit ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).
- `obf_sim --net` no longer counts a new round's own messages as deaths; that gave a false difference with some losses.

## 2027-01-02 — Bots see as far as the level says

- The original's dedicated server plays co-op alone and logs every death with both places: a yardstick for our bots ([measure-original.md](../guides/measure-original.md#bots-alone-on-the-original-server)). In Stalingrad ours died twice as often because they reach the fight in half the time, not because they shoot better.
- Bots saw 120 m all round; now as far as the level's `aiSettings` say (55 m in Berlin), in a view that narrows with distance, and they fire in bursts ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)). 36 levels: captures 81 → 89, deaths −7 %.

## 2027-01-02 — Bots find their way out

- First work for v0.9, whose theme is bots in cities. Stuck bots now feel for a way with physics where the map marks the inside of buildings as solid; with smaller fixes (small flags, closed pockets, steep hills, firefights counted as stuck) stuck sidesteps over 36 levels fell by four fifths, and captures rose slightly ([pathfinding.md](../formats/pathfinding.md#use-in-the-engine)).
- Fixed objects collide with their true form, not its convex hull: a hollow one was solid.
- The maintainer updated v0.8.0 to v0.8.1 from inside the game on Windows: it works. No release before the week of 2027-01-10 but for a point fix.

## 2027-01-02 — First reports on v0.8.0

- The maintainer died on every landing by parachute at Market Garden. Drifting ahead he touches down at 11.8 m/s, over the 8 that hurt, and the damage grows with the square of the whole descent; the original counts no speed under an open parachute ([vehicles.md](../formats/vehicles.md)).
- The program opened by itself printed its usage and closed. With no arguments it now starts the launcher beside it, which also finds the game when unpacked straight into its folder.
- Released as v0.8.1, the first version that v0.8.0 can install by itself. The icon stays green until v1 (the maintainer's decision; not a colour for every version).

## 2027-01-02 — v0.8.0

- The maintainer tried the guns and the menu on Windows and called the release. It is the first that updates itself on Windows and Linux; those before only point at the page.
- With updates coming from the game, the release notes now tell only what is new; the older lists stay on their own pages.
- New icon by the maintainer: white "42 PLUS" on one colour, which alone changes from version to version (`tools/icon.py`). Its letters are outlines of Freshman (William Boyd, "Free of Charge").

## 2027-01-01 — The coastal gun's sight is clear

- The maintainer saw only a dark wall inside Omaha's Defgun. Its cockpit inside is no `LodObject`, so we drew the turret around the eye; the Yamato's medium guns list theirs first and had the same fault ([vehicles.md](../formats/vehicles.md)).
- A gun's mount is now drawn from inside too; without it the Defgun's barrel floated.

## 2027-01-01 — Vehicles from outside, as the original

- The maintainer found Omaha's guns odd from outside. Our camera followed the barrel from its muzzle; the original's stays behind the hull or base, by its size, looks at the seat's eye and shows no crosshair ([vehicles.md](../formats/vehicles.md)). Applied to every vehicle.
- The retail guns do have a view from outside; only the soldier's camera turns it off, which confirms the change on foot.

## 2027-01-01 — The large map is translucent

- The maintainer played Omaha with the new death camera (better) and remembered the original's map as translucent. So it is: 0.8 × the profile's own transparency; ours was opaque ([hud.md](../formats/hud.md#minimap)).

## 2027-01-01 — The game updates itself on Windows and Linux

- The maintainer asked for updates from GitHub's releases and chose a question over a silent update. The launcher does it, not the program: a running .exe cannot be replaced, and the scripts have what it needs (curl, PowerShell). The dialog is an empty YES / NO one of the original's menus.
- Tried against the real v0.7.0, on Windows and Linux: installed and started; a wrong sum and a release that does not exist are refused; with a file in use (Windows) the old ones come back. The sum guards against a damaged download; who made it rests on HTTPS and the GitHub account.
- From now on the packages' names and their inner folder (`OpenBF1942-Plus-<tag>-windows-x64.zip`, `-linux-x86_64.tar.gz`) must not change, or installed versions stop finding them.

## 2027-01-01 — No third person on foot, the original's death camera

- The maintainer played the package with recoil, turrets and aircraft by mouse: all well, much smoother. They decided that the view from outside is for vehicles alone.
- When dead, the mouse turned the camera and the body with it. The original's camera moves by itself: 30 m up over the body, then round to the killer ([vehicles.md](../formats/vehicles.md#soldiers-on-foot-implemented-unverified)). Left out: going on to other players after 10 s.
- The menu shows our version and commit in its bottom right corner, at the maintainer's wish: reports can name the build.

## 2027-01-01 — A check of all weapons: recoil, flak, turrets

- Rate, magazines, reload, speed, heat and materials of the 97 retail weapons equal an independent reading of the data. What was missing was behaviour: the view's recoil, flak's proximity fuse and drawn lifetime, turrets beyond `setMaxSpeed` at their own acceleration, the Garand's clip, and the weapon taken after the last grenade. All done from the original's code ([weapons.md](../formats/weapons.md#weapons), [vehicles.md](../formats/vehicles.md#moving-parts-drawing)); turrets and recoil also checked on a recording of an original server.
- Recoil is drawn from the number of the action that fired, so client and server need not tell each other. The server has to apply it at the end of an action, not after a step: a shot in the action's second step came one late, and the view drifted up to 0.7 degrees. Now 0.005.
- Not tried by hand yet. Lesson: a recording of our own server had capped the turrets at our own limit; look at who made a recording before comparing with it.

## 2027-01-01 — The mouse in aircraft, and leaving a gun in a bunker

- The maintainer found the original's aircraft much smoother to fly. Their elevators keep the mouse's motion beyond full input and act on it over the next ticks (`rememberExcessInput`); ours threw it away. Done as the original, on our server too. With the keys nothing changes. Not flown by hand yet.
- Who leaves a stationary gun goes back to where they manned it, as bots already did: the exit point put 6 of Iwo Jima's 16 MG42 gunners on the bunker's roof. Checked on all 58 guns of Iwo Jima, Omaha Beach and the Bulge.
- Stationary guns have no zoom in the original (no `zoomFov` in their templates), so ours get none. Found and left: the original's turrets follow a quick mouse faster than ours.

## 2027-01-01 — What has no cut-outs, by a program that cannot cut

- A texture's least alpha, taken as it is read, tells which parts of a static mesh never cut anything out; those are drawn first, by the same shaders without `discard`, so that a phone's chip can skip what they hide. Berlin: 175 of 257 draws.
- Measured from a fixed camera at 1080 lines, three turns each on a Mali-G72: a street of Berlin 26.2 to 17.8 ms a frame, the screen's pace; El Alamein was at that pace before too. The same picture, on the phone and on eight levels of the desktop.
- Correction: the phone's Berlin figures in the stages below were taken on the spawn screen, before a wall, and El Alamein's partly so; they compare versions, they are not what a player sees. Lesson: compare from a fixed camera (`--cam`), above 720 lines so that the screen's pace hides nothing, and look at a picture of each run.

## 2027-01-01 — Far soldiers move every frame again

- Removed the half pace of far soldiers on phones (the stage "Standing vehicles sleep" below): it could be seen and gave no frames, the graphics chip being the limit. The sleeping vehicles stay: they relieve the desktop and the server too.

## 2027-01-01 — A phone's frame: the chip after all

- Correction to the two stages below: the run "at half the lines" had drawn 720, its option never reached the app. Drawn at 360 lines both levels reach the screen's 55 Hz, so the graphics chip is the limit at 720; the sleeping vehicles and the far soldiers' half pace save processor time (El Alamein's worst game step 7.8 to 4.9 ms) and no frame time.
- Shadows before the picture is begun, the ground after the objects and by a program without `discard`, and the shadows' sum only on patches they reach: taking turns on a hot phone, Berlin 22.5 to 20.8 ms a frame, El Alamein 22.4 to 21.1. The swap interval is set every frame: a new surface forgets it.
- Rejected: 16-bit floats in the fragment shader. All of them: 13 ms, but of a picture of nothing but fog; only where they suffice: no gain. Lesson: look at the picture of a fast variant, and take turns between versions, since the phone slows down as it warms.

## 2027-01-01 — Standing vehicles sleep, far soldiers move every other frame

- A vehicle at rest for a second costs nothing until something wakes it, on every platform and the server: a game step on a PC from about 320 to 190 us in El Alamein and 130 to 90 in Berlin. Not on ships or other vehicles, nor in water.
- On Android and with `--lod`, soldiers beyond 40 m (farther through a scope) are posed every other frame, half of them in each. Neither is measured on the phone yet.
- A longer error of the own soldier on a server in one El Alamein run was chance: over 112 games on four levels, more than 0.5 m off in 7 of 56 before and 6 of 56 after. Where vehicles rest differs by millimetres, so a bot game no longer goes as it did in the old build.

## 2027-01-01 — A phone's frame: the processor, not the chip

- Measured on a Mali-G72 at 720 lines: half the lines change nothing, so the graphics chip is idle and the time goes on the drawing thread, 15 to 20 us a draw whatever its state, 650 draws in Berlin; and a frame that missed the screen's refresh waited for the next one.
- Done (branch `android-perf`): textures of one size as layers of shared arrays, so a house is 5 to 7 draws and not 20 to 40; the ten shadows in one pass; a soldier posed once and skinned on four threads; on Android no swap interval, the program keeps the screen's pace. Berlin 33 to 44 frames a second, El Alamein 34 to 44; the pictures differ in 33 pixels of 921600 at most.
- Rejected as measured: a plain draw for a mesh placed once (same as the instanced one), fewer state changes (no gain), uniting a house's parts of equal texture alone (8 % fewer draws). Not done: the game step of El Alamein (6 ms on the phone), which would change the physics of parked vehicles.

## 2027-01-01 — A phone and a PC on one server

- First time a phone entered our server: Berlin over Wi-Fi with a PC, both ours, a whole round and the next, no drops; an app that was killed is let go after 30 s and comes back. The maintainer saw each other move smoothly; neither was killed by the other, so damage between people is still to be seen.
- The phone: 52 frames a second in El Alamein and 35 in Berlin alone, 25 to 28 in Berlin on the server.
- Rejected: two actions a frame below 30 frames a second. Measured under equal conditions it gains a few centimetres at most; a jump lasts the same at 25 and 60 frames a second.

## 2027-01-01 — The audit's twelve points

- Server: 64 bare requests kept everybody out for 30 s (now 5); a flood of broken datagrams wrote 160 MB of log in 5 s (now 8 KB); a peer's message could forge log lines; on SIGTERM it left without telling its clients; a round of some five days stood still, so after 12 h with nobody there it starts anew. Checked with real runs; the Windows one (`WSAENETRESET`, a datagram whose time to live expired) only from Microsoft's documentation.
- `PlayerInput` came out of the window's loop, with a test; one `lower` for all. On Android a screen opened again during the copy now hears of its end (built, not tried on the phone).
- `check_docs.py` reads every text file, and a push that touches the engine builds the three packages, so a break on Windows or Android shows before a release.

## 2027-01-01 — Documents brought up to v0.7.0

- v0.7.0 is out, with Android and the first outside contribution (pull request 2). It stays a while, for people to report; the bug form asks for the phone now.
- Several documents lagged behind: our client has entered an internet server, the original has followed a change of level, nothing is drawn beyond the view distance, ways are found on threads. Checked against the code and the stages below.
- `main` may move between releases for documents and issue forms alone: GitHub shows the forms of `main`. The maintainer's rule from now on: no push without a review of all the documentation ([how](DEVELOPMENT_GUIDE.md#before-every-push)).

## 2027-01-01 — Bolt-action rifles cycle their bolt after firing

- Bolt-action rifles (`No4`, `K98`, sniper and prone states) did not cycle their bolt between shots: retail `AnimationStatesShoot.con` chains `Ub_Fire*` into `Ub_StandReload*` via `setActiveState` + `addTransitionWhenDone`, and `AnimationStatesReload.con` binds the weapon skeleton via `setOtherState c_AsmWeaponState WeaponReload*` before `addAnimation`.
- Moved `AnimationStateMachine` state parsing and play-once `addTransitionWhenDone` chaining into `engine/anim.*` (`anim_states`, `resolve_upper`), preserving `next` and `weapon` across `copyState`/`copyState2`, and added synthetic unit tests in `engine/test_engine.cpp`.
- Verified live on `No4` / `K98` (1.00 s fire state + 1.67 s bolt-cycle handoff matches retail `roundOfFire 0.37` = 2.70 s); full engine, tool and doc checks pass.

## 2027-01-01 — v0.7.0, with Android as experimental

- The app's signing key is the maintainer's, made once, with two copies outside the repository; every later APK needs it. Its certificate: SHA-256 `D6:FE:33:66:…:21:E5:28`.
- New icon, the maintainer's choice among ours: "42+" in stencil on olive, one drawing for the three systems.

## 2027-01-01 — The Android app opens the menu

- The original's menu worked on the phone by touch as it was: INSTANT BATTLE lists the levels copied, a battle starts, Back pauses it behind the menu and returns. So the icon opens it instead of El Alamein.
- 720 lines by default, the maintainer's choice: 22 to 27 ms a frame in Berlin.
- For a public version: `release.yml` builds the APK, with a version, the licences inside and no `debuggable`. A tag without the signing key fails rather than sign with a passing one.

## 2027-01-01 — Nothing drawn beyond the view distance

- On the phone, Berlin: 55 to 42 ms a frame in the middle. The level sees 100 m and we drew to 1,500, all in the fog's plain colour. The view distance is now the far plane, as the original's; that also took away the sea's edge showing as a slanted band at Midway.
- A bone's name was looked for from the skeleton's start, 2,900 comparisons a pose; now on from the last one found, about 50 (8 to 2.5 ms a frame there). Soldiers out of sight whose shadow is too are not posed.
- Tried and left out: the repeated objects' places in a uniform buffer (no gain). Each draw costs the phone's processor about 20 to 27 µs, so fewer draws is what helps.

## 2027-01-01 — Bots' ways on threads of their own

- `PathFinder` (`engine/nav.*`): two threads look for the ways, and each answer is handed over 8 steps after the question, waited for if need be, so a run still repeats to the byte. At most 4 at a time; until then a bot goes on along its old way.
- On the phone, El Alamein: the game's part of the worst frame 194 to 11 ms, no stop over 0.1 s in three minutes (14 in six before). 78 levels: deaths 1,532 / 1,522, sidesteps 2,127 / 2,055, boardings 1,437 / 1,388. ThreadSanitizer clean.
- A way is now asked for only from a cell whose connected area holds the goal (`nav_area`), not by trying each.

## 2027-01-01 — On the phone again, and buttons that move (branch `android`)

- The maintainer played El Alamein for six minutes with the touch controls: fine in general, the rest is for people to say. 30 ms a frame in the middle (6 to 7 frames a second at first, now 25 to 35), no gaps in the sound, 38 °C.
- EDIT moves the buttons and the stick (`Pad::editing`, in `engine/touch.*`, so any other project gets it too); kept as distances from the nearer edge; the game waits meanwhile, a server's does not. Tried on the phone, kept after a restart. The first screen (`ChooseActivity`) ran too: a wrong folder is told, the right one copied (515 MB, same checksums) and the game opened.
- 14 stops of 0.1 to 0.2 s, nearly all a bot's long way over open desert. Weighting the search's guess (1.02 to 1.2) made it worse: more searches fail or repeat. Left for a thread (next stage).

## 2027-01-01 — News of a new version

- Withdrawn releases stay with whoever has them, so the menu now tells of a newer one: GitHub's `releases/latest` redirect, asked with the system's `curl` (ADR 0007, amended). The redirect has no hourly limit as the API has. Nothing is downloaded.
- From v0.6.2 on; those before cannot tell. Tried with builds marked v0.6.0, on Linux and Windows.

## 2027-01-01 — v0.6.1, and v0.6.0 withdrawn

- Released for the fault below, with the internet list. The maintainer asked for v0.6.0's release to be taken down; its tag stays.
- The fault is older than the stage below says: v0.3.0, v0.4.0 and v0.5.1 have it too (read in their source). Their releases were taken down as well, the tags stay.
- Trying the Windows package found another, as old: after the report that someone is gone (`WSAECONNRESET`) `Socket::receive` went on with an empty buffer, and the next datagram closed the program (`WSAEMSGSIZE`). The internet list, with its dead entries, did it nearly every time; Linux gets no such report. Sockets also ask for 1 MB of room now: the list's answers are 70 KB at once, Windows keeps 64.

## 2026-12-31 — Joining the internet's servers, and a fault that could stop them

- The proof of the CD key (`engine/cdkey.*`) is the original's: equal to a recorded one. With the maintainer's own key and yes, two visits to one empty community server: let in, loaded, spawned, walked, fired, died, spawned again.
- On the first visit that server fell silent and later showed a fresh start. Here the original server then crashed too: our client resent every unacknowledged action, up to 15 in a packet, where the original sends its last 3 and the server keeps room for few more. On a local network nothing waits that long; over the internet always. v0.6.0 has the fault. Now 3 (`kActionsSent`), and the writer refuses more.
- Measured on local original servers, Wake co-op: 5 of 6 fell before; none after in 24 short visits and 8 of 42 s at 150 ms and 3 % loss. Try a change to what we send on a server of ours first, with delay, never on other people's.

## 2026-12-31 — The internet server list

- MULTIPLAY → INTERNET asks `master.bf1942.org`, the players' master since GameSpy's closed: 70 servers on it, 62 to 65 answering, 70 people playing. `tcp_ask` (ADR 0007, amended), `master_list` and the "enctype 2" cipher (after Luigi Auriemma's decoder); the master wants no validate response. Headings sort, the filters and boxes work; favourites and the players and rules panel do not.
- One in internet mode turns away whoever brings no proof of a CD key (read in the Linux server): next stage.
- Our servers are not on the list: registering is a UDP `\\heartbeat\\` to the master (read, not sent). It publishes the host's address, so it needs its own yes.

## 2026-12-31 — Objects that look alike in one draw

- Of the 1,476 draws of objects in El Alamein's base 431 were different; those without a lightmap of their own now go as instances, up to 32 a draw, their places in a uniform array (no buffers to keep). The whole frame: 864 draws there, 243 in Stalingrad; nine views without a pixel changed, OpenGL ES among them.
- Graphics memory, as sent: textures 88 to 194 MB before mipmaps, models 22 to 117 MB (Midway the most). Left as it is.

## 2026-12-31 — A cheaper frame for the processor (branch `android`)

- Every vehicle and soldier was built anew from its templates in every frame, ships' meshes read from the archive too. Now once (`plan_object`), then only moved: same bits in five levels' games and pictures. The game's part of a frame on a PC, El Alamein: 6.7 to 1.3 ms; Midway went from under 100 frames in 14 s to 2 ms a frame.
- At a round's start every bot looked for its way in one step (194 ms on a PC). At most two a step now (`routes_left_`): 47 ms at worst; over the 78 runs bots die, board and get stuck about as before (deaths 1,493 / 1,532, boardings 1,356 / 1,437, sidesteps 1,997 / 2,127).
- Measured and left: skinning (0.4 ms for 24 soldiers on a PC), the physics step (0.25 ms in Midway), a tighter layout for `nav_path` (no gain).

## 2026-12-31 — Less to draw, and touch controls (branch `android`)

- El Alamein's base in full view, counted on a PC: 878,000 triangles and 18,000 uniforms a frame. The ground was always drawn whole; now by patches in view, uniforms and textures only when they change, neighbouring parts of one look in one draw: 12 views byte for byte the same.
- With `--lod` also far ground with fewer triangles where it is off by less than about a pixel (`terrain_patch`, edges whole so there are no cracks), and small objects gone past their last distance, as the original: 334,000 triangles. A flag's pole goes at 100 m, by the original's own mesh; the cloth stays. Not measured on the phone yet.
- `engine/touch.*`: our own, as the open one that fits (MobileTouchControls) is GPLv2 and ours is AGPLv3, and the others are Kotlin. Walking, looking, firing, weapons, crouching, a tank, its seats: tried with simulated fingers. The app's first screen (choose the game's folder, its `Mods` are copied) only builds so far.

## 2026-12-31 — A first run on Android (branch `android`)

- El Alamein with its bots runs on a phone (Mali-G72, 4 GB, Android 11), picture and sound right, no touch controls. 6 frames a second at first, the same at 1080, 720 and 480 lines: not the pixels but how much is drawn.
- Everything within 1.5 km was drawn, behind the camera too; now only what may be in view (`ball_in_view`), on every system, same pictures: 151 to 41 ms a frame at the same spot, facing a wall. In full view of the base still about 7 a second, 790,000 triangles.
- Far meshes by the original's distances (`--lod`, always on Android): not measured on the phone yet.

## 2026-12-31 — Alpha, v0.6.0

- The maintainer calls it an alpha from v0.6.0: playable from start to finish, tried by one person on few levels. The numbers go on; beta waits for more people and levels.
- READMEs (six languages), the packages' `README.txt` and these docs brought up to date with the menu.

## 2026-12-31 — Changing sides with the original client

- It could not: SetTeam is side, then player, and we had them the other way round at both ends, so our own check agreed with itself. Our client now sends a nonsense player number, as the original does, and the check fails if the order is wrong.
- The original's menu asks once only (`AllowTeamChange`), so a refused request cannot be repeated.

## 2026-12-31 — An icon

- `dist/icon/`: our own drawing (an olive tank and a gold plus), chosen by the maintainer of three; the original's icon is game data and is not used. In both Windows programs as a resource, on the window elsewhere.

## 2026-12-31 — The view from inside leans, and shells are seen

- Maintainer could not aim from inside a tank: the seat's view kept the horizon level while hull, gun and sight leaned, so turning the turret moved the aim aslant. The view now leans with the seat's `Camera`, in aircraft too.
- Shells, rockets, bombs and torpedoes are drawn in flight with their trails; before, only what is thrown was.

## 2026-12-31 — The menu by keyboard

- The menu files say what each key does; the engine only had to send them ([meme.md](../formats/meme.md), Keys). `--key <button>` presses one in `--shot` runs.
- Ours: the screen drawn on top is asked first, so that Enter in a question does not start the game behind it.

## 2026-12-31 — Rounds won

- The server counts them (`GameServer::won_`) and sends them in the score state's own field; the scoreboard shows them. Checked on a two-round game; not with the original client.
- `obf_sim --net` told of differences when a player came back just as its server stopped; it allows for that now. Known and older: Midway, 57 s, a view 6° off (5 allowed).

## 2026-12-31 — Changing sides on a server

- The spawn screen's AXIS and ALLIED tabs work on a server by the original's rules ([network.md](../formats/network.md)): it kills you, and a bot takes your place. `obf_sim --net` has both clients change, before and after a new round.
- A client loads both sides' models of its player at the start (`Game::bodies_`): the renderer takes no new meshes later.
- Rejected: moving people to another place in the list. The place is the player's number for every client.

## 2026-12-31 — Pilots sit in their cockpit

- Seen by the maintainer: pilots stood in their aircraft, feet out below. Half-body seats now show a sitting soldier without legs, by the original's rule ([vehicles.md](../formats/vehicles.md)); tank gunners in their hatch too.

## 2026-12-31 — The menu over a server's game

- Esc in a game joined or created from the menu shows the menu with DISCONNECT while the game goes on behind it (`behind` in `run_menu`: without it the server drops a silent client).
- `folder_in` (`engine/vfs.*`) finds a mod's folder whatever its case: map lists and servers name it in lower case, which failed on Linux.
- Giving up a level's loading (`GivenUp`) goes back to the menu without an error.

## 2026-12-30 — CREATE GAME and CUSTOM GAME

- `engine/hostgame.*` and `OwnServer` (`engine/mapview.cpp`): START runs `obf_server` as a child process and joins it ([profiles.md](../formats/profiles.md#server-settings)); checked by hidden clicks with conquest and co-op, two at once on neighbouring ports.
- The retail `ServerSettings.con` says dedicated 1: the original's screen ignores it, and so must ours, or the program turns into a server.
- `obf_server` without arguments serves until stopped (transport only): never run it bare in a script to see its usage.

## 2026-12-30 — The controls page changes keys

- `KeyMap` (`engine/controls.*`) reads the profile's four files, takes a key as the original does and writes them back ([profiles.md](../formats/profiles.md#keys)); punctuation, keypad signs and mouse buttons 4 and 5 work in the game too.
- The menu's rows do not match the names of their variables: INSIDE is number 4 (`ChaseRearIndex`). Go by the row's label.

## 2026-12-30 — The options' CUSTOMIZE and VIDEO pages

- They load, save and reset the profile's files as the original does, and the game follows them ([profiles.md](../formats/profiles.md#options)); graphics and texture quality are only kept. The window takes the profile's display mode: borderless full screen from the desktop's size.
- Menu text starts on whole pixels: centred labels were blurred.
- `obf_mapview <level> --play --shot` takes `--shot` as the soldier and opens a window: name the soldier (`--play GermanSoldier`).

## 2026-12-30 — The menus' lists as the original draws them

- Rows, columns, frame, selection and scroll bar by the Mac client's code and the Windows executable's numbers ([meme.md](../formats/meme.md)): the first row no longer covers the header; bar and wheel scroll.
- Levels carry the lexicon's names in its order (WAKE ISLAND, OPERATION ABERDEEN) and the expansions' marks; the version is the game files' (`BF1942 v1.61`).

## 2026-12-30 — The menu's movies play

- `engine/bink.*` decodes Bink pictures too (ours, checked against ffmpeg on the 12 movies: [bink.md](../formats/bink.md)). The menu's background moves, each mod's its own.
- The opening movies play as `startup.con` lists them, each with the seconds before a key ends it; INTRO plays the mod's. Escape leaves out the rest (ours). Not listened to yet.

## 2026-12-30 — Tanks and cars pull through their gears as the original's

- The engine's state is integrated as in the Mac client, 30 times a second (its top speeds depend on that step), and the hull gets the average of its wheels' corrections. T34 0 → 5 / 0 → 10: 1.50 / 3.02 s (original 1.7 / 3.2; was 1.65 / 3.97); T34-85 1.35 / 2.65 (1.3 / 2.5; was 1.57 / 3.40), with the recorded jumps at each gear ([vehicles.md](../formats/vehicles.md#gearbox-cars-tanks-partly-verified)).
- Only `c_PGFEngineGrip` wheels drive, and the throttle takes 0.1 s, not 1 s. Cars take the law unfitted and unmeasured: a Willys tops 30.7 m/s (24.6 before) and rolls on for long when let go. The Omaha climb is now too quick.
- 36 levels, 2 minutes: boardings 664 → 635, stuck sidesteps 853 → 830, bot deaths 716 → 704, flags taken 41 → 42.

## 2026-12-30 — Drivers with no flag to take guard a post

- They sat at the wheel where they had boarded: all of them at Battle of Britain, the Allies' tanks at Tobruk until a flag fell. They now follow the strategic AI's order, as those on foot ([weapons.md](../formats/weapons.md)).
- A driver caught on something backed off over 2 m, which cleared its count of jams, so it never gave up (a Sherman at Tobruk: 3 minutes). It counts until 20 m away.
- 36 levels, 2 minutes: boardings 644 → 664, bot deaths 684 → 716, flags taken 41 → 41.

## 2026-12-30 — A round ends with music

- The winners hear `setWinMusicFilename`, the losers `setLoseMusicFilename`, and nobody anything in a draw, as the Mac client's `DebriefingMenu::debriefing` ([sound.md](../formats/sound.md#music)). Not listened to yet.

## 2026-12-30 — Grenades are thrown as hard as one likes

- The trigger throws at full strength, the alternate one by how long it is held, with the HUD's strength bar; what is thrown leaves the hand after its `fireDelay` ([weapons.md](../formats/weapons.md)). On a server too.
- Read in the Mac client; not tried by the maintainer yet. Bots still throw at once and at full strength.

## 2026-12-30 — The view shakes

- `engine/shake.*`: hits, death, explosions, firing and walking shake the view as the animation states' scripts say, with the original's formula ([anim.md](../formats/anim.md#camera-shake)); shots keep to the still camera, as there.
- Not seen by the maintainer yet; whether the arms shake along is a guess.

## 2026-12-30 — Work moves to `dev`

- Decided by the maintainer: every change goes to `dev`, and `main` moves only at a release ([DEVELOPMENT_GUIDE](DEVELOPMENT_GUIDE.md#commits)). The packages are built from `dev` when their files change, the docs site from `main`.

## 2026-12-30 — Release v0.5.1 published

- Everything since v0.4.0, for Windows and, for the first time, Linux. Both packages tried: menu, server and, on Windows, a level; the Linux one only inside WSL, not on a desktop of its own.
- v0.5.0 was never published (draft and tag deleted): trying its zip showed Berlin's minimap white (a texture coordinate below 0 at the west edge read as "no picture"); fixed for v0.5.1.
- Next: camera shake on hits, grenade throw strength, cars.

## 2026-12-30 — The theme plays in the menu

- Asked for by the maintainer: the menu's and the loading screen's music, from the original's Bink files with a decoder of our own, `engine/bink.*` ([sound.md](../formats/sound.md#music)); the options' music volume and switch work.
- Same samples as ffmpeg's on three files. The music of a round's end and of campaigns is not played.

## 2026-12-30 — The original goes along to the next level, and finds us on the LAN page

- The maintainer played a whole round on our server with the original client, went along from Kursk to Berlin and joined from its LAN page; nothing odd seen, no unexpected disconnection in the log ([network.md](../formats/network.md#another-level)).
- Its window closing and opening at the change is its own way (`restartBf1942exe`).

## 2026-12-30 — Roof gunners turn with their turret

- The maintainer saw gunners beside their hatch and the M3A1's gunner looking from inside his gun: seats kept their place at rest, and the camera's `setPivotPosition` was not read ([vehicles.md](../formats/vehicles.md)). Shots at a gunner missed him for the same reason.
- Checked on pictures of the Sherman, Panzer IV and M3A1 with turrets turned.

## 2026-12-30 — Engines sound by their revolutions

- The engine curves follow the gearbox's state instead of the speed, aircraft engines get their `Extern` values (ignored before, so the dive whine played in level flight), and six-param ramps have their real shape ([sound.md](../formats/sound.md)).
- Read in the Mac client and traced on bots in four levels (a Kübelwagen climbs to 0.94 and drops to about 0.75 at each change); nobody has listened yet.

## 2026-12-30 — Sound, mouse and joining from the menu

- The original's sound and mouse screens load and save the profile's files, MULTIPLAY → LOCAL lists servers on the network, ADD SERVER joins an address, and the password and error dialogs show ([meme.md](../formats/meme.md#drawing-the-menus-c-engine), [profiles.md](../formats/profiles.md#sound-and-mouse-options)).
- Checked with scripted clicks against our own server; an original server has not been joined this way. The volume curve is a guess (linear).

## 2026-12-30 — The server answers the game's LAN list

- `obf_server` answers the GameSpy queries of the original's LAN page (UDP 22000 to 22010) and of query programs (23000): name, level, mode, people, tickets, players ([network.md](../formats/network.md#third-attempt-2026-11-10-maintainer-present)). Checked with a script that asks as the client's code does; not yet with the original's menu.
- The internet list is left out: it needs a master server run by others, and the way to register is unread.

## 2026-12-30 — The server goes through a map list

- `obf_server --maplist <file> --rounds n`: when a level's rounds are over it tells everybody, closes the connections with reason 25 and plays the next one, as the original's server does; our window and test client join again by themselves ([network.md](../formats/network.md#another-level)). A level that does not load is skipped.
- Read in the decompiled client and server; tried with our own clients only, not the original's.

## 2026-12-30 — Bots no longer walk into the wall beside a door

- One to three bots a level stood in one place all game: they took a waypoint behind a wall as reached. Now only if the way on is free; and off a stationary gun they are back where they boarded it ([pathfinding.md](../formats/pathfinding.md)).
- 36 levels, 2 minutes, one seed: stuck sidesteps 1,341 → 789.

## 2026-12-30 — Sounds vary, and engines passing by change pitch

- `randomPlay` plays one variant where all played at once (ricochets, debris, explosions), `randomStartPitch` shifts each start a little, and loops have the Doppler effect unless `dopplerOff` ([sound.md](../formats/sound.md)). Rules from the Mac client; DirectSound's own formula is unread.
- The rule we had guessed for soldiers' sounds (one variant unless triggers mix) is gone: the scripts say it with `randomPlay`.
- Checked by tests, not by ear.

## 2026-12-30 — Bots aim by the original's rule and man stationary guns

- Their aim error is the original's: it shrinks the longer a target is kept, by the AI skill ([weapons.md](../formats/weapons.md#skirmish-single-player)). The menu's CPU percentage sets how often they look for targets, which is ours.
- Bots man MG nests, AA and anti-tank guns that cover their target or an enemy flag. Gun crews swung past their target, correcting the elevation too hard, so MG nests hardly fired; probably why an earlier try had failed.
- Over 8 levels of 90 s, 37 guns manned, one kill from them; flags as before on 6. How it feels has not been played.

## 2026-12-30 — Grenades, mines and packs are seen, alone and online

- They were never drawn, not even one's own. They now are, and the server sends each as an object of its own, as the original's does ([network.md](../formats/network.md#ghost-updates)): clients, the original's too, had not been told of any.
- Triggers are sent, so that guns without a limit of rounds are seen firing. Checked by the network check on 6 levels; the original's client has not been tried with either.

## 2026-12-30 — Hits show, and who is thrown gets up

- A wounded soldier's upper body flinches for a second, by posture and by the side he was hit from; one an explosion throws lies, gets up in three seconds and meanwhile neither walks nor shoots ([weapons.md](../formats/weapons.md#damage)).
- The states go out to clients, ours and the original's. Checked by the network check and simulated battles, not by play.

## 2026-12-30 — Falls, parachutes, ladders and hot guns by the original's rules

- Falling 8 m kills (we allowed 20), bots included ([vehicles.md](../formats/vehicles.md)); the parachute opens with 9 only in a free fall and carries him where he faces; ladders are climbed at 4.3 m/s.
- Machine guns overheat ([weapons.md](../formats/weapons.md)) and the HUD's bar shows it; a weapon just taken in hand is raised, and may fire at once.
- Checked by tests and simulated battles, not by play. No recording has a parachute: its sinking speed is to be measured on the original.

## 2026-12-30 — The dead fall

- Bodies froze where they were hit, in mid-air too. They now fall on with their speed and the explosion's push, and the death played depends on posture, side and head, by the original's rules ([weapons.md](../formats/weapons.md#damage)).
- The server sends a body's place, speed and states, so clients show the same. Checked by tests, not by play nor against the original.

## 2026-12-30 — Crews in sight can be shot

- Until now nobody in a vehicle could be hit: a jeep's driver or the gunner on a tank was safe until the vehicle broke. Shots and explosions reach whoever has a visible seat, behind no armour, as in the original's code ([weapons.md](../formats/weapons.md#damage)); bots use it.
- Aircraft that crash into ships now break; taxiing on the deck does nothing. Checked by tests and simulated battles, not by play.

## 2026-12-30 — Explosions throw what they hurt

- By the original's rule ([weapons.md](../formats/weapons.md#damage)): artillery, bombs and mines shove tanks and cars, soldiers hop. Checked by tests and simulated battles on 8 levels, not by play.
- Distance LOD is dropped on purpose: the original's coarser meshes would only look worse. On the maintainer's PC Omaha holds the screen's 75 frames a second.
- The network check's differences on Coral Sea came from the check: it did not count the deaths of a round's end, nor a soldier spawning as the server stops.

## 2026-12-30 — A Linux package on every release

- `release.yml` builds, tests and packs Linux next to Windows ([DEVELOPMENT_GUIDE](DEVELOPMENT_GUIDE.md#releases)): `play.sh`, `server.sh`, SDL2 and libepoxy from the distribution. A v* tag drafts one release with both.
- The retail install's file names load the same on a case-sensitive disk (Kursk, El Alamein). Not tried by a person on a Linux desktop.

## 2026-12-30 — Explosions, abandoned vehicles and the edge of the world as in the original

- Damage rules read from the original's code, no longer guessed ([weapons.md](../formats/weapons.md#damage)): tank shells explode (10 m by default; ours only did damage to what they hit), cover and pose shelter from explosions, hits at an angle do less, pistols and submachine guns lose half their damage far away.
- A vehicle left alone away from its spawner falls apart and comes back there: landing craft return to their ships. 10 s outside the world cost 5 hit points a second ([terrain.md](../formats/terrain.md#material-map-materialmapraw)).
- Collisions between vehicles do damage, and running over takes 8 m/s instead of our guessed 3. All checked by tests and simulated battles on 8 levels, not by play nor against the original client.

## 2026-12-30 — Doorways are dark from afar

- `textureFade` read and drawn ([sm.md](../formats/sm.md#shader-file-rs)): from 70 m a barn's door is black, near it opens. It was missing: its texture has no alpha, so it was cut out.
- Frame time measured on Windows, RTX 5080, 1280 × 720, spawn views of 8 levels: 1.7 to 3.0 ms. Weaker cards not measured.

## 2026-12-30 — Four ships wear their own lightmaps

- `Texture/ObjectLightmaps` belongs to hulls whose mesh sets the byte version 10 adds: Fletcher, Hatsuzuki, Prince of Wales, Shokaku ([terrain.md](../formats/terrain.md#object-lightmaps-mapobjectlightmaps)). Checked by eye on Midway and Guadalcanal: the island's shadow lies on the Shokaku's deck.

## 2026-12-30 — Metal and glass mirror the level's sky

- `envmap` materials blend with the level's cube by their texture's alpha, in the sun only ([sm.md](../formats/sm.md#shader-file-rs)). Its orientation is checked against the sun's direction in the data; not compared with an original capture.
- Clouds and sun flares are closed: the scripts name them, but no mod has the geometry or the textures ([terrain.md](../formats/terrain.md#in-the-scripts-but-never-drawn)).

## 2026-12-30 — Vehicles and soldiers cast shadows on the ground

- An outline per object seen from the sun, laid on the terrain, by the rule read in the Mac client ([terrain.md](../formats/terrain.md#shadows-of-what-moves)). Seen on soldiers, tanks and planes in El Alamein and Kursk, falling the same way as the baked shadows; also on GLES. Not compared with an original capture.

## 2026-12-29 — Materials drawn as their files say

- Glass, nets and wire blend instead of being cut out at half alpha (a car's dusty windscreen was a stain with holes), metal shines, unlit materials stay unlit ([sm.md](../formats/sm.md#shader-file-rs)). Light is worked out at the vertices, as in the original. Checked by eye against the Berlin capture; tests, sweep clean.
- `rs_parse` kept the names' case and the original ignores it: `blendDest` and `depthWrite` were never found.

## 2026-12-29 — Buildings lit in the level's own colours

- The object lightmaps' colours are in `palette.pal`, one per level; the TGA files hold only a gray ramp, so every building stood in gray light ([terrain.md](../formats/terrain.md#object-lightmaps-mapobjectlightmaps)). Three facades in Berlin are now at 0.92 to 1.04 of an original capture. This closes the facade left open in the stage below.
- Open: the hull lightmaps of six ships (`Texture/ObjectLightmaps`).

## 2026-12-29 — Objects and soldiers dimmed in the terrain's shadow

- `LightmapShadowBits.lsb` decoded, and the rule the original dims objects by read in the Mac client ([terrain.md](../formats/terrain.md#objects-in-the-shadow-lightmapshadowbitslsb)). In Berlin a tank stopper in the shadow was twice as bright as in an original capture; now within 10 %. Tests, sweep clean.
- "Berlin's streets are darker" is out of the READMEs: measured again, the road is at 0.91 of the original's brightness. Open: a facade in the shadow at 0.75, moving objects' own shadows.

## 2026-12-29 — Deaths and captured flags are told on a client, in the original's words

- Our client read no `ScoreMsg`, so a networked game had no kill messages; flags changed in silence. Both show and sound now. `obf_sim --net` counts them: 37 deaths told of 37 on Berlin with 5 % of the packets lost.
- The texts were ours (`X died`, `captured by team 1`): they come from the lexicon now, weapons' names too, put together as the original's code does ([hud.md](../formats/hud.md)). `Sherman destroyed` is gone: the original has no such line.

## 2026-12-29 — Soldiers go smoothly from one animation to the next

- States blend by their `setMorphFactor`, as the Mac client does, and each weapon's own animation speeds (`set1p/3pAnimationSpeed`) are read: they were ignored ([anim.md](../formats/anim.md#animation-states)).
- Berlin, 55 s with and without it, about 117,000 poses each: bones that jump over 0.4 m from one frame to the next, 356 against 1,132; over 0.8 m, 92 against 368. In first person the hands stay on four weapons through firing and reloading. Open: comparison with the original, the weapons' own skeletons.

## 2026-12-29 — The original's loading screen

- `menu/LoadMenu` is drawn while a level loads: picture, level name, a bar that moves as files are read, Escape to give up ([meme.md](../formats/meme.md#drawing-the-menus-c-engine)). The briefing in that menu belongs to the campaign, so a skirmish lacks nothing now.

## 2026-12-29 — Bot medics, the scope over the network, no Jolt assertion

- Bot medics heal soldiers of their side, the player too, by the rule engineers mend by ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)).
- The server kept a sniper's scope shut for 3 s after a shot with *another* weapon, so a client's view was thrown about: each shot now holds its own weapon's time. With the check's own two slips (what was steered on leaving a vehicle, a lost packet's tick) `obf_sim --net 5` has no difference in 23 of 24 runs (eight levels, 45, 60 and 63 s). Open: Coral Sea at 60 s, one soldier 2 m off on a deck.
- Flat hull parts (a propeller's disc, plates) have 2 cm now: they tripped Jolt's assertion in debug builds. `test_engine` passes with the address sanitizer; level sweep clean.

## 2026-12-29 — Level pictures, the level's own map, bots that mend and bail out

- The maintainer saw no level pictures in the skirmish menu: nobody set its picture. The thumbnail shows now, and the level's loading picture while it loads ([meme.md](../formats/meme.md#drawing-the-menus-c-engine)). The minimap is the level's own `ingamemap.dds`, which hud.md had denied exists; the wheel goes through the kits on the spawn screen.
- Bot engineers mend vehicles and crews leave burning or overturned ones, by our reading of the Mac client's `BBMedicAssist` and `BBChange` ([weapons.md](../formats/weapons.md#ai-implemented-placeholder)); scripted on five levels, sweep clean. Kursk played with the original client on our server: all well.
- Documentation read against the code: a dozen claims overtaken since 2026-12-24 corrected (tracks, networking tried with the original, fog on the sky, sound loading), split tables joined. Open: bot medics, the loading screen's bar and briefing.

## 2026-12-29 — Vehicles burn down, break up on their backs and drown

- At critical damage, upside down or under water a vehicle loses hit points once a second, as the Mac client's `Armor::update`, by each vehicle's own settings; the kill goes to who hit it in the last 2 s ([vehicles.md](../formats/vehicles.md#losing-hit-points-by-itself-implemented-not-compared-with-a-recording)).
- Scripted on five levels: burning times match the settings. Level sweep clean; 76 vehicles destroyed in it, 65 before.
- Open: bots neither leave a burning vehicle nor repair one; not tried with the original client.

## 2026-12-29 — Water as the original draws it

- The flat blue plane is gone: two moving layers, colour and opacity by depth, and the sun's glitter from the normal map, all from each level's `Water.*` settings ([terrain.md](../formats/terrain.md#water-water-in-initcon)). `dds_decode` reads R5G6B5.
- A swimmer saw the sea floor: the near plane (0.5 m) cut the water below the eyes. Near plane 0.1 m and eyes 1.65 / 1.12 / 0.30 m over the feet, as the original ([network.md](../formats/network.md)). Open: comparison with an original capture.

## 2026-12-29 — Light, fog and ground as the original draws them, hands on the gun

- From three captures of Kursk by the maintainer and the Mac client's code: the terrain detail is added, not multiplied; the sky has no fog; the fog's default range and the order of its settings; the sun was half a turn round, which made up for normals the shader flipped ([terrain.md](../formats/terrain.md#sky-sun-fog-light-initcon-initskyandsuncon)). Battle of the Bulge has its ground: its texture path is quoted.
- First-person hands no longer slide along the gun: every body part ran at its own phase. Animation speeds are cycles per second ([anim.md](../formats/anim.md#animation-states)); soldiers ran at nearly twice the original's pace.
- Open: blending between states, lens flares, moving shadows.

## 2026-12-29 — Wrench, repair points and mines taken up

- The engineer's wrench repairs vehicles and, crouched, takes up mines; repair points repair the vehicles they list; packs drain and recover as in the original ([weapons.md](../formats/weapons.md)). Only an object's first depot was read, at the object's centre: ammo boxes now also rearm vehicles, docks work along their length, half-tracks and ships supply those beside them.
- Weapons without a magazine show their icon and bar instead of a line of text, as original captures do ([hud.md](../formats/hud.md#icon-weapons-healing-and-depots)). Tried in a scripted game on four levels, on the server's side and in pictures; the level sweep is clean. Not tried: with the original client, by ear.
- Open: bots do not repair; vehicles at critical damage do not burn down. `obf_sim --net` at 60 s shows 1 to 4 differences on Berlin, Kursk, Midway and Stalingrad, the same ones before this change.

## 2026-12-29 — Release v0.4.0 published

- Everything since v0.3.0, with notes and four new screenshots (weapon bar, Spitfire, spawn screen, scoreboard), taken in a game folder without a profile so that no player name shows.
- The zip tried on Windows: menu, a level, its server and our window joining it. The original client was not tried with this build.
- Next: the original client with the scoreboard, landing gear and spawn choice; other levels and several people.

## 2026-12-29 — Weapon bar and mouse wheel

- The maintainer missed the original's row of weapons at the bottom while choosing one. It is there now with its own pictures, times and sounds, and the wheel, unread until now, goes through it; the trigger takes the lit weapon without a shot ([hud.md](../formats/hud.md#weapon-bar)). Checked live with injected keys and wheel.
- Weapon keys count once per press: holding 4 as an engineer no longer flips between the pack and the detonator.
- The maintainer played the changes of 2026-12-28 on Windows (menu and pause, one window, spawn screen, scoreboard, first person, tracks, landing gear, sound): all well.

## 2026-12-28 — Aircraft raise their landing gear

- From the maintainer's play test. When the gear goes up was already known, for its sound; now its legs, wheels and hatches turn too ([vehicles.md](../formats/vehicles.md)).
- The original does not send the gear: each client works it out from the engine state, which our client now reads (other people's aircraft sounded idle on a server).
- Open: a belly landing still rolls on the wheels; not tried with the original client.

## 2026-12-28 — Scoreboard

- Tab held shows the original's scoreboard, as do the spawn screen's SCORE BOARD button and the round's end ([hud.md](../formats/hud.md#scoreboard)). Every player has a score, kills and deaths now, over the network too; the server had been sending kills where the score goes.
- Found on the way: the retail scripts do set the scores, by game mode, which we had denied, so kills were worth 3 instead of 1 ([weapons.md](../formats/weapons.md#other-game-modes-tdm-ctf-co-op-and-objective-mode-implemented)). Flags taken now score for those who took them. The menus' lists sit where the original's code puts them.
- Open: rounds won, votes, the objective's points; not tried with the original client.

## 2026-12-28 — Tracks run, the sniper's scope shows, a pointer over the paused game

- From the maintainer's play test. The menu over a paused game had no pointer: the game's captured mouse was never let go. The sniper rifles' scope hung on the main bone, inside the rifle: its bone's name is padded with spaces in the file ([anim.md](../formats/anim.md#held-weapons-unverified)).
- Tracks slide their texture by `setAnimatedTextureSpeed` and the ground their side covers, so a tank turning on the spot runs them opposite ways, its wheels too ([vehicles.md](../formats/vehicles.md)).
- Open: the original's rate depends on its frame rate; our 60 a second is an assumption.

## 2026-12-28 — Spawn point, kit and large map

- The player chooses where to appear and with which kit, on the original's own screen: the kit panel is the subtree of `menu/InGame` drawn with the menu code, the map and its clicks follow the Mac client's `MenuMapNode` ([hud.md](../formats/hud.md#spawn-screen-and-large-map)). M shows the large map, Enter the screen at any time. The same on a server, whose spawn requests now carry the choice.
- Every level of the three mods offers both sides a point, in conquest and, on the 65 with single player scripts, in a skirmish. `--shot`, `obf_sim` and `--drive` still appear at once.
- Open: changing sides and giving up on a server; the first spawn's delay in the original.

## 2026-12-28 — Every seat sees its own vehicle

- The maintainer, on a T-34's roof gun, saw no tank and a stray black frame: in first person we hid the whole outside and drew any cockpit inside within 3 m, here the gunner's sight below. Now a seat shows its own cockpit inside, and without one the vehicle's outside, as the original chooses ([vehicles.md](../formats/vehicles.md)). It also gave the landing craft and torpedo boats their helm, carriers their deck and rear gunners their tail; seats of 20 vehicles looked at.
- Open: no back-face culling, so a rear gunner sees the near side of the fuselage from within.

## 2026-12-28 — First-person arms placed by the data

- The maintainer saw the left sleeve end in mid-air with the DP: the arms' place was a fit by eye to one capture. They now hang by `center1pHands` plus the weapon's `soldierCameraPosition` and are drawn with `set1pFov`, as the Mac client does; an original capture with the explosive pack agrees within 20 pixels ([anim.md](../formats/anim.md#first-person)). No cut sleeve with any of the five Soviet kits.
- Open: the zoomed offset and field of view (`soldierZoomPosition`, `soldierZoomFov`).
- Seen on the way, not fixed: holding 4 as an engineer flips between the pack and the detonator every step, as the weapon keys count while held.

## 2026-12-28 — The profile's camera key changes the view

- C, the retail profiles' camera key (`c_PIToggleCameraMode`), drew our red collision meshes over the vehicle instead of changing the view: the binding was not read. It now does what V does; the collision meshes keep C in the free camera only (`--collision` anywhere). The view key also works with `--drive`, which has no soldier.
- Seen from outside, twelve vehicles are drawn whole. Open: the original's vehicle cameras also have a front view and modes on F9–F12, and its soldier camera has no third person (Mac client `CameraTemplate`, `SoldierCamera`); ours has two views everywhere.

## 2026-12-28 — Esc pauses a skirmish behind the menu

- Esc in a game started from the menu ended it. It now opens the menu over the game, which stands still and silent until Esc again, as the original does in single player; END CURRENT GAME, QUIT and starting another skirmish ask first with the menu files' own questions ([meme.md](../formats/meme.md#drawing-the-menus-c-engine)).
- The menu is loaded again each time over the game's own GL context, rather than kept: 0.1 s, and nothing of the two is mixed. Seven ways through it checked with scripted input and pictures, on X11 too.
- Open: the same on a server, where the game must go on (`--connect` still quits on Esc, as does a level started directly); the menu forgets the screen it was on. Not tried on Windows.

## 2026-12-28 — Sounds no longer cut, one window for menu and game

- The maintainer heard sounds cut in a battle on Linux: the mixer's cap of 256 voices was full without any stall, because some 200 loops of far vehicles counted and the oldest one-shot went, however near. Now loops do not count and the least audible one-shot goes: 1,457 audible layers cut in 3 minutes of Berlin before, none after, on six levels. The first guess, layers waiting for ever for their trigger, was measured and wrong.
- The menu and every level now share one window; each gets its own GL context, since the renderer leaves its textures and meshes to it. Live, both start at 1280 x 720 and keep the size the player gives; `--shot` sizes, pictures and logs are unchanged. Checked with injected clicks, three times menu, game, Esc.
- Not tried on Windows.

## 2026-12-28 — First tests on native Linux

- Kubuntu, NVIDIA: builds without warnings (GCC 15), both sweeps clean, 78 of 78; the window holds 75 Hz on Wayland and X11; `--gles` pictures equal desktop GL's on 8 levels but for a few pixels; WSLg's audio stalls are gone; `rfa.py extract` wrote all 112 archives, every file with its size.
- Found: the Python tools mounted nothing, without a word, where file names keep their case (`init.con` says `Mods/BF1942/`, the folder is `bf1942`). `load_mod` now looks in any case, as the engine does, and a missing mod folder is an error.
- The original client and server run under Wine against ours ([test-original-client.md](../guides/test-original-client.md#on-linux-with-wine)), which needs no second machine. Open: playing there by hand, mouse axes and sound by ear on Linux.

## 2026-12-28 — Hit mark in our window, radio between players (E2)

- Our window marks the crosshair when a shot hits, as `menu/InGame` draws it, alone and on a server. Radio messages travel with the original's numbers: people on `obf_server` hear and read each other, the team everywhere and anyone within 70 m for local ones (we had written "teammates": the enemy hears the voice).
- Found on the way: a client's game threw away the shots and voices of the others before the window played them, so on a server one heard only oneself.
- `obf_sim --net` now checks who hears which message; both sweeps clean, 78 of 78. Not tried: with the original client, by ear on Windows. Next: kill messages on a client.

## 2026-12-27 — Spawning on a ship under way (E2)

- The maintainer tried Midway with the original client: all well, but whoever appeared on a moving ship died at once. A soldier in the air lost the velocity of what he stood on, so the ship under him "ran him over" at 16 m/s; a jump on deck left him 26 m astern. He now keeps it, starts with it, and is never run over by what carries him.
- Two more causes seen on the way: a soldier who came back still had the ground (and its motion) of where he died, and some points left him on a slope or over the sea beside our hull. 50 spawns and jumps on the ships of Midway and Wake at full speed: no one hurt or overboard. The maintainer tried it again with the original client: all well.

## 2026-12-27 — Audit fixes: a server that stays up and keeps pace

- One malformed payload left a dead place on the server (events added while they were read), one refused `sendto` stopped it, NaN from the network crashed a client, an unreadable options file was written back nearly empty. All four fixed with a test each; the first two repeated against a running `obf_server`.
- 60 clients: Omaha's game took 27 of the 33 ms of a tick, Wake's 19. Whole waves appeared in one place inside a ship's hull and held each other there; they now appear side by side, on the nearest deck or on top (0.8 ms both). Rejected: letting the physics push them out, which left a man deep in a hull there in 24 of 60 tries; the Windows tests showed it. Packets are written by bytes: sending on Berlin 12 to 6 ms. Rejected: measuring an object's size without the control state (0.3 ms).
- One `Level` loads for all three executables, hidden wrecks are no longer rebuilt each frame, CI pins what it downloads. The refactor gave equal logs on 78 levels and equal pictures; both sweeps clean after the spawn change, 78 of 78.

## 2026-12-26 — Every barrel fires (E2)

- By the original's code a weapon with several barrels fires them all at once, a round each, or in turn (torpedoes, Katyusha, B-17 bombs); we fired one shot from the middle, so aircraft did half their damage. A seat's other guns on the same trigger fire too: a Fletcher's second turret, the Prince of Wales's AA mounts.
- Two seats with the same gun used one muzzle, the last drawn: a Fletcher's front guns fired from its stern turret. Each gun now has its own part, and kills go to the seat that fired. Checked where every shot of ten vehicles starts and points.
- Both sweeps clean, 78 of 78. Not yet tried with the original client. Next: the hit mark in our own window, radio messages.

## 2026-12-26 — Shots go where the original shows them (E2)

- The maintainer tried Midway again: ship at the shore, binoculars and the scout's camera are right, but hits were not shown and tanks seemed to aim wrong. We never told the client of a hit (a flag in the control object state); our shells lacked the 1.4 m/s upwards the original gives a tank's, so at 100 m they fell 1.4 m below what the client drew; every projectile had full gravity (a bazooka's rocket has 0.2); and the spread was random where the original takes it from the number of the player's action, the same on both sides.
- All four follow the original's code now; its table of seeds is `rand()` from `srand(1)`, so nothing of the game is copied. The maintainer played Midway again with the original client: all right.
- Both sweeps clean, 78 of 78; the net one now also counts the hits told to clients. Our own window draws no mark yet.

## 2026-12-26 — Scouts place the artillery's camera (E2)

- A click with binoculars now places the original's camera on `obf_server`: a projectile object 30 m over the scout, looking at the spot, for 2 minutes. By the client's code that is all it needs to list it for artillery crews; not tried with it yet.
- `obf_sim --net`: the second client is always a scout and places one, and both clients must have it as the server does. New random numbers then failed 13 levels by the way it measures, not by the camera (the version before fails the same way): it no longer loses the last third of a second's packets, and allows the own swimmer 0.3 m instead of 0.1. Both sweeps clean, 78 of 78. In 57 s runs of Tobruk and Midway our own view is 6° off for a moment (5 allowed), before this change too, cause unknown.
- Next: the maintainer tries it with binoculars and a ship near the shore. Radio messages are not passed on to the others yet.

## 2026-12-26 — Ships move by the original's laws (E2)

- The maintainer ran a destroyer aground on Midway and could not steer it off: our rudders did nothing astern. Boats now use the aircraft's laws in water, with the drag read in the Windows server's code (speed counted up to 25 times, so the force 625). Against an original server: Fletcher 15.4 m/s ahead (15.9 there) and the same turn, LCVP 16.3 (16.3); before, 25 and 46. In simulation big ships run aground, back off and turn.
- At real speed bots' landing craft scraped along the ship they hung on and Iwo Jima's beach never fell; they now go round it. On original Midway our client crawled, because all vehicles not yet shown were hidden in one place and collided; they are now apart.
- Both sweeps clean, 78 of 78, after `--net` allows its one soldier at a ledge 2.7 m instead of 2.5 (Wake, a jump over a ship's rail). Next: the scout's camera for artillery.

## 2026-12-26 — Aircraft fly by the original's laws, explosives by its detonator (E2)

- The maintainer played with the original client: no delay left on Berlin, ships sail and fire; the sniper's scope turned ten times too fast, Midway offered no spawn points (ships' points had no group), aircraft never lifted off and an engineer's packs did not go off. All four fixed; played again on Midway, aircraft and landing craft are right, and on El Alamein the scope and the packs. Binoculars could not be taken in hand; now they can, and zoom.
- Thrust, lift, drag and inertia are now the Mac client's, in place of our guesses. A Spitfire's run on an original server is followed within about a second; all 19 aircraft take off, the C-47 for the first time. The throttle is held, no longer stored; G no longer detonates.
- Both sweeps clean, 78 of 78. Next: the maintainer tries binoculars, the scout's camera for artillery, ships close to the shore (trouble reported), several people.

## 2026-12-26 — Our soldier moves as the original's (E2)

- Measured against an original server: a soldier's position is 1 m above its feet there, which we took and sent as the feet, and ours started, stopped, jumped and landed too sharply. People now build up speed, slow down and jump by the original's rules, in the window and on `obf_server`; an original client on our server predicts by those same rules, so part of the delay felt there may have been this (not tried yet).
- The prediction there went from about 1 m off (the height) to 0.01-0.05 m running in the open and from 0.47 to 0.12-0.19 m jumping; at obstacles it still reaches 1.5 m for a moment. `obf_sim --net` lets the own soldier stop 0.12 s later than the frozen server. Both sweeps clean, 78 of 78.
- Played live: Berlin and El Alamein, T34 and M10 driven, a new round. Next: aircraft and ships there, the content checksum; with the maintainer, whether the delay is gone.

## 2026-12-26 — Our client plays on an original server (E2)

- `obf_server --connect` and the window join `BF1942_w32ded.exe` on Berlin, spawn, walk and shoot. Missing were the answer to the challenge (CRC of the 1.61 executable), the Ack, a real spawn group and control states told against an earlier one, now resolved: the 2026-11-13 recording plays into our client without an error.
- Only with `serverInternet 0` and `serverContentCheck 0`: no CD-key proof is sent, and the content checksum needs the textures' part, still open. Rejected: sending a recorded checksum, which would vouch for files nobody checked.
- Next: walk there with the window and measure the prediction, vehicles, other levels; the content checksum. All 78 levels equal in `obf_sim --net`.

## 2026-12-26 — Release v0.3.0 published (E2)

- The zip gains `server.bat` (keeps `server.log`); notes, README.txt and the bug form ask testers for original clients on aircraft, ships, other levels and several people.
- The zip tried on Windows: the original client joined its server at `127.0.0.1` in 4 s; menu and a level open. An antivirus held each new program for up to about 90 s on its first start.
- Both level sweeps clean, 78 of 78 (against bots, and over the network).

## 2026-12-26 — Stationary machine guns turn (E2)

- An original client's player could not aim a stationary MG42. The orders arrived; the template names its inputs by number (`setInputToYaw 4`), and we read names only. The Browning, the Panzer IV's machine gun and six XPack2 vehicles do the same.
- They never turned in our own game either, for bots included. Checked on Berlin with a player on one over the network: it swings to its 70° stop.
- Next: whether the delay is gone; aircraft, ships and other levels with the original client.

## 2026-12-26 — The server's clock ran 10 % fast under WSL (E2)

- The player felt a delay. A recording showed the original client making 30 steps a second and `obf_server` 33: WSL had sped up Linux's steady clock (`adjtimex` tick 11000) to catch up with Windows. Server and window now count time on the raw clock (`net::clock_ms`), 1.000 of Windows' here.
- The recorder used the wall clock, which WSL set back 4 s every 27 s; it uses the raw one as well. The times in recordings made before may be off by as much; server ticks are not.
- Confirmed with the original client: tank guns, engineer's keys, the hit notice, two new rounds, no crash. Next: whether the delay is gone; aircraft, ships and other levels.

## 2026-12-26 — Weapon keys and the hit notice (E2)

- Played on with the original client: an engineer's wrench and explosives were swapped. Number keys took the kit's *n*th weapon; the original takes the one with `itemIndex` *n*, so knife and rifle were swapped too. Now by `itemIndex`, in the window's game as well.
- The player could not tell when hit: the original server sends HitFromPos (side and strength) with every hit, ours never did. Now sent, to vehicle crews too.
- The new round loaded on the original client without a crash. Next: aircraft, ships and other levels with it.

## 2026-12-26 — The round's end crashed the original client (E2)

- Its crash dump, at the same address as one of 2026-12-24, and the recorded packets show an order to destroy a soldier already gone: who dies aboard goes with the vehicle in the client, and we destroyed the vehicle first. The bodies now go first.
- Our own client now does the same and counts such orders, so `obf_sim --net` finds it: 5 of 16 runs of 150 to 230 s before, none after. The 45 s runs are too short, since a vehicle must have come back at its spawner.
- Next: driving and a new round with the original client.

## 2026-12-26 — Firing a tank crashed the original client (E2)

- Driving on `obf_server`, the original client closed with an access violation. Its crash dump puts it in the shot: the weapon had no magazine left to make a projectile from. We sent spare magazines, the original counts the loaded one too, so every tank gun was at 0.
- The same for weapons not yet in hand (sent as empty when made) and for those without a limit (−1 magazines). All now start full from the template, as recorded; `obf_sim --net` checks the magazines.
- Next: driving and a new round with the original client.

## 2026-12-25 — Tanks turn as recorded, and what turns them is sent (E2)

- Control states now hold the angular friction (contacts' place × friction, before the inertia), and none of the pushes of wings, floats and propellers, which the client works out itself. Meaning read in the Mac client and fitted on the recording.
- The recording has the steer input after all: tanks took 6 ticks to full turn, the original over a second. The commanded yaw rate now follows the recorded curve; in a hard turn the inner track runs backwards, as in the Mac client, and the tank loses half its speed as recorded. Bots do as well on the 78-level sweep.
- Next: an original client through a new round, and driving.

## 2026-12-25 — A driven vehicle as the original sends it (E2)

- The recording's control states of driven vehicles hold every field; ours lacked engine, springs, forces and turret speeds. Now sent, and compared with the recording on a driven T34.
- Comparing heights showed the suspension wrong: tanks stood 0.13 m high. Springs now follow the Mac client's law, hulls use the first collision block, and stationary guns stay where placed.
- `obf_sim --net` at another length found updates of unknown objects after a new round (creations still queued counted for the new objects); fixed, and the check now changes round at that moment. Equal on 78 levels. Next: an original client through a new round, and driving.

## 2026-12-24 — A new round as the original sends it (E2)

- The second session with the original client confirmed kill messages and lying bodies, and broke off at the new round: `obf_server` repeated the joining sequence. Now, as in the 2026-11-13 recording, players, cameras and flags stay, ResetMap names the last id kept, and updates wait until it has arrived. The next round loads in the background: the server had been silent for 5 s.
- A jump opened the parachute, since its key press lasts more than one step; it now takes a press of its own.
- `obf_sim --net` caught flags that no longer changed on clients after a new round (fixed); now equal on 78 levels. Also checked over UDP with `bfnet.py` against the recording. Next: an original client through a new round, and driving.

## 2026-12-24 — An original client plays on `obf_server` (E2)

- The original client joined, spawned and played on foot on Berlin. Found with it and fixed: animation numbers (copies for weapons without the animation take none: arms held rifles as knives, the dead sat), the control state of one's soldier (all 14 fields, state bits, steps), spawn groups by number, the player's spawn group and connected flag, and kill messages with killer and weapon.
- The numbers now fit the recording whole: in 1,304 states the animation's weapon is the one in hand. The fixes to animations, control state and kills are checked against the recording and the decompiled client, not yet in a second session.
- Next: that session, with vehicles; then a new round as the original sends it.

## 2026-12-24 — The joining sequence as the original's (E2)

- `obf_server`'s joining sequence compared with the 2026-11-13 recording and the decompiled client and server, and corrected: Challenge product, map and level fields, every player's camera, the remote and bot flags of `CreatePlayer`, round times, spawn group instead of team, 250 bytes of events a packet and packets under the client's 1,024-byte buffer. A client that is loading now reports what it gets by pinging.
- `obf_sim --net` found a round restarting while someone joins (fixed: answers to old databases are counted off). Its own vehicle comparison missed templates spelt in two ways. At 45 s the network data are equal on 78 levels, the window's game on 71 (network.md).
- Next: an original client against `obf_server` (guide step 4), then a new round as the original sends it.

## 2026-12-23 — The window plays on a server (E1)

- `obf_mapview --connect` joins `obf_server`, draws its game and predicts its own soldier (`Follower` in `engine/netgame.*`, `Game::show` in `engine/game_net.cpp`); a new round reloads and goes on. `obf_sim --net` now also compares that game with the server's and changes round half-way: clean on 78 runs.
- Found that way: vehicles whose first update was lost passed for wrecks; after a new round the client waited for the old round's tick; soldiers riding a deck moved at twice its speed.
- Next: two people over a real network; then an original client against `obf_server` (E2). `obf_server` has `--time-limit`.

## 2026-12-23 — `obf_server` runs the game and shows it (E1)

- `engine/netgame.*` and `engine/game_net.cpp`: people take bots' places, their actions drive soldiers and vehicles, and each client gets the original's events and object updates. `obf_sim --net` compares a client's picture with the game after a run with lost packets: equal, within the format's precision, on every level of the three mods (78 runs).
- That check found: slow changes dropped as if sent, seats with the same gun confused, and a connection that never opened when its Acknowledge was lost. Measured on the Berlin recording: look per mouse unit, rotations as conjugates, soldiers' speeds in every direction and the jump, now ours too (sideways and back 4.09 m/s instead of 6.13, the jump 0.93 m instead of 0.69).
- Reviewed RustBF1942 (behaviour specs) and bytefield (references.md). Next: join from the window and draw the networked game; then an original client against `obf_server`.

## 2026-12-23 — The engine speaks the original's payloads (E1)

- `engine/replica.*`: component lists from templates, player actions, all game events, object updates and control states, read and written. The whole recording (40,353 payloads) decodes and re-encodes to the same values; the lists of all templates of the three mods equal `bfnet.py`'s.
- New facts: the numbers of the player inputs (table in the Windows client, checked against the recorded actions), the full control object state with its baselines, how the original picks a compressed vector's width.
- Next: `obf_server` runs the game and sends it.

## 2026-12-23 — Every object update of the recording is read

- `bfnet.py` builds each object's network component list from its template (`descriptors`) in place of the hand-written Berlin lists and guesses: 7,342 of 7,342 ghost updates decode to the bit (97 % before). What was missing were the kits' hand weapons, ghosts with the ids after their kit's.
- Corrected: body field 0x10 and soldier field 0x80 are hit points (a stationary MG's "5 bits" were 6 without the motion fields it never sends); parts of one template share a property unless their info is unique; velocities read relative to zero (unverified).
- Next for E1: the same lists in the engine, for `obf_server`'s object updates. Wanted: a recording with aircraft, ships and a map change.

## 2026-12-23 — The server's template numbers

- Object templates are numbered by load order: level `Init.con`, every `.con` of `objects/` by path, then the mode; `ConObject::id` and `conscript.py` give the number. All 16 template numbers of the Berlin recording match, so `CreateObject` can be read and written for any level. The order came from openbf42-client and the Mac client.
- The first template of a name stays (we kept the last): about 30 templates per mod change, only in looks (animated flags, a shadow, a grenade's place on the belt). Sweep of 78 runs: play identical.
- Next for E1 / E2: build each object's component layout from its template; a recording with a map change to check the numbers after it.

## 2026-12-23 — Skirmish as the original's, back to the menu, ticket scale verified

- A skirmish now loads the level's `SinglePlayerAxis` / `Allied` scripts, not conquest, with the screen's sliders working (AI skill, unit ratio, death penalty, percentage of bots) and kept in the profile; Esc or the round's end returns to the menu. Checked by clicks and a live run (menu, game, menu, game, menu, quit); all 65 mod/level runs with those scripts load and play 120 s.
- Our conquest was wrong in two ways, found in the Mac client and confirmed on the Berlin recording: starting tickets and bleed scale with the player limit / 16 (160 / 200 from 80 / 100 with 32 players), and flags worth more than 100 do not bleed faster (10.0 a minute with 110). Sweep of the 78 conquest runs: clean, stuck sidesteps unchanged at 3,188.
- Reviewed Toresu45/openbf42-client (references.md): facts for the template numbering, authentication and checksums that E0 / E2 lack; read, not ported. Open: `timeToNextWave`, the level thumbnail, the original's level filter.

## 2026-12-20 — Full documentation review

- Four parallel reviews against the code: the AI layer and architecture (SYSTEM_SUMMARY tree, contracts, commands; boundaries matched to the real includes; roadmap and debt brought up to date from the `shortcut:` comments), the format docs (meme.md reordered, hud.md `.dif` decoded, coverage.md), vehicles / weapons / network / guides (one gearbox model description, current "ours" values), and the six READMEs, README.txt and the bug template (menu, obf_server, controls).
- Code-side findings fixed: right-mouse zoom without a profile, usage lines, `bfnet.py -h` and its connection-request check, stale comments; ADR 0003 amended (DXT1/3/5 to RGBA). Open: sm.md's two mesh counts (2,527 status, 2,458 footer) come from different counting; a recount gives 2,361 unique paths over the three mods, method of the old counts unknown.

## 2026-12-20 — Release v0.2.0: the menu as the way in

- `play.bat` with no arguments opens the original main menu (`--menu`); README.txt, the release notes and the six READMEs' prototype notes say what works (menu to a skirmish, calibrated tanks and soldiers) and what does not (campaign, multiplayer, options, return to the menu, cars). Checked on Windows: play.bat opens the menu.

## 2026-12-20 — Menu profiles and typing in edit boxes (C4)

- Profiles read from `Mods/<mod>/Settings/` (profiles.md): the current profile, the list, the player name; USE / NEW / DELETE bound. Writes go to the install through a temp file and rename; DELETE only removes a listed folder under `Profiles/` (never Custom, Default or the current one, no links). The profile panel opening first is the original's behaviour (Mac client: `ShowMainProfile` starts at 1, only USE clears it); USE now closes it. `--profiles <dir>` points at a copy.
- `BfEditNode` typing (SDL text input, Latin-1, `max_characters`, caret blinking 0.4 s, Enter / Esc end editing). Maintainer checked on Windows: menu sounds play. Open: the list's first row drawn over its header, numeric edit boxes, the other profile options.

## 2026-12-20 — A gearbox for cars and tanks; tank turning capped as recorded (phase D)

- From the Mac client: wheels chase engine state × differential × 3.5 / gear (3.5, 2.2, 1.5, 1.1, 0.94), gears shift up and down, the wheels' pull loads the engine against torque × a curve (0.7 / 1.0 / 0.7). Ours (`engine_ratio`, `engine_pull`, `engine_drag`) solves the engine state each step; two fitted constants; replaces constant power, `low_gear` and the 1.64 × tank factor. T34 0→5 / 0→10: 1.65 / 3.97 s (original 1.7 / 3.2; was 1.25 / 4.6); top speeds kept; Sherman climb within 7 %.
- Tank yaw: `setMaxSpeed` × 16, capped at 5 m/s² sideways (recording: 74°/s at 5 m/s, 21 at 12). Sweep: stuck 3,226 → 3,188, kills 985 → 982, captures 102 → 96. Open: the original's jumps at each gear change (why 5→10 is still slow), car rollover at top speed with full steer (no data).

## 2026-12-20 — Menu events, fades, animations and sounds; a game started by clicks (C4)

- Event and button numbers named from the executable's name tables (1 ButtonPress, 9/10 PointerIn/Out, 13–17 PreShow, PostShow, PreHide, PostHide, PreWaitShow; buttons 1 Select … 20); screen switches fade with their wait / show / hide events (Mac client `PathNode`), `BfAddSub…EffectNode` animations run over their times, `Sound/Play…` calls play patches of `menu/menusound.ssc`. `--menu-time s`; clicks now from 4 s (the opening animates).
- The C4 exit check for skirmish is met: SINGLEPLAY → INSTANT BATTLE → El Alamein → START, all by clicks, starts the game. Open: keys, rotation / blend effects, sliders, edit boxes, returning to the menu, the other game calls; sound playback untested on a live device.

## 2026-12-20 — A skirmish started from the original menu (C4)

- The "Instant battle" screen works: `Skirmish/SkirmishLevelsList` is filled with the mod's levels (list boxes drawn, row click selects), and `Skirmish/StartSkirmish` leaves the menu and starts the chosen level as `--play <Campaign/Team>` does; the game started from the menu matches `--play 1` byte for byte. `--click` repeats; `--path <layer> <screen>` places a screen until events (the SINGLEPLAY slide) work.
- Open: reaching the screen by clicks (events), the sliders (AI skill, bot ratio…), the level picture, returning to the menu after the game, which levels the original lists in xpacks.

## 2026-12-20 — Navigation grids for the 13 levels without an infantry map

- `nav_build`: a 1 m grid from the terrain (slopes over 30°), the static collision triangles 0.4–2 m above the floor (bridge decks become the floor over water or steep ground), grown by one cell, outside the world blocked; thresholds from the retail `AIPathFinding.con` infantry line (units unverified). Water stays open (our soldiers swim; blocking it split Liberation of Caen). On 14 levels that have a map, 91.2 % of cells agree with the retail one (`obf_sim --nav-check`).
- No-map levels: stuck sidesteps 772 → 177 (Caen 168 → 1, Aberdeen 18 → 0; the Philippines not better). Whole sweep with the calibration: stuck 3,929 → 3,226, kills 986 → 985, captures 105 → 102. Built with GCC and MSVC. Cost: 0.1–0.6 s load, Caen peak memory 32 → 99 MB.

## 2026-12-20 — The original main menu drawn by our engine (C4)

- `engine/meme.*` (C++ MemeFile reader; per-class counts match `meme.py` on all three mods), `engine/menu.*` (`.dif` fonts decoded, layout walk in the 800×600 space, button actions), `obf_mapview <BF1942_DIR> <mod> --menu`: background, navigation row, QUIT, the profile panel in the original fonts with lexicon text; hover pictures; clicks switch screens, and QUIT opens the confirm dialog. Layout rules inferred from the files are marked unverified in meme.md.
- Open: events (`TypeEvent` / `ButtonEvent` numbers, menu sounds, the SINGLEPLAY slide), animations (they jump to their end), list boxes, sliders, typing in edit boxes, the profile names, and the game calls (starting a skirmish is the C4 exit check).

## 2026-12-20 — Speeds calibrated on the Berlin recording (phase D)

- Measured with `bfnet.py track`: running soldier 6.13 m/s (ours 5, bots 4), T34 12.9 m/s (ours 6.8), T34-85 ≥ 13.9 (ours 7.7). From the Mac client: land top speed = differential × 3.5 / 0.94 (top-gear ratio); hull drag now balances the top-gear push there; tank power 3.33 → 1.64 × keeps the Omaha climb (17.22 s). Now soldier 6.13, T34 13.0, T34-85 14.9; every land vehicle still drives (Willys 24, Hanomag 17.6, unmeasured).
- Sweep: clean; kills 653 → 986, captures 89 → 105, stuck sidesteps 3,398 → 3,929 (faster bots cover ~50 % more ground). Open: acceleration (ours pulls harder off the line, 1.5–2 × slower from 5 to 10 m/s), car and half-track speeds, crouch / prone speeds.

## 2026-12-20 — Menus: every MemeFile class decoded (C4)

- Field layouts of all 96 classes in the menu files taken from the Mac client's `onStream` (base class first) and checked: every one of the 63,730 objects of the 94 files reads to its exact record size (the old 63,761 counted 31 float runs as records). `meme.py tree` / `stats`; layouts per class in meme.md.
- The front end: `Battlefield` → `Path` → `BattlefieldMenu` stacks the screens; buttons switch them with `SetPathAction`; the game is reached through named `Function` objects (37 groups in bf1942: skirmish, host, join…). Open: event / button type names (raw ints), how variables and functions bind to the game, text lookup.

## 2026-12-20 — Our transport connections and `obf_server`

- `engine/netconn.*`: server and client state machines over the original's transport (request, accepted / denied by version and password, acknowledge, ping every 3 s with RTT, 6-bit sequences with ack masks, timeouts, disconnect three times), pure with an injected clock; `pump` drives them on a `udp::Socket`. `obf_server` logs every connection event (`--connect` is our test client); `docs/guides/test-original-client.md` has the maintainer point an original client at it. Guessed values (resend 1 s, timeout 30 s, first data sequence 1) are marked.
- The recording's connection request carries header type 1 with junk sequence bits, not a zero header as the spec said: a request is byte 0 = 1 **and** type 1, which also tells it from a client given id 1. Checked: all 41,561 packets of the 2026-11-13 recording parse again. Built and tested with GCC and MSVC.

## 2026-12-20 — Bots: fallback routes on the 1 m map

- Stuck sidesteps sorted on all 78 levels: ~67 % on foot against a static mesh (Tobruk bunker: the 2 m grid sealed a 1 m door and the majority-rule fallback erased a 2 m wall, so bots planned through the wall), 16 % swimming against a ship's hull after leaving a deck with no route (Wake, Omaha, Midway), 4 % on levels without an infantry map.
- When the 2 m grid finds no route, bots now plan on the level's own 1 m map. Sweep: stuck sidesteps 6,310 → 4,224, kills 634 → 661, captures 79 → 86; Tobruk 230 → 30. Cost: peak memory on 2 km maps 128 → 283 MB.
- Over water with no route (a ship's deck, which the map does not cover, or swimming), bots head for the nearest cell within 300 m that reaches their goal: deck bots swim ashore instead of into the hull. Sweep: stuck 4,224 → 3,398, captures 86 → 89, kills 661 → 653 (≈1 % over three seeds, noise); Wake 188 → 13, Omaha 191 → 74. Open: Midway's carriers (no land within 300 m), the 13 levels without an infantry map.

## 2026-12-20 — Guides for the maintainer: network recording and measurements

- `docs/guides/record-network.md`: a 20-minute E2 session through the WSL relay (Wake conquest with carrier aircraft and boats, then El Alamein co-op, whose bots fill the server; map change, ammunition notes, server XML event log; optional second player with their own key). `docs/guides/measure-original.md`: 10 phase-D measurements (Thompson, running, Sherman turn and speed, Willys, Spitfire take-off, capture time, ticket bleed) read from a relay recording plus 60 fps video, with a results table.
- `bfnet.py track` (control position, speed and id per server packet, with a distance / top-speed summary) and `bfnet.py tickets` (each score-manager change). On the 2026-11-13 recording: running soldiers top out at 6.1–6.2 m/s (99th percentile), driven tanks at 12.8–13.8 m/s.

## 2026-12-20 — UDP sockets of our own (ADR 0007)

- Maintainer's decision: no networking library, a thin non-blocking IPv4 UDP layer over POSIX / Winsock (`engine/udp.*`), since we must speak the original's exact packets (`engine/net.*`). Test: a transport packet encoded, sent over loopback, received and parsed; built and tested with GCC and MSVC. `check_docs.py` accepts 127.x addresses (loopback is nobody's).

## 2026-12-20 — Renderer on OpenGL ES 3.0 (`--gles`)

- First step towards Android (issue #1): `obf_mapview --gles` asks SDL for an OpenGL ES 3.0 context; the shaders get an ES header and precisions, screenshots read back as RGBA. Same `--shot` on El_Alamein and Wake: every colour component within 2 / 255 of desktop GL (Mesa llvmpipe). The renderer prints the GL version and GPU at start (useful in bug reports).
- Windows: an ES 3.2 context is created (NVIDIA) but libepoxy resolves ES functions from ANGLE's `libGLESv2.dll`, absent, and crashed at `glGenBuffers`; `--gles` now stops with a clear error on Windows. Linux and Android go through EGL, where it works.

## 2026-12-20 — First release prepared (Windows zip)

- `.github/workflows/release.yml` builds a Windows zip on GitHub (exe, SDL2 / epoxy DLLs, MSVC runtime, licences, `dist/windows/play.bat` and `README.txt`) and attaches it to a draft release on a `v*` tag; bug report issue form; READMEs point to Releases. `play.bat` asks for the install folder once (or finds `..\Mods`), keeps it in `bf1942_dir.txt`; tried on Windows with a wrong path, the right one and a second run.
- Git for Windows could not check the repository out: `con.md`, `con.cpp`, `con.h`, `con.py` are Windows device names (any extension). Renamed to `conscript.*`; `check_docs.py` now rejects reserved names.

## 2026-12-20 — Static collision faces the right way

- Collision meshes wind outward faces clockwise; Jolt takes counter-clockwise as the front and its contacts ignore back faces, so every static mesh was inside out: a Sherman sank through Battle_of_Britain's bridge deck, and hulls touching a mesh were trapped by its inner faces. The physics now reverses the order; unit test with a file-wound floor.
- 78-level sweep: no errors; stuck sidesteps 8,909 → 6,310, kills 413 → 634 (tanks that never left their spawn on Battleaxe now fight); run-overs 121 → 140.

## 2026-12-20 — Network codec in C++ (E1/E2 groundwork)

- `engine/net.*`: the original's transport packets (connection request, accepted, acknowledge, data, ping / pong, disconnect, denied) parsed and written, the payload bit stream reader and writer, acknowledgement masks. Std only, no sockets yet (the socket layer and its library are the maintainer's call).

## 2026-12-20 — Stationary guns

- MG nests, AA guns, artillery and static ships (armed `PlayerControlObject`s with no wheels, wings or floats) are now vehicles with a static body: 1018 more of the 2587 spawner placements, manned by the player with their sights and HUD. Bots skip them (they boarded 450 in a sweep and scored once).
- Fixed the red cast on Battle_of_Britain (and 8 XPack levels): a light colour written as one value was read as red only.

## 2026-12-20 — Weapon zoom

- Right mouse on foot toggles the weapon's `zoomFov` (camera field of view now variable); scopes (`useScope`, `setScopeIcon`) draw their overlay and hide the 1p weapon; bolt-action `unZoomBetweenFireTime`. The zoomed 1p weapon offset (`soldierZoomPosition`) is not applied.

## 2026-12-20 — Soldier figure, out-of-bounds hatching, starting in a vehicle

- The soldier's figure (`setSoldier*Icon` by posture) right of the health bar; the minimap hatches ground outside the world (combat area or material 7) red in screen space.
- Leaving the world plays the OutOfCombatArea announcement (no damage: its values are unknown).
- `--play` with `--drive` starts in that vehicle (for HUD checks; the nearest parked one of that kind, else a new one — a new one at the camera spot sat in a bunker on Battle_of_Britain); the player's seated body is no longer drawn in the seat's first-person view (it stood in front of the eye in a Willys).

## 2026-12-20 — Respawn panel and tank turret dial

- Dead: "TIME TO SPAWN: n" and "SPAWN POINT SELECTED" boxes top centre, the radio bar hidden (the old "back in n s" note dropped). In a tank: the original's turret dial textures, the gun turned to the turret's angle on the hull (unverified which part turns). Teammates' names in blue over their heads (range 100 m guessed).

## 2026-12-20 — Kill messages as the original's

- `Killer [weapon] Victim` in the killer's team colour with its flag and a white bar, measured on the captures. Each shot records its shooter (a vehicle's by the seat holding the weapon); bots take names from the level's name lists, the player from the profile's `game.setPlayerName`.
- Weapon display names (`Panzerschreck`) are not in the game data: template names shown.

## 2026-12-20 — Minimap as the original's

- From the captures: the player is the ring icon (dark disc and arrow) turned to the view, teammates are soldier arrows turned to their heading, the grid cell (`D4`) is written bottom left, and a strip under the map shows each control point's owner. Markers drawn square (turned non-square quads squashed the ring). Still north-up, as the original; out-of-bounds hatching not drawn.

## 2026-12-20 — Cockpit first-person view

- Vehicles start in first person, as the original's captures show: the seat's `Camera` node is the eye and the cockpit `LodObject`'s `1P_` inside (49 in bf1942) is drawn over the scene; the Sherman's sight frame now matches the capture. Only the seat's weapons of the vehicle itself are drawn (no back-face culling). V: chase view. First try showed nothing: the static-cockpit hiding ran after the vehicles' pose.

## 2026-12-20 — Original crosshair

- From maintainer captures of the original (1920 × 1080): yellow 2 px ticks, 10 units long and 4 from the centre in the stretched 800 × 600 layout, a centre dot, opening with deviation. Ours was white and fixed. Original screenshots land as TGA in `<BF1942_DIR>/ScreenShots`.

## 2026-12-20 — Run over

- Maintainer noticed tanks did not crush soldiers. The damage table has no vehicle-vs-soldier pairs (the original uses its collision rule, thresholds unread), so ours: inside the hull box, ahead of the relative motion, (relative speed − 3) × 15 once a second, crew's team credited. Relative speed keeps landing-craft riders safe (first try killed them). Exits get 2 s of grace: the maintainer's own rolling Sherman killed him as he jumped out (play.log showed it).

## 2026-12-20 — Tank power measured

- Maintainer timed a Sherman up the Omaha draw to the bunker: 17.2 s in the original, 57.4 s here. Tank power is now 3.33 × the top-gear push × top speed, with a rev limit from 90 % of top speed so flat speed (7.7 m/s) is unchanged; cars stay uncalibrated. First calibration against the original's behaviour; re-timed here by the maintainer: ~18 s. Flat top speed itself still unmeasured.

## 2026-12-19 — No weapon while swimming

- Maintainer saw the rifle held across the screen while swimming: the player's held weapon was set after the swim / ladder / fall states hid it (bots had the right order). Now set before them.

## 2026-12-19 — Vehicle camera follows the gun

- Maintainer could not aim from a tank: the chase camera was locked behind the hull while the mouse turned the turret. It now follows the seat's weapon (yaw and elevation; the crosshair crosses the barrel line 60 m out); V gives a view from the weapon. `Camera` templates still unread.

## 2026-12-19 — Gears: tanks climb

- Maintainer's Sherman could not climb an Omaha beach rise: the fixed top-gear push (0.8 m/s²) held only 3° slopes. Drive now grows as top speed / speed up to a first-gear ratio from `setGearUp` / `setGearDown` / `setNumberOfGears`, grip-capped; top speeds unchanged. Test: a Sherman climbs 20° (rolled back before). Sweep 78/78.

## 2026-12-19 — Tracers as the original's

- Maintainer saw red tracers: every round was a red debug line. Now only `setTracerTemplate` weapons (27 vehicle and emplaced guns; no hand weapon) glow, every n-th round, with `TLight_m1` scaled by `tracerScaler` (seen on a forced shot; scaling unverified).

## 2026-12-19 — Terrain tile seams

- Maintainer saw a light line where colour tiles meet. Tiles share 2 texels with their neighbours (measured); the shader now spans n − 2 texels per tile and takes gradients from the continuous coordinate. The line showed on the Windows GPU only (WSL's driver hides it): confirmed gone there by a `--shot` before and after (Omaha cliff, seam z = 1024). Windows shots: `shot.ps1` next to `play.bat` (arguments as one string, or PowerShell eats negative numbers).

## 2026-12-19 — Stop sound as a machine gun

- Maintainer's report: walking played a fast loop. Above 60 fps, frames between two 60 Hz physics steps move nobody, so `SoldierStop` fired every few frames (never in headless or slow WSL runs). Stopping now needs 0.15 s under 0.5 m/s; 120 fps walking 5 s: 299 → 1 stop sounds (temporary harness). Windows play.log: no hitch over 130 ms, preload 151 ms.

## 2026-12-19 — Sounds preloaded

- With the timing split, live Omaha runs showed first-use sound loads as frame spikes: a weapon's first shot up to 196 ms, first impacts ~30 ms. Weapon, effect and vehicle part sounds now load with the level (520 files, 2.6 s under WSL, +25 MB); afterwards no sound phase over 25 ms. First-use texture loads (first frame ~500 ms) remain.

## 2026-12-19 — Path searches reuse their state

- `nav_path` allocated and filled two whole-grid arrays per call (32 MB on Tobruk); now kept between calls and reset where touched. Tobruk, 300 s: 5,286 → 482 ms of searching, slowest call 12 → 1.7 ms; game output identical.

## 2026-12-19 — Vehicles no longer fall through the terrain

- Most "vehicles fall off" cases were not bridges: a vehicle shoved under the one-sided terrain height field fell forever (Gazala, Salerno, Guadalcanal, Iwo Jima). Physics now lifts a vehicle whose centre of mass is 1 m under the terrain. Tested (unit); 36 levels: under-ground samples 139 → 0.
- Then drivers: only flags their vehicle map connects to, else the crew goes on foot (a failed route used to mean straight off a cliff). 36 levels × 3 seeds: drop samples 105 → 71, captures equal. Left: steep slopes, one bridge end on Bocage.

## 2026-12-19 — Where a slow frame goes

- The 1.6 s Omaha hitch is not in the last Windows play.log (worst 162 ms at the start, then 55–62 ms) and does not show in WSL: 400 s headless with no step over 30 ms, 240 s live with the worst frames at 100–600 ms, all from first-use loads (textures 500 ms on the first frame, `.wav` reads up to 200 ms).
- The `timing` line now splits the slowest frame into game, sound and draw, so the next Windows log names the phase. A cold disk on first-use loads is the suspect (unverified).

## 2026-12-19 — The white Market Garden ruin is its texture

- `ruin_suburbhouse_4_m1` (1120, 1446) uses `eusubhouse_wall1_H`, white plaster over a stone band (one copy, `texture.rfa`); its object lightmap is bound and as dark as the intact houses' (mean 49). No mesh on the level lacks a texture. Whether the original draws it as bright depends on the unverified ×2 lightmap blend (debt: look against the original).

## 2026-12-19 — Control point flags by owner

- The Soviet flags on Bocage and Omaha were `AnimatedFlag`'s own geometry (`flagso_m1`); `ControlPoint.setTeamGeometry` was ignored. The scene now emits one flag variant per team and the game shows the owner's (none while neutral, unverified).
- Checked visually on Bocage (German and US bases); sweep 78/78 clean.

## 2026-11-28 — README: game modes, bots, new screenshots

- Six languages updated (modes, strategic AI, rules from the server, controls); six renders of our own, camera placed by a temporary hook on simulated games (not kept).
- Seen on the way: Bocage and Omaha Beach flags show the Soviet emblem, a Market Garden ruin is untextured; not looked into.

## 2026-11-28 — Unreachable goals fail at once

- The coarse path grids carry connected areas; A* between two areas returns at once. Output unchanged on 9 levels; Peenemunde ran slower than real time (102 → 6 s for 60 s), Mimoyecques' worst AI step 2,113 → 39 ms. Tested (unit).
- The 1.6 s frame in the maintainer's Omaha run is not explained by it (worst step there 49 ms headless); Tobruk keeps 137 ms steps.

## 2026-11-28 — The ramp key ashore

- Landing the bots zeroed the boat's controls after the key had moved the ramp, so it never opened on the shore; the order is swapped. Checked headless with `step` and the key held: shut before, open after.

## 2026-11-28 — Landing the player's boat, the dead camera

- Maintainer's Omaha run (teams felt even): bots stayed in a boat the player drove; now the ramp key or getting out lands them in under 2 m of water. Checked headless (ashore empties the boat, at sea it does not); ramp collision stays closed.
- Dead, the camera followed the character parked 10 km below the world (white screen until the wave); it now stays with the body. Checked on a screenshot.

## 2026-11-28 — Even teams

- Bots fill the server to `--max-players` (32, the player included), each on the team under its share, as the server does; before, one per spawn point (Omaha 21 : 2). `team_to_add`, weapons.md; tested (unit).
- 36 levels × 3 seeds: bot deaths 459 → 581, stuck 7,697 → 9,204, captures 47 → 49 (within the spread); these are the new reference figures.

## 2026-11-28 — Mouse from the control maps

- Mouse axes, sensitivity and y inversion come from the profile's control maps (scale 5 s + 0.1, larger of two bindings, 30 Hz); the mouse flies aircraft, their gunners use the land map. conscript.md; tested (unit), not in the window.
- Open: the original's degrees per count on foot (ours kept at the default sensitivity), `c_PIMouseLook`, keyboard sensitivity, turn deviation.

## 2026-11-28 — Vehicle weapon deviation

- Vehicle guns and alternate weapons (player, crews) spread by `setFireDev` and `setMinDev`; weapons.md; tested (unit).

## 2026-11-28 — Stuck vehicles let the crew out

- The whole crew leaves a hopelessly stuck vehicle and no bot drives it for 5 minutes: bots trapped after getting out 116 → 51 (36 levels × 3 seeds).
- Rejected: holding at the route's end (no abandonment happens there; 152 of 159 flags are blocked on the tank map anyway), a terrain search for the shore (no effect).
- Open: vehicles still fall off bridges (Bocage, Baytown).

## 2026-11-28 — Navigation variants measured

- Five variants × 36 levels × 3 seeds (pathfinding.md): the half rule halves stuck sidesteps (13,572 → 7,067); vehicle maps on the majority rule and the fallback copy are kept (the fallback for Omaha Beach; overall neutral).
- Corrects the stage below and 033e2ad's message: captures 93 → 131 was one seed over repeated levels, the means are 47 → 49, within the spread; Kharkov's change was noise and its river-bank cause unproven.

## 2026-11-28 — Thin walls in the coarse path grid

- `nav_coarse` blocks a 2 m cell when at least half (was more than half) of its 1 m cells are, so 1 m walls (Tobruk's spawn bunkers) no longer vanish from the bots' map; tested (unit).
- Sweep with the strategic AI: stuck sidesteps 30,386 → 16,218, bot deaths 597 → 856, captures 92 → 93; Omaha Beach and Kharkov worse, cause not found.

## 2026-11-28 — Strategic AI

- The level `ai/` scripts (areas as corner + centre boxes, neighbours, types, order positions, strategies, prerequisites, conditions) drive a per-team SAI after the server's `SAI` / `AIStrategicArea` / `Strategy`: status from control points or presence, strategy by prerequisite score with the 0.83–1.2 band, timeLimit holds and roulette, attack / defence areas by temperature, bots split by aggression. `engine/sai.*`, ai.md; tested (unit).
- Runs in co-op (as the original) and conquest (ours). Sweep: no errors, bot deaths 536 → 597, captures 99 → 92, stuck sidesteps up (defenders leaving spawn bunkers); co-op 17 levels all pick strategies.
- Left out: object temperatures, the server's unknown X and S-curve, vehicles, artillery, landing zones.

## 2026-11-28 — Configurable controls

- The game window takes its keys from the original's `ControlMap` scripts (`Settings/Controls.con` → profile `Controls/*.con`, Default when a file is missing, bf1942's for the XPacks), per map: on foot, land / sea, air. `engine/controls.*`; tested (unit); the 63 key names of the install's profiles all map to SDL. Mouse axes and sensitivities not read.

## 2026-11-28 — Weapon deviation

- Hand-weapon spread as the server's `HandFireArms::updateDeviation`: shot, base, movement and air accumulators per 30 Hz tick, scaled by pose (`setDevMod`), applied as right / up offsets of total / 100 (`fireBarrel`; the 100 from the Mac client). Player and bots; tested (unit). Turning and vehicle weapons not yet.
- Sweep: no errors, bot deaths 538 → 536, captures 101 → 99.

## 2026-11-28 — Friendly fire

- Own-team damage is scaled by the server's friendly-fire ratios (`calcDamage`; retail settings 100 %) instead of dropped; `--friendly-fire <percent>`. Team kills score −3. Sweep at 0 vs 100 %: no errors, captures 95 → 101.

## 2026-11-28 — Vehicles come back

- Destroyed vehicles respawn at their spawner after the server's `calcSpawnDelay` (Min + (Max − Min) × (1 − players / max)); before, wrecks stayed for the whole round. `Physics::reset_vehicle`; tested (unit). Sweep: 78 came back, no errors.

## 2026-11-28 — Connection packets

- Transport types 1, 2, 4, 5 (and 3, unseen) laid out from the received spec and checked field by field on the 2026-11-13 recording: version `0x1002`, connection id 0 and server clock in the accept, disconnect reason 13 plus a 512-byte message; byte 0 is probably the connection id. network.md.

## 2026-11-28 — Respawn waves

- Bots and the player respawn on 20 s waves, at least 3 s after dying (retail `serverSpawnTime` / `serverSpawnDelay`; the 2026-11-13 recording's two deaths fit); was 10 s for bots, 3 s for the player. Sweep: no errors, bot deaths 427 → 481, captures 94 → 97.

## 2026-11-28 — Skin weights as the original

- Skin influences are trimmed as the Mac client's `dice::anim::Skin` does (drop < 0.01, heaviest first, at most two with the first = 1 − the second, equal weights when none is left); affects 116 retail vertices. Tested (unit).

## 2026-11-28 — .baf block size byte

- The `.baf` block's second byte is the block length in 16-bit words, header included (510,314 / 510,314 blocks); debt row closed.

## 2026-11-28 — .sm footer and v10 byte

- The `.sm` footer is a shadow flag, shadow LODs in the render-LOD layout (184 meshes) and a portal block (class `0x99C3C2FC`, in every mesh): all 2,458 meshes of the three mods now parse to their end (`tools/sm.py`). The v10 byte is the object-lightmap flag (344 / 344 with lightmap UVs). Tested (synthetic).

## 2026-11-28 — Path-finding cell maps

- The received specs' generic cell map (5-int header, uniform-pattern table, cells as index or words) parses all 460 level-k and info maps of the three mods (4 odd XPack2 boat maps aside); our level-0 reading was its special case. `tools/pathfinding.py` `cells()`; Tested (synthetic). Strategic `<type>.raw` sizes match; their records are still undecoded. Specs listed in references.md.

## 2026-11-28 — Capture progress resets

- Server `ControlPoint`: capture progress starts over when the attackers leave or only the owner stands there (both timers reset; we kept it, or let the owner undo it slowly); unset capture times default to 5 s (we had 10). Tested (unit); sweep identical (no half-made capture abandoned in the runs).

## 2026-11-28 — Level load order

- The server's `Game::load` runs the game mode before `StaticObjects.con` (we ran it after); fixed in the engine and `tools/conscript.py`. Sweep: same objects, bots and spawns; only parked-vehicle settling changes. Retail scripts use only `run`, `if`/`else`/`endIf`, `beginrem`, `include`, `var`: the spec's `while` / `elseIf` / `const` are not needed for them.

## 2026-11-28 — Bombers attack objectives

- In objective mode attacking pilots with bombs fly bomb runs on the nearest standing target: Battle of Britain, 10 min, bombs 4 → 14, defenders' tickets 100 → 84. Essen's attackers spawn off the infantry map (an airfield), so walking never reaches the silos.
- Tried and dropped: a 16 m corridor search for routes the 2 m A* gives up on (sweep captures 99 → 96, noise; it seldom triggers).

## 2026-11-28 — Ticket bleed by areaValue

- From the server's `gameStatusPlaying`: a team whose flags sum to `areaValue` ≥ 100 bleeds the other team `setTicketLostPerMin` × sum / 100 a minute, whole tickets (was: fewer flags bleed). All retail control points set it (Wake 20 each: only all five bleed). Tested (unit). Sweep: tickets lost 2,000 → 1,784 over 78 five-minute runs, no errors.

## 2026-11-28 — World gravity 14.73

- A received spec set (unknown author, from the same decompilation) said gravity is −14.73; confirmed in the Linux server's `BasicPhysicsSystem` constructor, no retail script changes it. Wing and float lift scale by g / 9.82 (Mac client `PhysicsWing` / `PhysicsFloatingBundle`), so the LCVP still floats 1.44 m deep. Bot aim, grenade arcs and particles use it too.
- 78-level sweep: no errors; grenades 150 → 191, packs 93 → 133, bombs 87 → 110, stuck 19,968 → 18,613.

## 2026-11-28 — C4 research: MemeFile menus

- `MemeFile 2.0` container read from the Mac client (`ClassIStream`, `Object::load`): string table, u16 name / class indices, size-framed records. `tools/meme.py` parses all 94 menu files of the three mods (63,761 objects, 97 classes); `TransformNode` (X, Y, Width, Height) read field by field. Spec: meme.md. Tested (synthetic).
- Positions are 800 × 600 and nest: the health icon reads (47, 525), as measured on captures. Rebuild or decode the menus is still the maintainer's call (roadmap).

## 2026-11-28 — B4: rounds per level

- `--rounds n` (`game.serverNumberOfRounds`, the server's `gameStatusEndGame`: restart while rounds are left, -1 for ever): checked in the window, Kursk twice then El Alamein CTF twice with 12 s rounds.

## 2026-11-28 — B4: objective mode

- Objective mode from the server's `Objective` classes: destroy-target, AND-composite and timer objectives with their delays, root objective per team wins, tickets = start × (1 − enemy root progress). Targets (Essen's silos, Battle of Britain's factory and radar towers) take splash damage to their box and show their wreck. Tested (unit); 8 packs bring down an Essen silo (checked in the sim).
- 7 objective levels, 5 min: no errors; the defenders' 900 s timer wins (bots seldom reach the targets). Conquest sweep unchanged.

## 2026-11-28 — Spawned objects collide

- Objects placed by spawners that are not vehicles (stationary MG42s, Brownings, AA and anti-tank guns, Essen's silos, Battle of Britain's factory) had no collision; they now collide as static meshes. 78-level sweep: 65 runs change, bot deaths 446 → 383, stuck sidesteps 18,150 → 19,968; no errors.

## 2026-11-28 — Spawn points inside objects, paratroopers

- Spawn points inside spawned objects that are not vehicles now count (the ship search, shared): Battle of Britain's Allies finally spawn (conquest 0 → 6 bots, co-op 22); Caen and Essen gain their paratrooper object's 6.
- `setSpawnAsParaTroper` opens the parachute at spawn (bots and player; the player died falling from Caen's 35 m). 78-level sweep: 10 runs change (those three maps and Market Garden), no errors.

## 2026-11-28 — B4: map rotation

- `--maplist <file>` in the game window reads `game.addLevel` lines (the original's `maplist.con`); 10 s after a round ends the next level loads in the same process, wrapping. Checked in the window: El Alamein CTF → Kursk → El Alamein with 15 s rounds.
- A level without the mode's game type file is now an error (the server's `setNextLevel` refuses it) instead of an empty level; the rotation skips it. 78-level sweep unchanged.

## 2026-11-28 — B4: time limit

- `--time-limit <min>` (`game.serverGameTime`, minutes unverified): at it the server's `gameStatusPlaying` rule picks the winner, the larger share of starting tickets in conquest and co-op, the higher score in TDM and CTF, equal a draw (HUD "DRAW"). Tested (unit); Kursk, 2 min, all four modes end on time. Sweep unchanged (no limit by default).

## 2026-11-28 — B4: co-op

- Co-op is conquest on the `SinglePlayer` folder (server: tickets and bleed for modes 2 and 4 alike); `--mode coop` already loaded it. 17 co-op levels, 5 min: all run, no errors; Bulge ends (team 1 out of tickets).
- Spawn groups `onlyForHuman` / `onlyForAI` are kept: Battle of Britain's bots now use only its 8 AI spawns. 78-level conquest sweep unchanged. Battle of Britain's Allies still never spawn (their spawns sit in object templates).

## 2026-11-27 — B4: capture the flag

- Flag and base rules from the dedicated server (`Flag` / `FlagBase::handleUpdate`): take on foot, capture only with one's own flag home (+20), drop on death, return on a friendly touch (+5) or after `TimeToReSpawn`; the score limit counts captures. Flags drawn at their position. Tested (unit).
- Bots: carriers run home, a third defend, the rest attack; CTF drivers head for the enemy base. 10 CTF levels, 10 min: 4 takes, 2 captures; on large maps bots stall ~80 m out (the conquest AI's weakness).

## 2026-11-27 — B4: team deathmatch

- Team scores (kill +3, death −1, server `ScoreManager` defaults); tickets only in conquest and co-op; TDM won at `--score-limit` (retail 0: none). The HUD shows scores where tickets do not count. Tested (unit).
- In TDM bots on foot hunt the nearest enemy (our rule): 16 levels, 5 min, bot deaths 36 → 75.
- Spawn groups without a flag take `spawnPointManager.groupTeam`: El Alamein TDM had no bots (its flags start neutral). It also adds base spawns in conquest: 22 of 78 sweep runs change (more bots), no errors.

## 2026-11-27 — B4 research: game modes

- Linux server decompilation: mode enum (1 CTF, 2 conquest, 3 TDM, 4 co-op, 5 objective), death tickets only in conquest and co-op, CTF / TDM end on `serverScoreLimit`. Written up in weapons.md; nothing implemented. Our engine runs conquest whatever `--mode` says (CTF gets no bots: no control points).

## 2026-11-27 — Bots man ship guns

- Larger ships were left out of boarding. Bots now man a free armed seat within 10 m on any ship (at most 2 per ship), never the helm: traced on Midway (Shokaku and Enterprise AA, Yamato and Hatsuzuki guns) and Wake.
- 78-level sweep: no errors; boardings 1,020 → 1,067, only Midway, Iwo Jima and Omaha change. Main guns seldom fire: gunners see 120 m.

## 2026-11-27 — Bombs burst on contact

- Maintainer report: no bombs in play. Bombs say `dieAfterColl 0` like grenades, so they bounced and went off only on their 20 s fuse. Bouncing now needs `hasCollisionEffect 0` too (grenades, mines, packs); bombs (`hasCollisionEffect 1`) burst on contact. Tested (parse); traced a Spitfire drop hitting the ground.

## 2026-11-27 — Pilots skip blocked aircraft

- Traces (contact listener, wheel forces; not committed) showed Wake's deck Zero pushing against the Val parked in front of it, not a wall or hull friction. Bots now take only aircraft with no vehicle in the 60 m ahead. The take-off rudder gain went from 3 to 1 (it pinned the Stuka's tail wheel at -20 deg).
- Still failing: aircraft whose parked heading is off the runway (Wake SBDs), the Kursk Stuka on bumpy grass; real taxiing needs runway data we do not have.
- 78-level sweep: no errors; wrecks 54 → 46, bombs 25 → 43.

## 2026-11-27 — Bombs and the alternate trigger

- Seats carry their first `setInputFire c_PIAltFire` FireArms as a second weapon (bomb racks, tank coaxials): right mouse or keypad 0, as the original's `air.con`. `weapon_def` used to drop velocity-0 weapons, which hid every bomb rack. Shots from vehicles now carry the vehicle's velocity (unverified).
- Bot pilots with bombs fly level over ground targets and release on the predicted fall. Traces showed passes 30 m off (a slow heading loop) and targets seen too late (400 m, the fall is ~270 m ahead): line-up gains raised, bombers see 800 m.
- 78-level sweep: 25 bombs, no errors; tested (alternate-trigger parse).

## 2026-11-27 — Vehicle collision damage

- Formula from the Mac client decompilation (`handleCollisionLandOrWater`): damage table (ground, vehicle) × speed² × |cos|³ (² in water) × `speedMod` (default 0.05). Jolt contact listener on hulls; static meshes now carry face materials. Tested (drop and splash).
- Rejected: counting hull contacts while wheels touch (our Willys died of scraping the terrain), and water impacts for land vehicles (water against light armour is ~800 in the table; the gating `Armor` flag is unread).
- Crashes showed the pilots flying into hills: the autopilot now takes the highest ground up to 5 s ahead and pulls out with 2.5 s of sink rate. 78-level sweep: wrecks 34 → 50, no errors.

## 2026-11-27 — B3: bot pilots

- Bots walk to empty aircraft within 80 m and fly them: a take-off run that holds the heading, then our own bank-to-turn autopilot to the nearest enemy flag at 100 m, strafing targets ahead with the fixed guns. Gains and heights guessed; the original's AI flight is unread.
- Checked with temporary traces (never committed): aircraft hold 90–100 m in turns once the pull grows with bank (a fixed pull lost the nose at 58°), and fire on El Alamein and Midway. Some parked aircraft never get off (Wake, Coral Sea decks, Kursk): pilots give up after 40 s and the aircraft rests 5 minutes.
- 78-level sweep, 300 s: no errors; levels without aircraft identical; bot deaths 471 → 384, as pilots leave the ground fight and vehicles take no collision damage yet (a crashed Bf109 stayed at 100 hp).

## 2026-11-15 — Documentation site

- GitHub Pages site built with Doxygen and doxygen-awesome-css (as OpenMOHAA-Plus), themed with the banner's colours and fonts: all `docs/` pages plus the `engine/` and `tools/` reference. Theme fetched at build time, not vendored.

## 2026-11-15 — New banner and visual identity

- `docs/banner.svg` replaced by the desert-dusk design; its fonts (Stardos Stencil, Oswald) embedded as woff2 subsets so GitHub renders them. Palette and fonts recorded in PROJECT_CONTEXT as the project identity.

## 2026-11-14 — B3: vehicle ammunition

- Seats keep their gun's rounds (`magSize` / `numOfMag`, read from the retail FireArms); depots that `workOnVehicles` refill them by `ammoType`, single-magazine guns round by round. The vehicle HUD shows the count and fills the bar. Checked with a probe (an empty Sherman gets 10 rounds a second at a repair pad) and a forced-seat screenshot; tested; Berlin 300 s identical.

## 2026-11-14 — C2: HUD placed as the original

- Vehicle HUD from each seat's `setVehicleIcon` / `setVehicleIconPos` / ammo icons and bar kinds, placed as measured (checked on a forced-seat screenshot of a Sherman).
- The radio menu drawn as the original's button row (`menu/texture/radio/` icons, slots measured on captures of each category; F8 toggles it); the captures confirm the decompiled key layout.
- Maintainer captures of the original client (1920 × 1080, kept out of the repository) show an 800 × 600 layout stretched per axis; health, ammunition panel and magazine (`setAmomBarPosX/Y` confirmed), tickets with flags above a top-right minimap with its grid, feed top left, measured and drawn so. Tests updated.

## 2026-11-14 — C2: health bar and magazine textures

- The kit's `healthbar_*` texture filled from the bottom and the weapon's `setAmmoBar` magazine filled by rounds over `setAmmoBarSize` rows (the art's height, checked on the pistol: 41 rows). Placement ours (`menu/InGame` is a MemeFile). Checked on screenshots (assault BAR, engineer No4); tested.

## 2026-11-14 — C3: mesh particles, first-person muzzle flash

- `Particle` templates draw their geometry (blending from its `.rs`: the flashes add). Emitters carry their view flags; the renderer spawns the held weapon's first-person emitters at its muzzle (the weapon's `setPosition` for the effect) and draws them with the arms. Checked on a screenshot (Thompson, first person); tested; Berlin 300 s identical.

## 2026-11-14 — C3: dust, exhaust and wakes

- Effects on vehicle parts (track and wheel dust, exhaust, bow waves, plane water touch) run while driven, over the materials their bundle lists (`addWorkOnMaterial`, 1 = water) and scaled by `IntensityAtSpeed`. Checked on a driven Sherman (the material-10 dust variant emits; the other stays off); Berlin 300 s identical.

## 2026-11-14 — C2: minimap

- The level's colour tiles shrunk into one texture (water tinted) drawn top left, north up, 250 m around the player, with `setMinimapIcon` markers: flags by owner, vehicles turned to their heading, teammates, the player. HUD quads now carry a texture and an angle. Checked on a screenshot (El Alamein base); layout tested.
- Open: the original HUD textures (`menu/texture/ingame/`), `.dif` fonts, capture progress icons.

## 2026-11-14 — C3: sprite effects

- `engine/effects.*`: `EffectBundle` / `Emitter` / `SpriteParticle` templates parsed and simulated on the CPU (`CRD_*` values, over-time curves, colours, frame grids), drawn as sorted camera-facing sprites. Shown: muzzle flashes, shot end effects (explosions), MaterialManager impacts, `addArmorEffect` damage smoke / fire and destruction effects.
- Checked on screenshots (a Sherman's shell exploding ahead; a damaged Sherman smoking and burning); synthetic test; Berlin 300 s identical (effects use their own random generator).
- Open: mesh particles, first-person muzzle flash, dust and wakes.

## 2026-11-14 — B2: bots use pistols, mines and packs

- A bot whose primary has no round and no magazine fires its kit's pistol (drawn and animated as it); engineers lay mines near flags their team holds and drop packs by enemy-crewed vehicles, set off once out of the blast. Placed charges now record their owner, so the player's detonator sets off only the player's packs. Rules guessed.
- Berlin 300 s: 15 mines laid, no wrecks, no packs (no enemy vehicle came within 6 m); tickets and deaths within one of the previous run. El Alamein: no mines (its engineers rode vehicles). Pistol fallback not seen in a 300 s run (bots rarely run dry).

## 2026-11-14 — copyState weapons; out-of-ammo slide lock

- `copyState` (not only `copyState2`) creates the per-weapon states of the K98, both snipers, the Panzershreck and the Walther P38: they had no arm, fire or reload animations. Weapon states take the weapon's own animation first. Checked by dumping the loaded states.
- With no rounds and no spare magazine, `WeaponOutOfAmmo<w>` holds the slide / bolt back.

## 2026-11-14 — Held weapon parts placed on their bones

- The maintainer's screenshot showed the Colt's slide always back: the 180° turn on held weapons was applied before each part's bone offset, mirroring it. Turning the meshes after the offsets puts the slide over the barrel and the MP40's magazine in its well (checked against mesh bounds).

## 2026-11-14 — B2: movement animations; legs at their own speed

- Swim, ladder (up, down backwards, idle), free fall, parachute and jump states replace walking, hiding the weapon where the state does; `pose()` plays negative speeds backwards (tested), and legs now run at their own state's speed (`Lb_RunBackward` had been playing forwards).
- Single-shot (`fireOnce`) fire states now play once from the shot instead of looping at the clock's phase.
- The maintainer saw a pistol slide stay back after a reload: not reproduced (states clear, data has the slide forward at rest and at the reload's end); asked for details. Berlin 300 s identical.

## 2026-11-14 — B2: ladders

- `c_CGLadders` objects become climbable boxes in physics: walk into one to climb (2.5 m/s, guessed), back off to climb down, stand still to hold on; `SoldierClimbLadder` while climbing. Tested on a synthetic ladder.
- 78-level sweep: all exit cleanly; only Aberdeen changed (one more stuck sidestep). The sweep script lives in the scratchpad again (sweep.sh: 16 at a time, 45 s).
- Open in B2: swimming / jump / ladder animations, bot pistols, bots with mines and packs.

## 2026-11-14 — C1: soldier sound triggers read from the animation states

- `animations/AnimationStates*.con` name each state's sound (`setSoundTrigger`, 72). No state uses Charge, so bf1942 never plays `SoldierCharge`; `SoldierSwimStand` is floating, not leaving the water. Added `SoldierStop` and floating; landing sounds have the original's 1 s cooldown.
- Our soldiers still start these from physics events, not state machines. Berlin 300 s identical. C1 is complete for bf1942 except ladders, which need ladders (B2).

## 2026-11-14 — C1: radio, gear, medic checked against the Mac client

- The decompiled Mac client gave the radio key layout (local confirm sits on F3–F6, vehicle swaps by kind, conquest page by control point with attack / defend by owner), TicketLow at 20 %, gear defaults 30 / 20 m and 0.65 / 0.85 with patch 0 going up, and the medic healing the first hurt teammate in range. All applied; Berlin 300 s identical.
- Found: bots never send radio; soldier sounds in the original start from animation-state triggers (our physics events are a stand-in), which is also where `SoldierCharge` lives.
- Open in C1: `SoldierCharge` (animation-state triggers), CTF radio page.

## 2026-11-14 — B2 / C1: medic pack heals

- `MedPack` (`magType 1`) is now a kit weapon: rounds heal the teammate aimed at within `healDistance`, else the medic (`healFactor` / `selfHealFactor` as hit points per round, unverified), with `SoldierHealedByMedic`. Headless: 10 → 24 of 30 hit points in 10 s, 10 heal sounds.
- Bots keep their first weapon with a projectile (`primary` skips packs); Berlin 300 s identical.
- Open in C1: `SoldierCharge`, bots on the radio. Bots do not heal yet.

## 2026-11-14 — C1: radio and announcements

- Radio menu from `menu/RadioMenu`'s strings: F1–F7 categories, F1–F8 messages, drawn in the HUD with `lexiconAll.dat` texts (parser tested); team messages crackle and play `MenuRadioSound`, local ones `SoldierVoice`. Key order per message unverified. All 45 messages play existing files (headless run).
- Seats moved from F1–F8 to number keys, as the original binds them. `GamePlay.ssc` announcements: flag gained / lost, ticket bleed starting, tickets below a quarter.
- Open: bots on the radio, `SoldierCharge`, medic healing; the maintainer to compare menu keys with the original.

## 2026-11-14 — C1: landing gear, swimming, falls

- Aircraft gear goes up and down by its `setGear*` values (rule guessed) and plays its `LandingGear` patch while moving; the mixer gained `trigger Release` (tested). A headless flight: gear up at 25 m on full throttle, 2 s of gear sound.
- Swimming state in physics (tested: floats 1.4 m deep), with splash in / out and strokes; free falls past 10 m/s loop `SoldierFallingHigh` until ground, parachute or water (bail-out at 87 m: wind from 1 s, ended on landing). Soldier patches play whole only when they mix triggered and untriggered layers.
- Berlin 300 s identical. Open in C1: radio and callouts, charge, medic healing.

## 2026-11-14 — C1: voices, parachute, depot refills

- Hurt soldiers say `SoldierHitDamage` (once a second at most), dying ones `SoldierKilled`, in the template's `setRadioLanguage` (`@Language` folder; Canadian falls back to English). The earlier note that these scripts are empty at HIGH was wrong: their voices sit under `sound/<rate>/<language>/`.
- `SoldierOpenParachute` when a parachute opens; `SoldierRefillAmmo` when a depot adds a magazine (`Ammo::supply` now says so, tested). Every voice path resolves for the 7 soldier templates; Berlin 300 s identical.
- Open in C1: radio and callouts, charge, swimming, falling wind / scream, medic healing, landing gear; the maintainer has not heard these yet.

## 2026-11-14 — C1: jumps, landings, posture changes

- Soldiers play `SoldierJump` when the physics takes a jump, `SoldierJumpLand` on touch-downs above 3 m/s (ground patch), and the four posture scripts; physics counts jumps and landings per character (tested). Game results unchanged (Berlin 300 s identical).
- Rejected: jumps inferred from leaving the ground while rising, 1,091 jumps against 62 landings on Berlin (bots climbing rubble).
- Open in C1: radio, voices, swimming, parachute, landing gear, refills; the maintainer has not heard the new sounds yet.

## 2026-11-14 — native Windows build

- The engine builds with MSVC 14.29 and vcpkg (SDL2, libepoxy, pkgconf); engine tests pass on Windows. Command in SYSTEM_SUMMARY.
- Fixes: the matrix header renamed from `math.h` to `engine/mat.h` (MSVC's `<cmath>` picked ours up through `-I engine`); Jolt on the `/MD` runtime like SDL2; `SDL_MAIN_HANDLED` so no SDL2main.
- The maintainer played it natively: runs fine, but the mouse was inverted on both axes. The earlier flips compensated WSLg, so they now apply only under WSL (`WSL_DISTRO_NAME`). Open: audio stalls check on the native build.

## 2026-11-14 — audio stalls traced to WSLg's device

- The maintainer heard stutter again after minutes. A per-5-s `timing` log showed our callback under 2 ms while the gap between callbacks grew from 23 ms to 3.7 s; not changed by 512 / 1,024 frames or 44.1 / 48 kHz. Confirmed outside the engine: a bare SDL device with no window feeding silence stalls the same way (0.9 s at 75 s, 4.9 s at 3 minutes).
- An offline bench (driving and a full Berlin battle, no device) mixed in at most 1.1 ms per frame, with voices rising and falling.
- The mixer now caps voices at 256 (oldest one-shots dropped); blocks back to 1,024 frames. Next check: a native Windows build.

## 2026-11-14 — C1: vehicle parts, shells in flight, footsteps, ambient; player starts at a spawn

- Vehicle parts with their own scripts loop (engine, tracks by speed, turrets by measured turning rate, wings); the mixer reads `Speed` and `Acceleration` curves. Shells and rockets loop their whine in flight; soldiers step by speed, posture and ground material; map objects loop their ambient scripts. Game results of the 78-level sweep unchanged by the sounds.
- The maintainer saw no map in the listening tests: `--play` without `--cam` started the player in the map's corner (under water on Berlin). It now starts on a spawn point its team owns (5 one-sided levels keep the corner).
- Open in C1: radio, voices, jumps / landings / swimming, landing gear, refills.

## 2026-11-14 — audio heard by the maintainer: stutter, knife, reload fixed

- Stutter and delay: one lock covered file loading and the voice list, so the audio thread waited on archive reads. The mixer now locks only its voices.
- Knife and reload were silent: `trigger Volume` layers (151 scripts) start when their volume rises; we played them from time 0, so short clips ended unheard. Implemented with a mixer test; device blocks 1,024 → 512 frames.
- Maintainer: shots, grenades, knife and reloads now play; a fixed delay remains, suspected to be WSLg's audio path.

## 2026-11-14 — C1: impacts, explosions and every driven engine

- A shot's end plays its effect's sound: the projectile's `endEffectTemplate`, else the MaterialManager `setEffectTemplate` for its material against the target (body part, armour, terrain material map). Physics hits now carry the shot id; `Game::fire` wraps every shot.
- Every vehicle with a driver, bot or player, loops its engine (`Sounds::engines`); the 78-level sweep's game results are identical to before.
- Open: projectiles in flight, aircraft wings and gear, soldiers, ambient; nobody has listened to the new sounds yet.

## 2026-11-14 — B1: opening nav cells from collision rejected

- Opening blocked infantry cells where vertical rays at 0.4–1.6 m find no collision made Stalingrad (63 → 227) and Battleaxe (1,065 → 1,695 stuck) worse and did not help Berlin: the rays miss low rubble and thin fences that physics blocks. Reverted; recorded in pathfinding.md.
- Also rejected: walking a bot stuck in a blocked cell back to its last free spot (captures 52 → 51, stuck events doubled by loops into the same trap). B1 left with the visible-exit route and the vehicle-target rule.

## 2026-11-14 — B1: bots stop duelling vehicles they cannot hurt

- Berlin's Soviet bots stood for minutes firing rifles at a bot in a Hanomag (5 damage of 100 per hit). Infantry now skips vehicles its weapon would need more than 10 hits to destroy (threshold guessed, in debt.md); Berlin's attackers end 11–19 m from their flags instead of 45–68 m.
- 78-level sweep neutral (captures 54 → 52, bot deaths 154 → 141, fewer pointless fights); no errors.
- Open: Berlin still captures nothing in 5 minutes; bots stand on 1 m ruin walls the infantry map marks blocked.

## 2026-11-14 — B1: bots leave blocked cells through a visible exit

- Berlin's stuck events were 83 % in cells the infantry map marks blocked (spawns inside building footprints); the planner snapped to the nearest free cell behind a wall. `Game::route` now heads first for the nearest free cell in sight (physics ray, 15 m).
- 5-minute games: Berlin stuck 134 → 72, Stalingrad 204 → 91; 78 levels: 7,010 → 6,427, captures 51 → 54. Rejected: a 1 m grid (worse in both cities).
- Open: Berlin and Stalingrad still capture no flag in 5 minutes.

## 2026-11-14 — back to the roadmap; collision choice re-measured

- The 2026-11-10 rejection of the last collision block (El Alamein stuck 33 → 474) does not reproduce with today's engine: 5-minute games 39 → 29 there, and lower on Gazala, Battleaxe and Stalingrad; Tobruk, Wake and Berlin up 9–21 %. The last block stays; pathfinding.md and debt.md updated.
- Roadmap E0 row updated to the decoded state; next in order is B1 (cities).

## 2026-11-13 — object descriptors understood, 97 % of ghost updates

- Descriptor rules found (`_analyseObject`, `compareProperties`) and checked bit-exactly: tree order, child PlayerControlObjects are separate ghosts (next id), every networked instance is a property except rotational bundles with identical controls; widths from template ammo and gear counts.
- Berlin's T34-85, Hanomag, stationary MG and vehicle MG seat decode completely (turrets, weapons, gears); 7,130 of 7,342 ghost updates.
- Open: layouts from templates (server template numbering differs from our script order), springs' high compression table, a hand weapon and small spawn objects.

## 2026-11-13 — player, score and spawn managers; 92 % of ghost updates

- Player (deaths, teamkills, score, kit, respawn countdown), score manager (two team blocks with tickets, score, deaths) and spawn manager (24 groups on Berlin, positions / 8) decoded, each checked against the events and the server log.
- Unnamed created objects are classified by fit: vehicle when body + engine decode within 5 m of the creation spot. 6,737 of 7,342 ghost updates of the recording now decode.
- Open: static guns, hand weapons, small objects; the vehicle components after the engine.

## 2026-11-13 — grenades, flags and kits in ghost updates

- Projectile (12-bit quaternion), control point and kit readers added; ghost decoding now takes an id → class map that `track_classes` builds from the events. 881 grenade updates read exactly their length.
- Ground truth: both grenades that killed the player land 2 and 4.6 m from the death positions in the server's XML log.
- Open: hand weapons, the managers (ids 1, 513, 514), the class of objects no event names.

## 2026-11-13 — vehicle body and engine in ghost updates

- A vehicle's update is its body (`SimpleObjectNetworkable`) and engine, then the other networked components; components sharing a networkable info read the same bits once. `bfnet.py` decodes body and engine: 1,474 updates, first positions within 1.2 m of the creation spot; the engine ends with a per-update sequence number.
- Compressed-vector mode 1 is 20 bits per component, fitted from the update lengths.
- Open: the order of turrets, springs and weapons after the engine (all zero in this recording: one bit unexplained); needs a session with another player in a tank.

## 2026-11-13 — soldier ghost updates decoded

- Ghost updates are per-descriptor lists of net properties read by networkable components. The soldier's reader (mask-driven position, rotation, velocity, animation states, state bits) is in `bfnet.py`: 180 updates read exactly their declared length, positions match the control position and the log's death spot.
- Widths the decompilation hides were fitted from update lengths: compressed-vector modes 2 / 3 = 16 / 12 bits, quaternion 16, animation states 11.
- Open: vehicle, weapon, projectile, control point and manager readers; the soldier's ammunition field width.

## 2026-11-13 — game events decoded

- The 51 game events (ids from the Mac client's `GameEvent::initEvents`, layouts from each `deSerialize`) are in `bfnet.py`; every data packet of the recording now decodes to its last byte. `readUnsigned(min, max)` is range-coded, which the first attempt missed.
- Matched against the server's XML log: spawn requests carry team and kit, `CreateObject` carries template, networkable id and exact position, vehicle enter / exit, score kinds 1 / 4 / 7, round status.
- Open: action values, per-object ghost updates, the download section.

## 2026-11-13 — second recording, payload walk verified

- 14-minute session (three 5-minute Berlin rounds, tanks entered, deaths) with the server's XML event log, kept outside the repository with the player's data. Every action and ghost section decodes to its last byte (24,223 client, 15,924 server payloads).
- Transport type 5 is the disconnect; the server tick runs at 30 Hz and restarts each round.
- Next: the game events (196 packets) against the event log's ground truth.

## 2026-11-13 — master server protocol documented

- `network.md` now has the GameSpy 2002 master-server exchange from keowu's research: TCP 28900, `\basic\secure\` challenge, validate + enctype 2, the server list as 6-byte query-port entries ending in `\final\`, then `\status\` to each server. All unverified.
- Open for E2: the validate algorithm and secret key, enctype 2, server heartbeats to the master.

## 2026-11-13 — static collision uses the detailed block

- Meshes with two collision blocks now collide on the last (detailed) one; the first is often a stub (2 faces on the suburb houses). 78-level sweep: no errors, stuck sidesteps 9,810 → 7,010, bot deaths 98 → 146, captures 54 → 51.
- Checked and left alone: textures named only by file name resolve through each level's `alternativePath`, already handled; the 41 non-power-of-two retail textures are all loading screens and fonts.
- Material map orientation verified (row = z): no spawn or flag of the 21 base maps lies on material 7, the original's outside-the-world material. Outside damage not implemented: its default values are unknown (debt, step D).

## 2026-11-13 — payload structure from the Mac client

- The payload is a 6-bit mask of stream managers (actions, events, ghosts, downloads) and their sections in id order; it explains every prefix seen in the recording, and the bit-94 floats are the player's control object position. `bfnet.py payload` walks actions and ghost entries.
- The 2026-11-10 recording was lost with its session scratchpad, so the walk is checked only on synthetic packets; recordings must live outside the scratchpad (still outside the repository).
- Open: game event readers, action values, per-object ghost updates, compressed-vector bit widths.

## 2026-11-13 — external sources reviewed

- Ten third-party BF1942 repositories reviewed; seven kept in `docs/references.md` with licence and allowed use (port GPLv3 code with attribution; facts only from unlicensed or decompiled sources, never committed).
- Key find: decompilations of the Linux dedicated server and Mac client keep DICE's symbol names (BitStream, ghost manager, networkables), the next lever for E0.
- Rejected: librfa, RefractorForgeLivery, RefractorForgeArchive (nothing beyond what we have or RefractorForge).

## 2026-11-10 — game transport decoded

- `tools/bfnet.py`: header (6-bit sequence and ack, 4-bit type, 32-bit received mask), data length, ping / pong clocks; holds on every packet of the recording. The relay that recorded it is its `record` command.
- Payload is an LSB-first bit stream with length-prefixed strings; client frame and server tick counters found. Message layout still open.

## 2026-11-10 — README and license

- README rebuilt on the OpenCoD2-Plus model (banner, screenshots rendered by our engine, transparency, notice) in six languages; gameplay called an early prototype, not playable.
- License chosen: AGPL-3.0, so modified servers also share their source; same as OpenCoD2-Plus Server.

## 2026-11-10 — repository moved

- The repository moved to the account `OpenGamePlus` (private, history kept); commits are now signed with that account's noreply address. Its `gh` token has no `workflow` scope: changing `.github/workflows/` needs `gh auth refresh -s workflow`.

## 2026-11-10 — Berlin ground still open

- The original's Berlin street is about 2.4 times our colour tile there, while El Alamein's sand matches tile ×1. Ruled out: a ×2 on the terrain, denser fog, a shifted colour map, patched tiles. Lead: `Terrain.ShadowAmbient` (per level).
- Sand tint fixed: the detail texture is now normalised by brightness, not per channel.

## 2026-11-10 — vehicle colour and barbed wire

- Vehicles looked less yellow than in the original because the sun was mirrored. `sunLightDirectionVec` with x and z negated brings El Alamein's tanks from 54/40/29 to 78/59/40 (original 88/67/44), with the sun opposite the baked terrain shadows.
- Cut-out textures are tested at full resolution, so barbed wire no longer vanishes beyond 10 m.

## 2026-11-10 — first-person arms matched to the original

- Against the El Alamein screenshot (Thompson): `set1pFov` read as the field of view drew the arms nearly twice as large, and the legs' 3p animation lifted the gun. Now the 1p animation plays alone, with a 0.75 rad field of view and no `center1pHands` x, all fitted by eye.

## 2026-11-10 — same-spot comparison with the original

- Our camera was matched to the maintainer's Berlin screenshot, using the parked tanks and the tank stoppers (`rh_tsp_M1`) as landmarks. The field of view is the same; buildings and haze match within 10 %.
- Only the terrain is darker: ×1.85 at that spot, ×2.2 at the first spot. An El Alamein capture at the same spot (the Allied flag facing the factory) shows the sand already matches, so the ×2 is rejected and the Berlin gap is something else. The sky rule became "fogged as geometry 250 m away", which gives a blue sky over El Alamein and a sepia one over Berlin, as in the original.

## 2026-11-10 — compared with the original client

- Berlin, with the maintainer spawning in the original and screenshots taken; we rendered from the same base's spawn points. Gaps by size: no terrain detail texture, colour and lighting too cold and dark, haze too far, faceted lighting on soldiers.
- The vertical mouse axis is flipped, at the maintainer's request. Soldiers get smooth normals, recomputed each frame from the posed triangles with welded seams, instead of face normals. Terrain detail texture and anisotropic filtering added. Rejected: a ×2 on the terrain tiles, which matched one Berlin street but whitened the desert maps. Fog now uses each level's `renderer.fogStart` / `fogEnd` (Berlin 0–100 m, a sepia haze from the camera on), and the sky is washed towards the fog colour.

## 2026-11-10 — first live test by the maintainer

- They saw the map and heard the shots; the reload animation was almost complete. Two bugs fixed: a shot left a sound looping, because the patches were merged; mouse look needed the right button.
- Patches are now used by role (0 shot, 1 reload, 2 distant, 5 automatic loop with `stop FinishSample`). Playing captures the mouse (F10 frees it). Second test: loops gone, third person fine; the mouse feels inverted (axis unknown; the code turns right with the mouse and looks down with it), the player model flickers, textures look incomplete. Reload animations were cut halfway and are now fitted to `reloadTime`.

## 2026-11-10 — first network recording (E0)

- Elevated `pktmon` sees only LAN broadcasts: the client sends a GameSpy `\status\` to port 22000, and same-machine traffic is loopback. A UDP relay in WSL (a separate host) recorded a full 5-minute session: 14,707 packets. The query protocol on port 23000 is documented.
- Kept out of the repository: the recording (player name, CD-key hash). Next: decode the bit-packed game packets.

## 2026-11-10 — landing craft and ship spawns (roadmap B3)

- Spawn points inside ships (`teamOnVehicle 1` spawners) belong to the spawner's team and move with the ship: 1,936 bots over 78 levels (was 1,689), 5 levels still one-sided (Battle of Britain ×3, Santo Croce, Essen).
- Bots carry passengers in troop boats and land them at the beach (40 m from the flag or aground).

## 2026-11-10 — vehicle seats (roadmap B3)

- Nested `PlayerControlObject`s read as seats: each has its own weapon, mouse-look parts, `SeatObject` position and exit. The player enters the first free seat and changes with F1–F8.
- Bots board land vehicles and drive them to flags on the tank path-finding map. Armed seats aim with the seat's mouse-look and fire. Stuck drivers back out, then give up. Over 78 levels: 718 boardings, captures 57 → 78, bot deaths 368 → 173 (crews resist rifles).
- Seated soldiers drawn per `seatFlags` with the seat animations, pelvis on the `SeatObject` (checked on a Willys). Open: pilots and boats, entry points.

## 2026-11-10 — fire and reload animations (roadmap B2)

- Fire (looping) and reload (play once) upper-body states and the weapon's own `WeaponFire` / `WeaponReload` skeleton animations play for the player (both views) and bots. The upper body has its own speed and start time.
- Open: the state machine's transitions, weapon switch / deploy, recoil and sway.

## 2026-11-10 — first person (roadmap B2)

- Live play starts in first person (V toggles). It uses the original 1p arms and the states' second (1p) animation, hung from the camera by `center1pHands`, and drawn in a last pass with `set1pFov`.
- Open: fire, reload and switch animations; the 0.47 field-of-view reading.

## 2026-11-10 — animation fix and held weapons (roadmap B2)

- `.baf` quaternions are now read conjugated, and biped roots get a quarter turn from Max space instead of being dropped. Soldiers no longer lean back about 28°; legs, height and knees check out. Rejected: our own two-hand barrel rule, which hid the real error.
- Soldiers hold their weapon on its skeleton (`useSkeletonPartAsMain`, `bindToSkeletonPart`, `copyState2` per-weapon arm states); a 180° turn on the main bone was fitted from the left-hand position. Open: first person, reload / fire arm animations.

## 2026-11-10 — parachutes and fall damage (roadmap B2)

- `setParachuteDrag` read as quadratic drag (24 / 100 kg: 6.4 m/s descent). Space while falling opens it, and the model is drawn above the soldier. Landings above 10 m/s hurt; guessed.
- Open: bots take no fall damage; the original's opening rules are unread.

## 2026-11-10 — crouch and prone (roadmap B2)

- The player crouches (ctrl) and lies down (Z). The capsule shrinks, so shots pass over a prone soldier. Speeds are guessed, standing up needs room, and the crouch / lie animation states play.
- Bots crouch (scouts lie down) while fighting and throw grenades at 12–35 m. Over 78 levels in 5 minutes: 302 grenades, bot deaths 258 → 368, flag captures 68 → 57.
- Open: prone capsule upright, posture transitions.

## 2026-11-10 — explosions and kit weapons (roadmap B2)

- Projectile `radius` read: `material2` damage hits everything within it, falling off linearly (unverified); fuses that run out explode. Over 78 levels bot deaths 236 → 258.
- The player carries the whole kit (keys 1–9), each weapon with its own magazines. `dieAfterColl 0` projectiles bounce and rest: grenades on their fuse, mines near vehicles, explosive packs on G. Open: bots using secondary weapons.

## 2026-11-10 — magazines and reload (roadmap B2, first part)

- `magSize`, `numOfMag`, `reloadTime` and `fireOnce` read. Player and bots count rounds, reload on empty or with R; the HUD shows rounds / spare magazines.
- Supply depots read (1,567 over 78 levels): ammunition and health within their radius; bots out of spare magazines walk to one.
- Bot deaths over 78 levels in 5 minutes fell from 494 to 236. Measured: reload pauses cut bot shots by about a third (El Alamein 663 → 445); running dry was not the cause. Kept, as it is the original rule.

## 2026-11-10 — HUD (roadmap C2, first part)

- `.font` decoded (glyph `x0 y x1`, gray TGA type 3 added to the decoder). An on-screen overlay replaces the window-title HUD: crosshair, tickets and flags, health, weapon, vehicle hit points, a feed of kills / captures / wrecks, round result.
- Open: original HUD textures and layout, `.dif` fonts, ammo (needs magazines, roadmap B2), minimap.

## 2026-11-10 — audio (roadmap C1, first part)

- SDL2 device plus our own mixer ([ADR 0006](../architecture/adr/0006-audio.md)); `.ssc` layers with distance / time / control curves; every shot and the driven vehicle's engine play. Templates now record their script folder (relative `loadSoundScript` paths), in both CON interpreters.
- Sweep: every template's script in the three mods parses, every referenced `.wav` decodes; HIGH level chosen because some scripts ship only `High/`.
- Open: soldiers, impacts, explosions, ambient, radio; real engine rpm; not heard by a person yet (built remotely).

## 2026-11-10 — AI navigation (roadmap B1)

- Level-0 path-finding maps decoded (tile markers 0 / 1 / bit tiles, 1 = blocked; all 207 parse, aligned with level objects). Bots route with A* on a 2 m grid: over 78 levels stuck sidesteps −32 %, bot deaths +36 %.
- Goal hysteresis added (bots swapped between equidistant flags every step). Tried the detailed (last) collision block for static meshes: worse on open maps, rejected.
- Open: cities (Berlin, Stalingrad: spawns inside buildings, doorways), levels 1+ of the maps, 13 levels without level-0 maps.

## 2026-11-10 — second network capture attempt (E0)

- Relays on the query port (with game-port rewriting) and the game port saw no packet: the client reaches the server another way. The server's query port follows `game.gameSpyPort`; ASE is game port + 123.
- Config changed for seconds and restored byte-identical again; no process or file left behind.
- Next: one elevated `pktmon` capture with the maintainer present.

## 2026-11-10 — consolidate (roadmap A)

- `mapview.cpp` (~1,400 lines) split into `engine/game.*` (headless game layer), `engine/render.*` (GL) and thin `mapview.cpp`; new `obf_sim` runs the demos without a window; CI on GitHub.
- Proven equivalent: old and new builds give identical `--shot` logs and images on five scenarios — after finding that moving code changed results by 1 ulp: Jolt's `-mfma` reaches our sources, so the compiler fused multiply-adds differently per file. Our code now builds with `-ffp-contract=off` (needed for replays and network sync).
- Open: obf_render still includes game.h for its view types.

## 2026-11-10 — first network session attempt (E0)

- Ran the original server and client on the maintainer's machine (allowed, maintainer remote): Berlin loads, but no packets captured — the client discovers LAN servers and connects to the reported address, bypassing a relay on `+joinServer`'s address.
- The server reads only `Mods/<mod>/Settings/ServerSettings.con`; its port was changed for seconds and restored byte-identical (sha1 checked). No other install file touched.
- Next: relay that also answers the LAN query and rewrites the port, or one elevated capture with the maintainer present.

## 2026-11-10 — roadmap

- Maintainer goal: play with original BF1942 clients and servers (ADR 0005); all phases in scope, order delegated to the agent.
- Order: consolidate the code, start protocol research early (riskiest, shapes the game layer), then AI navigation, audio, HUD, gameplay completeness, fidelity measurements, modes, menus, networking, rendering, distribution.
- Open: maintainer runs the original game for captures (E0) and measurements (D).

## 2026-11-10 — conquest

- `engine/conquest.*`: flags neutralise and capture by who stands in their radius, tickets bleed and drop per death, a team at 0 loses; spawn points follow their flag. Bots on both teams target the nearest visible opponent; window title is the HUD.
- Straight-line bots got stuck behind buildings (11 of 11 still "running" after 5 min); a 2 s stuck check with a 1.5 s sidestep fixed most. A simulated El Alamein game ends after ~32 min.
- Open: path finding, real conquest rules, vehicles for bots, other game modes.

## 2026-11-10 — first AI, control points

- Enemies see (line of sight), turn, fire with aim error, and otherwise run to the nearest flag their team does not hold; the player takes damage, dies and respawns at home.
- Control point instances were missing in both interpreters: `ControlPoints.con` is run bare and re-checks `v_arg1 == host`. A bare `run` now keeps the caller's arguments; C++/Python parity re-checked (78 levels, 0 mismatches).
- Open: path finding, capturing and tickets, AI in vehicles.

## 2026-11-10 — teams, kits, enemy soldiers

- `--play 1|2` takes the team's soldier (`game.setTeamSkin`) and kit primary (`game.setKit`, `--kit`); enemies stand on the other team's spawn points (SpawnPoint group → ControlPoint team) and can be shot dead.
- Soldiers are hittable through a Jolt inner body on their character; killed ones are parked under the world so shots pass.
- Open: AI, spawning on carriers, secondary weapons.

## 2026-11-10 — weapons and damage

- Damage = materialDamage × damageMod(attGroup, defGroup) from the MaterialManager files the engine runs; the target is the armour material of the collision face hit. Sherman shells need 3 front / 2 side / 1 rear hits on a Sherman and 13 on a Tiger's front: the retail armour design shows through.
- `roundOfFire` is rounds per second (first read as seconds: a Garand fired every 3.2 s). Destroyed vehicles switch to their wreck detail level.
- Open: explosion radius, effects, magazines, kits, soldiers as targets.

## 2026-11-10 — parked vehicles are drivable

- Spawner placements that can move become physics vehicles; E gets into the nearest. `build_scene` returns spawn points; `build_object` no longer follows nested spawners.
- Sweep of 1,546 parked vehicles found real defects: spawns under our terrain fell through it (now lifted), a carrier's single convex hull threw its aircraft off (now per-part hulls, big parts as 8 m columns), hard brakes nosed planes over.
- Open: LCVPs on davits, two Salerno Willys, entry points.

## 2026-11-10 — soldier on foot (step 7 starts)

- `--play USSoldier`: Jolt `CharacterVirtual` capsule walking on terrain, buildings and vehicles; lower-body animation follows the movement; E gets into the `--drive` vehicle and out at its `setSoldierExitLocation`.
- Templates hold no soldier speeds; all movement numbers are guesses to calibrate.
- Open: entry points, crouch/prone, weapons, several vehicles to choose from.

## 2026-11-10 — moving parts

- `build_object` takes a joint function (template name + visit index); physics animates rotational bundles from their own input, limits and speeds, wheels from the ground, wing deflections and propellers. Turrets follow the mouse.
- Engine rotation deliberately not applied: car wheels hang under the Engine and would orbit its axis.
- Open: tracks (`AnimatedBundle`), gear retraction, propeller rpm.

## 2026-11-10 — boats

- `FloatingBundle` = buoyant column (lift × submerged fraction); with it LCVP, Hatsuzuki, Prince of Wales, Fletcher, Shokaku, Sub 7C and Elco rest within ~0.3 m of where the retail levels place them — the strongest check so far.
- Water drag at each float pinned long hulls (Fletcher 0.08 °/s): sideways damping now acts at the centre only. Ship thrust read like aircraft (Σ torque) — torque × differential made the PT boat as slow as an LCVP. The viewer stops drawing `createInvisible` parts.
- Open: big ships turn slowly; submarine diving; unused float settings; all 78 maps load with physics (27,630 static bodies).

## 2026-11-10 — aircraft

- Wings push along their normals (angle-of-attack lift + control flap); regulated main wings hold 1 g; thrust = summed engine torque. Parked fighters' retail pitch (−11° to −14°) matches the Mustang's spring rest (14.4°): independent check of the spring reading.
- Rejected readings: regulate 4.91 per wing (Il-2 half lift, SBD 1.5 g); thrust from torque × differential (twins and B-17 never take off). Found: a Spitfire driven from its spawn point started inside the parked static copy and was pushed under the terrain — spawner vehicles are no longer static bodies.
- Open: C-47 (no regulator), XPack2 jets and rockets, gear retraction, calibration.

## 2026-11-10 — tracked vehicles

- Maintainer confirmed the fidelity target: approximate first, calibrate later. Tanks drive: zero-strength rollers carry nothing, the engine's yaw input turns the hull on the spot, running gear is left out of the hull.
- A whole-fleet sweep found the real causes: springs along the tilted body axis cost half the acceleration (now along the ground normal); centre of mass at hull height rolled jeeps in ordinary turns (lowered to wheel height).
- Open: M3A1 and Sexton hulls still touch the ground; turret, track and wheel animation; aircraft and boats.

## 2026-11-10 — physics: Jolt + Refractor wheels

- Maintainer chose the hybrid: Jolt (ADR 0004) for bodies and collision, our ray-cast `Spring` wheels, engine and grip as forces; `--drive Willy` drives a jeep on any map.
- Reading strength/damping per wheel mass makes a Willys rest exactly at its model wheel positions; first run rolled over (grip at ground level, 2 m spawn drop) and crept on slopes — fixed with grip near COM height and an idle hold.
- Open: units of torque/drag (placeholders), tanks/aircraft/boats, wheel animation, calibration against the original.

## 2026-11-10 — object lightmaps

- Per-instance lightmaps decoded: name = mesh file + truncated instance position (67/67 on Wake), 8-bit colour-mapped TGA, second UV of `.sm`.
- First tried ×1 from one bright Wake bunker; measured mean lightmap brightness (0.13–0.21) showed ×2 is needed. Added a format coverage table.
- Open: `palette.pal`, `.lsb` shadow bits, exact blend.

## 2026-11-10 — vehicle structure survey

- `LodObject` children are alternative detail levels; the viewer drew all of them (hull + low-detail + wreck overlapping) — now only the first.
- Documented vehicle trees (Engine, RotationalBundle wheels, Spring suspension, Wing) as research for step 6; parameter units unknown.
- Open: physics approach (own code vs. library) and fidelity target — decision for the maintainer.

## 2026-11-10 — C++ review fixes

- Independent review found three confirmed crashes on malformed mods: `std::regex` stack overflow in `.rs`, self-recursive `run`, NaN frame index; plus template fan-out and unchecked allocation sizes.
- All fixed with regression tests; rules added to boundaries (no regex on file data, budgets on data-driven recursion).
- Open: Unicode whitespace and lone-`if` handling differ slightly from Python on unusual files.

## 2026-11-10 — level look and collision meshes

- Viewer draws the sky box, fog to the map's view distance and sun lighting from `Init.con`; terrain stays unlit (baked).
- Collision blocks decoded to triangles + `MaterialManager` ids (all 1,815 blocks); wireframes overlay the visible geometry exactly.
- Open: the collision tree, the role of a second block, fog start and light scale.

## 2026-11-10 — animated meshes in the C++ viewer

- `engine/anim.*` ports the readers, pose and skinning; the viewer skins control-point flags and a `--soldier` demo with lower + upper body states.
- Biped root kept only as pelvis height; skinned meshes lit with face normals since no bind pose exists.
- Open: frame rate (25 fps guessed), state machine transitions, held weapons, the 20° stance lean.

## 2026-11-10 — skeletons, skins, animations (Python)

- Decoded `.ske`, `.skn` (with bone name table) and `.baf` (per-channel RLE of i16); all 1,799 files parse to their end; skin links to `.sm` vertices by position.
- Conventions fixed visually with a throwaway rasterizer: standard quaternions, `T·R` locals; the conjugate gives impossible knees.
- Open: the Biped root (`Bip01`) is in 3ds Max space — replaced by identity for soldiers; residual 20° stance lean unverified.

## 2026-11-10 — map objects in the viewer

- C++ ports of the CON interpreter (parity with Python on all 78 levels) and `.sm`; new `.tm` format; `scene` places instances, children and spawner vehicles.
- Rotation convention (D3D yaw/pitch/roll) checked against baked building shadows in Berlin; tree sprites are group 3 of `.tm`.
- Rejected: decoding the collision tree to skip it in `.tm` — the geometry is found from the end of the file instead.

## 2026-11-09 — C++ engine start: terrain viewer

- `obf_mapview` (SDL2, OpenGL 3.3, epoxy) renders heightmap, colour tiles and water; all 78 levels open; RFA/LZO/VFS ported with bounds checks.
- Height formula (`value × yScale / 256`, rows along z) fitted on all base maps; tile order picked as the only seamless variant.
- Open: map objects in the viewer need a C++ CON interpreter; `texOffset`, material map and water rules unknown.

## 2026-11-09 — static meshes

- `tools/sm.py` parses all 2,527 `.sm` (v9/v10, triangle lists and strips) and exports OBJ + MTL + textures; geometry checked visually.
- Rejected: writing a renderer for the model viewer — Blender already opens OBJ/DDS; rendering waits for the map viewer.
- Open: collision blocks, mesh footer, the `alpha` field.

## 2026-11-09 — CON interpreter

- `tools/conscript.py`: VFS over the mod stack + interpreter with an active-object model; all 78 levels load and every placed object resolves to a template.
- Path rule settled from data: script folder, then level folder, then mod root; a test caught `->` targets being substituted.
- Open: the level load sequence and object file order are assumed; no game logic, the props are only recorded.

## 2026-11-09 — documentation system

- Added AI memory layer, ADRs, format specs and `tools/check_docs.py`; English docs, README also in Spanish.
- Rejected: the full template structure (boundaries, glossary, development/) — no content yet.
- Open: boundaries doc when the C++ engine starts.

## 2026-11-09 — CON language survey

- Inventoried all `.con`/`.inc` in retail data: subsystem.method commands with an active-object model, `run`/`include`/`if`/`beginrem`.
- Retail scripts contain junk lines, so the interpreter must ignore unknown lines.
- Open: `run` path resolution; interpreter not started.

## 2026-11-09 — RFA reader

- Decoded RFA layout and implemented LZO1X in pure Python; verified on all 31,254 retail files.
- Rejected: third-party LZO packages (stdlib-only tools).
- Open: meaning of the per-archive `unk` field; patch override order.
