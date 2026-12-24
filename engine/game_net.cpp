// The game layer's part for networked play: people in the bots' places, driven by input that came over the network,
// and the state a server shows of its game. The network itself: engine/netgame.*.
#include <algorithm>
#include <cmath>

#include "game.h"

namespace obf {

void Game::equip(Bot& b) {
    b.weapon = weapon_def(con, primary(b.team, b.kit));
    b.grenade = b.mine = b.pack = b.sidearm = WeaponDef{};
    b.loadout.clear();
    for (const std::string& w : kit_weapons(b.team, b.kit)) {
        WeaponDef g = weapon_def(con, w);
        if (b.human) b.loadout.push_back({g, Ammo::full(g)});
        WeaponDef& slot = g.bounce && g.radius > 0 && g.ttl < 60 ? b.grenade
                        : g.bounce && g.near > 0 ? b.mine
                        : g.bounce ? b.pack
                        : g.fire_once && !g.heals && g.mag_size > 0 && g.name != b.weapon.name ? b.sidearm : g;
        if (&slot != &g && slot.name.empty()) slot = g;
    }
    b.ammo = Ammo::full(b.weapon);
    b.grenades = Ammo::full(b.grenade), b.side_ammo = Ammo::full(b.sidearm), b.mines = Ammo::full(b.mine), b.packs = Ammo::full(b.pack);
    if (!b.human) return;
    b.sidearm = WeaponDef{};  // a person's pistol is one more weapon to take in hand
    b.slot = b.loadout.size();
    for (size_t i = 0; i < b.loadout.size() && b.slot == b.loadout.size(); ++i)
        if (b.loadout[i].first.name == b.weapon.name) b.slot = i;
    if (b.slot == b.loadout.size()) b.slot = 0;
}

void Game::arm(Bot& b, size_t slot) {
    if (slot >= b.loadout.size() || slot == b.slot) return;
    b.loadout[b.slot].second = b.ammo;
    b.loadout[b.slot].second.reload_until = -1;  // as select(): switching away cancels a reload
    b.slot = slot, b.weapon = b.loadout[slot].first, b.ammo = b.loadout[slot].second, b.next_fire = now + 0.3f;
}

void Game::enter(Bot& b, size_t bi) {
    const int at = vehicle_at(b.pos);
    if (at < 0) return;
    Veh& v = vehicles[static_cast<size_t>(at)];
    if (v.wrecked || (v.team && v.team != b.team)) return;
    for (size_t s = 0; s < v.seats.size(); ++s) {
        if (v.seats[s].who != -2) continue;
        v.seats[s].who = static_cast<int>(bi), v.team = b.team;
        b.veh = at, b.vseat = static_cast<int>(s);
        phys.set_character_active(b.ch, false), phys.walk(b.ch, 0, 0, false);
        if (phys.set_posture(b.ch, 0)) b.posture = 0, b.lying = false;
        return;
    }
}

// One step of a person's soldier or seat: step()'s player part, for a place among the bots. What was pressed counts once.
void Game::drive_human(Bot& b, size_t bi, float t, float step) {
    GameInput in = b.in;
    b.in.use = b.in.reload = b.in.prone = b.in.detonate = false;
    b.in.select = b.in.seat = -1;
    if (in.use) {
        if (b.veh >= 0) {
            Veh& v = vehicles[static_cast<size_t>(b.veh)];
            const bool land = b.vseat == 0 && !v.wrecked && troop_boat(v);
            leave(b);
            if (land) ashore(v, t);
        } else {
            enter(b, bi);
        }
    }
    b.move_f = b.move_r = 0;
    if (b.veh >= 0) {
        Veh& v = vehicles[static_cast<size_t>(b.veh)];
        if (in.seat >= 0 && static_cast<size_t>(in.seat) < v.seats.size() && v.seats[static_cast<size_t>(in.seat)].who == -2) {
            if (b.vseat == 0) phys.drive(v.id, 0, 0);
            phys.look(v.id, 0, 0, b.vseat);
            v.seats[static_cast<size_t>(b.vseat)].who = -2, v.seats[static_cast<size_t>(in.seat)].who = static_cast<int>(bi), b.vseat = in.seat;
        }
        float throttle = in.throttle;
        if (v.plane && b.vseat == 0) throttle = v.throttle = std::clamp(v.throttle + in.throttle * 0.5f * step, 0.0f, 1.0f);
        if (b.vseat == 0 && in.pitch > 0 && troop_boat(v)) ashore(v, t);
        if (b.vseat == 0) phys.drive(v.id, throttle, in.yaw, in.pitch, in.roll);
        phys.look(v.id, in.look_x, in.look_y, b.vseat);
        if (in.fire || in.alt_fire) refresh_muzzles(v);
        if (in.fire && fire_seat(v, static_cast<size_t>(b.vseat), b.team, t)) b.last_shot = t;
        if (in.alt_fire) drop(v, v.seats[static_cast<size_t>(b.vseat)], t, b.team);
        Mat4 m = phys.transform(v.id);
        std::copy(m.m + 12, m.m + 15, b.pos);
        b.moving = false, b.fire_held = in.fire;
        return;
    }
    if (float d = fall_damage(b.ch, hitpoints(b.tmpl)); d > 0) {
        hurt(b, d, 0);
        if (b.dead) return;
    }
    if (in.jump && !phys.character_on_ground(b.ch) && chute_k > 0) phys.open_parachute(b.ch, chute_k);
    if (in.prone) b.lying = !b.lying;
    if (int want = b.lying ? 2 : in.crouch ? 1 : 0; want != b.posture && phys.set_posture(b.ch, want)) b.posture = want;
    if (in.select >= 0) arm(b, static_cast<size_t>(in.select));
    b.ammo.tick(t, b.weapon);
    if (in.reload) b.ammo.reload(t, b.weapon);
    b.move_f = in.forward, b.move_r = in.right, b.moving = in.forward != 0 || in.right != 0;
    walk(b.ch, b.yaw / 57.29578f, b.posture, in.forward, in.right, in.jump, in.slow);
    const bool pull = in.fire && !(b.weapon.fire_once && b.fire_held);
    b.fire_held = in.fire;
    if (!pull || b.weapon.name.empty()) return;
    if (b.weapon.heals) return heal(t, b.pos, b.team, b.tmpl, b.hp, b.weapon, b.ammo, b.next_fire, b.last_shot, static_cast<int>(bi));
    if (t < b.next_fire || !b.ammo.take(t)) return;
    b.next_fire = t + b.weapon.interval, b.last_shot = t;
    const float yaw = b.yaw / 57.29578f, pitch = b.pitch / 57.29578f;
    const float d[3] = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    float pos[3], vel[3];
    for (int i = 0; i < 3; ++i) pos[i] = b.pos[i] + d[i] * 0.6f, vel[i] = d[i] * b.weapon.velocity;
    pos[1] += b.posture == 2 ? 0.35f : b.posture == 1 ? 1.0f : 1.5f;  // eye_height()
    deviate(vel, b.dev.total, rng);
    b.dev.shot(b.weapon);
    const int id = fire(b.weapon, pos, vel, -1, b.ch, b.team);
    if (id >= 0 && b.weapon.bounce && b.weapon.ttl > 60) placed.push_back({id, b.weapon.near, static_cast<int>(bi), b.weapon.radius, t});
    sounds.push_back({b.weapon.name, {pos[0], pos[1], pos[2]}, static_cast<int>(bi)});
}

void Game::serve(float t, float dt) {
    now = t;
    sounds.clear();
    placed_charges(false);
    think(t, dt);
    phys.step(dt);
    apply_hits();
    footsteps(t, dt);  // also what motion_states() goes by: falling, swimming, jumping
    landing_gear(dt);
}

int Game::add_human(const std::string& name, int tm) {
    int people[3] = {}, best = -1;
    for (const Bot& b : bots)
        if (b.human) ++people[std::clamp(b.team, 0, 2)];
    if (tm != 1 && tm != 2) tm = people[1] < people[2] ? 1 : 2;
    for (int side : {tm, 3 - tm})  // a dead bot's place first
        for (size_t i = 0; i < bots.size(); ++i)
            if (const Bot& b = bots[i]; b.team == side && !b.human && (best < 0 || (bots[static_cast<size_t>(best)].team == side && !bots[static_cast<size_t>(best)].dead && b.dead)))
                best = static_cast<int>(i);
    if (best < 0) return -1;
    Bot& b = bots[static_cast<size_t>(best)];
    if (!b.dead) {
        leave(b);
        phys.kill_character(b.ch);
        b.dead = true;
    }
    b.human = true, b.wants_spawn = false, b.name = name, b.in = {}, b.died_at = now, b.kills = b.deaths = 0, b.want_veh = -1;
    return best;
}

void Game::remove_human(int who) {
    Bot& b = bots.at(static_cast<size_t>(who));
    if (!b.human) return;
    if (!b.dead) {
        leave(b);
        phys.kill_character(b.ch);
        b.dead = true;
    }
    b.human = false, b.died_at = now, b.name = bot_name(b.team), b.kills = b.deaths = 0, b.move_f = b.move_r = 0;
    equip(b);
}

void Game::human_input(int who, const GameInput& in, float turn, float up) {
    Bot& b = bots.at(static_cast<size_t>(who));
    const GameInput held = b.in;  // pressed since the last step and not yet used
    b.in = in;
    b.in.use = in.use || held.use, b.in.reload = in.reload || held.reload, b.in.detonate = in.detonate || held.detonate;
    b.in.prone = in.prone != held.prone;
    if (b.in.select < 0) b.in.select = held.select;
    if (b.in.seat < 0) b.in.seat = held.seat;
    if (b.dead || b.veh >= 0) return;
    b.yaw = std::remainder(b.yaw + turn, 360.0f), b.pitch = std::clamp(b.pitch + up, -85.0f, 85.0f);
}

void Game::human_spawn(int who, int tm, int kit) {
    Bot& b = bots.at(static_cast<size_t>(who));
    if (!b.dead) return;
    // shortcut: the side stays the one given on joining (each place has its team's soldier model); let people change it
    // once places are not tied to a side
    (void)tm;
    b.kit = std::clamp(kit, 0, 4), b.wants_spawn = true;
}

void Game::soldier_view(const Bot& b, SoldierView& v) const {
    if (b.dead) {
        v.lower = "lb_diecheststand", v.upper = "ub_diecheststand";
        return;
    }
    const bool side = on_sidearm(b, now);
    const Seat* seat = shown_seat(b.veh, b.vseat);
    const WeaponDef& gun = side ? b.sidearm : b.weapon;
    const std::string& w = gun.name;
    if (b.human) {
        const char* way = b.move_f > 0.1f ? "forward" : b.move_f < -0.1f ? "backward" : b.move_r > 0.1f ? "straferight" : b.move_r < -0.1f ? "strafeleft" : "";
        const bool along = std::fabs(b.move_f) > 0.1f;
        v.lower = b.posture == 2 ? std::string("lb_lie") + way : b.posture == 1 ? std::string("lb_crouch") + way
                : *way ? (along ? std::string("lb_run") : std::string("lb_")) + way : "lb_stand";
    } else {
        v.lower = b.posture == 2 ? "lb_lie" : b.posture == 1 ? "lb_crouch" : b.moving ? "lb_runforward" : "lb_stand";
    }
    std::string upper = b.posture == 2 ? "ub_lie" + w : b.posture == 1 ? "ub_crouch" + w : b.moving ? "ub_runforward" + w : "ub_standaim" + w;
    v.upper = w.empty() ? "" : upper;
    if (!w.empty()) arm_states(v, w, gun, side ? b.side_ammo : b.ammo, b.last_shot, b.posture);
    if (seat) v.lower = seat->lower, v.upper = seat->upper, v.weapon.clear(), v.held_parts = 0;  // c_AsmHideWeapon
    else if (b.veh < 0) motion_states(b.ch, b.human ? b.move_f : b.moving ? 1.0f : 0.0f, v);
}

std::vector<SoldierState> Game::soldier_states() const {
    std::vector<SoldierState> out;
    out.reserve(bots.size());
    for (const Bot& b : bots) {
        SoldierState s;
        s.life = b.life, s.human = b.human, s.dead = b.dead, s.team = b.team, s.kit = b.kit, s.tmpl = b.tmpl, s.name = b.name;
        s.yaw = b.yaw, s.pitch = b.pitch, s.hp = std::max(0.0f, b.hp), s.veh = b.veh, s.seat = b.vseat, s.kills = b.kills, s.deaths = b.deaths;
        std::copy(b.pos, b.pos + 3, s.pos);
        if (!b.dead && b.veh < 0) {
            phys.character_position(b.ch, s.pos), phys.character_velocity(b.ch, s.vel);
            s.parachute = phys.parachute_open(b.ch);
        }
        SoldierView v;
        soldier_view(b, v);
        s.lower = v.lower, s.upper = v.upper;
        const bool side = on_sidearm(b, now);
        const Ammo& a = side ? b.side_ammo : b.ammo;
        s.weapon = side ? b.sidearm.name : b.weapon.name;
        if (!a.unlimited) s.rounds = a.rounds, s.mags = a.spare;
        if (b.dead) s.spawn_in = std::max(0.0f, next_wave(b.died_at) - now);
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<VehicleState> Game::vehicle_states() const {
    std::vector<VehicleState> out;
    out.reserve(vehicles.size());
    for (const Veh& v : vehicles) {
        VehicleState s;
        s.name = v.name, s.life = v.life, s.wrecked = v.wrecked, s.hp = std::max(0.0f, v.hp), s.at = phys.transform(v.id);
        phys.velocity(v.id, s.vel), phys.spin(v.id, s.spin), s.angles = phys.part_angles(v.id);
        for (const Seat& st : v.seats) {
            const int seat = static_cast<int>(s.seats.size());
            s.seats.push_back(lower(st.pco));
            for (const auto& [w, a] : {std::pair<const WeaponDef&, const Ammo&>{st.weapon, st.ammo}, {st.alt, st.alt_ammo}})
                if (!w.name.empty()) s.ammo[{seat, lower(w.name)}] = a.unlimited ? std::array<int, 2>{-1, -1} : std::array<int, 2>{a.rounds, a.spare};
        }
        out.push_back(std::move(s));
    }
    return out;
}

std::map<int, std::array<float, 2>> Game::spawn_groups(std::map<int, int>& teams) const {
    std::map<int, std::array<float, 2>> at;
    for (const SpawnPt& sp : spawn_points) {
        at.emplace(sp.group, std::array<float, 2>{sp.pos[0], sp.pos[2]});
        teams[sp.group] = spawn_team(sp, 1);
    }
    return at;
}

}  // namespace obf
