#!/usr/bin/env python3
"""Battlefield 1942 game traffic (UDP game port): transport layer reader and a recording relay. Stdlib only.

Spec: docs/formats/network.md

Usage:
  bfnet.py record <listen_port> <server_ip> <server_port> <out.jsonl> <seconds>
      UDP relay: point the client at this machine (+joinServer <this ip>:<listen_port>); every datagram both
      ways is forwarded and logged as one JSON line {t, dir: c2s|s2c, client, hex}. The log holds the player's
      name and CD-key hash: keep it out of the repository.
  bfnet.py summary <in.jsonl>
      packets per direction and type, sequence gaps, acknowledgement mismatches, payload sections (stream manager
      mask), how many fully decoded payloads end in their last byte, game events by name, client frame / server tick
      range, ghost ids
  bfnet.py track <in.jsonl> [--from <s>] [--to <s>] [--csv]
      the player's control object, one row per server packet: t (s, relay time), server tick (30 Hz), x, y (up), z,
      horizontal speed (m/s over the last 0.5 s of ticks, same object; blank after a change), networkable id
      (soldier or vehicle). Without --csv a last line sums the rows: path, straight distance, mean and top speed.
  bfnet.py tickets <in.jsonl>
      each score manager update that changes a value: t, tick, team 1 and team 2 tickets, the changed fields
"""
import collections
import json
import math
import select
import socket
import struct
import sys
import time

DATA, CONNECT_REPLY, CONNECT_ACK, DISCONNECT, PING, PONG = 15, 2, 4, 5, 7, 8  # header types (CONNECT_*: one of each, unverified)


class BitReader:
    """Least-significant bit first, across bytes (the game payloads' order)."""

    def __init__(self, data, pos=0):
        self.data, self.pos = data, pos

    def left(self):
        return len(self.data) * 8 - self.pos

    def u(self, n):
        if n > self.left():
            raise ValueError("bit reader: past the end")
        v = 0
        for k in range(n):
            i = self.pos + k
            v |= ((self.data[i >> 3] >> (i & 7)) & 1) << k
        self.pos += n
        return v

    def s(self, n):
        """Sign bit, then an (n - 1)-bit magnitude."""
        neg = self.u(1)
        v = self.u(n - 1)
        return -v if neg else v

    def bytes(self, n):
        return bytes(self.u(8) for _ in range(n))

    def bits(self, n):
        """n raw bits as an int (fields whose length is counted in bits)."""
        return self.u(n)

    def vec(self):
        return tuple(struct.unpack("<f", self.u(32).to_bytes(4, "little"))[0] for _ in range(3))

    def ufloat(self, n):
        return self.u(n) / ((1 << n) - 1)

    def sfloat(self, n):
        return self.ufloat(n) * 2 - 1

    def quat(self, n=16):
        """Unit quaternion (x, y, z, w): sign of w, then x, y, z as n-bit signed floats."""
        neg = self.u(1)
        x, y, z = (self.sfloat(n) for _ in range(3))
        w = math.sqrt(max(0.0, 1 - min(1.0, x * x + y * y + z * z)))
        return (x, y, z, -w if neg else w)

    def cvec(self, scale, base):
        """Compressed vector: u2 mode; 0 = full vector, else base + scale x three signed integers."""
        mode = self.u(2)
        if mode == 0:
            return self.vec()
        if mode not in CVEC_BITS:
            raise ValueError(f"compressed vector: mode {mode} width unknown")
        return tuple(base[i] + scale * self.s(CVEC_BITS[mode]) for i in range(3))

    def string(self):
        """8-bit length, then that many 8-bit characters."""
        n = self.u(8)
        return bytes(self.u(8) for _ in range(n)).decode("latin-1")


def parse(d):
    """One datagram -> dict. Raises ValueError on a malformed packet."""
    if not d:
        raise ValueError("packet: empty")
    if d[0] == 1 and (len(d) < 3 or d[2] >> 4 == 1):  # header type 1, as engine/net.cpp
        return {"kind": "connect", "raw": d[1:]}  # 84-byte connection request; fields not decoded
    if d[0] != 0 or len(d) < 7:
        raise ValueError(f"packet: unknown first byte {d[0]} or too short")
    h = d[1] | d[2] << 8
    p = {"kind": "game", "seq": h & 63, "ack": (h >> 6) & 63, "type": h >> 12,
         "ackbits": int.from_bytes(d[3:7], "little")}
    if p["type"] == DATA:
        if len(d) < 9:
            raise ValueError("data packet: too short")
        n = d[7] | d[8] << 8
        if n != len(d) - 9:
            raise ValueError(f"data packet: length {n}, {len(d) - 9} bytes follow")
        p["payload"] = d[9:]
    elif p["type"] == PING:
        if len(d) != 13:
            raise ValueError("ping: not 13 bytes")
        p["time"], p["flag"] = int.from_bytes(d[8:12], "little"), d[12]
    elif p["type"] == PONG:
        if len(d) != 17:
            raise ValueError("pong: not 17 bytes")
        p["value"], p["echo"] = d[7], int.from_bytes(d[8:12], "little")
        p["time"], p["flag"] = int.from_bytes(d[12:16], "little"), d[16]
    else:
        p["rest"] = d[7:]
    return p


CVEC_BITS = {1: 20, 2: 16, 3: 12}  # compressed-vector mode -> bits per component, fitted from update lengths
BODY_KIT_BITS = 7  # SimpleObject field 0x10: range set by the object's weapon; 7 bits on Berlin's tanks and Hanomags
ANIM_STATE_BITS = 11  # range 0..states-1 of retail bf1942's animation state machine, from update lengths
MANAGERS = ("actions", "events", "ghosts", "downloads")  # stream manager ids 0..3, in packet order


def actions(r):
    """PlayerActionManager section: u4 count, then if any a signed 32-bit first frame, then per action six u12
    values and a u32 (meaning of the values open)."""
    n = r.u(4)
    first = r.s(32) if n else None
    return {"first": first, "actions": [([r.u(12) for _ in range(6)], r.u(32)) for _ in range(n)]}


def soldier(r, base):
    """BFSoldierNetworkable update: u14 mask, a flag, then the fields whose mask bit is set."""
    m = r.u(14)
    e = {"mask": m, "flag": r.u(1)}
    if m & 0x1:
        e["position"] = r.cvec(0.001, base)
    if m & 0x4:
        e["rotation"] = r.quat()
    if m & 0x2:
        e["velocity"] = r.cvec(0.001, base)
    for bit in (0x200, 0x400):
        if m & bit:
            e[hex(bit)] = r.cvec(0.0001, base)
    for bit in (0x8, 0x10):  # 16-bit signed floats scaled by template limits (raw value kept)
        if m & bit:
            e[hex(bit)] = r.sfloat(16)
    for bit in (0x20, 0x40):
        if m & bit:
            e[hex(bit)] = r.u(ANIM_STATE_BITS)
    if m & 0x1000:
        e["0x1000"] = r.u(16)
    if m & 0x80:
        raise ValueError("soldier: kit part field width unknown")
    if m & 0x100:
        e["0x100"] = r.u(32)
    if m & 0x800:
        e["state"] = r.u(15)
    if m & 0x2000:
        e["kit_state"] = r.u(1)
    return e


def body(r, base):
    """SimpleObjectNetworkable update (a vehicle's body): u11 mask, then the fields whose bit is set."""
    m = r.u(11)
    e = {"mask": m}
    if m & 0x2:
        e["position"] = r.cvec(0.0005, base)
    if m & 0x1:
        e["rotation"] = r.quat()
    for bit, scale in ((0x4, 0.001), (0x20, 0.0001), (0x8, 0.001), (0x40, 0.0001), (0x100, 0.0001), (0x200, 0.0001)):
        if m & bit:  # 0x4 velocity; the others are open
            e[hex(bit)] = r.cvec(scale, base)
    if m & 0x80:
        e["0x80"] = r.u(1)
    if m & 0x10:
        e["0x10"] = r.u(BODY_KIT_BITS)
    if m & 0x400:
        e["0x400"] = r.u(2)
    return e


def engine(r, gears=None):
    """EngineNetworkable update: u10 mask, fields by bit, then a u32 that rises by one per update."""
    m = r.u(10)
    e = {"mask": m}
    for bit in (0x1, 0x2, 0x4):
        if m & bit:
            e[hex(bit)] = r.u(1)
    if m & 0x8:
        if gears is None:
            raise ValueError("engine: gear width unknown")
        e["gear"] = r.u(_range_bits(0, gears))  # range 0..the engine template's number of gears
    for bit in (0x10, 0x20, 0x40):
        if m & bit:
            e[hex(bit)] = r.sfloat(16)  # times a template limit
    for bit in (0x80, 0x100, 0x200):
        if m & bit:
            e[hex(bit)] = r.sfloat(12) * 1.25
    e["sequence"] = r.u(32)
    return e


def bundle(r):
    """RotationalBundleNetworkable update: u7 mask, then a 16-bit signed float per set bit (angles x180, speeds,
    the last x41; raw value kept)."""
    m = r.u(7)
    e = {"mask": m}
    for i in range(7):
        if m & (1 << i):
            e[hex(1 << i)] = r.sfloat(16)
    return e


def firearm(r, mag, mags):
    """FireArmsNetworkable update: u2 mask; 0x1 range 0..magSize+1, 0x2 range 0..numOfMag+1 (template values)."""
    m = r.u(2)
    e = {"mask": m}
    if m & 0x1:
        e["ammo"] = r.u(_range_bits(0, mag + 1))
    if m & 0x2:
        e["mags"] = r.u(_range_bits(0, mags + 1))
    return e


def spring(r):
    """SpringNetworkable update: u1; when set, two vectors in the 'high' compression table (widths unknown)."""
    if r.u(1):
        raise ValueError("spring: high-compressed vectors not decoded")
    return {"mask": 0}


# Component lists ("descriptors") of objects seen on Berlin, built by hand from their templates with the rules in
# network.md: tree order, sub-PlayerControlObjects excluded (own ghost), one entry per networked instance except
# rotational bundles with the same controls and limits, which count once; widths from template values (body 0x10
# fitted).
# shortcut: hand-written per object type; build them from the templates when the engine needs them (E1).
LAYOUTS = {
    "t34-85": [("body", 7), ("engine", 5), ("spring",), ("spring",), ("spring",), ("spring",), ("bundle",), ("bundle",),
               ("firearm", 30, 1), ("firearm", 400, 1)],
    "hanomag": [("body", 7), ("engine", 4), ("spring",), ("spring",), ("spring",), ("spring",), ("bundle",)],
    "stationary_mg": [("body", 5), ("bundle",), ("bundle",)],
    "vehicle_mg_seat": [("bundle",), ("bundle",), ("firearm", 500, 1)],
}


def composite(r, base, layout):
    """Read an object's update as the components of a LAYOUTS entry, in order."""
    global BODY_KIT_BITS
    out = []
    for c in LAYOUTS[layout]:
        if c[0] == "body":
            BODY_KIT_BITS = c[1]
            out.append(("body", body(r, base)))
        elif c[0] == "engine":
            out.append(("engine", engine(r, c[1])))
        elif c[0] == "spring":
            out.append(("spring", spring(r)))
        elif c[0] == "bundle":
            out.append(("bundle", bundle(r)))
        else:
            out.append(("firearm", firearm(r, c[1], c[2])))
    return {"layout": layout, "components": out}


def vehicle(r, base, end):
    """A vehicle's update: body, engine, then the other components (springs, turrets, weapons; not decoded)."""
    e = {"body": body(r, base), "engine": engine(r)}
    e["rest_bits"] = end - r.pos
    if e["rest_bits"] < 0:
        raise ValueError("vehicle update: read past its length")
    return e


def control_point(r, base):
    """ControlPointNetworkable update: u2 mask; 0x1 a 4-bit signed value, 0x2 a flag."""
    m = r.u(2)
    e = {"mask": m}
    if m & 0x1:
        e["value"] = r.s(4)
    if m & 0x2:
        e["flag"] = r.u(1)
    return e


def kit(r, base):
    """KitNetworkable update: u4 mask; 0x1 position (full vector), 0x2 range 0-256, 0x4 flag, 0x8 range 0-8."""
    m = r.u(4)
    e = {"mask": m}
    if m & 0x1:
        e["position"] = r.vec()
    if m & 0x2:
        e["0x2"] = r.u(_range_bits(0, 0x100))
    if m & 0x4:
        e["0x4"] = r.u(1)
    if m & 0x8:
        e["0x8"] = r.u(_range_bits(0, 8))
    return e


def projectile(r, base):
    """ProjectileNetworkable update: u8 mask; position and velocity at scale 0.01, a 12-bit quaternion."""
    m = r.u(8)
    e = {"mask": m}
    if m & 0x2:
        e["position"] = r.cvec(0.01, base)
    if m & 0x1:
        e["rotation"] = r.quat(12)
    for bit in (0x4, 0x8):
        if m & bit:
            e[hex(bit)] = r.u(1)
    if m & 0x10:
        e["velocity"] = r.cvec(0.01, base)
    for bit, n in ((0x20, 4), (0x40, 8), (0x80, 2)):
        if m & bit:
            e[hex(bit)] = r.u(n)
    return e


def player(r, base):
    """BFPlayer update: u24 mask, ranged fields by bit, then always a flag. Names are those matched against the
    recording's events and server log; the others keep their bit."""
    m = r.u(24)
    e = {"mask": m}
    byte = _range_bits(0, 0xff)
    if m & 0x2:
        e["team"] = r.u(_range_bits(0, 0x7f))  # set while choosing a spawn, cleared on spawning
    if m & 0x4:
        e["0x4"] = r.u(1)
    for bit, name in ((0x8, "deaths"), (0x10, "0x10"), (0x20, "0x20"), (0x40, "0x40"), (0x80, "0x80"), (0x100, "0x100"),
                      (0x200, "flag_attacks"), (0x400, "teamkills")):
        if m & bit:
            e[name] = r.u(byte)
    if m & 0x800:
        e["score"] = r.s(16)
    for bit, name in ((0x1000, "0x1000"), (0x4000, "firing"), (0x8000, "0x8000")):
        if m & bit:
            e[name] = r.u(1)
    if m & 0x10000:
        e["ping"] = r.u(_range_bits(0, 0x3ff))  # unverified name
    if m & 0x2000:
        e["spawn_countdown"] = r.u(_range_bits(0, 0x7f))
    if m & 0x40000:
        e["0x40000"] = (r.u(_range_bits(0, 0x12)), r.u(1))
    for bit, name in ((0x80000, "0x80000"), (0x100000, "0x100000"), (0x200000, "0x200000"), (0x400000, "0x400000"),
                      (0x800000, "kit")):
        if m & bit:
            e[name] = r.u(byte)
    e["flag"] = r.u(1)
    return e


TEAM_FIELDS = {0: "deaths", 6: "flag_attacks", 7: "teamkills", 8: "score", 9: "tickets", 10: "rounds_won"}


def score_manager(r, base):
    """ScoreManager update: u24 mask; bits 0-10 team 1 and 11-21 team 2 (signed 18-bit each), 22 and 23 signed
    3-bit round-end values."""
    m = r.u(24)
    e = {"mask": m, "teams": [{}, {}]}
    for i in range(22):
        if m & (1 << i):
            e["teams"][i // 11][TEAM_FIELDS.get(i % 11, str(i % 11))] = r.s(18)
    for i in (22, 23):
        if m & (1 << i):
            e[str(i)] = r.s(3)
    return e


def spawn_manager(r, groups):
    """BFSpawnPointManager update: a mask with one bit per spawn group of the level, then per set bit u4 team, a
    flag (active), and the group's x / 8 and z / 8 as bytes."""
    m = r.u(groups)
    return {"mask": m, "groups": {i: {"team": r.u(4), "active": r.u(1), "x8": r.u(8), "z8": r.u(8)}
                                  for i in range(groups) if m & (1 << i)}}


def spawn_groups(data, start, bits):
    """The spawn manager's group count, found as the mask width that makes an update end exactly at its length."""
    for n in range(1, 65):
        r = BitReader(data, start)
        try:
            spawn_manager(r, n)
        except ValueError:
            continue
        if r.pos == start + bits:
            return n
    raise ValueError("spawn manager: no group count fits")


GHOST_READERS = {"player": player, "score_manager": score_manager, "soldier": soldier, "vehicle": None, "control_point": control_point, "kit": kit,
                 "projectile": projectile}


def classify(classes, nid, data, start, bits, base):
    """Give an object no event named a class from its update: a LAYOUTS entry that reads it exactly (with the body,
    if it has a position, within 5 m of the CreateObject position); else a vehicle when it decodes as body and engine
    near that position; else a control point when it is 7 bits or less and fits."""
    created = classes.get("created", {}).get(nid)
    for name in LAYOUTS:
        r = BitReader(data, start)
        try:
            u = composite(r, base, name)
        except ValueError:
            continue
        body_ = next((c for k, c in u["components"] if k == "body"), None)
        near = created is not None and body_ and "position" in body_ and math.dist(body_["position"], created) < 5
        known = classes.get(nid) == "vehicle"  # an event already said so: the exact fit is enough
        if r.pos == start + bits and (near or known or body_ is None or "position" not in body_):
            classes[nid] = ("layout", name)
            return
    if created is not None:
        try:
            v = vehicle(BitReader(data, start), base, start + bits)
            if "position" in v["body"] and math.dist(v["body"]["position"], created) < 5:
                classes[nid] = "vehicle"
                return
        except ValueError:
            pass
    if bits <= 7:  # shortcut: only flags are this small so far
        r = BitReader(data, start)
        try:
            control_point(r, base)
            if r.pos == start + bits:
                classes[nid] = "control_point"
        except ValueError:
            pass


def ghosts(r, classes=None):
    """GhostManager section: u32 server tick, u8 entry count, a flag, the player's control object state when the
    flag is set, then the entries. Each entry is a u2 kind and a u16 networkable id; kind 1 carries a flag and an
    u11 bit length of its update (skipped here), kind 3 removes the ghost, kind 2 is an error."""
    g = {"tick": r.u(32), "entries": []}
    n, has_control = r.u(8), r.u(1)
    base = (0.0, 0.0, 0.0)  # the stream's compression vector
    if has_control:
        size = r.u(12)
        end = r.pos + size
        c = {"bits": size, "frame": r.s(32), "flag": r.u(1)}
        try:
            c["position"] = base = r.cvec(1.0, base)
            c["id"] = r.u(16)
        except ValueError:
            pass
        r.pos = end
        g["control"] = c
    for _ in range(n):
        kind, nid = r.u(2), r.u(16)
        e = {"kind": kind, "id": nid}
        if kind == 2:
            raise ValueError("ghost entry: kind 2")
        if kind == 1:
            e["flag"], e["bits"] = r.u(1), r.u(11)
            if e["bits"] > r.left():
                raise ValueError("ghost entry: update past the end")
            end = r.pos + e["bits"]
            if classes is not None and classes.get(nid) in (None, "vehicle") and (nid in classes or nid - 1 in classes):
                classify(classes, nid, r.data, r.pos, e["bits"], base)  # nid - 1: a vehicle's MG seat is its next id
            cls = (classes or {}).get(nid)
            if cls:
                e["class"] = cls
                try:
                    if isinstance(cls, tuple):
                        e["class"] = cls[1]
                        e["update"] = composite(r, base, cls[1])
                        if r.pos != end:
                            raise ValueError(f"{cls[1]} update: read {r.pos - end + e['bits']} bits of {e['bits']}")
                    elif cls == "vehicle":  # trailing components are not decoded, so no exact length check
                        e["update"] = vehicle(r, base, end)
                    elif cls == "spawn_manager":
                        if "spawn_groups" not in classes:  # per level: fitted on the first update
                            classes["spawn_groups"] = spawn_groups(r.data, r.pos, e["bits"])
                        e["update"] = spawn_manager(r, classes["spawn_groups"])
                    else:
                        e["update"] = GHOST_READERS[cls](r, base)
                        if r.pos != end:
                            raise ValueError(f"{cls} update: read {r.pos - end + e['bits']} bits of {e['bits']}")
                except ValueError as x:
                    e.pop("update", None)
                    e["error"] = str(x)
            r.pos = end
        g["entries"].append(e)
    return g


# Game events by id: name and field list, read in order. Field kinds: ("u", bits), ("s", bits) sign-magnitude,
# ("b",) flag, ("raw", bytes), ("str",) u8 length then bytes, ("vec",) full vector. Events with branches have a
# function instead. From the Mac client's GameEvent::initEvents and each event's deSerialize.
def _u(n): return ("u", n)


def _range_bits(lo, hi):
    """Width BitStream::readUnsigned(min, max) uses: the smallest n with 2^n - 1 >= max - min + 1."""
    n = 0
    while (1 << n) - 1 < hi - lo + 1:
        n += 1
    return n
B, STR, VEC = ("b",), ("str",), ("vec",)


def _create_object(r):
    e = {"template": r.u(32), "id": r.u(16), "placed": r.u(1)}  # template index, networkable id
    if e["placed"]:
        e["position"], e["rotation"] = r.vec(), r.vec()
    return e


def _chat(r):
    e = {"text_part": r.u(1)}
    if e["text_part"]:
        e["flags"] = [r.u(1) for _ in range(3)]
        if not e["flags"][1]:
            e["player"] = r.u(8)
        e["channel"] = r.u(8)
    e["text"] = r.bytes(r.u(4))
    return e


def _game_status(r):
    e = {"status": r.u(8)}
    if e["status"] == 5:
        e["raw"], e["text"] = r.bytes(5), r.bytes(r.u(8))
    return e


def _score(r):
    e = {"kind": r.u(_range_bits(0, 10)), "player": r.u(8)}
    if e["kind"] in (3, 6):
        e["victim"], e["weapon"], e["extra"] = r.u(8), r.u(32), r.u(8)
    return e


def _map(r):
    e = {"flag": r.u(1)}
    n1, n2, e["value"] = r.u(8), r.u(8), r.u(8)
    e["a"], e["b"] = r.bytes(n1), r.bytes(n2)
    return e


def _checksum(r):
    a = r.bits(r.u(8))
    return {"a": a, "b": r.bits(r.u(8)), "sum": r.u(32)}


def _stats(r):
    return {"player": r.u(8), "count": r.u(8), "rows": [(r.u(32), r.u(16)) for _ in range(10)]}


EVENTS = {
    2: ("Ack", [_u(32)]), 3: ("Debug", [("s", 32)]), 4: ("Simulation", [B, ("raw", 4)]),
    5: ("CreateMultipleObjects", [_u(32), _u(16), _u(4)]), 6: ("DestroyObject", [_u(16)]),
    7: ("CreateObject", _create_object),
    8: ("CreatePlayer", [_u(3), _u(4), B, _u(8), _u(16), _u(16), _u(16), _u(16), B, ("raw", 32)]),
    9: ("SetDefaultVehicle", [_u(8), _u(16)]), 10: ("SetVehicle", [_u(8), _u(16)]), 11: ("ExitVehicle", [B, _u(8)]),
    12: ("DestroyPlayer", [_u(8)]), 13: ("SetPlayerName", [STR, _u(8)]), 14: ("SetTempCamera", [_u(16)]),
    15: ("ConnectionType", [_u(_range_bits(0, 6))]), 16: ("UpdateRate", [_u(8)]), 17: ("CreatePlayerAck", [_u(8)]),
    18: ("Vote", [_u(8)] * 5 + [("raw", 4), _u(_range_bits(0, 4)), _u(_range_bits(0, 3))]), 19: ("Map", _map),
    20: ("Challenge", [("raw", 10), ("s", 32), STR, ("raw", 8)]),
    21: ("ChallengeResponse", [("raw", 73), _u(32), _u(32), _u(32), ("s", 32), ("raw", 32), B]),
    22: ("GameRules", [("raw", 4), B, B, ("raw", 4), _u(32), _u(32), B]), 23: ("WelcomeMsg", [STR, ("s", 8)]),
    24: ("ResetMap", [_u(32)]), 25: ("CheckSum", _checksum), 26: ("ServerInfo", [STR, STR, STR]),
    27: ("ServerInfo2", [STR]), 30: ("FlagHolder", [B, _u(8)]), 35: ("HandlePickup", [_u(8), _u(16)]),
    36: ("GameStatus", _game_status), 37: ("ControlPointCaptured", [_u(8), _u(8)]),
    38: ("ReqScoutCamera", [_u(8), _u(16)]), 39: ("SpecialGame", [_u(2)]), 40: ("ChatFragment", _chat),
    41: ("TimerSync", [_u(32), _u(32)]), 42: ("ScoreMsg", _score),
    43: ("PBFragment", None), 47: ("SpawnRequest", [_u(8), _u(8)]),
    48: ("StatsKills", _stats), 49: ("StatsShots", _stats), 50: ("StatsHits", _stats), 51: ("Suicide", []),
    52: ("DataBaseComplete", [_u(16), _u(16)]), 53: ("DatabaseCompleteAck", []),
    54: ("SetLevel", [("raw", 64), ("raw", 64), _u(8), _u(8), _u(16), _u(8), _u(16), _u(16), _u(8), _u(32), _u(32)]),
    55: ("SessionId", [("raw", 64)]), 57: ("SetTeam", [_u(8), _u(8)]), 58: ("RadioMessage", [_u(16), B, _u(8)]),
    59: ("TriggerObjectSpawner", [_u(8)]), 60: ("HitFromPos", [_u(3), _u(8)]),
    61: ("RemoteCommand", [("raw", 9), ("raw", 64)]), 62: ("ChangeKit", [_u(8)]),
}


def _pb_fragment(r):
    e = {"more": r.u(1)}
    if e["more"]:
        e["id"], e["part"] = r.u(32), r.u(16)
        e["data"] = r.bytes(r.u(16))
    return e


def event(r):
    """One game event: 7-bit id, then its fields. Raises ValueError on an unknown id."""
    eid = r.u(7)
    if eid not in EVENTS:
        raise ValueError(f"game event: unknown id {eid}")
    name, spec = EVENTS[eid]
    if eid == 43:
        spec = _pb_fragment
    if callable(spec):
        return {"id": eid, "name": name, **spec(r)}
    vals = []
    for f in spec:
        kind = f[0]
        vals.append(r.u(f[1]) if kind == "u" else r.s(f[1]) if kind == "s" else r.u(1) if kind == "b" else
                    r.bytes(f[1]) if kind == "raw" else r.bytes(r.u(8)) if kind == "str" else r.vec())
    return {"id": eid, "name": name, "fields": vals}


def events(r):
    """GameEventManager section: u8 count, u5 block index, a flag, then the events."""
    n, block, flag = r.u(8), r.u(5), r.u(1)
    return {"block": block, "flag": flag, "events": [event(r) for _ in range(n)]}


def payload(direction, data, classes=None):
    """Data payload -> {"mask", section name: decoded, "end": bit position where decoding stopped, "open": name of
    the first section not decodable yet (downloads) or None}. A 6-bit mask names the stream managers that wrote into
    the packet; their sections follow in id order. `classes` maps networkable ids to a GHOST_READERS name; their
    ghost updates are decoded with it (see `track_classes`)."""
    r = BitReader(data)
    out = {"mask": r.u(6), "open": None}
    for i, name in enumerate(MANAGERS):
        if not out["mask"] >> i & 1:
            continue
        if name == "actions":
            out[name] = actions(r)
        elif name == "ghosts":
            out[name] = ghosts(r, classes)
        elif name == "events":
            out[name] = events(r)
        else:  # downloads: not decoded
            out["open"] = name
            break
    out["end"] = r.pos
    return out


def load(path):
    with open(path) as f:
        return [(r["t"], r["dir"], bytes.fromhex(r["hex"])) for r in map(json.loads, f)]


def track_classes(classes, m):
    """Update `classes` (networkable id -> ghost reader) from a decoded payload's events and ghost entries:
    CreatePlayer names a player, DataBaseComplete the spawn and score managers, SetDefaultVehicle the player's soldier, SetVehicle a vehicle, HandlePickup a kit, CreateMultipleObjects
    projectiles; other CreateObject ids are left for `classify`. DestroyObject forgets an id (ids are reused)."""
    for e in m.get("events", {}).get("events", []):
        n = e["name"]
        if n == "SetDefaultVehicle":
            classes[e["fields"][1]] = "soldier"
        elif n == "CreatePlayer" and e["fields"][4]:  # server's echo: the player's networkable id
            classes[e["fields"][4]] = "player"
        elif n == "DataBaseComplete":
            classes[e["fields"][0]], classes[e["fields"][1]] = "spawn_manager", "score_manager"
            classes.pop("spawn_groups", None)
        elif n == "SetVehicle":
            classes[e["fields"][1]] = "vehicle"
        elif n == "HandlePickup":
            classes[e["fields"][1]] = "kit"
        elif n == "CreateMultipleObjects":
            for i in range(e["fields"][2]):
                classes[e["fields"][1] + i] = "projectile"
        elif n == "CreateObject":
            classes.setdefault(e["id"], None)
            if e["placed"]:
                classes.setdefault("created", {})[e["id"]] = e["position"]
        elif n == "DestroyObject":
            classes.pop(e["fields"][0], None)
            classes.get("created", {}).pop(e["fields"][0], None)


def summary(rows):
    out, counts = [], collections.Counter()
    last = {"c2s": None, "s2c": None}
    gaps = mismatches = data = 0
    frames = {"c2s": [], "s2c": []}
    masks, errors, tails, positions, ids = collections.Counter(), collections.Counter(), collections.Counter(), [], set()
    names, classes, ghost_stats = collections.Counter(), {}, collections.Counter()
    for _, d, b in rows:
        p = parse(b)
        if p["kind"] == "connect":
            counts[(d, "connect")] += 1
            continue
        counts[(d, p["type"])] += 1
        if p["type"] != DATA:
            continue
        other = "s2c" if d == "c2s" else "c2s"
        if last[other] is not None:
            data += 1
            mismatches += p["ack"] != last[other]
        if last[d] is not None and (p["seq"] - last[d]) % 64 != 1:
            gaps += 1
        last[d] = p["seq"]
        try:
            m = payload(d, p["payload"], classes)
        except ValueError as e:
            errors[(d, str(e))] += 1
            continue
        masks[(d, m["mask"])] += 1
        if m["open"] is None:  # fully walked: what is left must be byte padding
            tails[(d, len(p["payload"]) * 8 - m["end"] < 8)] += 1
        if m.get("actions", {}).get("first") is not None:
            frames[d].append(m["actions"]["first"])
        for e in m.get("events", {}).get("events", []):
            names[(d, e["name"])] += 1
        track_classes(classes, m)
        for e in m.get("ghosts", {}).get("entries", []):
            if e["kind"] == 1:
                ghost_stats[("all", "with an update")] += 1
            if "class" in e:
                ghost_stats[(e["class"], "decoded" if "update" in e else e["error"])] += 1
                ghost_stats[("all", "decoded")] += "update" in e
        if "ghosts" in m:
            frames[d].append(m["ghosts"]["tick"])
            ids.update(e["id"] for e in m["ghosts"]["entries"])
            if "position" in m["ghosts"].get("control", {}):
                positions.append(m["ghosts"]["control"]["position"])
    labels = {DATA: "data", PING: "ping", PONG: "pong", CONNECT_REPLY: "type 2", CONNECT_ACK: "type 4", DISCONNECT: "disconnect",
              "connect": "connect"}
    for (d, t), n in sorted(counts.items(), key=str):
        out.append(f"{d} {labels.get(t, t)}: {n}")
    out.append(f"sequence gaps: {gaps}; acks behind the last packet received: {mismatches} of {data}")
    for (d, mask), n in sorted(masks.items()):
        out.append(f"{d} mask {mask} ({'+'.join(x for i, x in enumerate(MANAGERS) if mask >> i & 1) or 'none'}): {n}")
    for (d, ok), n in sorted(tails.items()):
        out.append(f"{d} fully decoded payloads ending {'in the last byte' if ok else 'EARLY'}: {n}")
    for (d, e), n in sorted(errors.items()):
        out.append(f"{d} decode errors '{e}': {n}")
    for d, label in (("c2s", "client frames"), ("s2c", "server ticks")):
        if frames[d]:
            out.append(f"{label}: {min(frames[d])}..{max(frames[d])} in {len(frames[d])} packets")
    for d in ("c2s", "s2c"):
        ev = sorted((k[1], n) for k, n in names.items() if k[0] == d)
        if ev:
            out.append(f"{d} events: " + ", ".join(f"{k} {n}" for k, n in ev))
    for (cls, what), n in sorted(ghost_stats.items()):
        out.append(f"{cls} updates {what}: {n}")
    if ids:
        out.append(f"ghost ids: {len(ids)} distinct, {min(ids)}..{max(ids)}")
    if positions:
        lo = [min(v[i] for v in positions) for i in range(3)]
        hi = [max(v[i] for v in positions) for i in range(3)]
        out.append(f"control object positions: {len(positions)}, x {lo[0]:.0f}..{hi[0]:.0f} y {lo[1]:.0f}..{hi[1]:.0f} z {lo[2]:.0f}..{hi[2]:.0f}")
    return out


def server_payloads(rows):
    """(t, decoded payload) for each server data packet that decodes, with ghost classes tracked."""
    classes = {}
    for t, d, b in rows:
        p = parse(b)
        if d != "s2c" or p["kind"] == "connect" or p["type"] != DATA:
            continue
        try:
            m = payload(d, p["payload"], classes)
        except ValueError:
            continue
        track_classes(classes, m)
        yield t, m


def track(rows, start=-math.inf, stop=math.inf):
    """Control object positions: [(t, tick, x, y, z, speed, id)]. speed: horizontal (x, z) m/s over the last 0.5 s
    of server ticks (30 Hz) for the same object, None at the first row, after a round restart or an object change."""
    out, back = [], collections.deque()
    for t, m in server_payloads(rows):
        c = m.get("ghosts", {}).get("control", {})
        if "id" not in c:
            continue
        tick, (x, y, z) = m["ghosts"]["tick"], c["position"]
        if back and (back[-1][0] > tick or back[-1][3] != c["id"]):
            back.clear()
        back.append((tick, x, z, c["id"]))
        while tick - back[0][0] > 15:
            back.popleft()
        speed = math.hypot(x - back[0][1], z - back[0][2]) * 30 / (tick - back[0][0]) if tick > back[0][0] else None
        if start <= t <= stop:
            out.append((t, tick, x, y, z, speed, c["id"]))
    return out


def track_summary(rows):
    """One line over `track` rows: horizontal path length (jumps at an object change or round restart left out),
    straight distance first to last row, mean and top speed."""
    path = sum(math.hypot(b[2] - a[2], b[4] - a[4]) for a, b in zip(rows, rows[1:]) if a[6] == b[6] and a[1] <= b[1])
    top = max(rows, key=lambda r: r[5] or 0)
    t = rows[-1][0] - rows[0][0]
    return (f"{rows[0][0]:.2f}..{rows[-1][0]:.2f} s: path {path:.1f} m, straight "
            f"{math.hypot(rows[-1][2] - rows[0][2], rows[-1][4] - rows[0][4]):.1f} m, mean {path / t if t else 0:.2f} m/s, "
            f"top {top[5] or 0:.2f} m/s at {top[0]:.2f} s")


def tickets(rows):
    """Each score manager update that changes a value: [(t, tick, team 1 tickets, team 2 tickets, changes)]."""
    out, state = [], [{}, {}]
    for t, m in server_payloads(rows):
        for e in m.get("ghosts", {}).get("entries", []):
            if e.get("class") != "score_manager" or "update" not in e:
                continue
            changes = [f"team{i + 1}.{k}={v}" for i in (0, 1) for k, v in e["update"]["teams"][i].items() if state[i].get(k) != v]
            changes += [f"{k}={v}" for k, v in e["update"].items() if k not in ("mask", "teams")]
            for i in (0, 1):
                state[i].update(e["update"]["teams"][i])
            if changes:
                out.append((t, m["ghosts"]["tick"], state[0].get("tickets"), state[1].get("tickets"), " ".join(changes)))
    return out


def record(listen_port, server_ip, server_port, path, seconds):
    front = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    front.bind(("", listen_port))  # all interfaces
    ups = {}  # client address -> socket to the server
    t0 = time.time()
    with open(path, "w") as out:
        while time.time() < t0 + seconds:
            ready, _, _ = select.select([front] + list(ups.values()), [], [], 0.5)
            for s in ready:
                if s is front:
                    data, addr = front.recvfrom(65535)
                    if addr not in ups:
                        ups[addr] = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                        ups[addr].connect((server_ip, server_port))
                    ups[addr].send(data)
                    d = "c2s"
                else:
                    data = s.recv(65535)
                    addr = next(a for a, v in ups.items() if v is s)
                    front.sendto(data, addr)
                    d = "s2c"
                out.write(json.dumps({"t": round(time.time() - t0, 4), "dir": d, "client": f"{addr[0]}:{addr[1]}",
                                      "hex": data.hex()}) + "\n")
            out.flush()


def main(argv):
    if len(argv) < 2 or "-h" in argv or "--help" in argv:
        print(__doc__)
        return 0
    if len(argv) == 7 and argv[1] == "record":
        record(int(argv[2]), argv[3], int(argv[4]), argv[5], float(argv[6]))
    elif len(argv) == 3 and argv[1] == "summary":
        print("\n".join(summary(load(argv[2]))))
    elif len(argv) >= 3 and argv[1] == "track":
        opt = lambda name, default: float(argv[argv.index(name) + 1]) if name in argv else default
        rows = track(load(argv[2]), opt("--from", -math.inf), opt("--to", math.inf))
        if "--csv" in argv:
            print("t,tick,x,y,z,speed,id")
            print("\n".join(",".join("" if v is None else str(v) for v in r) for r in rows))
        else:
            print("\n".join(f"{t:9.2f} {k:6} {x:8.2f} {y:7.2f} {z:8.2f} {'' if v is None else f'{v:6.2f}':>6} {i}"
                            for t, k, x, y, z, v, i in rows))
            if rows:
                print(track_summary(rows))
    elif len(argv) == 3 and argv[1] == "tickets":
        print("\n".join(f"{t:9.2f} {k:6} {a} {b}  {c}" for t, k, a, b, c in tickets(load(argv[2]))))
    else:
        print(__doc__)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
