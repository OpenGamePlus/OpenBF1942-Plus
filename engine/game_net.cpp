// The game layer's part for networked play: people in the bots' places, driven by input that came over the network,
// the state a server shows of its game, and a client's game that shows it. The network itself: engine/netgame.*.
#include <algorithm>
#include <cmath>

#include "game.h"

namespace obf {

void Game::equip(Bot& b) {
    b.weapon = weapon_def(con, primary(b.team, b.kit));
    b.grenade = b.mine = b.pack = b.wrench = b.sidearm = WeaponDef{};
    b.loadout.clear(), b.windup = {};
    for (const std::string& w : kit_weapons(b.team, b.kit)) {
        WeaponDef g = weapon_def(con, w);
        if (b.human) b.loadout.push_back({g, Ammo::full(g)});
        if (g.heals) b.wrench = g;
        WeaponDef& slot = g.bounce && g.radius > 0 && g.ttl < 60 ? b.grenade
                        : g.bounce && g.near > 0 ? b.mine
                        : g.bounce ? b.pack
                        : g.fire_once && !g.heals && g.mag_size > 0 && g.name != b.weapon.name ? b.sidearm : g;
        if (&slot != &g && slot.name.empty()) slot = g;
    }
    b.ammo = Ammo::full(b.weapon);
    b.grenades = Ammo::full(b.grenade), b.side_ammo = Ammo::full(b.sidearm), b.mines = Ammo::full(b.mine), b.packs = Ammo::full(b.pack), b.wrench_charge = Ammo::full(b.wrench);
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
    b.windup = {}, b.slot = slot, b.weapon = b.loadout[slot].first, b.ammo = b.loadout[slot].second, b.raised = now;
}

void Game::enter(Bot& b, size_t bi) {
    const int at = vehicle_at(b.pos);
    if (at < 0) return;
    Veh& v = vehicles[static_cast<size_t>(at)];
    if (v.wrecked || (v.team && v.team != b.team)) return;
    for (size_t s = 0; s < v.seats.size(); ++s) {
        if (v.seats[s].who != -2) continue;
        v.seats[s].who = static_cast<int>(bi), v.team = b.team;
        b.veh = at, b.vseat = static_cast<int>(s), std::copy(b.pos, b.pos + 3, b.manned_from);
        phys.set_character_active(b.ch, false), phys.walk(b.ch, 0, 0, false);
        if (phys.set_posture(b.ch, 0)) b.posture = 0, b.lying = false;
        return;
    }
}

// One step of a person's soldier or seat: step()'s player part, for a place among the bots. What was pressed counts once.
void Game::drive_human(Bot& b, size_t bi, float t, float step) {
    GameInput in = b.in;
    b.in.use = b.in.reload = b.in.prone = false;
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
        b.windup = {}, b.zoomed = b.alt_held = false, b.pace[0] = b.pace[1] = 0;
        Veh& v = vehicles[static_cast<size_t>(b.veh)];
        if (in.seat >= 0 && static_cast<size_t>(in.seat) < v.seats.size() && v.seats[static_cast<size_t>(in.seat)].who == -2) {
            if (b.vseat == 0) phys.drive(v.id, 0, 0);
            phys.look(v.id, 0, 0, b.vseat);
            v.seats[static_cast<size_t>(b.vseat)].who = -2, v.seats[static_cast<size_t>(in.seat)].who = static_cast<int>(bi), b.vseat = in.seat;
        }
        if (b.vseat == 0 && in.pitch > 0 && troop_boat(v)) ashore(v, t);
        if (b.vseat == 0) phys.drive(v.id, in.throttle, in.yaw, in.pitch, in.roll);
        phys.look(v.id, in.look_x, in.look_y, b.vseat);
        if (in.fire || in.alt_fire) refresh_muzzles(v);
        if (in.fire && fire_seat(v, static_cast<size_t>(b.vseat), b.team, t, in.number)) b.last_shot = t;
        if (in.alt_fire) drop(v, v.seats[static_cast<size_t>(b.vseat)], t, b.team, in.number);
        Mat4 m = phys.transform(v.id);
        std::copy(m.m + 12, m.m + 15, b.pos);
        b.moving = false, b.fire_held = in.fire;
        return;
    }
    if (in.select == 8) open_chute(b.ch);
    if (in.prone) b.lying = !b.lying;
    if (int want = b.lying ? 2 : in.crouch ? 1 : 0; want != b.posture && phys.set_posture(b.ch, want)) b.posture = want;
    const size_t next = charge_slot(b.loadout, b.slot, b.ammo, in.alt_fire && !b.alt_held, in.select);
    if (b.windup.leaves_at < 0) arm(b, next != b.slot || in.select < 0 ? next : slot_of(b.loadout, in.select));
    b.ammo.tick(t, b.weapon, step);
    if (in.reload) b.ammo.reload(t, b.weapon);
    b.move_f = in.forward, b.move_r = in.right, b.moving = in.forward != 0 || in.right != 0;
    walk(b.ch, b.pace, b.yaw / 57.29578f, b.posture, in.forward, in.right, in.jump, in.slow, step);
    if (in.alt_fire && !b.alt_held && b.weapon.zoom_fov > 0) b.zoomed = !b.zoomed;
    b.alt_held = in.alt_fire;
    if (b.ammo.reloading(t) || in.select >= 0) b.zoomed = false;
    const bool pull = in.fire && !(b.weapon.fire_once && b.fire_held);
    b.fire_held = in.fire;
    if (b.weapon.name.empty()) return;
    bool began;
    const bool leaves = b.windup.step(b.weapon, b.ammo, pull, in.alt_fire, t, step, b.next_fire, began);
    if (began) b.last_shot = t;
    if (!leaves) return;
    if (b.weapon.looks) return place_scout_camera(b, bi);
    if (b.weapon.heals) return heal(t, b.pos, b.team, b.tmpl, b.hp, b.weapon, b.ammo, b.next_fire, b.last_shot, static_cast<int>(bi));
    if (t < b.next_fire || !b.ammo.take(t, b.weapon)) return;
    b.next_fire = t + b.weapon.interval;
    if (b.weapon.detonates) return b.last_shot = t, set_off(static_cast<int>(bi));
    shoot(b, bi, b.windup.power);
    if (b.weapon.fire_delay > 0) b.windup.power = 0;
}

// The original's FireArms::placeScoutCamera: 30 m over the soldier, looking at what the binoculars look at
void Game::place_scout_camera(const Bot& b, size_t bi) {
    scout_cameras_.erase(static_cast<int>(bi));
    const float yaw = b.yaw / 57.29578f, pitch = b.pitch / 57.29578f, sight = 10000, above = 30;
    const float d[3] = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    const float eye[3] = {b.pos[0], b.pos[1] + eye_height(b.posture), b.pos[2]};
    const float far = phys.distance(eye, d, sight, b.ch);
    if (far >= sight) return;  // the sky
    ScoutCamera c;
    c.number = ++scout_camera_, c.team = b.team, c.until = now + 120, c.tmpl = b.weapon.projectile;  // its timeToLive
    for (int i = 0; i < 3; ++i) c.target[i] = eye[i] + d[i] * far;
    const float down = eye[1] + above - c.target[1];
    c.at = translate(eye[0], eye[1] + above, eye[2]) * rotation_ypr(b.yaw, std::atan2(down, far * std::cos(pitch)) * 57.29578f, 0);
    scout_cameras_[static_cast<int>(bi)] = c;
}

void Game::shoot(Bot& b, size_t bi, float power) {
    if (opt.client || b.weapon.fire_delay <= 0) b.last_shot = now;  // else since the arm began to swing; a client only hears of the throw
    if (b.weapon.unzoom > 0) b.unzoomed_until = now + b.weapon.unzoom;  // this weapon's: a pistol fired before does not close the scope
    const float yaw = b.yaw / 57.29578f, pitch = b.pitch / 57.29578f;
    const float d[3] = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    float pos[3], vel[3];
    for (int i = 0; i < 3; ++i) pos[i] = b.pos[i] + d[i] * 0.6f, vel[i] = d[i] * b.weapon.velocity * power;
    pos[1] += eye_height(b.posture);
    if (b.weapon.fire_delay > 0) b.windup.gone_at = now;
    deviate(vel, b.dev.total, rng, b.in.number > 0 ? b.in.number - 1 : b.in.number);
    b.dev.shot(b.weapon);
    if (b.human && !opt.client) b.recoil.shot(b.weapon, b.in.number);
    if (opt.client && b.weapon.networked) return;  // the server's own object shows it
    const int id = fire(b.weapon, pos, vel, -1, b.ch, b.team);
    if (id >= 0 && b.weapon.bounce && b.weapon.ttl > 60) placed.push_back({id, b.weapon.near, static_cast<int>(bi), b.weapon.radius, now, b.weapon.projectile});
    effect(b.weapon.muzzle, pos, d, false);
    sounds.push_back({b.weapon.name, {pos[0], pos[1], pos[2]}, static_cast<int>(bi)});
}

void Game::serve(float t, float dt) {
    now = t;
    sounds.clear();
    placed_charges();
    for (auto c = scout_cameras_.begin(); c != scout_cameras_.end();) c = c->second.until <= t ? scout_cameras_.erase(c) : std::next(c);
    think(t, dt);
    seat_crews(), bodies();
    phys.step(dt);
    apply_hits();
    footsteps(t, dt);  // also what motion_states() goes by: falling, swimming, jumping
    landing_gear(dt);
}

int Game::add_human(const std::string& name, int tm, int place) {
    int people[3] = {}, best = place;
    for (const Bot& b : bots)
        if (b.human) ++people[std::clamp(b.team, 0, 2)];
    if (tm != 1 && tm != 2) tm = people[1] < people[2] ? 1 : 2;
    for (int side : {tm, 3 - tm})  // unless told which: a dead bot's place first
        for (size_t i = 0; i < bots.size(); ++i)
            if (const Bot& b = bots[i]; place < 0 && b.team == side && !b.human && (best < 0 || (bots[static_cast<size_t>(best)].team == side && !bots[static_cast<size_t>(best)].dead && b.dead)))
                best = static_cast<int>(i);
    if (best < 0) return -1;
    Bot& b = bots[static_cast<size_t>(best)];
    if (!b.dead) {
        leave(b);
        phys.kill_character(b.ch);
        b.dead = true;
    }
    b.human = true, b.wants_spawn = false, b.name = name, b.in = {}, b.died_at = now, b.tally = {}, b.want_veh = -1;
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
    b.human = false, b.died_at = now, b.name = bot_name(b.team), b.tally = {}, b.move_f = b.move_r = 0;
    equip(b);
}

void Game::take_side(int who, int tm) {
    Bot& b = bots.at(static_cast<size_t>(who));
    if (b.team == tm || !team_skins.count(tm)) return;
    b.team = tm, b.tmpl = team_skins[tm], b.spawn_group = 0, b.wants_spawn = false;
    if (!b.human) b.name = bot_name(tm), b.tally = {};
    equip(b);
}

// As the original's GameServer::setTeam: the side first, then the death of whoever was alive, which is nobody's kill.
// The bot that takes the place over is ours, so that the sides stay as large as they were.
void Game::change_side(int who, int tm) {
    Bot& b = bots.at(static_cast<size_t>(who));
    if (!b.human) return;
    int people[3] = {}, swap = -1;
    for (const Bot& o : bots)
        if (o.human && &o != &b) ++people[std::clamp(o.team, 0, 2)];
    if (tm != 1 && tm != 2) tm = people[1] == people[2] ? b.team : people[1] < people[2] ? 1 : 2;
    const int from = b.team;
    if (tm == from || !team_skins.count(tm)) return;
    for (size_t i = 0; i < bots.size(); ++i)  // a dead one first
        if (const Bot& o = bots[i]; o.team == tm && !o.human && (swap < 0 || (!bots[static_cast<size_t>(swap)].dead && o.dead))) swap = static_cast<int>(i);
    take_side(who, tm);
    if (!b.dead) leave(b), hurt(b, b.hp, 0);
    if (swap < 0) return;
    Bot& o = bots[static_cast<size_t>(swap)];
    if (!o.dead) {
        leave(o);
        phys.kill_character(o.ch);
        o.dead = true, o.died_at = now;
    }
    take_side(swap, from);
}

void Game::recoil(Bot& b) {
    if (std::exchange(b.recoiled, b.in.number) == b.in.number) return;
    if (b.dead || b.veh >= 0) return void(b.recoil.left = 0);
    float turn, up;
    b.recoil.kick(b.weapon, b.posture, turn_axis(b.in.forward, b.in.right), turn, up);
    b.yaw = std::remainder(b.yaw + turn, 360.0f), b.pitch = std::clamp(b.pitch + up, -85.0f, 85.0f);
}

void Game::human_input(int who, const GameInput& in, float turn, float up) {
    Bot& b = bots.at(static_cast<size_t>(who));
    recoil(b);  // of an action that got no step of its own: two came at once
    const GameInput held = b.in;  // pressed since the last step and not yet used
    b.in = in;
    b.in.use = in.use || held.use, b.in.reload = in.reload || held.reload;
    b.in.prone = in.prone != held.prone;
    if (b.in.select < 0) b.in.select = held.select;
    if (b.in.seat < 0) b.in.seat = held.seat;
    if (b.dead || b.veh >= 0) return;
    // Zoomed, the view turns slower by the weapon's zoomFov (the original's BFSoldier::handlePlayerInput)
    if (b.zoomed && now >= b.unzoomed_until) turn *= b.weapon.zoom_fov, up *= b.weapon.zoom_fov;
    b.yaw = std::remainder(b.yaw + turn, 360.0f), b.pitch = std::clamp(b.pitch + up, -85.0f, 85.0f);
}

void Game::human_spawn(int who, int group, int kit) {
    Bot& b = bots.at(static_cast<size_t>(who));
    if (!b.dead) return;
    b.spawn_group = group, b.kit = std::clamp(kit, 0, 4), b.wants_spawn = group != 0;
}

void Game::soldier_view(const Bot& b, SoldierView& v) const {
    if (b.dead) {
        death_view(b.ch, 0, v);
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
    if (!w.empty()) arm_states(v, w, gun, side ? b.side_ammo : b.ammo, b.last_shot, b.posture, b.raised);
    flinching(b.ch, b.last_shot, v);
    if (b.windup.empty_hand(b.weapon, now)) v.held_parts = 0;
    if (seat) v.lower = seat->lower, v.upper = seat->upper, v.half = seat->show == 2, v.weapon.clear(), v.held_parts = 0;  // c_AsmHideWeapon
    else if (b.veh < 0) motion_states(b.ch, b.human ? b.move_f : b.moving ? 1.0f : 0.0f, v);
}

std::vector<SoldierState> Game::soldier_states() const {
    std::vector<SoldierState> out;
    out.reserve(bots.size());
    for (const Bot& b : bots) {
        SoldierState s;
        s.life = b.life, s.human = b.human, s.dead = b.dead, s.team = b.team, s.kit = b.kit, s.tmpl = b.tmpl, s.name = b.name;
        s.yaw = b.yaw, s.pitch = b.pitch, s.hp = std::max(0.0f, b.hp), s.veh = b.veh, s.seat = b.vseat, s.tally = b.tally;
        std::copy(b.pos, b.pos + 3, s.pos);
        if (!b.dead && b.veh < 0) {
            phys.character_position(b.ch, s.pos), phys.character_velocity(b.ch, s.vel);
            s.parachute = phys.parachute_open(b.ch), s.on_ground = phys.character_on_ground(b.ch);
            s.forward = b.human ? b.pace[0] / 127 : b.moving ? 1.0f : 0.0f, s.right = b.human ? b.pace[1] / 127 : 0;
            s.recoil = b.recoil.left;
            s.zoomed = b.zoomed && now >= b.unzoomed_until, s.alt_held = b.alt_held;
        }
        // A bot has no trigger: it is held for a moment with each shot
        if (!b.dead) s.fire = b.human ? b.in.fire : now - b.last_shot < 0.1f;
        if (!b.dead && b.human) s.alt_fire = b.in.alt_fire;
        else if (!b.dead && b.veh >= 0)
            if (const Seat& st = vehicles[static_cast<size_t>(b.veh)].seats[static_cast<size_t>(b.vseat)]; !st.alt.name.empty() && st.next_alt > 0) s.alt_fire = now - (st.next_alt - st.alt.interval) < 0.1f;
        if (b.dead && b.life && b.ch >= 0) phys.character_velocity(b.ch, s.vel);  // its body, falling
        SoldierView v;
        soldier_view(b, v);
        s.lower = v.lower, s.upper = v.upper;
        const bool side = on_sidearm(b, now);
        const Ammo& a = side ? b.side_ammo : b.ammo;
        s.weapon = side ? b.sidearm.name : b.weapon.name;
        if (!a.unlimited) s.rounds = a.rounds, s.mags = a.spare + 1;
        if (b.dead && b.wants_spawn) s.spawn_group = b.spawn_group;
        if (b.dead) s.killer = b.killer, s.killed_with = b.killed_with;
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
        s.rates = phys.part_rates(v.id), s.engine = phys.engine(v.id, s.steer), s.springs = phys.springs(v.id), s.footing = phys.footing(v.id);
        for (const Seat& st : v.seats) {
            const int seat = static_cast<int>(s.seats.size());
            s.seats.push_back(lower(st.pco));
            for (const auto& [w, a] : {std::pair<const WeaponDef&, const Ammo&>{st.weapon, st.ammo}, {st.alt, st.alt_ammo}})
                if (!w.name.empty()) s.ammo[{seat, lower(w.name)}] = a.unlimited ? std::array<int, 2>{-1, -1} : std::array<int, 2>{a.rounds, a.spare + 1};
        }
        out.push_back(std::move(s));
    }
    return out;
}

// ---- a client's game ----

int same_seat(const std::vector<std::string>& from, int i, const std::vector<std::string>& to) {
    if (i <= 0 || static_cast<size_t>(i) >= from.size()) return i == 0 ? 0 : -1;
    const std::string& name = from[static_cast<size_t>(i)];
    auto before = std::count(from.begin() + 1, from.begin() + i, name);
    for (size_t k = 1; k < to.size(); ++k)
        if (to[k] == name && before-- == 0) return static_cast<int>(k);
    return -1;
}

std::array<float, 3> Game::player_position() const {
    if (player_dead) return {player_died[0], player_died[1], player_died[2]};
    std::array<float, 3> p{};
    phys.character_position(player, p.data());
    return p;
}

void Game::push_player(const float by[3]) {
    if (player_dead || cur >= 0) return;
    float p[3], v[3];
    phys.character_position(player, p), phys.character_velocity(player, v);
    for (int i = 0; i < 3; ++i) p[i] += by[i];
    phys.move_character(player, p, v);
}

void Game::show(const Shown& s) {
    // Vehicles: each object is the one of ours of that template, the nearest to where ours starts
    std::vector<char> used(vehicles.size(), 0);
    for (auto i = shown_vehicles_.begin(); i != shown_vehicles_.end();)
        if (s.vehicles.count(i->first)) used[(i++)->second] = 1;
        else i = shown_vehicles_.erase(i);
    for (const auto& [id, v] : s.vehicles) {
        auto at = shown_vehicles_.find(id);
        const bool fresh = at == shown_vehicles_.end();
        if (fresh) {
            size_t best = vehicles.size();
            float near = 1e30f;
            for (size_t i = 0; i < vehicles.size(); ++i) {
                if (used[i] || lower(vehicles[i].name) != v.name) continue;
                const float* a = vehicles[i].start.m;
                const float d = std::hypot(a[12] - v.at.m[12], a[13] - v.at.m[13], a[14] - v.at.m[14]);
                if (d < near) near = d, best = i;
            }
            if (best == vehicles.size()) continue;  // shortcut: one our spawners do not make is not drawn; add it if a server has such
            used[best] = 1, at = shown_vehicles_.emplace(id, best).first;
        }
        auto was = shown_before_.find(id);
        show_vehicle(vehicles[at->second], v, was == shown_before_.end() ? nullptr : &was->second, fresh);
    }
    shown_before_ = s.vehicles;
    for (size_t i = 0; i < vehicles.size(); ++i) {
        vehicles[i].team = 0;
        for (Seat& st : vehicles[i].seats) st.who = -2;
        if (used[i]) continue;
        const float still[3] = {};
        phys.set_motion(vehicles[i].id, translate(500.0f * static_cast<float>(i), -9000, 0), still, still);  // the server has none now: out of sight, apart: hidden ships in one place would collide all the time
    }
    // Soldiers: ours is the player, the others take places of their team
    for (auto i = shown_places_.begin(); i != shown_places_.end();) {
        auto p = s.soldiers.find(i->first);
        Bot& b = bots[i->second];
        if (p != s.soldiers.end() && p->second.team == b.team && p->first != s.me) {
            ++i;
            continue;
        }
        if (p != s.soldiers.end() && p->second.team != b.team && p->second.name == b.name) joined(b.name, p->second.team);
        phys.kill_character(b.ch);
        b.dead = true, b.life = 0, b.veh = -1, b.pos[1] = -10000;
        i = shown_places_.erase(i);
    }
    std::vector<char> taken(bots.size(), 0);
    for (const auto& [n, i] : shown_places_) taken[i] = 1;
    for (const auto& [n, p] : s.soldiers) {
        int veh = -1, at = -1;
        if (p.veh >= 0)
            if (auto v = shown_vehicles_.find(static_cast<uint16_t>(p.veh)); v != shown_vehicles_.end()) {
                Veh& ours = vehicles[v->second];
                std::vector<std::string> names;
                for (const Seat& st : ours.seats) names.push_back(lower(st.pco));
                at = same_seat(s.vehicles.at(v->first).seats, p.seat, names);
                if (at >= 0 && static_cast<size_t>(at) < ours.seats.size()) veh = static_cast<int>(v->second), ours.team = p.team;
            }
        if (n == s.me) {
            show_player(p, veh, at);
            if (veh >= 0) vehicles[static_cast<size_t>(veh)].seats[static_cast<size_t>(at)].who = -1;
            continue;
        }
        auto i = shown_places_.find(n);
        if (i == shown_places_.end()) {
            size_t k = 0;
            while (k < bots.size() && (taken[k] || bots[k].team != p.team)) ++k;
            if (k == bots.size()) continue;  // more on a side than half of the most players: not drawn
            taken[k] = 1, i = shown_places_.emplace(n, k).first;
        }
        show_soldier(bots[i->second], i->second, p, veh, at);
        if (veh < 0) continue;
        Veh& v = vehicles[static_cast<size_t>(veh)];
        Seat& st = v.seats[static_cast<size_t>(at)];
        st.who = static_cast<int>(i->second);
        // No rounds tell of the shots of a gun without a limit: its trigger does
        if (p.fire && !p.dead && st.ammo.unlimited) refresh_muzzles(v), fire_seat(v, static_cast<size_t>(at), p.team, now);
    }
    show_thrown(s.thrown);
    for (size_t i = 0; i < s.flags.size() && i < game.flags.size(); ++i)
        if (const int was = std::exchange(game.flags[i].team, s.flags[i]); was != s.flags[i] && flags_shown_) flag_line(game.flags[i], was);
    flags_shown_ = flags_shown_ || !s.flags.empty();
    for (int t = 1; t <= 2; ++t) game.tickets[static_cast<size_t>(t)] = s.tickets[t], game.score[static_cast<size_t>(t)] = s.score[t], game.rounds_won[static_cast<size_t>(t)] = s.rounds_won[t];
    // shortcut: the server does not say who won: the side with tickets left
    game.winner = !s.over ? 0 : s.tickets[1] >= s.tickets[2] ? 1 : 2;
}

// The server moves and ends what is thrown. The player's own has flown here since the click: the first object of its kind
// near it takes it over.
void Game::show_thrown(const std::map<uint16_t, Thrown>& all) {
    for (auto i = shown_thrown_.begin(); i != shown_thrown_.end();)
        if (all.count(i->first)) ++i;
        else phys.explode(i->second, false), i = shown_thrown_.erase(i);
    for (const auto& [id, s] : all) {
        const float* to = s.at.m + 12;
        auto have = shown_thrown_.find(id);
        if (s.over) {
            if (have == shown_thrown_.end()) continue;
            phys.lead(have->second, to, 0.01f), phys.explode(have->second, s.exploded);
            shown_thrown_.erase(have);
            continue;
        }
        if (have == shown_thrown_.end()) {
            int ours = -1;
            float near = 15;
            for (const auto& [shot, th] : thrown_) {
                const float far = std::hypot(th.at.m[12] - to[0], th.at.m[13] - to[1], th.at.m[14] - to[2]);
                if (th.own && !th.over && th.tmpl == s.tmpl && far < near &&
                    std::none_of(shown_thrown_.begin(), shown_thrown_.end(), [&, n = shot](const auto& x) { return x.second == n; })) near = far, ours = shot;
            }
            if (ours < 0) {
                auto w = throwers_.find(s.tmpl);
                if (w == throwers_.end()) {
                    w = throwers_.emplace(s.tmpl, WeaponDef{}).first;
                    for (const auto& [name, t] : con.templates["objecttemplate"])
                        for (const auto& [k, a] : t.props)
                            if (w->second.name.empty() && k == "projectiletemplate" && !a.empty() && lower(a[0]) == s.tmpl) w->second = weapon_def(con, name);
                }
                const float still[3] = {};
                if (w->second.name.empty() || (ours = fire(w->second, to, still, -1, -1, s.team)) < 0) continue;
            }
            have = shown_thrown_.emplace(id, ours).first;
        }
        phys.lead(have->second, to, 0.05f);  // a little over a tick, so that it does not stop between two
        if (auto th = thrown_.find(have->second); th != thrown_.end()) std::copy(s.at.m, s.at.m + 12, th->second.at.m);
    }
}

void Game::hear_death(int kind, const std::string& killer, int side, const std::string& weapon, const std::string& victim) {
    if (kind == 6) return note(killer + " " + word("TEAM_KILL"));  // the server tells of the victim apart
    Killer k;
    k.name = killer, k.weapon = display(weapon), k.team = side;
    if (kind == 3 && victim == opt.player_name)  // for the death camera
        for (size_t i = killer_ = -1; ++i < bots.size();)
            if (bots[i].name == killer) killer_ = static_cast<int>(i);
    kill_line(kind == 3 ? &k : nullptr, victim, 0);
}

void Game::hear_radio(int who, int number) {
    const auto i = shown_places_.find(who);
    if (i == shown_places_.end() || player < 0 || player_dead) return;
    const Bot& b = bots[i->second];
    const RadioLine m = radio_line(number, b.team);
    if (b.dead || m.text.empty()) return;
    float p[3];
    if (b.veh < 0) std::copy(b.pos, b.pos + 3, p);
    else std::copy_n(phys.transform(vehicles[static_cast<size_t>(b.veh)].id).m + 12, 3, p);
    say(m, b.name, b.team, b.tmpl, p, static_cast<int>(i->second));
}

void Game::show_vehicle(Veh& v, const VehicleState& s, const VehicleState* before, bool fresh) {
    if (fresh) {
        ++v.life, v.wrecked = false, v.gear_down = true, v.gear_moving = 0;
        phys.reset_vehicle(v.id, s.at);
        for (Seat& st : v.seats) st.ammo = Ammo::full(st.weapon), st.alt_ammo = Ammo::full(st.alt);
    }
    v.hp = s.hp;
    if (s.wrecked && !v.wrecked) wreck(v);
    // Part of the way to where the server has it: evens out what arrives early or late
    Mat4 at = phys.transform(v.id);
    const float off = std::hypot(s.at.m[12] - at.m[12], s.at.m[13] - at.m[13], s.at.m[14] - at.m[14]);
    float turned = 0;
    for (int i = 0; i < 11; ++i) turned = std::max(turned, std::fabs(s.at.m[i] - at.m[i]));
    if (off > 0.02f || turned > 0.01f) {
        const float part = off > 5 || turned > 0.5f ? 1.0f : 0.4f;
        for (int i = 0; i < 15; ++i) at.m[i] += (s.at.m[i] - at.m[i]) * part;
        phys.set_motion(v.id, at, s.vel, s.spin);
    }
    v.revs = s.engine.state;
    if (v.plane) phys.set_propellers(v.id, s.engine);  // its sound and landing gear go by them
    std::vector<std::string> names;
    for (const Seat& st : v.seats) names.push_back(lower(st.pco));
    for (const auto& [part, a] : s.angles)
        if (int seat = same_seat(s.seats, part.first, names); seat >= 0) phys.set_part_angle(v.id, seat, part.second, a);
    for (const auto& [part, a] : s.ammo) {
        const int k = same_seat(s.seats, part.first, names);
        if (k < 0 || static_cast<size_t>(k) >= v.seats.size() || a[0] < 0) continue;
        Seat& st = v.seats[static_cast<size_t>(k)];
        const bool main = lower(st.weapon.name) == part.second;
        if (!main && lower(st.alt.name) != part.second) continue;
        Ammo& ammo = main ? st.ammo : st.alt_ammo;
        if (before && !fresh)  // rounds gone since the last update: shots
            if (auto was = before->ammo.find(part); was != before->ammo.end() && was->second[0] > a[0])
                for (int each = (main ? st.weapon : st.alt).rounds_a_shot(), n = std::min((was->second[0] - a[0] + each - 1) / each, 4); n > 0; --n) {
                    ammo.rounds = std::max(ammo.rounds, each), ammo.reload_until = -1, ammo.heat = 0, st.next_fire = st.next_alt = 0;
                    if (main) fire_seat(v, static_cast<size_t>(k), v.team, now);
                    else drop(v, st, now, v.team);
                }
        ammo.rounds = a[0], ammo.spare = std::max(0, a[1] - 1);
    }
}

// The posture an animation state's name tells of; -1: it does not (in the air, on a ladder, seated).
static int pose_of(const std::string& lower_state) {
    const auto is = [&](const char* s) { return lower_state.rfind(s, 0) == 0; };
    return is("lb_lie") ? 2 : is("lb_crouch") ? 1 : is("lb_run") || is("lb_strafe") || is("lb_forward") || is("lb_backward") || is("lb_stand") ? 0 : -1;
}

static bool reloads(const std::string& upper_state) {
    return upper_state.rfind("ub_standreload", 0) == 0 || upper_state.rfind("ub_liereload", 0) == 0;
}

void Game::show_fall(int ch, const SoldierState& s) {
    Stride& st = strides_[ch];
    st.flight = s.lower == "lb_explosionforward" ? 1 : s.lower == "lb_explosionbackward" ? -1 : 0;
    if (s.lower.find("survive") != std::string::npos && now - st.down_at >= 3)
        st.down_at = s.lower.find("standup") != std::string::npos ? now - 1 : now, st.on_face = s.lower.find("front") != std::string::npos;
    if (s.upper.rfind("ub_hit", 0) == 0 && (now - st.hit_at >= 1 || st.hit != s.upper.substr(3))) st.hit = s.upper.substr(3), st.hit_at = now;
    if (!s.dead) return st.death.clear();
    const std::string how = s.lower.rfind("lb_", 0) == 0 ? s.lower.substr(3) : "diecheststand";
    if (!st.flight && how != st.death) st.death = how, st.dead_at = now;
}

void Game::show_soldier(Bot& b, size_t bi, const SoldierState& s, int veh, int seat) {
    b.human = true;  // moved by what comes over the network, not by our AI
    b.name = s.name, b.tally = s.tally, b.ping = s.ping, b.person = s.human, b.kit = s.kit;
    if (s.life == 0) return;  // has not spawned yet
    const bool fresh = b.life != s.life;
    b.life = s.life;
    if (s.hp < b.hp && !fresh && !b.dead) voice(b.ch, b.pos, b.tmpl, static_cast<int>(bi), s.dead);
    b.hp = s.hp;
    if (s.dead) {
        if (!b.dead || fresh) phys.kill_character(b.ch), b.died_at = fresh ? -1000.0f : now;
        const float part = fresh || b.veh >= 0 ? 1.0f : 0.3f;
        for (int i = 0; i < 3; ++i) b.pos[i] += (s.pos[i] - b.pos[i]) * part;
        show_fall(b.ch, s);
        if (fresh) strides_[b.ch].dead_at = -1;
        b.dead = true, b.veh = b.vseat = -1;
        return;
    }
    show_fall(b.ch, s);
    const bool was_dead = b.dead || fresh, on_foot = veh < 0;
    b.dead = false, b.yaw = s.yaw, b.pitch = s.pitch;
    if (fresh || lower(b.weapon.name) != lower(s.weapon)) {
        b.weapon = weapon_def(con, s.weapon), b.sidearm = WeaponDef{}, b.ammo = Ammo::full(b.weapon), b.last_shot = -10;
        auto model = armory_.find(lower(b.weapon.name));
        b.held_first = model == armory_.end() ? 0 : model->second.first, b.held_parts = model == armory_.end() ? 0 : model->second.second;
    } else if (on_foot && b.veh < 0) {
        for (int n = std::min(b.ammo.rounds - s.rounds, 4); s.rounds >= 0 && !b.weapon.heals && n > 0; --n) shoot(b, bi);
        if (b.weapon.heals && s.rounds >= 0 && s.rounds < b.ammo.rounds)
            b.last_shot = now, sounds.push_back({b.weapon.name, {b.pos[0], b.pos[1] + 1, b.pos[2]}, static_cast<int>(bi)});
    }
    if (s.rounds >= 0) b.ammo.rounds = s.rounds, b.ammo.spare = std::max(0, s.mags - 1);
    if (!reloads(s.upper)) b.ammo.reload_until = -1;
    else if (!b.ammo.reloading(now)) b.ammo.reload_until = now + b.weapon.reload;
    const bool got_out = b.veh >= 0 && on_foot;
    b.veh = veh, b.vseat = on_foot ? -1 : seat;
    phys.set_character_active(b.ch, on_foot);
    if (!on_foot) return;
    if (int p = pose_of(s.lower); p >= 0 && p != b.posture && phys.set_posture(b.ch, p)) b.posture = p;
    if (s.parachute && !phys.parachute_open(b.ch)) phys.open_parachute(b.ch, chute_k);
    if (s.lower.find("jump") != std::string::npos && now - strides_[b.ch].jumped > 1.5f) strides_[b.ch].jumped = now;
    const float yaw = s.yaw / 57.29578f, fx = std::sin(yaw), fz = std::cos(yaw);
    b.move_f = (s.vel[0] * fx + s.vel[2] * fz) / 6, b.move_r = (s.vel[0] * fz - s.vel[2] * fx) / 6;  // for the way it steps
    b.moving = std::fabs(b.move_f) > 0.1f || std::fabs(b.move_r) > 0.1f;
    float at[3];
    phys.character_position(b.ch, at);
    const float off = std::hypot(s.pos[0] - at[0], s.pos[1] - at[1], s.pos[2] - at[2]), part = was_dead || got_out || off > 3 ? 1.0f : 0.3f;
    for (int i = 0; i < 3; ++i) at[i] += (s.pos[i] - at[i]) * part;
    phys.move_character(b.ch, at, s.vel);  // and on, until the next update
    std::copy(at, at + 3, b.pos);
}

void Game::joined(const std::string& who, int tm) { note(who + " " + word("JOINED_THE") + " " + word(tm == 1 ? "AXIS_TEAM" : "ALLIED_TEAM"), "", tm); }

void Game::show_side(int tm) {
    const auto b = bodies_.find(tm);
    if (tm == team || b == bodies_.end()) return;
    for (const auto& [first, parts] : {std::pair(sol_first, sol_parts), std::pair(fp_first, fp_parts)})
        for (size_t i = 0; i < parts; ++i) scene[first + i].world = translate(0, -10000, 0);
    team = tm, soldier_tmpl = b->second.tmpl;
    sol_first = b->second.first, sol_parts = b->second.parts, fp_first = b->second.fp_first, fp_parts = b->second.fp_parts;
    spawn.chosen = spawn.lost = false, spawn.group = 0;
    parachute_of(soldier_tmpl);
    std::printf("you are on team %d now\n", team);
    joined(opt.player_name, team);
}

void Game::show_player(const SoldierState& s, int veh, int at) {
    show_side(s.team);
    if (s.life != 0 && s.life != player_life_ && !s.dead) {  // spawned
        player_life_ = s.life, player_dead = false, lying = false, posture = 0;
        equip_player(s.kit);
        for (size_t i = 0; i < loadout.size(); ++i)
            if (lower(loadout[i].first.name) == lower(s.weapon)) slot = i;
        if (!loadout.empty()) hand = loadout[slot].first, hand_ammo = loadout[slot].second;
        phys.set_character_active(player, true), phys.set_posture(player, 0);
        phys.place_character(player, s.pos[0], s.pos[1], s.pos[2]);
        cam.yaw = s.yaw / 57.29578f, cam.pitch = 0, cur = -1, player_hp = s.hp;
        std::printf("spawned at %.0f %.0f %.0f with %s\n", s.pos[0], s.pos[1], s.pos[2], hand.name.c_str());
    }
    respawn_at = now + s.spawn_in, own_tally_ = s.tally, own_ping_ = s.ping, opt.player_name = s.name;
    if (s.dead) {
        if (s.life != 0) show_fall(player, s);
        if (player_dead) {
            for (int i = 0; i < 3 && s.life != 0; ++i) player_died[i] += (s.pos[i] - player_died[i]) * 0.3f;
            return;
        }
        player_dead = true, player_died_at = now, player_hp = 0, cur = -1;
        std::copy(s.pos, s.pos + 3, player_died);
        voice(player, player_died, soldier_tmpl, -1, true);
        phys.set_character_active(player, false);
        std::printf("you died\n");
        return;
    }
    if (player_dead) return;
    show_fall(player, s);
    if (s.hp < player_hp) {
        const auto p = player_position();
        voice(player, p.data(), soldier_tmpl, -1, false);
    }
    player_hp = s.hp;
    if (veh != cur) {
        if (cur >= 0 && veh < 0) phys.place_character(player, s.pos[0], s.pos[1], s.pos[2]);
        phys.set_character_active(player, veh < 0);
        lying = false, posture = 0;
        phys.set_posture(player, 0);
    }
    cur = veh, seat = std::max(at, 0);
    if (cur >= 0) return;
    // What we did ourselves holds until the server has disagreed for a while
    if (int p = pose_of(s.lower); pose_off_(p >= 0 && p != posture, now)) lying = p == 2;
    const bool same = lower(hand.name) == lower(s.weapon);
    if (!ammo_off_(!same || (s.rounds >= 0 && (s.rounds != hand_ammo.rounds || std::max(0, s.mags - 1) != hand_ammo.spare)), now)) return;
    for (size_t i = 0; i < loadout.size() && !same; ++i)
        if (lower(loadout[i].first.name) == lower(s.weapon)) select(i);
    if (s.rounds >= 0 && lower(hand.name) == lower(s.weapon)) hand_ammo.rounds = s.rounds, hand_ammo.spare = std::max(0, s.mags - 1), hand_ammo.reload_until = -1;
}

std::map<int, SpawnGroup> Game::spawn_groups() const {
    std::map<int, SpawnGroup> all;
    std::map<int, int> points;
    for (const auto& [group, tm] : group_team_) all[group].team = tm;
    for (const SpawnPt& sp : spawn_points) {
        SpawnGroup& g = all[sp.group];
        const float n = static_cast<float>(++points[sp.group]);  // the middle of its points
        g.x += (sp.pos[0] / info.world_size - g.x) / n, g.z += (sp.pos[2] / info.world_size - g.z) / n;
        if (const int tm = spawn_team(sp, 1)) g.team = tm, g.active = true;
    }
    return all;
}

}  // namespace obf
