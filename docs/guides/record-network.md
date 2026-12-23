# Recording a network session (roadmap E2)

A 20-minute session in which you play the original game on your own dedicated server while a small relay in WSL logs every packet. The agent decodes the log with `tools/bfnet.py` ([network.md](../formats/network.md)). Two sessions exist already (Berlin, tanks and deaths). This one adds what is still missing:

- a **map change** (and a mode change: conquest, then co-op);
- **aircraft** (take-off, flight, landing or crash) and a **boat**;
- **vehicles with springs moving**: a jeep over rough ground, and bot-driven vehicles seen from outside;
- **ammunition changes** you write down, to settle the soldier's ammunition field;
- **many objects**: co-op bots, their vehicles, grenades, dropped kits;
- optionally a **second human player**.

Time: about 10 minutes of setup, 20 minutes of play, 5 minutes to check and hand over.

**Privacy.** The recording, the server log and any video carry your player name and the MD5 of your CD key. Keep them outside the repository. Never commit them or paste their contents. Give the agent only their paths.

## What you need

- The Windows PC with the retail game in `<BF1942_DIR>` (the v1.61 install), WSL with this repository checked out in `<REPO_DIR>`.
- A stopwatch (phone) and this page printed or on a second screen.
- A notes table (below) on paper or in a text file.

## 1. Server settings (5 min)

The dedicated server reads only `<BF1942_DIR>\Mods\bf1942\Settings\ServerSettings.con` and `maplist.con`; options on its command line are ignored ([network.md](../formats/network.md#observed-2026-11-10-berlin-conquest-client-and-server-on-one-windows-machine)).

1. Back up both files: copy them to `ServerSettings.con.bak` and `maplist.con.bak` in the same folder.
2. In `ServerSettings.con` change these lines (leave the rest):

   | Line | Why |
   |---|---|
   | `game.serverGameTime 8` | round time in minutes (unverified unit: if the first round does not end after about 8 minutes, write down when it did end) |
   | `game.serverNumberOfRounds 1` | one round per map, so the server moves to the next map |
   | `game.serverEventLogging 1` | the server's XML event log: the ground truth for spawns, vehicles, deaths and positions |
   | `game.serverEventLogCompression 0` | keep the log as plain XML |
   | `game.serverPunkBuster 0` | as in the earlier sessions |
   | `game.serverPort 14567` | the default game port; the relay forwards to it |

3. Replace the contents of `maplist.con` with:

   ```
   game.addLevel wake GPM_CQ bf1942
   game.addLevel el_alamein GPM_COOP bf1942
   game.setCurrentLevel wake GPM_CQ bf1942
   ```

   Why these maps:
   - **Wake, conquest**: the Japanese side starts on a carrier with Zero fighters and DaiHatsu landing craft, so one life gives a carrier take-off and the next a boat ride to a flag.
   - **El Alamein, co-op**: co-op is the one multiplayer mode with bots. They fill both teams and drive Shermans, Panzers, jeeps and aircraft around you, which gives many objects and moving springs. You get a Willys jeep, a Sherman and a Spitfire on a flat airstrip at the Allied base. Co-op on the dedicated server is untested here. If no bots appear, carry on alone.

## 2. Start the server (1 min)

Use the command line, not `DedicatedServer.exe` (the launcher may write its own settings over your files; unverified). In a Windows command prompt:

```
cd /d "<BF1942_DIR>"
BF1942_w32ded.exe +game bf1942 +restart 1 +dedicated 1
```

If Windows Firewall asks, allow it on private networks. Wait until the server window shows Wake loaded.

## 3. Start the relay in WSL (2 min)

The relay must run in WSL. WSL is a separate virtual machine, so the client really sends its packets through it. Relays on Windows addresses were bypassed ([network.md](../formats/network.md#third-attempt-2026-11-10-maintainer-present)).

In a WSL terminal:

```
mkdir -p ~/bf1942-recordings
hostname -I | awk '{print $1}'
ip route show default | awk '{print $3}'
```

- The first number is the **WSL address**: write it down as `<WSL_IP>`.
- The second is the **Windows host as WSL sees it**: `<WINDOWS_HOST_IP>`.
- If `<WSL_IP>` equals your Windows address from `ipconfig`, WSL is in "mirrored" networking mode, which was never tested. Stop and tell the agent.

Start the relay:

```
cd <REPO_DIR>
python3 tools/bfnet.py record 14567 <WINDOWS_HOST_IP> 14567 ~/bf1942-recordings/e2-<date>.jsonl 1800
```

| Argument | Meaning |
|---|---|
| `14567` (first) | the port the relay listens on, inside WSL |
| `<WINDOWS_HOST_IP> 14567` | where it forwards: the dedicated server on Windows |
| `~/bf1942-recordings/e2-<date>.jsonl` | the log file, outside the repository; put the date in the name |
| `1800` | it stops by itself after 1,800 s (30 min); Ctrl+C stops it earlier without losing data |

It prints nothing while it runs. **Start your stopwatch at the moment you press Enter**: the times in the log count from that moment, so your stopwatch readings line up with it directly.

## 4. Join (1 min)

In a second Windows command prompt:

```
cd /d "<BF1942_DIR>"
BF1942.exe +restart 1 +joinServer <WSL_IP>:14567 +isInternet 0
```

If you normally start the game through Borderless1942, start that first, as your usual launcher does.

**Do not leave and rejoin.** The server keeps your old session, and the same CD key is refused ("CD KEY IN USE") until the server restarts. If the game crashes, write down the time, restart the server (section 2), keep the relay running and join again.

## 5. Notes table

Write a row for every event in the script below, with the **stopwatch time** (mm:ss) and what you saw. Approximate times (±5 s) are enough: the agent aligns them with the packets.

| Stopwatch | Map | What happened | HUD ammo (rounds / magazines) or other value |
|---|---|---|---|
| 00:00 | – | relay started | |
| | Wake | joined, chose Japan, kit … | |
| | | … | |

## 6. Play script

Follow the order; the times are targets, not limits. If something fails (you crash early, a vehicle is gone), write it down and go on to the next step.

### Wake, conquest, Japan (about 0:00–9:00)

| Target time | Do | Write down |
|---|---|---|
| 0:00–1:00 | Join, choose **Japan**, any kit, spawn on the carrier | kit chosen, spawn time |
| 1:00–3:00 | On the deck: walk, run, jump, crouch, go prone, stand up. Then **ammunition**: fire your rifle or gun **one shot at a time** five times with 2 s pauses; then a burst of 3; then **reload with the magazine half full** (R); switch to the pistol, fire 2 shots; throw one grenade into the sea; switch back | the HUD ammo number after **every** shot or burst and after the reload |
| 3:00–5:30 | Take a **Zero** from the deck, full throttle, take off. Fly to the island and find the US airfield (about 1 km from the carrier). Fly level at full throttle for 30 s, then turn over the airfield. Try to **land on the runway**; if you cannot, crash or bail out | take-off time, start and end of the level flight, landing / crash / bail-out time |
| 5:30–6:00 | Respawn on the carrier (wait for the wave) | death time, respawn time |
| 6:00–8:00 | Take a **DaiHatsu landing craft** (at the carrier's side). Hold full throttle **straight** for at least 30 s, then steer for the nearest flag on the shore. Beach the boat, get out | boat entered, full-throttle start and end, beached |
| 8:00–9:00 | Stand at that flag until it turns (US flag: first neutral, then Japanese). Stay until the round ends | flag neutral, flag yours, round end |

When the round ends the server loads El Alamein. Write down when the loading screen appears and when you are back in.

### El Alamein, co-op, Allies (about 9:00–19:00)

| Target time | Do | Write down |
|---|---|---|
| 9:00–10:00 | Choose **Allies**, kit **Medic** (Thompson), spawn at the Allied base | kit, spawn |
| 10:00–12:00 | Take a **Willys jeep**. Drive fast over rough ground and dunes, not only the road, for 1 min. Change to the passenger seat (F2) and back (F1). Get out (E) | entered, rough ride, seat changes, exit |
| 12:00–14:00 | Take a **Sherman**. Drive 30 s, turn the turret, fire the cannon twice, change to the machine-gun seat (F2), fire a burst, back to the driver (F1) | each action |
| 14:00–16:30 | Go down to the airstrip below the base and take a **Spitfire**. Full throttle, take off, fly one wide circle, **land** on the airstrip and taxi to a stop | take-off, landing, stop |
| 16:30–18:00 | On foot near bots: fire the Thompson in short bursts noting the ammo, reload when half empty, **pick up a kit** from a dead soldier if you find one. Getting killed is fine | ammo after each burst, kit pickup, death |
| 18:00–19:00 | If you are still alive, get into any vehicle and stay in it until it is destroyed (**death in a vehicle**) | time |
| ~19:00 | Leave through the menu (**Disconnect**, not by closing the window), so the disconnect packets are recorded | time |

Then press Ctrl+C in the relay terminal and stop the server (close its window).

## 7. Check the recording (2 min)

In WSL:

```
cd <REPO_DIR>
python3 tools/bfnet.py summary ~/bf1942-recordings/e2-<date>.jsonl <BF1942_DIR> bf1942
```

Good signs:
- `c2s` and `s2c` data packet counts are in the tens of thousands, both directions;
- `fully decoded payloads ending in the last byte` is large and there are few `decode errors` (errors are fine to hand over: new vehicles are exactly what we want to see);
- the `s2c events` line contains `SetLevel 2` or more (both maps);
- `control object positions` shows a wide range of x and z.

Bad signs:
- No packets at all: the game reached the server without the relay. Check that you joined `<WSL_IP>`, not the server itself.
- `c2s` packets but no `s2c`: the server's answers are blocked. Allow `BF1942_w32ded.exe` in Windows Firewall and repeat.

Then put your settings back: copy `ServerSettings.con.bak` over `ServerSettings.con` and `maplist.con.bak` over `maplist.con`.

## 8. Hand it over

Send the agent one message with:

1. the path of the recording (`~/bf1942-recordings/e2-<date>.jsonl`);
2. the path of the server's event log: the newest `ev_14567-<date>_<time>.xml` in `<BF1942_DIR>\Mods\bf1942\Logs\`; give its Windows path, the agent finds it from WSL;
3. the output of `summary`;
4. your notes table;
5. anything odd: crashes, a round that did not end at 8 minutes, no bots in co-op.

Do not copy any of these files into the repository.

## Optional: a second player

Multiplayer conquest has no bots. A second human needs **a second copy of the game with its own CD key**, a friend on your network for example: the server refuses the same key twice. Their soldier and vehicles reach your recording as ghost updates, which is what we need (springs, turrets and layouts seen from outside). A second client also shows which connection id the server gives each client.

1. The friend needs the same version (v1.61 with the same community patch, or the server may refuse them).
2. Find your Windows LAN address with `ipconfig`: `<WINDOWS_LAN_IP>`.
3. **The friend joins first**, directly to the server, not through the relay: `BF1942.exe +restart 1 +joinServer <WINDOWS_LAN_IP>:14567 +isInternet 0`. Joining first gives them connection id 0 and you the next one.
4. Then you start the relay and join as in sections 3 and 4.
5. In the script, ask the friend to stay near you. They should drive a jeep and a tank past you, fly over you, and shoot at you once or twice.
6. In the hand-over, say the friend's player name and when they joined and left.

The friend's own packets are not recorded; only yours pass the relay. Recording theirs too would need WSL reachable from the network, which is not set up.
