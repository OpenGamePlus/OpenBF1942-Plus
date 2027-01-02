# Strategic AI (level `ai/` scripts)

Status: **scripts read on every level that has them (17 of 21 bf1942 levels, 23 of XPack1's 27, 25 of XPack2's 30); a first SAI runs them in co-op and conquest.** Code: `engine/sai.*`. Source: the Linux dedicated server's `dice::bf::ai::SAI`, `AIStrategicArea` and `Strategy` (read from the decompilation, constants from the Mac client where the Linux one leaves them as data). The received specs ([references.md](../references.md)) pointed the way; every rule below was checked in the decompilation or is marked.

## Files

A level's `ai.con` runs, with the host argument, `ai/StrategicAreas.con`, `ai/conditions.con`, `ai/prerequisites.con` and `ai/Strategies.con`, then `ai.addSAIStrategy <team> <strategy>` for each strategy a team may use (the first added is the starting one; nothing adds a default). Only co-op's mode script runs `ai.con` (the original's bots are single player and co-op); the engine runs it in conquest too (ours). The interpreter keeps the `aiStrategicArea`, `aiStrategy` and `ai` commands in order as settings ([conscript.md](conscript.md)), because these scripts name and select their own objects.

### Areas

| Command | Meaning |
|---|---|
| `aiStrategicArea.create <name> <corner x/z> <centre x/z> <temperature> [category]` | a box centred on the second point, the first point a corner (`AIStrategicArea` constructor, `isInside` → `insideCentreBox`; extent = 2 × (centre − corner)); the number is its basic temperature |
| `aiStrategicArea.setActive <name>` | selects the area the following lines edit (it enables nothing) |
| `addNeighbour <area>` | one-way link |
| `addObjectTypeFlag <type>` | Flank, Centre, Base, Close, Remote, AirSpawner, LandSpawner, NavalSpawner, SoldierSpawner, StrongPoint, ChokePoint, Bridge, AirField, SupplyPoint, Route, ControlPoint, North, West, South, East |
| `setOrderPosition <path-finding map> x/z` | where units of that map are sent (Infantry, also spelt Infantery; Tank, Car, Boat, LandingCraft, Amphibius); default the centre |
| `setSide <n>` | 1: team 1's and team 2's enemy; 2 the reverse; else neutral to both |
| `setTakeable <team> <0/1>` | whether presence can give it to that team (default 1) |
| `vehicleSearchRadius`, `addAllowedVehicleGroup`, `addExpelledUnit`, landing zones, categories | read by the server; not used here |

Status per team: Owned, Hostile or Neutral. An area with the ControlPoint type follows the control point inside its box (found once): that team's Owned, the other's Hostile; a neutral point leaves Neutral areas Neutral and makes the others Hostile. Other areas change by presence: a team alone inside makes it Owned for itself if takeable by it, and Hostile for the other if takeable by the first. Any status change releases every bot.

### Strategies

| Command | Meaning |
|---|---|
| `aiStrategy.createStrategy <name>` | then `Aggression` (default 0.5), `NumberOfAttacks`, `NumberOfDefences`, `TimeLimit` (s, default 10⁹), `setPrerequisite <name>` |
| `setStrategicObjectsModifier <type> <factor> [Owned/Hostile/Neutral]` | per status table (none: all three); types as the area types plus Front, Safe, Enemy, Neutral (tactical states); default 1 |
| `createPrerequisite <name>`, `addCondition <condition> [weight]` | weight default 1 |
| `createConstantCondition <name> <Crisp/Fuzzy/FuzzySqr> <compare> <Friendly/Enemy/Both> <conditional> <constant>` | compares one side's value with the constant |
| `createHomogenousCondition <name> <type> <compare> Both <conditional>`, `TargetValue <v>` | compares the two sides (difference or quotient) with the target value (default 0) |
| `setConditionStrength <s>`, `setIsAbortCondition <0/1>` | Required, RequiredPositive, RequiredNegative, Advisory, AdvisoryPositive, AdvisoryNegative |

Compare: Equal, EqualGreater, EqualSmaller, Quotient…, Difference… (the last word picks =, ≥, ≤). Crisp gives +1 when met, −1 when not; Fuzzy the signed margin (= : −|d − ref|, ≥ : d − ref, ≤ : ref − d); a quotient over 0 gives the extreme (±1000 fuzzy). FuzzySqr (sign × square) is taken as Fuzzy (no retail level uses it).

Conditionals the retail scripts use: area types (the team's own areas of that type), Front (own areas next to a hostile one), Front<type>, NumberOfFriendly/Hostile/NeutralAreas, Ticket, Time, StartTime, UnitConstant. The mapping of these names to the server's statistics is inferred.

## Rules

Every 2 s (`setSAIUpdateFrequency`, a period: `AISettings::reset` sets 2.0):

1. **Status** of every area, as above.
2. **Strategy** (`chooseStrategy`): score = Σ condition × weight over its prerequisite, at least 0; a Required or RequiredPositive condition below 0, or a RequiredNegative one above 0, makes it 0; AdvisoryPositive / Negative clip to ≥ 0 / ≤ 0; abort conditions count only for the strategy in force. Re-chosen at once when any score's old / new ratio is ≤ 0.83 or ≥ 1.2, else when the hold runs out: timeLimit × (2 − 0.5ⁿ) after n holds. The pick is a roulette over the scores. A new strategy releases every bot.
3. **Temperature** of an area for a team: basic × the modifier of each of its types × the tactical modifier (own: Front with a hostile neighbour, else Safe; Hostile: Enemy; Neutral: Neutral), from the table of its status.
4. **Attack value** (not own, with an own neighbour): temperature × 1, 1.5 or 1.25 (a hostile neighbour / only neutral ones / neither) − 1.5 × enemies inside × (1 + friendly share inside). **Defence need** (own): (enemies inside + temperature) × 1.5 with a hostile neighbour, 1.25 with only neutral ones. Kept over 0.1: the top numberOfAttacks attack areas plus up to as many again within 80 % of the last; the top numberOfDefences defence areas.
5. **Bots** (`distributeResources`): a bot becomes an attacker while attackers / total ≤ aggression (all attack without defence areas, all defend without attack areas); it keeps its area while that is still among its role's. Ordered bots on foot run to the area's control point while their team does not hold it (ours), else to a random point of the area open on the infantry path-finding map (20 tries; the server's `WPMoveTo` order), else the order position; within 0.25 × the area's extent + 1 m they wait.

The server's extra terms are left out: object temperatures inside the area and area-specific modifiers (unread), an area value X that nothing visible writes (taken as 0), the S-curve of the wanted strength, the comparator that hands out leftover bots, strengths by combat type (bot counts here), artillery, vehicles and landing zones. Each bot goes to the emptiest area of its role, the nearest on a tie, instead of filling each area to its wanted strength. The server's random points span −0.5 to +0.3 of the extent (read as is); ours are centred.

6. **Where a bot comes back** (`BotSpawner::findSuitableSpawnGroup`), among the spawn groups its team holds. Half the time it means to take the one nearest an area it is given, but never notes the least distance, so it takes the last, and they go by number: the highest. Else by lot: each weighs the temperature of the area nearest to it, a tenth of the greatest and half the greatest for each empty vehicle known there (ours: without the vehicles, and nearest by plain distance where the original has a function of its own, `gravity`). **Checked** on 9 rounds of a retail server in Berlin, where the Germans hold groups 1, 3 and 4: from the second wave to 135 s 65 % of them came back at 4, the farthest from the front, 19 % at 1 and 16 % at 3 (two thirds and a sixth each by the rule at equal weights). Levels without strategic AI: any point its team owns.

## Measured

78-level sweep (conquest, 300 s): no errors; bot deaths 536 → 597, captures 99 → 92 (mixed by level: Bocage 2 → 4, Market Garden 6 → 4), stuck sidesteps 18,751 → 30,386, mostly defenders now leaving spawn bunkers they used to stand in (Tobruk). The coarse path-finding grid had lost those bunkers' 1 m walls; the fix halves the stuck sidesteps ([pathfinding.md](pathfinding.md)). Co-op, 17 bf1942 levels: every one chooses strategies, 61 captures.
