# Measuring the original game (roadmap D)

Our vehicle handling and several game rules are read from field names or guessed ([debt.md](../roadmap/debt.md)). Measurements already fixed some of them: a timed Sherman climb up the Omaha Beach draw (17.2 s) and the 2026-11-13 Berlin recording (running soldier, T34 top speeds, starts and turns) calibrate the gearbox and the soldier run ([vehicles.md](../formats/vehicles.md#measured-on-the-original)). This page lists the measurements that fix the most per minute of your time. All of them run in **one El Alamein session of about 40 minutes**, alone on your own server.

## How we measure

**Alone on a dedicated server, with the relay recording.** Use the setup of [record-network.md](record-network.md) (sections 1–4), with the changes below. You have the map to yourself: no bots get in the way or change the tickets. The relay recording also carries your soldier's or vehicle's **position about 20 times a second** (the "control object" in [network.md](../formats/network.md#payload)). From it the agent computes distances and speeds with `tools/bfnet.py track` (position, speed and soldier / vehicle id per packet; `--from` / `--to` seconds give one run's path, straight distance, mean and top speed) and reads the tickets with `tools/bfnet.py tickets`, so for most measurements you only drive and note when each run starts. Without the relay, the measurements still work with a stopwatch, less exactly.

Changes to the settings of [record-network.md](record-network.md):
- `game.serverGameTime 60`: one long round;
- `game.serverEventLogging 1`, as there;
- `maplist.con`, the whole file:

  ```
  game.addLevel el_alamein GPM_CQ bf1942
  game.setCurrentLevel el_alamein GPM_CQ bf1942
  ```

Name the recording `~/bf1942-recordings/measure-<date>.jsonl` and give the relay `3000` seconds.

**Video.** Record the screen for the whole session. Windows' Xbox Game Bar: Win+Alt+R starts and stops recording. Set 60 fps first under Settings → Gaming → Captures. The files land in your Videos folder, under Captures. OBS works as well. You do not need to read times off the video yourself: give the agent its path, and it reads it frame by frame (±1/60 s). The video carries your player name, so keep it out of the repository like the recording.

**Stopwatch.** Start it when you press Enter on the relay command, as in record-network.md. Note the stopwatch time of the **start of every run** in the results table. That is how the agent finds each run in the recording and the video.

**Accuracy.** Stopwatch alone: ±0.2 s per reading (reaction time). Video: ±0.02 s. Recording: positions every ~0.05 s, as exact as the server's own. Repeat each run as listed. The spread between repetitions tells us how far to trust the result.

**Spots.** El Alamein, Allies (British). Outposts carry the level's own flag names (`EastOpenBase`, `NorthOpenBase`, `SouthOpenBase`), not checked against the compass:
- **Allied base**: your spawn, with three Willys jeeps, Shermans, an M10, a half-track and a Priest;
- **the airstrip**: the flat strip just below the base, with three Spitfires and a B-17;
- **outposts**: three neutral flags, East, North and South. The East outpost is the nearest to the Allied base, about 670 m;
- **Axis base**: across the map, 1,327 m from the Allied base flag in a straight line.

Our engine has no position readout. The agent repeats each run in ours at the same spots, taken from the level files. To try one yourself: `play.bat El_Alamein --play 2 --drive Willy` starts you in the nearest parked Willys.

## The measurements

Order chosen to save travel. Times in brackets are your minutes per step.

### 1. Thompson: rate of fire, reload, magazines (4 min)

Spawn with the **Medic** kit (Thompson). Its template says 30 rounds a magazine, 5 magazines, reload 4.8 s. Two questions: is the loaded magazine one of the 5, and is the reload really 4.8 s?

1. Write down the HUD ammo display at spawn: rounds and magazines.
2. Hold fire until the magazine is empty. Video gives the time from first to last shot.
3. The reload starts by itself, or press R. Write down when you could fire again; the video times it.
4. Repeat until no rounds are left at all. Count the full magazines you fired.
5. Repeat once with a reload started by R with a half-full magazine. Do the remaining rounds come back, or are they lost?

Record: the ammo display at spawn, time to empty (×2), reload time (×3), the total magazines fired, what happened to the half magazine.

### 2. Soldier running speed (2 min)

Ours: 6.13 m/s, measured on the Berlin recording ([vehicles.md](../formats/vehicles.md#measured-on-the-original)); this run checks it on open ground. On flat ground at the base, run straight ahead for 15 s, ×3, with a short stop between runs. No crouching, no jumping.

Record: start of each run. Without the relay, run between two things whose distance you can pace out, or skip this one.

### 3. Sherman: turning on the spot (3 min)

Ours: 64 °/s on the spot, from the template and a factor of ours; turns at speed match the Berlin recording, on-the-spot turns are unmeasured ([debt.md](../roadmap/debt.md), "Tank turn rate"). Take a Sherman at the base, on flat ground, engine idle. Hold **turn left only** (no throttle) for three full turns, then **turn right only** for three.

On the video, the agent times the passes of one landmark at the screen centre. Pick a building or a tank in front of you to make that easy.

Record: start of each direction; anything odd (does it creep forward, does it need the throttle to turn at all?).

### 4. Sherman: top speed on flat ground (3 min)

From a standstill on the flattest open ground near the base, full throttle **straight** for 40 s, ×2 (turn around between runs). Do not steer unless you must.

Record: start of each run; whether the ground was flat; if you had to steer. Stopwatch fallback: the time to the East outpost flag, driving straight at it from the base flag (about 670 m, if the ground allows).

### 5. Willys: acceleration and top speed (3 min)

Take the Willys parked by the airstrip, or drive one there. From a standstill on the airstrip, full throttle **straight along its length** for 30 s, or until it ends, ×2.

Record: start of each run, and the time at which it stops gaining speed (by ear or eye; the video settles it).

### 6. Spitfire: take-off run and top speed (6 min)

At the airstrip, take a Spitfire.

1. **Hands-off take-off**, ×2. Full throttle, stick neutral (no pitch input), only keep it straight. Write down when the wheels leave the ground, or that it did not lift by itself within 30 s. Then pull up as usual. With no pilot technique in it, this compares the bare wing lift.
2. **Level top speed**, ×1. At a safe height, full throttle, level flight in a straight line for 30 s.
3. **Base to base**, ×1, the stopwatch fallback for 2. At full throttle and level, fly over the Allied base flag towards the Axis base flag. Time from passing over the first to passing over the second (1,327 m).

Then land or bail out. A crash only costs a ticket.

Record: the start of each take-off, the lift-off times, the start of the level run, the base-to-base time, your height if the HUD shows it.

### 7. Capturing a flag alone (5 min, with 8)

The outposts are neutral, with `timeToGetControl 10` (seconds?) in their templates. We read the rules from field names; this checks them.

1. Drive a Willys to the **East outpost**.
2. **Interrupted capture**: enter the flag's area, wait until the flag starts moving, stay 5 s, then drive well out of the area (about 100 m) and wait 15 s. Come back and stay until the flag is yours. Does it start from zero again, or go on where it stopped?
3. Note the stopwatch times: entering the area, flag starts moving, leaving, coming back, flag yours.
4. Do the plain capture again at the North and South outposts during step 8. One more full timing each.

### 8. Ticket bleed (12 min, with 7)

The team holding flags worth 100 or more makes the other lose tickets. El Alamein's outposts count 50 each, so our reading is ([weapons.md](../formats/weapons.md)):
- one outpost: no bleed;
- two or three: the Axis lose 5 × player limit / 16 a minute (10 with `game.serverMaxPlayers 32`). Berlin's recording already agrees; El Alamein is a second check.

Read both teams' ticket counters at each of these moments:

| When | Read the tickets at |
|---|---|
| Before you capture anything | start, +1 min |
| After the East outpost is yours | then, +2 min |
| After the North outpost is yours too | then, +2 min |
| After the South outpost is yours too | then, +2 min |

Stay alive meanwhile: each of your deaths costs your team a ticket. The recording logs the tickets exactly, so if you are busy driving, a reading 10 s late is fine; note the time you read it.

### 9. Outside the combat area (optional, 2 min)

Read from the code, not yet seen: 10 s after leaving, 5 hit points a second ([terrain.md](../formats/terrain.md#material-map-materialmapraw)). In a Willys, drive straight away from the map centre, beyond the Allied base, until the out-of-area warning appears. Keep going. Note when the warning appeared, any damage you see, and when you died. Do this last: it costs a ticket.

### 10. Boat top speed (optional)

El Alamein has no boats. Two ways:
- The landing craft run of [record-network.md](record-network.md) (Wake, 30 s at full throttle, straight) already gives it, if you did that session.
- Otherwise, on Omaha Beach (`game.addLevel omaha_beach GPM_CQ bf1942`; restart the server), take a landing craft at the Allied destroyer: full throttle straight for 30 s, ×2.

## Bots alone on the original server

The dedicated server plays co-op by itself, with no client and no relay, and its event log tells who died where, killed by whom from where (done 2027-01-02).

1. Back up `ServerSettings.con` and `maplist.con` ([where](record-network.md#1-server-settings-5-min)) and put them back afterwards.
2. Set `game.serverInternet 0` (it is not announced), `serverEventLogging 1`, `serverEventLogCompression 0`, `serverGameTime 10`, `serverNumberOfRounds 1`, and levels with `GPM_COOP` in `maplist.con`. Bots fill the server to `serverMaxPlayers`.
3. Start `BF1942_w32ded.exe +game bf1942 +restart 1 +dedicated 1` in a console window of its own. Started from WSL without one it ends with "couldn't change console flags".
4. Each round writes `Mods/bf1942/logs/ev_<port>-<date>_<time>.xml`: `spawnEvent` with the place, `scoreEvent` `Kill` with the killer's place, then `DeathNoMsg` with the victim's. A bot's weapon is "(none)" in that victim's event; the `Kill` names it.
5. Away from any person the original's AI thinks less (`AISettings` level of detail): in the log of a server nobody is on, bots live longer than those a player meets. To measure what a player meets, set `lodEnable 0` in `AiDefault.con` of a **copy** of the server's folder, never in the installed game.
6. With `+restart 1` the server starts itself again after every map with another process id, and it writes its own settings back: stop it before you restore them, and look that no new one came.

**What bots do between deaths** is not in the log. A client that joins and never spawns is sent every soldier on a small level (Berlin, Stalingrad): place, pose, animation, weapon, trigger and hit points. Ours, written for that and not kept here, was `net::GameClient` printing `soldiers()` five times a second and `fire` at every packet; it needs `game.serverContentCheck 0` on that server. An observer on the same machine is enough, and nothing leaves it with `serverInternet 0`.

`obf_sim <BF1942_DIR> bf1942 <level> --play 2 --mode coop --sim <seconds>` plays the same game with ours.

## Results table

Fill it in and paste it to the agent together with the paths of the recording, the event log (`<BF1942_DIR>\Mods\bf1942\Logs\ev_14567-<date>_<time>.xml`, the newest) and the video. Leave the agent-only columns empty. Times are stopwatch mm:ss; results in seconds or counts.

| # | Measurement | Runs: start (mm:ss) | Your reading | Notes | Ours today (agent) |
|---|---|---|---|---|---|
| 1 | Thompson: ammo at spawn (rounds / magazines) | | | | 30 / 5 |
| 1 | Thompson: time to empty a magazine | | | | |
| 1 | Thompson: reload time | | | | 4.8 s |
| 1 | Thompson: full magazines fired in total | | | | |
| 1 | Thompson: half magazine on R: kept or lost? | | | | lost |
| 2 | Soldier run, 15 s ×3 | | | | 6.13 m/s |
| 3 | Sherman on-the-spot turn, left ×3 / right ×3 | | | | 64 °/s |
| 4 | Sherman top speed, 40 s ×2 | | | | 14.7 m/s |
| 5 | Willys from standstill, 30 s ×2; time it stops gaining | | | | 24.6 m/s |
| 6 | Spitfire hands-off take-off ×2: lift-off time | | | | |
| 6 | Spitfire level top speed, 30 s | | | | |
| 6 | Spitfire base flag to base flag (1,327 m) | | | | |
| 7 | East outpost, interrupted: enter / moving / leave / back / yours | | | | restarts from zero |
| 7 | North outpost: enter / moving / yours | | | | 10 s |
| 7 | South outpost: enter / moving / yours | | | | 10 s |
| 8 | Tickets (Allies / Axis) at each reading | | | | |
| 9 | Out of area: warning / death | | | | |
| 10 | Boat, 30 s ×2 | | | | |

Also note anything that surprised you, even outside these measurements.
