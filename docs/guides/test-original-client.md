# Joining our server with the original client (roadmap E1 / E2)

A 10-minute check: the original `BF1942.exe` joins `obf_server`, our server. To play on it go straight to step 4. Started without a game, as in step 1, the server answers the connection request, keeps the link alive and logs everything that happens, but sends no game data. After connecting, the client waits for the server's first game event (the Challenge, [network.md](../formats/network.md#game-events)), so **expect it to hang on the connecting screen, then time out or show a message**. That is the expected result. What matters is the log: whether the original accepts our handshake, pings and pongs, and how long it waits.

**Privacy.** The log holds IP addresses of your machines, but no player name, CD key or packet contents (only sizes and the 6-bit stream-manager mask). Keep it outside the repository anyway; give the agent its path or paste it.

## What you need

- The Windows PC with the retail game in `<BF1942_DIR>`, WSL with this repository checked out and built in `<REPO_DIR>` (`cmake -S . -B build && cmake --build build -j`).
- **No original server running** (close `BF1942_w32ded.exe`): the client looks for LAN servers and may go to a real one instead ([network.md](../formats/network.md#observed-2026-11-10-berlin-conquest-client-and-server-on-one-windows-machine)).

## 1. Start obf_server in WSL (1 min)

Run it in WSL, not on Windows. WSL is a separate virtual machine, so the client really sends its packets there; the same reason the recording relay works ([network.md](../formats/network.md#third-attempt-2026-11-10-maintainer-present)). In a WSL terminal:

```
hostname -I | awk '{print $1}'
cd <REPO_DIR>
build/obf_server --port 14567 --seconds 300 | tee ~/obf_server-<date>.log
```

- The number printed first is the **WSL address**: write it down as `<WSL_IP>`.
- It prints `obf_server listening on` port 14567 (all interfaces) and then one line per event. It stops after 300 s, or earlier with Ctrl+C (which disconnects the client first).
- `--password p` makes it require a password; try it in step 3.

## 2. Join (2 min)

In a Windows command prompt:

```
cd /d "<BF1942_DIR>"
BF1942.exe +restart 1 +joinServer <WSL_IP>:14567 +isInternet 0
```

Leave the client alone until it gives up or shows a message, or for 2 minutes. Write down, with the stopwatch from the moment you pressed Enter:

| What | Your note |
|---|---|
| what the client shows while it waits | |
| when it gives up and the message text (exactly) | |
| whether the WSL terminal shows `connection request`, `acknowledged: connected`, `ping`, `pong` lines | |

Then quit the client (Esc / Alt+F4 if it hangs). If it disconnects cleanly, the log shows `disconnected by the peer, reason 13`.

## 3. Optional: a wrong password (2 min)

Restart `obf_server` with `--password secret` and join again as in step 2 (no password). Note the message the client shows; the log should show `denied, reason 17`.

## 4. Optional: with a game (3 min)

Start it with a level:

```
build/obf_server "<BF1942_DIR>" bf1942 berlin --port 14567 --seconds 600 | tee ~/obf_server-game-<date>.log
```

and join from a Windows command prompt in `<BF1942_DIR>`, with the mod named too:

```
BF1942.exe +restart 1 +game bf1942 +joinServer <WSL_IP>:14567 +isInternet 0
```

**Known to work (2026-12-24, Berlin):** it joins, loads, shows the spawn screen with its points, spawns with every kit, walks, shoots, dies and spawns again; tickets, flags, minimap, names, health and ammunition are right. So do tanks, stationary machine guns and the next rounds (2026-12-26). On Midway, aircraft, ships and landing craft (2026-12-26). On El Alamein, the sniper's scope and an engineer's explosives (2026-12-26). **Not tried:** binoculars since their fix, most other levels, two people at once. Not there yet: the scout's camera for artillery. Known trouble: a ship very close to the shore.

- Start `BF1942.exe` itself. A launcher that makes the window borderless may start a second copy without the arguments, which joins nothing.
- The game may open in a window. Leave the window alone while it loads: a client whose window was changed then crashed once (cause not confirmed).
- Print Screen saves a picture in `<BF1942_DIR>/ScreenShots`. Pictures and this log hold player names: keep them out of the repository.

## 5. Hand it over

Give the agent:

1. the paths of the logs (or their contents);
2. the notes table;
3. anything odd: no lines at all (the client went elsewhere: check no original server is running and that you joined `<WSL_IP>`), `malformed datagram` lines, a crash.

## If WSL is not available

`obf_server.exe` is in the Windows release zip and runs the same way in a command prompt (allow it through Windows Firewall when asked). On the same machine as the client, join `127.0.0.1:14567`; the original client accepts it (2026-12-26, zip build, no LAN server around).
