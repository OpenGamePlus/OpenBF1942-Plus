# Network (roadmap E0, research in progress)

Status: **two client/server sessions recorded (2026-11-10, 5 min; 2026-11-13, 14 min with three rounds, vehicles and deaths, plus the server's XML event log). Discovery and query protocols identified; the game transport layer decoded and checked on every packet of the recording (`tools/bfnet.py`); payload structure read from the Mac client decompilation and checked on the second recording: every action, game event and ghost section is walked to its last byte.** Goal and rules: [ADR 0005](../architecture/adr/0005-network-compatibility.md).

## Programs

| Program | Notes |
|---|---|
| `BF1942.exe` | client; the maintainer's install is a community-patched v1.61 (window title "Ver: Henk, 23 Feb. 2022") |
| `BF1942_w32ded.exe` | dedicated server; `DedicatedServer.exe` (GUI launcher) starts it with `+game <mod> +restart 1 +dedicated 1` |
| `pb/` | PunkBuster (`pbcl.dll`, `pbsv.dll`); off in the maintainer's `ServerSettings.con` (`game.serverPunkBuster 0`) |

## Observed (2026-11-10, Berlin conquest, client and server on one Windows machine)

- The server reads `Mods/<mod>/Settings/ServerSettings.con` and `MapList.con` at start; `+config` / `+mapList` on its command line were ignored. `game.serverPort` sets the game port (14567 by default; 14570 tested).
- Server sockets: UDP game port on all interfaces; on one interface address only (here the WSL virtual adapter): the GameSpy query port (`game.gameSpyPort`, 23000 when 0) and the ASE port, game port + 123 (14690, 14693). `game.gameSpyLANPort` 23005 opened no socket.
- The client's command line builds `+joinServer <ip>:<port> +isInternet 0|1` (strings in the exe). With `+joinServer` pointing at a relay, the client still reached the server **directly**, even with the server on a non-default port: it apparently finds LAN servers through the query port and connects to the address and port the server reports.
- Connecting twice with the same CD key after killing a client gives "CD KEY IN USE" until the server is restarted: the server keeps the old session.

- Second attempt: server on game port 14570 with its query on 23006, relays on 23000 (query, rewriting the reported port) and 14567 (game) on all interfaces. The client again loaded the server's level without sending a single packet to either relay: it neither queries port 23000 nor uses the `+joinServer` address.

## Third attempt (2026-11-10, maintainer present)

How it was captured:
- **Elevated `pktmon`:** it records only the client's LAN broadcasts. Client and server on one machine talk over loopback, which `pktmon` does not see.
- **What worked:** a UDP relay inside WSL. WSL is a separate virtual machine, so its address is a real network hop. The client joined with `+joinServer <WSL address>:14567`, the relay forwarded to the server on the Windows host and logged every datagram.
- **Why the earlier relays failed:** they sat on Windows addresses (a second loopback address, the query port), not on a reachable separate host.
- **Where the recording is:** it stays outside the repository, because it carries the player's name and CD-key hash.

**LAN discovery.** The client broadcasts the GameSpy (v1) query `\status\` to the UDP broadcast address, port 22000, about every second.

**Query protocol.** The server answers GameSpy queries on `game.gameSpyPort` (23000 when 0).

| Query | Answer (backslash-separated key/value pairs) |
|---|---|
| `\status\` | `gamename bfield1942`, `gamever v1.61`, `hostname`, `hostport`, `mapname`, `gametype conquest`, `numplayers`, `maxplayers`, `tickets1/2`, `password`, `dedicated`, server options (`spawn_wave_time`, `soldier_friendly_fire`, …) |
| `\players\` | per player N: `playername_N`, `keyhash_N`, `team_N`, `score_N`, `kills_N`, `deaths_N`, `ping_N`; `teamname_0/1`; ends with `\final\\queryid\<n>.1` |

**Who asks and who answers** (Mac client and Linux server, read; ours checked against a script of ours, and with the original's LAN page, which lists our server and joins it, 2026-12-30):

- The LAN page asks UDP 22000 to 22010 by broadcast (`GameSpyLanJoin::serverListFullUpdate`) and takes answers with `gamename bfield1942`; the address joined is the answer's sender with its `hostport`. A server binds 22000 for them and 23000 for the others, or the next free port above (`BfMultiplayerLobby::host`, `qr_init`).
- A query may name parts: `\basic\`, `\info\`, `\rules\`, `\players\`; `\status\` is all of them. An answer over about 1,400 bytes is split: every datagram ends in `\queryid\<n>.<part>`, the last one with `\final\` before it. About 250 queries at once and 15 a second are answered (`qr_parse_query`).
- `gamemode` is `openplaying`, `closedplaying` (full), `pre`, `end` or `pause`; `status` how fast the server runs, 1 to 4 (over 50 frames a second); `mapname` the level with spaces for `_`; `numplayers` people without bots.
- `obf_server` with a level answers all of it (`GameServer::answer`) but the options under `\rules\` and `keyhash_N`. `dedicated` is 1, or 2 on Linux (the list then shows a penguin, `BfMultiplayerLobby::outputServer`).

**Master server (internet server list).** GameSpy 2002 SDK. GameSpy's own master is gone; the players run `master.bf1942.org`, which patched clients and servers use. **Checked** against it on 2026-12-31 (`engine/query.*`, `master_list`): 70 entries, 65 of them answered `\status\`. The first facts came from keowu's research ([references.md](../references.md)).

1. The client opens TCP port 28900. The master speaks first: `\basic\\secure\<challenge>` (this one always sends `MASTER`).
2. The client sends `\gamename\bfield1942\enctype\2\final\` and `\list\\gamename\bfield1942\final\`. The original adds `gamever`, `location 0`, `queryid 1.1` and a `validate` response computed from the challenge; this master answers without them.
3. The master answers, encrypted with **enctype 2** whatever is asked for, and hangs up.
   - The first byte XOR `0xEC` is the length n of the seed that follows (6 to 11 seen; 0 is a refusal). The first 6 bytes after it are XORed with the game's key, the one all such query programs carry.
   - The seed sets a table of 256 words, the table makes the key stream: 16 words at a time, low byte first, the 64th byte of each round unused. It is XORed over the rest.
   - Decrypted: 6-byte entries (IPv4 address and port, network byte order), then `\final\`. The port is the server's **query port** (23000 and up), not its game port.
4. The client sends `\status\` over UDP to every entry. `gamever` is `v1.61` or `v1.612` on those seen. **Ours** asks the silent ones once more after 1.5 s, and leaves out private addresses.

**Registering (not implemented).** A server sends UDP `\heartbeat\<query port>\gamename\bfield1942` to the master, with `\statechanged\<n>` after it when something changed, every 5 minutes, and every 30 s up to ten times at first (Linux server `send_heartbeat`, `qr_check_send_heartbeat`, by reading). Port 27900 is GameSpy's usual one, **unverified** here.

**CD-key hash.** `keyhash` (in `\players\` answers and in the client's first data packets) is the MD5 of the CD key, in hex; the key itself is in the registry. The duplicate-key check compares these hashes, so the same key twice on one server blocks the second player. Our recording confirms the blocking; the MD5 claim comes from keowu's paper.

**Game traffic.** UDP on the game port. Rates in the recording:

| Phase | Packets |
|---|---|
| Connect | one 84-byte connection request (byte 0 = 1, header type 1), one type-2 / type-4 exchange, then pings and the first data packets |
| Keep-alive | a ping every 3 s from each side (13 bytes), answered by a pong (17 bytes) |
| Play | client about 30 data packets/s, mostly 54 bytes; server about 20/s, mostly 72 bytes, up to 587 |
| 5 minutes in total | client 8,863 packets / 468 KB; server 5,844 / 675 KB |

### Transport (checked on all 14,707 packets of the recording)

Little-endian. Byte 0: `01` in the connection request; otherwise, per the received spec (references.md), the connection id the server gave the client (0 for the only client of the recording, so a fixed `00` here; two clients would settle it).

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | connection id (`00` in the recording) |
| 1 | 2 | bits 0–5 sequence (+1 per data packet, wraps at 64); bits 6–11 acknowledgement: the last sequence received from the other side; bits 12–15 type |
| 3 | 4 | received bitmask: one bit per recent packet from the other side (`ffffffff` once 32 have arrived; `01`, `03`, `07` … at the start) |
| 7 | … | by type, below |

| Type | Rest of the packet |
|---|---|
| 15 data | u16 payload length (always the bytes that follow), payload |
| 7 ping | u8 padding, u32 sender's clock (ms), u8 flag (1 once the sender has sent data; 0 in the very first) |
| 8 pong | u8 padding (the server leaves 5 there, the client junk), u32 the ping's clock echoed, u32 own clock (ms), u8 flag |
| 2 accepted (13 bytes, server) | u8 padding, u8 the connection id given (0), u32 server clock (ms; 12,650, the clock its next ping carries) |
| 4 acknowledge (8 bytes, client) | header only; byte 0 is the id received |
| 5 disconnect (524 bytes) | u8 padding, u32 reason (13 both ways when the client quits), 512 bytes of NUL-terminated message (empty; the client's copy carries junk after the NUL); sent three times each way |
| 3 denied (16 bytes) | u32 reason at 8 (received spec: 2 full, 7 no free id, 17 wrong password, 22 banned, 23 / 24 version too old / new, 30 reserved slots); not seen |

Types 9 and 10 (Mac client and Linux server, not seen): anybody asks with a bare header of type 9 whether a server is there; it answers with 136 bytes of type 10: byte 0 is 1, the server's name at 8.

Connection request (type 1, 84 bytes): byte 0 is 1 and the header's type bits are 1; its sequence, acknowledgement and bitmask hold junk in the recording (`f8 13`, then `00 46 02 00`), and a client given id 1 is told apart by that type, since it sends no type-1 packet; u8 padding, u32 transport version `0x1002` at 8, a u32 at 12 (`0x64a`, meaning unknown), the server password at 16 (64 bytes, NUL-terminated; empty here, junk after the NUL), a 4-character reconnect password at 80 (empty). Layouts from the received spec, each field checked on the recording.

**C++ (`engine/net.*`):** every packet type above parsed and written (sizes checked, paddings written as zero), the payload bit stream read and written, and the acknowledgement state (last sequence, 32-bit mask: a new sequence shifts the mask by the gap and sets bit 0; repeats and late packets leave it). Checked against `tools/bfnet.py` on synthetic packets and on the 2026-11-13 recording: all 41,561 packets parse, and every data, ping and pong packet (40,353 + 598 + 598) re-encodes byte for byte; the request, accepted and disconnect packets differ only in the junk the original leaves after NULs and in paddings. Datagrams go over the wire through `engine/udp.*`, a thin non-blocking IPv4 socket layer over POSIX / Winsock with no framing of its own ([ADR 0007](../architecture/adr/0007-udp-sockets.md)); used against the original client and server since 2026-12-24.

**Our connections (`engine/netconn.*`, `obf_server`).** Server and client side of the transport as above, as pure state machines (clock in ms passed in). Tested in memory, on loopback between two of ours, and against the original client ([test-original-client.md](../guides/test-original-client.md)) and [server](#joining-an-original-server).

- Server: a request is checked (transport version: below `0x1002` denied 23, above 24; wrong password 17; full 2; no free id 7) and answered with Accepted (the lowest free id, 0 for the first client; its clock in ms) or Denied. A repeated request before the Acknowledge repeats the Accepted. Clients are told apart by address. The connection opens, and keep-alive starts, when the Acknowledge or any later packet of that client arrives (**ours**: a lost Acknowledge is not repeated).
- Client: sends the request, resends it every second until answered (**ours**: one request was enough in the recordings), gives up after the timeout; on Accepted sends the Acknowledge (byte 0 the id received) and again whenever Accepted repeats.
- Both: a ping at once, then every 3 s, flag 1 once data has been sent; every ping answered by a pong echoing its clock (the server's pong pads 5, ours otherwise 0); round trip from the echo. Data packets numbered from 1, as in the recording, wrapping at 64; other packets repeat the last data sequence in their header (**unverified**). Every packet carries the acknowledgement of the peer's data. A data payload newer than the last is delivered; repeats and late packets are dropped. Every acknowledgement received tells, for each data packet since the last one reported on, whether it arrived; a ping or pong with flag 1 repeats the last data sequence, so a packet lost at the end is noticed too (it marks that sequence as sent and not received). At most 30 packets wait for a report; then no more data goes out. **No resends at this layer:** the stream managers above decide what to send again.
- **Events, reliable** (`EventQueue`, `EventOrder` in `engine/replica.*`): numbered blocks (5 bits, from 0), at most 14 not yet reported delivered; a lost block goes out again whole, with its number and the section's flag set; the receiver hands blocks over in order and drops repeats. The flag as *sent again* and the limit of 14 come from openbf42-client; the recording has no loss, so its flag is always 0 (**unverified**).
- Silence for 30 s ends a connection (**ours**, the original's timeout not measured); one that never opened gives its place back after 5 s (**ours**), or 64 bare requests would keep everybody out. Disconnect: three copies at once (spacing not measured), reason 13 when the client quits; the side that receives one answers with three of its own, echoing the reason.
- Byte 0 is both the connection id and the request marker (1): a packet with byte 0 = 1 is read as a request only when its header type is 1, as in the recording's request; a client given id 1 sends no type-1 packet, so it still works. That the original decides by the type too is **unverified**.
- `obf_server` without a game accepts connections, keeps them alive and logs every connection event, no game data sent: an original client that connects waits for the server's first game event (the Challenge) and is expected to time out or show a message. With a game: "Our networked game" below.

Every data packet in the recording had the next sequence number (no loss on one machine); 89 of 14,163 acknowledgements lagged the latest packet sent, the ones in flight. Pings and pongs do not advance the sequence.

### Payload

Read from the symbol-named Mac client decompilation ([references.md](../references.md): `dice::ref2::io::BitStream`, `dice::bf::ClientConnection`, the stream managers) and decoded by `tools/bfnet.py` `payload`. **Checked on the 2026-11-13 recording:** all 24,223 client action payloads and all 15,924 ghost-only server payloads end in their last byte, with no decoding error; field meanings inside the sections stay unverified unless stated.

**Bit stream.** Least-significant bit first, multi-byte values little-endian. Signed integers are a sign bit then an (n − 1)-bit magnitude. Unsigned floats are an n-bit integer divided by 2ⁿ − 1, signed floats that times 2 minus 1. A unit quaternion is a sign bit for w, then x, y, z as signed floats; w is rebuilt. Strings are an 8-bit length and 8-bit characters at any bit offset.

**Vectors.** A full vector is three 32-bit floats. A compressed vector is a 2-bit mode: 0 = full vector; 1–3 = three signed integers of 20 / 16 / 12 bits (springs: 12 / 10 / 8), times a scale, plus a base vector. The writer takes the narrowest mode in which the offset's **length** divided by the scale is below 2^(bits − 1), and truncates (Mac client `writeCompressedVector`); against the stream's own compression vector while none is set it writes mode 0. Ours rounds instead of truncating, and rejects a payload whose full vectors hold NaN or infinity (none of the 48,627 floats of the 2026-11-13 recording is).

**Actions.** The number of an input is its place in the engine's `c_PI*` list (read from the name table of the Windows client). Inputs 0–5 are the six axes: yaw, pitch, roll, throttle, mouse look X, mouse look Y. An axis is sent as (v / 16 + 1) / 2 × 4095, truncated, with v / 16 clamped to ±1: 2047 is rest, 2175 full throttle. Input n from 8 up is bit n − 8 of the buttons: 8 fire, 9 action (jump), 10 use, 11 mouse look, 12 walk, 13 run, 14–22 menu select 1–9 (weapons, seats), 23 alternate fire, 24 reload, 25 drop, 26 toggle camera mode, 27 toggle camera, 28 lie, 29 crouch. **Checked** on the recording's 24,233 actions: throttle and yaw are only ever 1919, 2047 or 2175, and *use* is pressed exactly when the player enters and leaves the tank.

**Packet.** An optional u32 (only on connections with a flag set; not seen yet), then a **6-bit mask** of the stream managers that wrote into the packet, then their sections in id order:

| Id | Manager | Section |
|---|---|---|
| 0 | PlayerAction (client → server) | u4 count; if any, s32 frame of the first action; per action six u12 axes and a u32 of buttons (below) |
| 1 | GameEvent (reliable) | u8 count, u5 block index, a flag; per event a 7-bit event id, then the event's own fields (see [Game events](#game-events)) |
| 2 | Ghost (server → client) | u32 server tick, u8 entry count, a flag; when set the player's **control object state**; then the entries |
| 3 | Download | open |

So the client's 11 constant bits are mask 1, count 3 and the sign of the first frame: each client packet carries three actions. The original never sends more than its last three (`PlayerActionManager::add`), whatever is acknowledged, and its server reads them into fixed room: **never send more** (`kActionsSent`). Server prefix 4 is ghosts only (ordinary updates), 6 is events and ghosts, 2 events only.

The server tick counts at 30 Hz from the start of each round: it reached 9,001 at the end of each 5-minute round and restarted at 0.

**Control object state** (the player's own soldier or vehicle): u12 bit length of the rest, s32 number of the last action applied (−1 never travels: no state is sent before the first action), a flag (a shot of the player's **hit** someone since the last packet: the client marks its crosshair; Mac and Windows client and server code, 0 throughout the recording; [weapons.md](weapons.md#damage)), a compressed vector with scale 1 (always mode 0, so the full position), a u16 networkable id, a flag *delta*, a u3 baseline number, then the object's components as in a ghost update but with 32-bit quaternions. Without *delta* the state is whole and is kept by both sides as that baseline; with it, positions, velocities and the body's angular velocity are relative to the named baseline (Mac client `writeControlObjectState`). The client keeps eight such baselines; `engine/replica.*` resolves them (`Object::baselines`): with the whole recording played into our client, every packet reads, and its soldier's place never moves over 0.69 m between two states in 1,477 m on foot. **Checked:** all 16,085 control states of the recording (13,396 of them deltas) read exactly their length. In the 2026-11-13 recording the id is always the player's soldier or a vehicle named by `SetDefaultVehicle` / `SetVehicle`, switching to the vehicle on `SetVehicle` and back to the soldier with no event (leaving a vehicle), and 2 (also sent by `SetDefaultVehicle`) before the first spawn and while the player has no soldier (death or round end; unverified which). `bfnet.py track` lists the position and id per packet with the horizontal speed, `bfnet.py tickets` the score manager's ticket changes; on that recording the soldier ran at up to 6.2 m/s (99th percentile) and the driven vehicles reached 12.8–13.9 m/s.

**Ghost entries:** u2 kind, u16 networkable id. Kind 0: nothing more. Kind 1: a flag and a u11 bit length, then the object's update (read by its networkable; skipped by the length). Kind 3: the ghost is removed. Kind 2: invalid.

### Ghost updates

What a kind-1 ghost entry carries, from the Mac client (`NetworkManager::setNetUpdate`, the `*Networkable::setNetUpdate` readers). `bfnet.py` reads them with component lists built from the level's templates, and **all 7,342 updates of the 2026-11-13 recording decode to exactly their declared length**. Field names come from the Mac client and from openbf42-client's readers; those not marked checked are unverified in meaning, only their widths are.

- An object is a **descriptor**: a list of unique net properties, each served by one or more networkable components (soldier, engine, firearms, rotational bundle, spring, kit, projectile, control point…). For each property the reader rewinds to the property's first bit, and every component sharing it reads from there; the next property starts where they stopped.
- Each component starts with its own state mask and reads only the fields whose bit is set. Positions are compressed vectors relative to the stream's compression vector (reset at the start of the ghost section, set to the player's position by the control object state). Velocities, accelerations and friction are relative to zero (Mac client). The scale comes from the reader: 0.001 for soldier positions, so mode 2 reaches ±32.8 m and mode 3 ±2 m around the player.
- **Soldier** (`BFSoldierNetworkable`): u14 mask, a flag, then by mask bit. **Checked:** the 186 soldier updates of the recording read exactly their declared length, and the own soldier's decoded position matches the control position (0 m at spawn) and the server log's death spot:

  | Bit | Field |
  |---|---|
  | 0x1 | position, compressed vector, scale 0.001 |
  | 0x4 | rotation, unit quaternion with 16-bit components |
  | 0x2 | velocity, compressed vector, scale 0.001 |
  | 0x200, 0x400 | acceleration, friction, compressed vectors, scale 0.0001 |
  | 0x8, 0x10 | horizontal and vertical look, signed floats, 16 bits, scaled by limits from the template |
  | 0x20, 0x40 | animation states, range 0 – (states − 1) of the animation state machine: 11 bits with retail bf1942 |
  | 0x1000 | 16 bits: two signed bytes, the way it steps sideways (low, right positive) and forward (high), ±127 (**checked** against the recorded animations) |
  | 0x80 | hit points, range 0 – the template's `maxHitPoints` (30: 5 bits). **Checked:** 30 and 0 in the 6 updates seen |
  | 0x100 | u32 |
  | 0x800 | u15 state bits: 0x1 forward, 0x2 back, 0x4 left, 0x8 right, 0x10 parachute, 0x20 zoomed, 0x40 on the ground, 0x80 alternate fire inhibited while its key stays down, 0x1f00 steps of the recoil left ([weapons.md](weapons.md#weapons); movement, ground and recoil **checked** against the recorded animations and speeds; the others from the client's `setStateBits`; 0x4000, seen in jumps and falls, open) |
  | 0x2000 | flag (kit part state) |

- Widths found from the update lengths (the constants are not visible in the decompilation): compressed-vector mode 1 = 20 bits per component (5,047 of 5,053 vehicle updates fit, no other width does), mode 2 = 16, mode 3 = 12; quaternion components 16 bits. Each guess is checked against every update's u11 bit length.
- **Descriptor contents** (`NetworkManager::_analyseObject`, `compareProperties`; checked bit-exactly on the recording):
  1. Only objects whose template names a declared networkable info (`setNetworkableInfo` or `networkableInfo`) get a component (`*::initNetworkableComp`).
  2. The object tree is walked in order, but a child `PlayerControlObject` (a seat) is not entered. It is a ghost of its own, with the next networkable id (532 → 533), a seat's own seats before its next sibling. A root `PlayerControlObject` reads as a body (`SimpleObjectNetworkable`); a child one reads nothing.
  3. Parts share one property, read once, when they are of the same template, or of the same type with the same controls and limits (rotational bundles, wings, engines: automatic reset, inputs to yaw / pitch / roll, rotation limits, speeds, accelerations). A part whose info says `setIsUnique` never shares (`SpringInfo`: each spring is its own).
  4. A part whose info says `setForceNetworkableId` (`HandFireArmsInfo`) is left out of its parent's list and is a ghost of its own: a kit's hand weapons take the ids after the kit's, in order (kit 540, its weapons 541–543). A weapon without an info (the knife) has none.
  5. Component by template type: `RotationalBundle`, `Wing`, `LandingGear`, `FloatingBundle` a rotational bundle; `Engine`, `Spring`, `Kit`, `Projectile`, `ControlPoint`, `BFSoldier` their own; `FireArms` and `HandFireArms` a weapon; the rest a body. `FreeCamera` (what the player controls before the first spawn) has its own: u4 mask, 0x2 position at scale 0.0005, 0x1 quaternion of 32-bit components, 0x4 s8, 0x8 flag (checked as a control object). `Flag` and objectives have theirs too, in no recording yet and without a reader.
  6. Widths come from template values: `magSize` + 1, `numOfMag` + 1, `setNumberOfGears` (1 when not set), `maxHitPoints` when `hasArmor` is 1.
- `tools/bfnet.py` `descriptors` applies these rules to any template. For example the T34-85 is a body, an engine, four springs, turret, gun base, gun and coaxial MG, and a second ghost with its MG seat; the list exists for every vehicle, soldier and kit of the three mods.
- **Vehicle** (checked on 1,474 updates of the three tanks the player entered; first positions within 0.03–1.2 m of each object's `CreateObject` position):
  - Body (`SimpleObjectNetworkable`): u11 mask. 0x2 position, compressed vector, scale 0.0005. 0x1 rotation, quaternion. Only with `hasMobilePhysics`: 0x4 velocity and 0x8 angular velocity, scale 0.001; 0x20 and 0x40 their accelerations, 0x100 friction, 0x200 angular friction, scale 0.0001; 0x80 sleeping flag. Only with armor: 0x10 **hit points** (checked: tanks fall from 100 to 0, stationary MGs start at 45). 0x400 u2.
  - Engine (`EngineNetworkable`): u10 mask. 0x1, 0x2, 0x4 flags. 0x8 gear, range 0 – the template's number of gears. 0x10, 0x20, 0x40 16-bit signed floats times template limits. 0x80, 0x100, 0x200 12-bit signed floats × 1.25. Then always a u32 that rises by one per update. Meaning, from the values of driven vehicles in the recording and the Mac client: 0x1 the engine runs (someone drives), 0x10 throttle, 0x20 and 0x100 steer (tracked vehicles; 0 on cars), 0x80 engine state, 0x200 load ([gearbox](vehicles.md#gearbox-cars-tanks-partly-verified)), each 0.8 × the value before scaling; 0x2, 0x4 and 0x40 always 0.
  - Then the other properties. At rest they are all-zero masks: 22 bits on the tanks, 11 on the Hanomag.
  - Rotational bundle: u7 mask, then a 16-bit signed float per set bit (angles ×180, speeds, the last ×41); 0x7FFF reads as 0.0.
  - Spring: u1, then when set position and error, compressed vectors with their own widths (12, 10, 8 bits for modes 1–3), scale 0.002, relative to zero (unverified: never set in the recording).
  - Weapon: u2 mask, 0x1 rounds in the magazine, 0x2 magazines, each sent plus one (−1 means no limit). The magazines include the loaded one, also when it is empty (a tank's guns are always at 1 in the recordings; a clip goes from 0 rounds, 4 magazines to 8, 3 when reloaded). **Never send 0 or, for a weapon without a limit of rounds, −1 where `numOfMag` is not:** the client resizes its list of magazines to it, and with none left the next shot makes no projectile and the original client crashes (2026-12-26, a tank's gun).
- **Projectile** (grenades; the three objects `CreateMultipleObjects` makes at each spawn): u8 mask. 0x2 position and 0x10 target, compressed vectors at scale 0.01 relative to the player. 0x1 rotation, quaternion with **12-bit** components. 0x4 ended, 0x8 detonated. 0x20 u4 sequence, 0x40 u8 player, 0x80 u2 team. **Checked:** 881 updates read exactly their length. Both grenades that killed the player land within 2 and 4.6 m of the death positions in the server log. Every projectile whose template names a networkable info is one: grenades, landmines, explosive packs, floating mines. A client never makes them itself (`FireArms::createProjectile`): the original's server makes a few ready for each weapon (`initProjectilePool`: its rounds plus one at most) and wakes the next with each throw (ended 0, sequence + 1), tells place and rotation nearly every tick, and at the end ended 1 with detonated 1 for an explosion. Our server makes one object a throw and removes it 2 s after its end; that the original's client draws those is **unverified**. **A scout's camera** (`BinocularsProjectile`, `damageType 3`) is one too, by the client's code: with player, team, place, view and target, not ended. The client announces it with every update, so we send one, whole (tried with the original client).
- **Control point:** u2 mask, 0x1 the owning team (4-bit signed), 0x2 enabled. The four Berlin flags' 13 updates fit.
- **Kit:** u4 mask, 0x1 position (full vector), 0x2 owning player plus one (range 0–256, 9 bits), 0x4 enabled, 0x8 team plus one (range 0–8, 4 bits); 114 bits with all set, as in the recording.
- **Player** (`BFPlayer`; its networkable id is a u16 of the server's `CreatePlayer` event, 1 here): u24 mask, then by bit; ranges are `readUnsigned(min, max)`. 0x2 the **spawn group** asked for (range 0–127; 0 until a `SpawnRequest` and again on spawning). 0x4 flag. 0x8 **deaths**, 0x10 **kills** (Mac client `BFPlayer::setNetUpdate`), 0x20–0x100 three more counters, 0x200 flag attacks, 0x400 **teamkills** (each range 0–255). 0x800 **score**, s16. 0x1000 calls for a medic. 0x4000 the **trigger** and 0x8000 the alternate trigger, held (Mac client `GameServer::checkPlayerTriggers`; 0x4000 toggles in bursts in the recording): we send both, and our client shows the shots of guns without a limit of rounds by the first. 0x10000 range 0–1023, small changing values: **ping** (what the Mac client's scoreboard shows). 0x2000 **respawn countdown**, range 0–127, falling 20 → 0 by seconds. 0x40000 range 0–18 and a flag. 0x80000–0x400000 ranges 0–255. 0x800000 **kit**, equal to each `SpawnRequest`'s kit. Then always a flag: connected (Mac client `setIsConnected`; 1 throughout the recording). Bold names are matched against the events and the server log: +2 score per flag attack, −2 and a teamkill per grenade suicide.
- **Score manager** (`ScoreManager`; the second id of `DataBaseComplete`, 514): u24 mask. Bits 0–10 are team 1 and 11–21 team 2, each a signed 18-bit value: +0 deaths, +1 kills, +6 flag attacks, +7 teamkills, +8 score, +9 **tickets**, +10 rounds won (+2–+5 open). Bits 22 and 23 are signed 3-bit values set at round end. Team 1 started at 160 tickets and team 2 at 200, falling by one every ~6 s; the log's `roundInit` says 160 for both, so which team is which is open.
- **Spawn manager** (`BFSpawnPointManager`; the first id of `DataBaseComplete`, 513): a mask with one bit per spawn group of the level (24 on Berlin, fitted from the update length), then per set bit u4 team, an active flag, and the middle of the group's points as bytes: 255 × position / map width, cut off. Bits go by **group number**, lowest first, not by the scripts' order (Mac client, a sorted map; Berlin's 24 groups come out equal to the recording's). A group without points keeps its `groupTeam` and is not active.
- `bfnet.py` assigns components to networkable ids from the events (`track_classes`). Given the game's folder, `SetLevel` loads the level's templates and every `CreateObject` gets its lists. Without it only the ids an event names are read: `CreatePlayer` player, `DataBaseComplete` spawn and score managers, `SetDefaultVehicle` soldier, `HandlePickup` kit, `CreateMultipleObjects` projectiles.
- **C++ (`engine/replica.*`):** component lists, every section and event above, read and written from one description of each layout. All 40,353 payloads of the recording decode, control states included, and written again give the same bytes; the exceptions are padding bits (2 packets) and the last bit of 32-bit quaternions and near-zero delta vectors (5,664 packets, values within 0.00005). The lists of all 12,425 templates of the three mods equal `bfnet.py`'s.
- First body positions fall within 0.1 m of the object's `CreateObject` position (1.14 m for four, which settled first).
- In the 2026-11-13 recording, 45 networkable ids received updates: id 1 every few ticks, 513 and 514 rarely, the level's vehicles (519–535, 544) the most (up to 1,726 updates for a driven tank), grenades (546–548, 555–557) in short bursts, and the player's soldier only 116 times, since its state travels in the control object state.

### Game events

From the Mac client's `GameEvent::initEvents` (id → class) and each class's `deSerialize`, implemented in `bfnet.py` `EVENTS`. With them every data packet of the 2026-11-13 recording decodes to its last byte (24,233 client, 16,120 server), events followed by ghosts included. Fields read with `readUnsigned(min, max)` use the smallest n with 2ⁿ − 1 ≥ max − min + 1 bits (`ScoreMsg` kind: 4 bits; `ConnectionType`: 3).

"Seen" marks the meanings matched against the server's XML event log of the same session; the rest are names and layouts only.

| Id | Event | Fields | Seen |
|---|---|---|---|
| 2 | Ack | u32 | client, after loading: the checksum of what it loaded ([Joining an original server](#joining-an-original-server)) |
| 4 | Simulation | flag, f32 | once after joining |
| 5 | CreateMultipleObjects | u32 template, u16 first networkable id, u4 count | with every spawn (the kit's weapons) |
| 6 | DestroyObject | u16 networkable id | wrecks removed, round end |
| 7 | CreateObject | u32 template, u16 networkable id, flag; when set position and rotation (full vectors) | yes: the log's vehicle positions match to the centimetre |
| 8 | CreatePlayer | u3 team, u4 spawn group, flag remote, u8 player, 4 × u16 (player object, what it controls: soldier or camera, its camera, its kit or 0), flag bot, 32-byte name | client sends its name; the server answers with remote 0, which makes that client take the player for its own. Others' (remote 1): from the decompiled programs, in no recording |
| 9 | SetDefaultVehicle | u8 player, u16 networkable id | the player's soldier at each spawn |
| 10 | SetVehicle | u8 player, u16 networkable id | yes: entering a vehicle |
| 11 | ExitVehicle | flag (1 on death), u8 player | yes |
| 12 | DestroyPlayer | u8 player | |
| 13 | SetPlayerName | u8 length, name, u8 | |
| 15 | ConnectionType | range 0–6 | client: 0 at join, 5 later |
| 16 | UpdateRate | u8 | |
| 17 | CreatePlayerAck | u8 player | |
| 19 | Map | flag, u8 and u8 lengths, u8 game mode, two strings | the server's map list (level, mod), one event each. Modes: 1 CTF, 2 conquest (recorded), 3 TDM, 4 co-op, 5 objective |
| 20 | Challenge | 10 bytes (9 random letters and NUL), s32 product, u8 length + mod name, 8 bytes | with ServerInfo, the server's first events. Product: −1 for bf1942 (recorded); 713 XPack1, 783 XPack2: the client has to prove that expansion's key too, or it leaves with reason 11 (decompiled) |
| 21 | ChallengeResponse | 73 bytes (begins with the CD-key hash in hex), 3 × u32, s32, 32 bytes, flag | client's answer; the two first u32 are checks ([Joining an original server](#joining-an-original-server)) |
| 22 | GameRules | f32, flag, flag, f32 (conquest, co-op: ticket ratio; TDM, CTF: score limit), u32 round time (s), u32 time gone (s), flag | each round |
| 23 | WelcomeMsg | u8 length, text, s8 | |
| 24 | ResetMap | u32: highest object id kept; new objects are numbered from the next on | new round |
| 25 | CheckSum | u8 n, n bits, u8 m, m bits, u32 | |
| 26 / 27 | ServerInfo / ServerInfo2 | three strings (game, mod, game) / server name | at join |
| 30 | FlagHolder | flag, u8 | |
| 35 | HandlePickup | u8 player, u16 networkable id | the kit at each spawn |
| 36 | GameStatus | u8 status (5: 5 bytes and a string follow) | 3 before a round, 1 playing, 2 round over; 5 [on to another level](#another-level): the reconnect password (4 characters, NUL) and the next level's mod |
| 37 | ControlPointCaptured | u8, u8 | |
| 38 | ReqScoutCamera | u8 player, u16 camera | the client's code; it has already changed its view when it says so, and our server ignores it |
| 39 | SpecialGame | range 0–3 | 0: the sound of ammunition taken on (bursts every half second at a depot); 1: mark the crosshair, a hit, which the original's server tells in the control object state instead (client and server code) |
| 40 | ChatFragment | flag; when set three flags, u8 player unless the second flag, u8 channel; then u4 length and text | |
| 41 | TimerSync | u32 round time, u32 time gone (s) | every 10 s |
| 42 | ScoreMsg | kind (range 0–10), u8 player; kinds 3 and 6 add u8 victim, u32 weapon (a template's number), u8 (its meaning open; the client does not read it) | 0 = flag captured, 1 = attack, 2 = defence, 3 = kill, 4 = death, 5 = death without a message, 6 = team kill, 7 = spawn, 8 = objective, 9 = own objective (names from the server's event log) |
| 43 | PBFragment | flag; when set u32, u16 part, u16 length, data (PunkBuster) | |
| 47 | SpawnRequest | u8 spawn group (0 takes the request back), u8 kit | yes: kits 2, 0, 3, 2, 1 were AT, Scout, Medic, AT, Assault |
| 48–50 | StatsKills / Shots / Hits | u8 player, u8 count, 10 × (u32, u16) | round end |
| 51 | Suicide | none | |
| 52 / 53 | DataBaseComplete / Ack | u16, u16 / none | at join |
| 54 | SetLevel | 64-byte level path, 64-byte game mode file, u8, u8, u16, u8, u16, u16, u8, u32, u32 | `bf1942/levels/berlin/`, `conquest.con`. Recorded 10, 50, 300, 211, 80, 100, 2, 300, 2: the third is the name-tag distance, the fifth and sixth the sides' tickets as the scripts say them, the last the game mode; the others are open |
| 55 | SessionId | 64 bytes (`_ClientID_<n>`) | |
| 57 | SetTeam | u8 team, u8 player | not recorded (Mac client, Linux server); the retail client's request read so by our server |
| 58 | RadioMessage | u16 message ([hud.md](hud.md#radio-menu-menuradiomenu-a-memefile)), flag to the team (else to those near), u8 sender | yes |
| 59 | TriggerObjectSpawner | u8 | |
| 60 | HitFromPos | u3 side, u8 strength | to a player who is hit (server `_giveDamage`, by reading): where from, seen by its soldier, or by the vehicle for each of its crew, in eighths: 0 ahead, 1–3 right, 4 behind, 5–7 left; damage / all hit points × 255. The client's screen shows it. Ours: the shooter's place for shots, the blast's for explosions (which place the original takes, and the edges between the sides, are unverified); none for falls and crashes |
| 61 | RemoteCommand | 9 bytes, 64 bytes | |
| 62 | ChangeKit | u8 | |

Ids 3 (Debug, s32) and 18 (Vote) are registered too. Networkable ids of the level's objects and vehicles start above 512; the template numbers follow the load order ([conscript.md](conscript.md#what-the-engine-loads-by-itself); on Berlin 1741 the Soviet soldier, 2544 the Hanomag, 2827 the Panzer IV, 2949 the T34-85, 2982 the T34). The player's own vehicle is not among the ghost entries while driven (its position comes in the control object), and the engine's gear field of the other tanks stayed at 1 on this recording (bots hardly drove them).

A second client with the same CD key gets 20 packets of handshake and no more until the server restarts (confirmed).

### Joining an original server

Our client on `BF1942_w32ded.exe` 1.61 (**verified** live on Berlin, 2026-12-26: joins, spawns, walks, shoots, reads tickets and vehicles; with `obf_server --connect` and with the window). What the server asks (Linux server, by reading, and the recordings):

| Step | Check | Ours |
|---|---|---|
| ChallengeResponse, first u32 | the challenge's first four bytes (little-endian) XOR the CRC-32 of the released `BF1942.exe`, a constant in the server: 0xa14aac64, which is that of the unpatched executable in the maintainer's install. Wrong or missing: disconnected, reason 27 | sent |
| ChallengeResponse, second u32 | the same with the CRC-32 of `Archives/Objects.rfa` (matches the install's); the server does not compare it | 0 |
| ChallengeResponse, first string | proof of the CD key, 72 characters: the MD5 of the key as the registry has it (with its dashes), a random number r in 8 hex digits, and the MD5 of key, r mod 65535 in decimal and the challenge's 9 letters. **Checked** against a recording of the original client. Not looked at when the server is in LAN mode (`game.serverInternet 0`). In internet mode a shorter one is "Bad CD Key"; the server passes the proof to GameSpy's key server and takes the player when none answers (`gcd_authenticate_user`, `gcd_think`, by reading) | sent when a key is found (`engine/cdkey.*`), else empty. An expansion's server asks for that one's key too: not sent |
| Ack | the challenge's first four bytes XOR 0x61314213 XOR the content checksum, compared with `game.serverContentCheck` 1 or 2. With 0 any value does, but the event has to come before DatabaseCompleteAck, or: disconnected, reason 27 | 0: **`serverContentCheck 0` only** |
| SpawnRequest | a real spawn group; our "anywhere", 127, is ignored | one of our side's active groups, from the spawn manager's state |

- CRC-32 here is polynomial 0x04C11DB7, high bit first, start and end inverted (the form bzip2 uses).
- **Content checksum** (not implemented): the CRC of two numbers, high byte first: the checksum of the textures loaded, and that of every script read, each followed by a line feed, from the level's `Init.con` to `ScoreManagerSettings.con`, `/ai/` folders left out. By reading the Mac client and Linux server; which textures count, and in what order, is open, so the recorded value of Berlin is not reproduced yet.
- A soldier's position there is 1 m above its feet, standing, crouched or prone (**checked**: standing still on two levels the difference is 1.00 m). Eyes: `setPoseCameraPos` in `CommonSoldierData.inc` (0.65 / 0.12 / −0.7 m) above that position, so 1.65, 1.12 and 0.30 m over the feet; a swimmer's position is held 0.4 m under the water, the eyes 0.25 m above it (Mac client `BFSoldier::handleUpdate`, `updateSwimming`). Ours is at the feet; `engine/netgame.cpp` turns one into the other both ways.
- Our own soldier's prediction against the original server, average of the corrections: 0.01–0.05 m running, sideways, back, crouched and prone; 0.15 m in a steady turn (the original's direction follows the view two actions late, ours at once); 0.12–0.19 m jumping; up to 1.5 m for a moment at obstacles, where each side slides its own way. The rules are in [vehicles.md](vehicles.md#soldiers-on-foot-implemented-unverified).
- Tried live: Berlin and El Alamein, driving a T34 and an M10, a Spitfire's take-off, a new round (it reloads, spawns and drives again); Midway, a Fletcher and an LCVP; Kharkov, Stalingrad and Guadalcanal on foot (server under Wine, 2026-12-28); over the internet, two visits to one empty community server with the installed game's CD key (2026-12-31). Not tried: other people there.
- Someone standing still turns the spine before the body: the state's horizontal look (0x8) goes to ±1 at 60° (three links of 20°, `setTurnLeftRightAngle`), counted to the left, and the body follows from 0.7 on. Where he looks is the body yaw − 60° × the field (**checked** 2027-01-02, a client of ours on the original server, and on its bots' shots). Until then our client read the body alone and turned people on original servers back. Our server turns the whole body and leaves the field at 0.

### Our networked game

`engine/netgame.*` on top of the transport and the payloads; **ours** unless marked; played on with the original client too ([test-original-client.md](../guides/test-original-client.md)).

- **Joining**, in the recorded order: server ServerInfo, ServerInfo2, Challenge; client ConnectionType 0, CreatePlayer, ChallengeResponse (empty; the server does not check it yet); server SetLevel, SessionId, Map, CreateObject for every player's camera (at `game.setBeforeSpawnCameraPosition`), flag, vehicle, soldier and kit, CreatePlayer for every place (others' followed by ScoreMsg 7 if alive, SetTeam and SetVehicle), DataBaseComplete (513, 514), GameStatus 3 (in a round's first tick), WelcomeMsg, GameRules, GameStatus 1, TimerSync; client CreatePlayerAck, DatabaseCompleteAck, ConnectionType 5; server Simulation, and object updates begin.
- **Ids:** player n has 1 + 2n and its camera 2 + 2n; 513 spawns, 514 score, objects from 515 on, each followed by those of its seats and weapons. They run on through the round, as recorded, and start again behind the flags' in the next.
- **Object updates**, 30 a second: the fields that changed since they were last sent to that client, or were in a lost packet. Order: ticks since the last update over 1 + distance / 50 m, until 1,000 bytes. An object's updates start once its CreateObject is known to have arrived. Control states are always whole (no *delta*) and begin with the client's first action. A soldier's holds all 14 fields, as recorded: without the acceleration (0x200) the original client takes the upper body's animation from the server too and starts it over with every packet. **A vehicle's** is whole too, with the fields of the 4,843 recorded ones: body 0x7ff, engine 0x3ff, each spring 0x1, weapons 0x3, and the turning parts' angles with their speeds (of 16 × `setMaxSpeed`; the original sends the moving axis only, we all three), or the original client stops the turret with every packet. Body acceleration: gravity (−14.73) and −0.08 × the velocity; friction: what the wheels do to the velocity; sleeping 0. Spring position: the wheel's place in its part, compression included; its error: the compression, downwards in world axes. Our friction is what the last step did to the velocity, for vehicles on springs only: wings, floats and propellers push as acceleration inside the step (Mac client), so the client works those out itself. **Angular friction** is the mean of place × friction over the wheels' contacts, before the inertia divides it (Mac client; on the recording the yaw speed changes by 0.060 × it a second, r² 0.93, which is the client's inertia (width² + length²) / 3 of a tank's hull, and its level part is friction × 0.56 m, the height of the origin). Ours: friction at the wheels' height, and the last step's change of yaw speed × that inertia. Angular acceleration stays 0, as in 92 % of the recorded states. Compared with the recording on driven tanks; cars, half-tracks, aircraft, landing craft and ships only read back whole with `bfnet.py` (15 kinds, no recording of them). Not yet tried with an original client. Others see angles only, and springs never.
- **Limits of the original kept:** at most 250 bytes of events a packet, as its server sends. Its client reads a payload into a fixed buffer of 1,024 bytes (both decompiled; recorded packets are under 600 bytes).
- **Reporting while loading:** a client with nothing to send pings within 200 ms of receiving data, or the server, 30 packets ahead, would stop. The original client does so too: it pings at once on receiving data if its last ping is some 0.2 s old (recorded).
- **Actions:** the client repeats every action the server has not reported applied, 15 at most; the server applies one a tick, two when more than four wait.
- **Changing sides:** the client sends SetTeam with the side and, for the player, whatever was in memory (it never sets it), and its menu lets it ask once only: `AllowTeamChange` counts up from 0 and nothing found puts it back; the server takes the player from the connection, a side of 0 or autobalance on meaning the one with fewer people for the ratio, tells everyone SetTeam (side, player) and kills the player if alive and the side is new, without a killer, so the side they joined pays the ticket (Mac client `GameClient::setTeam`, `GameServer::setTeam`). Ours does the same, for the seven changes at a time that radio messages are limited to, and has a bot of that side swap over (`Game::change_side`); the sides stay for the next round. Checked with the original client (2026-12-31, El Alamein).
- **Dying:** killed by an enemy ScoreMsg 3 (killer, victim, weapon) and 5, by its own side 6 and 4, by nobody 4 (server `_giveDamage`, `killPlayer`; only the last is in the recording); then ExitVehicle 1, riding or not, and SetDefaultVehicle to the camera. A vehicle's crew gets the same, and there the body stays part of the vehicle in the client (Mac client `PlayerControlObject::exitPlayer`; ExitVehicle 0, `exit`, takes it out): destroying the vehicle removes the body too, and a DestroyObject for an object the client no longer has crashes it (crash dump, 2026-12-26). So the bodies of those who died aboard are destroyed before their vehicle. **Spawning**, with the next wave after SpawnRequest: the old body and kit go, CreateObject soldier, SetDefaultVehicle, ScoreMsg 7, CreateObject kit, HandlePickup. **Round over**, as recorded twice: GameStatus 2; ScoreMsg 4, ExitVehicle 1 and SetDefaultVehicle for everyone alive; DestroyObject for all but flags and cameras; the tick stands still (ours runs on). **A new round**, 10 s later: GameStatus 3, GameRules, ResetMap with the last flag's id, in a packet without object updates; once ResetMap has arrived, updates again from tick 0, and CreateObject for the vehicles. Creations of the old round still waiting to be sent then go out first and must not count for the new objects under the same numbers. Players, cameras and flags are not sent again, there is no SetLevel, and the numbers of the client's actions run on. Repeating the joining sequence instead made an original client fall silent (2026-12-24). Ours sends GameStatus 1 at once.
- **Radio:** a client's RadioMessage goes on to those the original's server would send it to, not back to the sender. Ours drops numbers that name no message or no control point of the level (the original client looks the point up unchecked), a wrong team flag, the dead, and what is over the limit of seven.
- **The window's game** (`Game::show`, `Follower`): built from the level like the server's, it decides nothing. Others' soldiers go on at the speed last told and are moved 0.3 of the way to each new place (all of it over 3 m), vehicles 0.4 (over 5 m); shots are made from the rounds that go. A vehicle shows once its hit points have come: when its first update is lost, its position may come first.
- **Prediction:** one's own soldier walks, aims and fires at once. Each action tells of the 1/30 s just gone; the client keeps where it was after each and compares when the server reports that action applied: a fifth of the difference is made up at a time, all of it over 2 m. Over 120 ms and 5 % loss it is 0.02-0.1 m off on most levels. Rounds, weapon and posture give way when the server has disagreed for half a second.
- **Check:** `obf_sim <BF1942_DIR> <mod> <level> --net 5 --sim 55` (in 10 s nobody gets to spawn). Two clients, 60 ms each way, 5 % lost; after 3 s at rest names, teams, scores, hit points, places, weapons, rounds, animation names, turret angles, flags and tickets must equal the game's, within what the format holds (a heading near 180° is up to 0.6° off in a 16-bit quaternion). Half-way a new round begins, as people spawn, so that creations are still waiting to be sent (before 2026-12-25 it missed updates of objects the client did not have). The first client also runs a window's game (below), whose soldiers and vehicles must be where the server's are. At the end both send radio messages, which must reach exactly who should hear them. Both are equal on the 78 levels of the three mods (2026-12-28). A ship aground may be 0.7 m off: the bottom pushes it along at up to 4 m/s, which its velocity does not tell. A run that ends on a spawn wave (`--sim 40`) reports the player who has just spawned. Before the new round was sent as the original does, one to three things of the window's game stood 0.3-1.1 m off on 7 levels, others at other lengths; not explained, so it may come back.

Measured on the 2026-11-13 recording for it:

- On foot a soldier turns 5.99° per unit of `MouseLookX` (right is positive heading) while walking and half of that standing still, upright, crouched or lying (**checked** 2027-01-02 on the original server, by turning a client of ours both ways; not seen: swimming, falling, on a ladder). Ours turned the full 5.99° always until then: a v0.8.1 client and a newer server, or the other way round, disagree on the view of someone who stands and turns. A unit of `MouseLookY` moves the soldier's look field (0x10) by 0.0262, 1/38 of its range. The range as ±85° fits grenades thrown there at 0, 0.12 and 0.24 of it (they left at about 0°, 9° and 21°); steeper is **unverified**.
- Rotations are the conjugate of the usual active quaternion: checked with soldiers' run directions and with the vehicles' `CreateObject` angles.
- Speeds on foot: [vehicles.md](vehicles.md#measured-on-the-original).
- Animation state numbers follow the order in which `AnimationStateMachine.createState`, `copyState` and `copyState2` make them. A copy takes a number only when its name is new and at least one of its animations exists. A state's animations are two, third and first person; one whose only file is a first-person one (its path holds `1p`) has an empty third-person place, so its copies look for their first-person file (server `copyState`, `addAnimation`). **Checked:** 1,395 states in bf1942, and in all 1,304 whole states of the recorded soldier the weapon in the state's name is the one in hand.

### Another level

The original's server plays each level of its map list `serverNumberOfRounds` times, then goes on to the next and round again (server `gameStatusEndGame`, `nextLevelInMaplist`; client `handleGameEventManagerEvent`, `reconnectToServerUpdate`; read, not recorded):

1. It sends GameStatus 5 and closes every connection with reason 25.
2. It starts its own program anew, with the same reconnect password and as many places kept for those who bring it, for 180 s.
3. The client asks with type 9 packets until one of type 10 comes, for 180 s at most, starts its own program anew with that mod and joins with the reconnect password.

Ours (`obf_server --maplist <file> --rounds n`) loads the next level while the score shows and does not start anew: it sends GameStatus 5, closes the connections a second later and takes them again at once. It keeps no places, and its type 10 answer is the bare header, all the client looks at. Our window joins again by itself, also on reason 25 alone. Checked with our own clients and with the original (Kursk to Berlin, 2026-12-30): its window closes, a new one opens and it is back in 23 s, with the reconnect password.

## Next

- The download section; the meaning of the unlabelled event fields.
- Record a session with a second player (or a bot crew) in vehicles, to see springs, turrets and other vehicles in ghost updates.
- Record more sessions with the WSL relay (`tools/bfnet.py record`); this needs no elevation and works remotely. Wanted: two clients, aircraft, ships, a map change.
