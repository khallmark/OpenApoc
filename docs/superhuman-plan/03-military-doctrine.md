# 03 - Military doctrine (Superhuman)

Baseline: develop `874a5700`, checked 2026-12-21, with that build's extracted data. "Superhuman" is UI button 5, engine difficulty 4. **Nothing here has won a campaign.** `[EXE]` is read from the 1997 binaries, `[ENGINE]` from this fork's code or data; `[DERIVED]` is arithmetic with the model stated; `[MEASURE]` is unknown until a run; `[UNBOUND]` has no binary evidence; `[GUIDE name url]` is a guide.

The doctrine in ten lines:

1. **Keep the Government's ALIEN INFILTRATION reading at 49% or less.** At 49% the takeover chance is zero; a displayed 50% may already roll. A takeover is permanent and ends funding at the next Monday.
2. **One ladder decides the response:** WATCH above 0, DISPATCH at 15% or under 48 h to 50%, EMERGENCY at 35% or under 24 h (2.3).
3. **A sweep clears a building even if the squad leaves at once** (section 3). Any squad that can land and leave alive beats no sweep. Read from code and the original's listing, never run: it is the first probe.
4. **Only the Senate can carry the Government over 50% from one drop**, and it rarely does. Stacked drops are the threat (2.2).
5. **Lethal kit is the Auto Cannon with AP clips or the Megapol Plasma Gun, plus AP grenades.** Lawpistol, M4000 and Laser Sniper do almost nothing to Skeletoids, Megaspawn, Cultists and building security on develop (section 5).
6. **Armour is a consumable**: it loses value on hits and is never repaired.
7. **The air arm kills droppers before they deposit.** It never fires at buildings or human craft (section 4).
8. **Cult raids are an income pillar**: RAID button, Cargo Module at the temple, eight raiders with lethal kit, garrisons intact (6.3).
9. **A base with no armed people present is not owned.** Never leave a base defence: on develop a lost base kills everyone in it (section 7).
10. **Dates live in [08](08-integrated-schedule.md).** This file cites its milestones and prints no calendar.

Rule IDs are `ML-n`. Fix keys (G4, NA-WEAR, BD03 ...) are those of [04](04-engine-fidelity.md); harness steps and defects (`A`..`G`, `H-n`) are [05](05-harness-ai.md); metrics (`BM-n`) are [06](06-benchmark.md); cash rules (`EC-n`) are [01](01-opening-economy-bases.md); research rules (`RS-n`) are [02](02-research-and-endgame.md). Day 1 starts at 12:00; the first Monday is Day 7.

## 1. Terms

- **Reading**: the percent on an organisation's ALIEN INFILTRATION graph or UFOpaedia page: the hidden raw value (0 to 200) halved and truncated, so a reading of 50 covers raw 100 and 101 [ENGINE game/state/shared/organisation.cpp `infiltrationDisplayPercent`].
- **Product P** of a building: function speed x owner's organisation speed. The Government's speed is 1: its buildings are P = 5 (the Senate), 3 (Eden Mansions, Quadrax Tower) or 2 (eight warehouses and slum blocks).
- **Speed-sum** of a crew: sum of count x species speed (Anthropod, Skeletoid, Spitter, Micronoid 2; Psimorph 3; Brainsucker, Multiworm, Hyperworm, Popper, Megaspawn, Queenspawn 1; Egg, Chrysalis 0) [ENGINE agent_types.xml].
- **Sweep**: an Exterminate mission in a building. **Land and leave**: a sweep aborted on entry. **Blind sweep**: a sweep of a building nothing has located.
- Relation labels: Allied 75 and up, Friendly 25, Neutral -24, Unfriendly -49, Hostile -50 and below [ENGINE organisation.cpp `isRelatedTo`].

## 2. Government containment

### 2.1 The rules

| Rule | Statement | Evidence |
| --- | --- | --- |
| Takeover roll | Each organisation is tested once per 5 game hours: taken over iff `rand(0..100) < raw - 100`. Zero chance at raw 100 or less. X-COM and the Aliens are never tested | [EXE `FUN_0006fd9c`, T1]; [ENGINE organisation.cpp `takeOver`; tests/test_organisation.cpp `takeover_roll_ufo2p_rules`] |
| Accrual | Hourly per organisation: `raw += floor(N / 38)`, then `raw -= 1` on odd hours, clamp 0..200. N = sum over all its buildings of speed-sum x P; the floor is taken on the total. A cleared organisation loses 6 displayed points a day | [EXE `FUN_0006fcc0`]; [ENGINE organisation.cpp `updateInfiltration`] |
| Brainsucker kick | Each Brainsucker that "grows" in the hourly pass (20 in 101) adds P to raw, undivided, and is gone | [EXE `FUN_0006f3a8`]; [ENGINE game/state/city/building.cpp `alienGrowth`] |
| Growth, attrition | Hourly: Egg 20% to Multiworm; Multiworm 12% to four Hyperworms; Hyperworm 12% to Chrysalis; Chrysalis 12% to Brainsucker, Anthropod, Spitter or Popper; adults leave at 2% an hour each | same |
| Spread | Hourly and right after a deposit: each species moves `count x (move% + r) / 100`, one shared `r = rand(0..30)`, move% 30 to 40; nothing moves unless 3 or more would; then with chance `15 + 3 x movers` (+20 if the owner is taken over or allied to the Aliens) they go together to one of the first 15 intact buildings, in list order, centred within 14 tiles on both axes. Four or fewer aliens never spread | [EXE `FUN_0006f7f8`, BD06]; [ENGINE building.cpp `alienMovement`, `rankNearbyIntact`] |
| Detection | Each building is checked every 110 minutes at this difficulty; an incident flags it, raises the alert and silences it for 6 hours. Chance rises with the crew's detection weight and the building's (2.4), less 8 at this difficulty; halved for an owner hostile to X-COM or allied to the Aliens, again if taken over. An X-COM base is checked like any other building; nothing forces a report | [EXE `FUN_0006f964`]; [ENGINE building.cpp `detect`, building_functions.xml] |
| Effects | Relation to X-COM -100; the Government's fails the funding test at the next Monday for good; bribes and offers refused; no decay | [EXE T3-T5]; funding in 01 |
| Empty sweep | Exterminate on a building with no alien: no battle, owner's relation to X-COM -9. Answering an alert costs nothing if the flag has gone by arrival | [EXE `FUN_000b426c`, F08]; [ENGINE game/ui/city/buildingscreen.cpp; game/ui/tileview/cityview.cpp] |

**Engine today:** a building holding only Eggs or Chrysalises starts a battle, where the original starts none and charges nothing (F08).

### 2.2 What one drop is worth

Model `[DERIVED]`: the rules of 2.1 run hourly on the difficulty-4 building list (109 buildings as extracted), 1,500 trials per cell, no player action. "Crew stays" switches spread off and is the worst case; "with spread" uses the real neighbour lists. Nothing is fitted to a run.

| UFO (first week it appears) | Aliens deposited | Speed-sum | Reading gained per hour, first 6 h | Crew stays: median hours to 50% | With spread: peak reading, median / 9 in 10 below | With spread: ever above 50% |
| --- | --- | --- | --- | --- | --- | --- |
| Probe (1) | 4 | 7 | 0.25 | never | 2 / 2 | 0 |
| Scout (1) | 13 | 16 | 0.9 | 39 | 18 / 30 | 1 in 1,000 |
| Transporter (2) | 20 | 23 | 1.25 | 23 | 24 / 37 | 1.5% |
| Fast Attack (2) | 10 | 16 | 0.25 | rarely crosses | 6 / 14 | 0 |
| Assault (3) | 27 | 35 | 1.7 | 18 | 30 / 47 | 6% |
| Destroyer (4) | 22 | 29 | 1.4 | 23 | 25 / 40 | 2% |
| Bomber (5) | 8 | 16 | 0.3 | rarely crosses | 5 / 13 | 0 |
| Escort (6) | 13 | 14 | 0.25 | 51 | 13 / 24 | 0 |
| Battleship (7) | 20 | 28 | 0.7 | 28 | 20 / 33 | 0.3% |
| Mothership (8) | 24 | 33 | 0.75 | 25 | 20 / 33 | 0.5% |

All columns are for a drop into **the Senate** `[ENGINE vehicle_types.xml crew_deposit, ufo_growth_lists.xml]`.

1. **The Senate is the only Government building where one drop matters.** In Eden Mansions or Quadrax Tower (P = 3) no drop crossed 50%; the largest (Assault) peaked at 9% median, 25% in 1 trial in 100. In the eight P = 2 buildings the median peak was 4% or less. Those ten matter because their crews add to the Senate's before the division by 38.
2. **Spread drains the Senate.** Its neighbour list has four buildings and none is the Government's (The Ozone Building, Appliances Two, Temple of Doom, Cultivator Two) `[ENGINE difficulty-4 buildings and city list]`. A large crew sheds much of itself within hours. One of the four is a Cult temple (P = 12), so Senate drops also shorten the Cult-raid window (EC-18). Warehouse Ten and Eleven are the only Government pair that feed each other.
3. **The worst case is under a day:** a Transporter, Destroyer or Assault crew that stays takes the Senate past 50% in 18 to 23 hours. The ladder is set for it.
4. **Stacked drops are the real threat.** The reading decays only 6 points a day: a second Transporter-class crew in the Senate within 24 to 48 hours crossed 50% in about a third of trials (two trials added: an upper estimate). How often the aliens pick it twice in two days is `[MEASURE]`.
5. **An early sweep caps the peak.** Removing the Senate crew 12 hours after a Transporter drop holds the peak to 10% median, 23% in 99 trials in 100; at 24 hours, 15% and 32%. For an Assault drop: 13% and 30%, then 19% and 39%.
6. **The slope names the crew** with no hidden count: 1.25 points an hour or more is a Transporter-class crew in the Senate; a jump of 2 or 3 in one hour is a Brainsucker growing.
7. **The Day-1 seed is small:** 1 to 4 Brainsuckers and 1 to 5 Anthropods in one building whose owner's relation to X-COM is not negative [ENGINE game/state/gamestate.cpp `startGame`]. Even in the Senate it peaked at 6% median, 13% in 9 trials in 10, and never crossed.

**Once above 50%, clearing is not enough**, because the value decays slowly while the test keeps running `[DERIVED]`:

| Reading when the crew is removed | 51 | 52 | 55 | 60 | 65 | 70 or more |
| --- | --- | --- | --- | --- | --- | --- |
| Chance it is still taken over | 0.01 | 0.05 | 0.2 | 0.6 | 0.87 | 0.98 |

**The December benchmark** (16 runs, earlier build) lost the Government by Day 25 in about eleven runs in twelve, under a rule that could roll at any non-zero value. In all 15 takeovers the last midnight reading was 15% or less, which cannot roll today, so those rates do not carry over. A new baseline is the first benchmark job (06).

### 2.3 The ladder

Read the Government reading every game hour and at each midnight (ML-1). The projection is `hours to 50% = (50 - reading) / (rise per hour over the last three hourly samples)`; no rise means no projection.

| ID | Rung | Trigger | Action | Until |
| --- | --- | --- | --- | --- |
| **ML-1** | WATCH | Government reading above 0 | Sample hourly. Note every alert, flagged building and UFO seen hovering over a Government building. No relation is spent | reading 0 |
| **ML-2** | DISPATCH | Projection under 48 h, or reading 15% or more | Send a squad to every **located** Government target (alert, flag, or a hover seen to finish with the UFO alive), Senate first, then by P. Land and leave is enough (ML-8). Discretionary missions wait | two falling readings |
| **ML-3** | EMERGENCY | Projection under 24 h, or reading 35% or more | As DISPATCH, and if no target is located, **sweep Government buildings blind** in the order of ML-4, each -9 if empty. Every squad that leaves its garrison whole (ML-28) may fly. Stop at the relation floor (ML-5) | two falling readings, or the floor |

Why these numbers `[DERIVED from 2.2]`: a Transporter-class Senate drop projects about 40 hours at once, so DISPATCH fires on the drop, not a day later; 15% is above nearly every single-drop peak outside the Senate. From 35% one more median Transporter-class crew reaches the line. From a low reading, a projection under 24 hours needs a rise above 2 points an hour, which two crews produce and one does not.

### 2.4 Where to look

| Government building | Function, P | Detection weight | Smallest speed-sum that alone gains 1 raw an hour |
| --- | --- | --- | --- |
| The Senate | Senate, 5 | 155 | 8 |
| Eden Mansions | Luxury Apartments, 3 | 130 | 13 |
| Quadrax Tower | Offices, 3 | 120 | 13 |
| Warehouse One, Two, Eight, Ten, Eleven | Warehouse, 2 | 90 | 19 |
| Thomas More Tower, Grimoire Block, Lovecraft Block | Slums, 2 | 95 | 19 |

`[ENGINE difficulty-4 buildings.xml, building_functions.xml]`. The eight P = 2 buildings are the base sites; the random start base is one of them and leaves the list.

**ML-4. Blind-sweep order:** the Senate; Eden Mansions; Quadrax Tower; Warehouse Ten and Eleven; the other P = 2 sites, nearest first. Stop when a sweep finds aliens and the reading turns down.

**ML-5. Relation floor: 25.** The Government's relation is also the funding leg, so blind sweeps stop while it still reads Friendly. It starts at 55 to 75 [ENGINE organisations.xml; gamestate.cpp `startGame`] and each empty sweep is -9: **three empty Government sweeps** are safe from any start (55 to 28); a fourth can leave Friendly. The harness counts its empties, never starts a blind sweep below Friendly, and counts the three as spent sooner if X-COM fire has hit Government buildings (-5 a hit on develop, 4.4).

**ML-6. Other organisations.** Use the same projection, located targets only, never blind:

| Organisation | Why it matters | Act at |
| --- | --- | --- |
| Megapol, Marsec (speed 2) | Armour, guns, missiles, craft; a hostile maker sells nothing `[EXE F-M5]`. Megapol's five Police Stations are P = 6. In December's runs (older takeover rule) Megapol was lost in 13 of 14, most by Day 12, and arming stopped that day | DISPATCH thresholds; served after located Government targets |
| Superdynamics, Nanotech (2) | Cargo Modules, fuel, medi-kits | reading 35% |
| Osiron, Diablo, Psyke (3); Mutant Alliance (1) | Raiders once hostile (7.2); hybrids. In the original a won Food Chamber raid frees the Alliance `[EXE F14]`; develop never does (T4/F14) | reading 35%, squad idle |
| S.E.L.F. (0) | Cannot be infiltrated. Androids come while it is not hostile: never sweep it | never |
| Cult of Sirius (4) | The loot source: raid it, do not sweep it (EC-18) | never |

**ML-7. After a Government takeover:** funding ends at the next Monday and 01's cut ladder runs. No more Government sweeps without a located target: its guards now join the aliens in its buildings [ENGINE game/state/rules/battle/battlemap.cpp `createBattle`]. Its raids on bases become likelier (7.2). The air arm keeps flying (H-4).

**Not to do.** Never RAID a Government building. Abandon an alert once the building's flag is gone. Never read alien counts: choose by UFO type seen and by the reading (H-34).

## 3. Clearing without winning: land and leave

**ML-8.** When the ladder calls for a sweep and a full fight is not clearly winnable, send any squad that can reach the building, start the Exterminate mission, and abort at once if the abort box reports no units lost. The building is cleared as if the battle had been won. Reserve full clears for loot, score and captures. Read from code and the original's listing, never run: its campaign value is `[MEASURE]` (06 experiment 1, 05 step D7).

### 3.1 What develop does, step by step

| Step | Code | What happens | Cost or limit |
| --- | --- | --- | --- |
| Launch | game/ui/city/buildingscreen.cpp | EXTERMINATE needs one selected agent in the building or in a craft parked there. Any alien present, Eggs included, starts the battle | Empty building: no battle, owner -9 |
| Build | battlemap.cpp `createBattle` | The whole crew leaves the building. Up to 36 are spawned, in the crew list's order; the rest are put back. Civilians are added unless the owner is Hostile to X-COM; then its guards join the aliens instead | Crews above 36 are not fully removed |
| Leave, way A | game/ui/general/ingameoptions.cpp; game/state/battle/battle.cpp `killStrandedUnits`, `abortMission` | The Abort box shows "Units Lost: N" before Yes or No. On Yes an X-COM unit dies if a hostile organisation currently sees it **and** that organisation's nearest living unit is closer than three times the unit's distance to the nearest exit tile. Everyone else leaves, the unconscious included | A unit no hostile sees is never lost. On a map with no exit tile every unit is lost |
| Leave, way B | battleunit.cpp `retreat` | A unit ordered to an exit tile with retreat allowed leaves the map on arrival | Slower, under fire |
| Verdict | battle.cpp `checkMissionEnd` | No conscious X-COM unit left on the map means not won. No minimum time, no contact test | - |
| Aliens | battle.cpp `finishBattle` | For every mission except a UFO recovery, spawned aliens are dropped whoever won; none returns to any building | None |
| Leftovers | `finishBattle`; game/state/city/building.cpp `relocateAliens` | Aliens the limit left behind all move to one neighbour (same list as spread), no roll. If it is an X-COM base, each species exposes it with chance 5% x its count | Can expose a base |
| Flag, loot | `finishBattle` | The alert flag is cleared. Not won: no bodies, captures or ground loot, and every item lying on the map is destroyed | Dropped kit is gone |
| Score | battle.cpp `BattleScore::getTotal`; battleitem.cpp `die` | Added to Tactical Missions whatever the result: kills made, -10 per dead X-COM agent (-20 if brainsucked), minus the score of X-COM items destroyed on the ground, plus a leadership term on kills. **No penalty for leaving** | A clean leave scores 0 |
| Relations | battle.cpp `exitBattle`; battleunit.cpp | Nothing for entering or leaving. Kills count as in any battle: a civilian killed by X-COM costs the Civilian organisation -30 | - |
| Squad, clock | `finishBattle`, `exitBattle`; game/state/gamestate.cpp `updateAfterBattle` | Survivors gain experience and do not heal until the next midnight. Craft fly home. The city clock is set back to the moment the battle began | No city time passes; the squad is away until it lands |

The removal is unconditional in code; its test, `building_battle_aliens_do_not_return` [tests/test_battle_original_rules.cpp], covers a lost Raid only; won and withdrawn battles run the same lines untested.

**ML-9. Never leave these** (same code, other mission kinds):

- **Base defence**: the base is destroyed, and on develop everyone in it dies (7.4).
- **UFO recovery**: the surviving crew moves into a nearby building and the wreck is removed. In the original a lost recovery unlocks nothing `[EXE RR-13]`.
- **Cult raid**: the loot is forfeit. Leave only to save the squad (ML-24).
- **Alien building** before its objectives are destroyed. After, leaving is the plan (6.4).

### 3.2 What the original does

- The tactical game reports a win only when X-COM holds the field with no conscious hostile. Units that left are removed first, so an abort reads like a wipe-out; the city tests only for the win `[EXE TACP FUN_00022f90, FUN_000126d0; docs/original-game/findings/base-defence.md]`.
- Evacuated units survive; units left on the map are lost, and the abort box lists them `[EXE TACP string pool]`. Which ones is `[UNBOUND]`; the three-times rule is the engine's. Tactical score is credited either way, with no retreat penalty found.
- For an Exterminate or alert mission the building's count falls as each alien is placed on the map, nothing writes them back, and the after-battle step moves whatever is left to one neighbour, win or lose `[EXE UFO2P FUN_000ae218, FUN_000b32ac, FUN_0006f738]`. A static reading, agreed by an independent analysis of the same binary (upstream #1738); not watched in the running game.
- A guide gives the same move: search with one agent, retreat by the exit tiles `[GUIDE UFOpaedia Alien Infiltration https://www.ufopaedia.org/index.php/Alien_Infiltration_(Apocalypse)]`. It says the aliens move next door; the listing says they are deleted. Either way the building empties.
- **A cost the engine lacks.** After a sweep in the human city the original debits the building's owner 50 x N and lowers a relation by a tier, win or lose, where N counts map parts destroyed in the battle: nothing below N = 70, -10 at 250, a floor of -50 at 2,250 `[EXE FUN_000b32ac]`. Whose relation moves is `[UNBOUND F10]`. A clean leave costs nothing; a grenade fight in the Senate may.
- The original's **Raid** button brings no aliens into the battle and only moves them next door; develop's Raid fights and deletes them. Do not use a Raid as a sweep.

### 3.3 Procedure

1. **Who goes.** Squad A if it is home, otherwise armoured soldiers beyond the garrison. One is enough in code; no lethal kit is needed.
2. **Enter in real time, pause, do not move.** Open the options menu, press Abort, read N. If N is 0, confirm.
3. **If N is above 0**, cancel. Move the listed soldiers out of sight or toward the exit tiles, re-open, re-read. Fight only as far as it takes to reach N = 0. Do not drop kit.
4. **After.** Re-read the owner's graph for two hours. A reading still rising means a crew above 36 or another infested building.

Whether N is 0 on entry is `[MEASURE]` and may differ by map.

### 3.4 What the harness does today

The exit exists (`leave_battle`, tools/oa_play.py) but answers the box without reading "Units Lost", and `win_battle` uses it only for decided or hopeless battles, never a base defence. The decision layer's `withdraw` [tools/oa_capabilities.py] presses `BUTTON_OK`, not the abort control. Nothing enters a building meaning to leave; step D7 of 05 adds it.

### 3.5 The probe

One save with a located crew in a Government building, played twice: fight to a decision, and land and leave. Record N on entry, soldiers lost, whether the flag and the reading fell, score change, relation label, whether a neighbour lit up, wall time (the city clock is rolled back). Then 06 experiment 1. ML-8 is the rule for a player now; the harness keeps it switched off until that experiment, whose control arm never uses it.

## 4. Air war

**Purpose, in order:** (1) kill a dropper before it deposits: a UFO destroyed during its hover deposits nothing [ENGINE game/state/city/vehiclemission.cpp]; (2) score: a kill earns the hull score, an escape through a gate costs a quarter of it; (3) wrecks for research (02). It does not protect buildings by shooting over them.

### 4.1 The enemy

| UFO | First week | Health / crash at | Side armour | Kill / escape score | Guns | Janitor hits | Bikes to commit |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Probe | 1 | 80 / 15 | 2 | 50 / 12 | Light beam | 4 | 1 |
| Scout | 1 | 120 / 35 | 5 | 100 / 25 | Light beam | 5 | 1 |
| Transporter | 2 | 400 / 150 | 6 | 150 / 37 | Light beam | 16 | 3 |
| Fast Attack | 2 | 500 / 150 | 10 | 200 / 50 | Medium beam | 30 | 5 |
| Assault | 3 | 850 / 200 | 8 | 300 / 75 | Medium beam | 47 | 7 |
| Destroyer | 4 | 600 / 200 | 14 | 250 / 62 | Disruptor Bomb | 50 | 7 |
| Bomber | 5 | 700 / 100 | 15 | 300 / 75 | Light beam, Multi-Bomb | 86 | 12 |
| Escort | 6 | 500 / 80 | 20 | 250 / 62 | Stasis Bomb | 210 | no |
| Battleship | 7 | 1,800 / 300 | 17 | 500 / 125 | Heavy beam, Disruptor Bomb | 300 | no |
| Mothership | 8 | 2,800 / 350 | 15 | 700 / 175 | Heavy beam, Multi-Bomb, Stasis | 350 | no |

`[ENGINE vehicle_types.xml, ufo_growth_lists.xml]`. A hit does `damage - armour` and the UFO comes down when health reaches the crash value [ENGINE game/state/city/vehicle.cpp `applyDamage`], so hits are `[DERIVED]` as `ceil((health - crash) / (damage - side armour))`, no shield.

Other weapons, same formula `[ENGINE vehicle_equipment.xml, economy.xml]`: the Janitor array is 1,200 with 24 missiles at 110 each, damage 22. The Prophet array (1,500; 8 missiles at 200; damage 26) needs 13 hits on a Transporter, 37 on an Assault, 34 on a Destroyer, 55 on a Bomber. Justice (800; one missile at 330; damage 50) needs 6, 16, 12 and 18; Retribution (1,100; one at 420; damage 68) needs 5, 11, 8 and 12. The Bolter laser (12) and the Hoverbike's 40mm cannon (10) cannot hurt a Destroyer or anything later; the displaced bike cannons are sold (01).

**ML-11. Engagement test.** Commit a group only if its expected hits are at least 2.5 times the hits needed. A Janitor array is 24 missiles at accuracy 76, taken as 18 hits `[DERIVED]`; the 2.5 is a starting margin for misses, dodging and shields `[MEASURE]`. "Bikes to commit" applies it. A Hoverbike has 25 health and armour 1: two Light-beam hits or one Medium-beam hit kills it.

### 4.2 The fleet and its budget

This file owns the air budget that 08 books. It is paid last (08 rule 3).

| When (08) | Amount | Buys | Why |
| --- | --- | --- | --- |
| Day 1 | 30,300 | 4 Hoverbikes (20,000), 4 Janitor arrays (4,800), 50 missiles (5,500) | The first incursion attempt is at 22:00 to 24:00 on Day 1 [ENGINE gamestate.cpp, gametime.h]. Four is the bike row's guaranteed stock; the start stores hold 150 missiles |
| Monday, Day 7 | 5,000 | about 45 missiles | Refill |
| Monday, Day 14 | 16,000 | 2 Hoverbikes with arrays (12,400), about 32 missiles | Six or seven bikes for the Assault ships of week 3 |
| Mondays, Days 21, 28, 35 | 27,400 each | 3 replacement bikes with arrays (18,600), 80 missiles (8,800) | Assault and Destroyer weeks. Losses are `[MEASURE]` |
| Each Monday after | 15,000 | missiles, one or two replacements | From the Bomber on, Janitor bikes fail the test and nothing planned replaces them: answer those drops on the ground (ML-8) |

Kept from the start: both Phoenix Hovercars (Bolter and Janitor) and the Valkyrie, squad A's transport, which does not dogfight. In variant b of 08 the Day-1 bikes and half this budget are cut: the air arm is then the two Phoenixes. In variant c the bikes stay and three quarters of the budget goes from the Monday of the cut. In both, drops are answered mainly on the ground with ML-8.

**ML-15. Ammunition.** Reloads come from base stock; an empty stock leaves the craft unarmed [ENGINE game/state/city/vequipment.cpp]. Hold one full reload per array in stores every Sunday. Janitor and Justice are Megapol's, Prophet and Retribution Marsec's: if either maker reads 35% (ML-6), buy two weeks ahead.

### 4.3 Rules

- **ML-10. Scramble and target order.** When an alien craft appears, send every armed craft that carries no agents, one UFO at a time: (a) a UFO hovering over the Senate or a Megapol or Marsec building and inside the test; (b) by deposit speed-sum: Assault, Destroyer, Transporter, then Scout, Fast Attack and Bomber, then Probe; (c) nearest. Outside the test do not engage: answer the drop on the ground.
- **ML-12. Fire discipline.** Attack orders name alien craft only: never a building, never manual fire into the city, never a Government, Megapol, police or civilian craft. Guided missiles only when the target is over a building.
- **ML-13. Burst the withdrawal window.** A damaged UFO runs for a gate when its health is between its crash value and a threshold of 10% to 50% of full health fixed at launch `[EXE F7]`. Against Assault, Bomber, Battleship and Mothership fire everything at once.
- **ML-14. Break contact** under 40% health or when dry. Never fly agents on an interceptor: a downed craft kills them. Do not follow a UFO through a gate.
- **ML-16. No hold-fire gate.** Low score or a lost Government is never a reason to stop intercepting. 01's score bands (EC-33 to EC-37) raise the bar for marginal targets only; target (a) is exempt.

### 4.4 What fire costs

- **City damage (score).** Every projectile hit on a human-city building, by X-COM or alien fire, costs the tile's value, destroyed or not `[EXE C6]` [ENGINE game/state/city/scenery.cpp `handleCollision`].
- **Relations.** Original: a stray hit costs nothing unless the tile is destroyed (-5); an ordered or manual hit -5, -25 if destroyed `[EXE F01-F05]`. A human craft shot down costs -10. The engine does the same [ENGINE scenery.cpp `updateRelationWithAttacker`; vehicle.cpp `adjustRelationshipOnDowned`].
- **Escalation.** At each midnight alien craft gear unlocks on the UFO Shot Down score, this week plus last: 1,000 small shield, 2,000 large shield, 4,000 cloak, 8,000 teleporter `[EXE F9]`. **Engine today** (F9, softer): escort and attack ships launch without the new gear.
- **Speed.** Speed 5 is refused while a hostile organisation's craft flies a mission [ENGINE gamestate.cpp `checkCityTurbo`].

## 5. Squads and kit under scaled armour

### 5.1 What Superhuman units are

Every unit that is not X-COM's is scaled when created: health, time units, stamina and reactions x1.16; natural armour x1.64; inaccuracy x0.84 `[EXE TD1-TD3]` [ENGINE game/state/shared/agent.cpp `applyBattleDifficulty`; tests/test_battle_original_rules.cpp]. That covers aliens, human guards, civilians, reinforcements and X-COM's base turrets. Guards wear no armour items; their armour is natural.

A hit rolls 50% to 150% of weapon power, the target's damage modifier applies, then the armour of the body part is subtracted [ENGINE game/state/battle/battleunit.cpp]. A blast does exactly the power that reaches the tile, with no roll, to a random body part, and stuns that part with an eighth of it on top.

> **Engine today (NA-WEAR).** Natural armour loses `damage x 3 / armour` on every hit, like worn armour, and is gone when the loss reaches its value `[EXE TACP FUN_0005f860]`. Develop matches since [#148](https://github.com/khallmark/OpenAIpoc/pull/148). The same routine caps one hit on the arms or legs of agents, civilians, human guards and the human-shaped aliens at a third of maximum health. A hit on the head or body has no cap, and neither has any hit on a turret, egg, worm, Brainsucker, Chrysalis, Popper or Queenspawn.

### 5.2 Hits to kill

Mean body hits to kill, **before #148 / original rule, which develop now follows** `[DERIVED: 4,000 trials per cell, mean health, every hit on the body; the original column lets armour wear; the hit cap never applies to the body; "never" = the best roll does not exceed the armour]`.

| Weapon (power) | Anthropod 69 hp, armour 9 | Skeletoid 39, 26 | Multiworm 394, 13 | Egg 92, 8 | Psimorph 487, 16 | Megaspawn 301, 60 | Queenspawn 696, 49 | Cultist 46-58, 26 | Building security 46-58, 32 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Lawpistol (24) | 5 / 4 | 19 / 6.5 | 36 / 18 | 6 / 4.7 | 59 / 22 | never / 49 | never / 51 | 25 / 7 | 133 / 10 |
| M4000 (21) | 7 / 4.5 | 59 / 8 | 51 / 21 | 8 / 5.5 | 90 / 26 | never / 61 | never / 62 | 79 / 9 | never / 13 |
| Laser Sniper (26) | 4.6 / 3.6 | 13 / 6 | 31 / 16 | 5.7 / 4.4 | 48 / 21 | never / 43 | never / 46 | 17 / 6 | 52 / 9 |
| **Auto Cannon, AP clip (40)** | 2.8 / 2.5 | 3.5 / 2.9 | 15 / 11 | 3.4 / 3.1 | 21 / 13 | never / 24 | never / 28 | 4.3 / 3.4 | 6 / 4.3 |
| **Megapol Plasma Gun (35)** | 3.3 / 2.8 | 4.8 / 3.7 | 19 / 12 | 4.0 / 3.4 | 27 / 15 | never / 29 | never / 33 | 6 / 4.3 | 10 / 5.6 |
| **AP grenade (56), at the centre** | 2.3 / 2.2 | 2.0 / 1.9 | 11 / 9 | 2.7 / 2.5 | 14 / 11 | 64 / 16 | 71 / 20 | 2.6 / 2.4 | 3.1 / 2.8 |
| Toxigun, B clip (65) | 2.3 / 2.1 | 2.2 / 2.0 | 8 / 7 | 2.2 / 2.2 | 14 / 10 | 105 / 17 | 91 / 20 | never / 12 | never / 18 |
| Devastator Cannon (70) | 1.6 / 1.6 | 1.5 / 1.4 | 7.5 / 6.4 | 2.1 / 2.0 | 10 / 8 | 22 / 11 | 32 / 14 | 1.7 / 1.7 | 2.0 / 1.9 |
| Heavy Launcher HE (90) | 1.5 / 1.5 | 1.3 / 1.3 | 6.4 / 5.7 | 1.8 / 1.8 | 8 / 7 | 12 / 8 | 20 / 12 | 1.5 / 1.5 | 1.6 / 1.6 |
| Marsec High Explosive (120) | 1.2 / 1.2 | 1.1 / 1.1 | 4.7 / 4.4 | 1.4 / 1.4 | 6 / 5 | 6 / 5 | 12 / 8.5 | 1.2 / 1.2 | 1.3 / 1.3 |
| Vortex Mine (150) | 1.1 / 1.1 | 1.0 / 1.0 | 3.8 / 3.6 | 1.3 / 1.3 | 4.7 / 4.3 | 4.4 / 4.0 | 8 / 7 | 1.1 / 1.1 | 1.1 / 1.1 |

`[ENGINE agent_types.xml, agent_equipment.xml, damage_types.xml]`. Spitters (75 hp, armour 11) and Poppers (40, 11) fall like Anthropods. A Megaspawn's legs, arms and head are 45, 49 and 55, so Auto Cannon and Plasma get a little through on its limbs. Police are tougher than security (body 41). Micronoids (92 hp, no armour) take a fifth of Lawpistol, M4000 and Auto Cannon damage and half of Plasma: 13 Auto Cannon hits, 6 Plasma, 2.4 AP grenades.

- **ML-17. Lethal kit** is an Auto Cannon with AP clips or a Megapol Plasma Gun, with AP grenades. A Lawpistol, M4000 or Laser Sniper counts only against Anthropods, Spitters, Poppers, Brainsuckers and worms; a Stun Grapple alone does not count. Launchers count for garrisons (they destroy loot), as 08 books them, and are required as objective breakers in alien buildings (6.4).
- **Megaspawn and Queenspawn** need Marsec High Explosive, a Heavy Launcher, Vortex Mines or Devastators; until then avoid them (RS-31).
- **Since #148** the right-hand numbers apply, and sidearms are slow but workable against guards and Skeletoids. Re-baseline before changing ML-17.
- **The market binds.** Two starters carry Auto Cannons; the market sells about 3.9 a week, and 3.5 Plasma Guns from week 2 (08). Lethal kits go to squad A first. Until 08's milestone **Lethal garrison** the garrison stands with armour, grenades, the starters' lasers and M4000s, and the turrets: the opening's largest accepted risk.

### 5.3 Armour

Worn armour loses `damage x 3 / armour value` on every hit of a kind that damages armour, stopped or not, and is destroyed when the loss reaches its value `[EXE]` [ENGINE battleunit.cpp; tests/test_battle_original_rules.cpp `armour_wears_on_hits_it_stops`]. Nothing repairs it. A Megapol body piece (45) ignores hits under 15 and erodes under anything heavier; enzyme lowers it too.

- **ML-18.** Read each piece's remaining value on the equip screen; five pieces present proves nothing. Replace a piece under half value before a raid, and budget armour as a running cost of raids and base defences.
- Megapol armour for everyone (08 has the market rate); Marsec only where flight is needed. Disruptor armour gates nothing (02).

### 5.4 Squads

| Squad | Size, carrier | Kit | Work |
| --- | --- | --- | --- |
| A | 10; Valkyrie (8 seats + Passenger Module 4, Cargo Module) | all lethal kit first, 2 AP grenades and a medi-kit each | UFO recoveries, sweeps, alien buildings |
| Raiders | 8 with guns; Wolfhound APC (14 seats, Cargo Module, road only) | lethal kit, no launchers | Cult raids: squad B when it has 8, else squad A |
| B | 8; fills as kit and cash allow (08) | lethal kit | Cult raids; with A, alien buildings (16 on the Bio-Transport) |
| Garrisons | 7.3 | lethal kit from milestone **Lethal garrison** | stay home |

- **ML-19. One sortie a day for the whole force** (08 rule 6), none that breaks a garrison (ML-28). DISPATCH and EMERGENCY sweeps are exempt: they fly as often as a squad and a craft are ready.
- **Full clear or leave?** Fight to a decision when the drop was a Probe, Scout, Fast Attack or Bomber and squad A has six lethal kits or more, when 02 needs the bodies, or when 01's Recovery or Emergency band (EC-35, EC-36) asks for tactical score. Otherwise ML-8. The six is a starting value `[MEASURE BM-13]`.
- **ML-20. Real time, paused on contact.** Poppers, Brainsuckers and Hyperworms close and strike within the turn they are seen in turn-based play `[GUIDE UFOpaedia Real-Time vs Turn-Based https://ufopaedia.org/Real-Time_vs_Turn-Based_(Apocalypse)]`.
- **ML-21. Targets.** Brainsuckers and Poppers first; then Psimorphs and Micronoids; Skeletoids with Auto Cannon and grenades only. Androids lead where Brainsuckers are expected (Scout, Transporter, Destroyer and Assault deposits hold 2, 3, 4 and 5). Inside human buildings use AP grenades only: heavier explosives destroy loot, kill civilians and, in the original, run up the owner's bill (3.2).
- **Alien kit rises with the lifetime Tactical Missions score**: thresholds 1,000, 2,200, 4,000, 6,600, 10,000, 18,000, 28,000 `[EXE TD4]` [ENGINE equipment_sets.xml]. Every battle adds to it. 01's cap (EC-17) stops lethal Cult raids at 4,000 while funding lasts.

## 6. Ground missions

### 6.1 Sweeps (ML-22)

Launch per the ladder; full clear or ML-8 per 5.4. Civilians are present unless the owner is Hostile; then its guards fight beside the aliens. One row per sweep: owner, rung, squad, lethal kits, N on entry, result (resolved, lost, returned), soldiers lost, score, relation label, reading before and after (BM-14).

**ML-32. Aliens in an X-COM building** can only walk in. They start no base defence by being there. They feed no takeover after a reload; before one, develop still counts a bought site for the Government (the stale list of BD08). 3 or more arriving in an hour can expose the base (7.1), and on develop a UFO base attack fields the residents too (BD03). Exterminate in a base building opens a **base-defence battle** on develop [ENGINE battlemap.cpp `createBattle`]: losing or leaving it destroys the base. Clear residents only with the full garrison present, never with ML-8, and log it as a sweep (H-9): in December 29 of 38 logged "base defences" were this.

### 6.2 UFO recoveries (ML-23)

- Probe and Scout wrecks are unmanned: one agent recovers them. Every other wreck is a ground battle against the crew aboard `[ENGINE vehicle_types.xml crew_downed]`: Fast Attack 11, Escort 13, Destroyer 14, Transporter 15, Bomber 15, Assault 18, Mothership 25, Battleship 30. Bomber, Battleship and Mothership crews hold Micronoids; Escort, Battleship and Mothership hold Megaspawn.
- **The three alien-system topics need a won ground mission at a manned UFO** `[EXE RR-12, RR-13]`. **Engine today** (softer): a Probe or Scout wreck, or a lost manned recovery, also unlocks them [ENGINE battle.cpp `exitBattle`]. The plan does not use that.
- Squad A flies E1 and E3 (the first won manned recovery and the won Transporter recovery, 02) with all the lethal kit. Minimum for a Transporter or Fast Attack wreck: 8 soldiers, 6 lethal kits, a Cargo Module, and a Bio-Transport Module when 02 wants specimens (RS-14). Decline Bomber, Escort, Battleship and Mothership wrecks until the kit can hurt what is inside (5.2). Starting values `[MEASURE BM-13]`.
- Only a flying craft can start a recovery [ENGINE vehiclemission.cpp]. Never leave one (ML-9).

### 6.3 Cult of Sirius raids (ML-24)

Economics, the score cap (EC-17) and the window (EC-18) are 01's; the start is 08's milestone **First Cult raid**. Every base keeps its garrison while the raiders are out: a hostile Cult raids back (7.2). The military conditions:

| Condition | Value | Evidence |
| --- | --- | --- |
| Button | RAID at a Temple of Sirius (six in the city). Exterminate is a sweep and yields no loot | [ENGINE buildingscreen.cpp] |
| Relations | The launch makes X-COM's own view of the Cult hostile for the battle only. The Cult starts at -50 to -70, Hostile in 20 starts of 21: each guard killed costs it -5 and no one else objects. Never raid a sponsor | [EXE F-M11]; [ENGINE battleunit.cpp; gamestate.cpp `startGame`] |
| Guards | 7 to 12, no civilians. Health 46 to 58; armour body 26, legs 26, arms 19, head 29; it wears with each hit since #148. Kit rises every Monday (EC-19) | [ENGINE organisation.cpp `getGuardCount`; agent_types.xml] |
| Raiders | 8 with lethal kit, armour at half value or better. Guns first, AP grenades only away from the loot, no launchers (01). About 4 Auto Cannon or 6 Plasma body hits per guard | 5.2 |
| Shielded guards | From the tier-9 Monday (EC-19) every guard wears a Personal Disruptor Shield: a buffer of 100 that swallows any hit smaller than what is left of it and regains 1 a second. The same guns serve, at about 6 Auto Cannon or 8 Plasma body hits per guard, if two raiders fire at one guard until he falls. Four weapon rows in ten are then Disruptor Guns (42), which pierce and wear Megapol armour. Raid on only with armour at full value and half as many clips again; otherwise stop | [ENGINE battleunit.cpp `applyDamage`, `updateDisruptorShield`]; `[DERIVED]`; starting value `[MEASURE]` |
| Cargo | A craft with a Cargo Module must be at the temple or the haul is discarded | [ENGINE battle.cpp `exitBattle`] |
| Infested temple | On develop the raid fights the temple's aliens too. If the temple is flagged, raid another | [ENGINE battlemap.cpp] |
| Leave | When more than three raiders are down, or the kit cannot hurt what is met. Leaving forfeits the loot and nothing else (3.1) | starting value `[MEASURE]` |

Yield and risk are **not measured**: 08 books 30,000 gross, 3,000 in clips and repairs and half a soldier killed per raid.

**Stun-first is a probe arm, not doctrine.** A Stun Grapple (power 90) knocks out a Cultist in one body hit about 57% to 70% of the time on develop, adds less tactical score, and costs no relation while `StunHostileAction` is off `[DERIVED; ENGINE framework/options.cpp]`. Whether armour reduces stun in the original is `[UNBOUND]`. Run it as one arm of the first raid measurement.

### 6.4 Alien-dimension buildings (ML-25)

02 owns the entry gate (RS-31), the objective tiles and the per-building notes. **The gate is kit, not armour research:** raiders who can hurt the residents and break the objective tiles, both squads complete, every garrison home.

- **Destroy the objectives, then leave.** The raid succeeds when the objectives are gone, whoever is left on the map; killing every alien with objectives standing does not end it `[EXE VC-1]` [ENGINE battle.cpp `checkMissionEnd`, `tryDisableBuilding`, `exitBattle`]. Once "building disabled" shows, use the abort box as in 3.3 and leave no one behind.
- **Objective breakers aboard**, per RS-31: Marsec High Explosive, Heavy Launcher HE missiles or Devastators. Here explosives are required and loot is not the aim. Raid 7 has no tiles: the Queenspawn and six Eggs must be dead or unconscious when the battle ends (5.2).
- **Squads A and B, 16, on the Bio-Transport**, androids and the best armour in front.
- **Engine today (TD12, harsher):** up to four reinforcements per interval instead of one. Time on the map is the cost: go for the tiles.
- **Engine today (UFO_GROWTH_STOP + VC-10):** UFO growth stops at the Organic Factory (raid 8) on develop, at the Control Chamber (raid 6) in the original; no mass assault follows raid 6 on develop. Keep garrisons at strength through raid 8.

### 6.5 Capture (ML-26)

02 says which specimens are wanted and when. A unit is unconscious while its stun is at or above its health; stun wears off, so an alien that wakes before the end is not captured. Storage is a Bio-Transport Module on a craft at the site. Eggs and Chrysalises count as captured as they stand `[EXE TD15]`; wound a Multiworm to about half before grappling. Capture needs a won battle: if the squad cannot both win and capture, win (RS-15).

## 7. Base defence

### 7.1 What starts one

1. **An Infiltration UFO landing on a base** attacks at once `[EXE BD01a]` [ENGINE game/state/city/vehiclemission.cpp].
2. **A Subversion UFO** attacks only a base the aliens already know; otherwise it marks it. A base also becomes known when 3 or more aliens walk in within an hour (chance 5% x movers) or by a post-battle relocation (3.1) `[EXE BD05, BD06]` [ENGINE building.cpp; tests/test_base_exposure.cpp].
3. **A hostile organisation's Raid or Storm** on a base building (7.2).
4. **Engine today (BD02, harsher):** from week 7 an Overspawn ship deposits its crew on develop and can start a defence, or destroy a base with nobody in it.
5. Nothing else: aliens moving into, or detected in, a base building start no defence [tests/test_city_rules.cpp].

### 7.2 Attackers

- **From a UFO** `[EXE BD03]`: its own crew less Eggs, Chrysalises and Queenspawn: Probe 4, Bomber 8, Escort 9, Scout 10, Fast Attack 10, Transporter 15, Battleship 15, Destroyer 17, Mothership 19, Assault 22. **Engine today** (BD03, harsher): the crew is deposited first and the whole building crew fights, residents and Eggs included, up to 36.
- **From an organisation**: `average guards x 75..125%`: Cult and Psyke 7 to 12, Diablo 9 to 16, Government 10 to 17, Megapol and Osiron 12 to 20 `[EXE BD12]` [ENGINE organisation.cpp]; scaled like any unit, armed by the weekly tier.
- **How often** `[EXE BD08-BD11]`: once a day each pair at -50 or worse may launch a mission at a random building of the victim; only Raid and Storm attack a base, and what share of a Raid falls on a base is `[UNBOUND]`, half or all (Raid or Storm per trigger: Cult 25%, Megapol 62%, Psyke, Diablo, Osiron and any taken-over organisation 45%). **Engine today** (BD08, softer): the target list is built at load, so organisation raids reach a base only after a save and reload. Do not size garrisons from their absence.

### 7.3 Who defends

- **Original** `[EXE BD04, TD10]`: everyone employed and present, armed or not, plus soldiers aboard docked craft. The roster has `36 - min(12, 4 x finished Security Stations)` places; if more are present, soldiers and each staff class are cut pro rata. Each station adds four turrets (580 health, armour 57 after scaling). So technicians dilute soldiers: with two stations and 30 technicians, 17 soldiers field 10 (table in 08).
- **Engine today** (BD04 bundle, softer): soldiers aboard docked craft, then every soldier present, then staff by home base, to 36; no dilution. Turrets are an invented laser type: 580 health, armour 0, Laser Sniper damage [ENGINE battlemap.cpp; common_patch agent_types.xml]. Plan to the original rule.
- **ML-27. Garrison** = soldiers fielded after dilution, at every base, with every squad away: **8 until milestone Lethal garrison, 10 after** (08 rule 5), with lethal kit from that milestone; **12 under a named threat** (Megapol, Osiron, Diablo or Psyke hostile or taken over, or a base already attacked by a UFO). 08 does not fund 12 as a standing force: squad B stands down into the threatened base.
- **ML-28. Never empty, never diluted.** No dispatch may leave a base below its garrison or with no armed soldier disembarked. A base whose building holds no agent when an attack arrives is destroyed without a fight [ENGINE vehiclemission.cpp; organisation.cpp]; technicians count for that test and die in the battle that follows.

### 7.4 Losing one

- **Original** `[EXE BD14, BD16]`: a defence lost or left loses the base; its people and craft are re-homed to the next base; game over only when the last base goes. A won defence bills X-COM 50 per map part destroyed (BD14b).
- **Engine today** (BD14a+BD16, harsher): `Base::die` kills every agent and craft in the building [ENGINE game/state/city/base.cpp]. A second base saves nobody who was in the first.
- **ML-29. Never leave a base defence and never fight one to save kit.** Hold inside turret cover, let the attackers come, real time with pause. A budget expiry re-enters the battle (H-25).

### 7.5 Building for it

- **ML-30. Two Security Stations at every base**, next to the Access Lift, ordered the day the base is bought (2,000, two midnights, 200 a week). No third: each takes four roster places, and with 30 technicians a third raises the soldiers needed from 17 to 22 (08). Attackers arrive at the lift and in Vehicle Repair Bays `[GUIDE UFOpaedia Security Station https://www.ufopaedia.org/index.php/Security_Station_(Apocalypse)]`: keep quarters and labs away from both.
- **ML-31. Base 2** is bought at 08's milestone **Base 2**: a 2x2 topic within 48 hours, ten soldiers with lethal kit staged beyond base 1's garrison and squad A, the spending rule passing. Never on Day 1 as insurance: the harness did that in December and the base stood empty in every save. The garrison flies in on the purchase day, **disembarks**, and stands as visitors for the three midnights before quarters finish; both rule sets draft soldiers by presence, and on develop a base whose only people sit in a docked craft counts as empty. Whether the harness can keep them there is `[MEASURE]`. No Medical Bay there: a wounded soldier swaps with one from base 1.
- **Declared arm, not the default:** the starting-base planner (two options, off by default, free) can choose Warehouse One, Lovecraft Block or Thomas More Tower and hold the build list in one base, with the limits 01 states. It is not an original rule, it changes seeds, its site list omits the seeded building (hidden information), and the harness cannot drive it [ENGINE framework/options.cpp; game/ui/general/startingbasescreen.cpp].
- An armed transport parked at a base lifts off, squad aboard, when the base building is attacked [ENGINE building.cpp `underAttack`]. Disembark the garrison.

## 8. Agents

- **ML-33. Hire to the roster of 08** (peak 45 soldiers: garrisons of 10 and 17, squad A 10, squad B 8) in 01's order (EC-6). A hire needs an applicant, a finished bed, cash and a full armour set on sale; the recruit gets armour, 2 AP grenades, a medi-kit and a Lawpistol that day, a lethal primary when the market has one. Pick by accuracy, then reactions. **Engine today** (RR-09+RR-10; softer early, harsher after takeovers): applicants scale with each organisation's relation, a hostile or taken-over one supplies none, and the original's caps (100 agents, 50 per class) are absent [ENGINE organisation.cpp `updateHirableAgents`].
- **ML-34. Training.** One Training Area per ten soldiers living at the base. Original: one roll set per soldier per midnight `[EXE V-AG-01]`. **Engine today** (softer): six a day [ENGINE game/state/shared/agent.cpp], so skills grow up to six times too fast.
- **ML-35. Healing.** 0.8 health an hour at the home base while its Medical Bay has room, none on the day of a battle [ENGINE agent.cpp]. Fly the healthy first; count only healthy soldiers toward a garrison.
- **ML-36. Androids** cannot be brainsucked, resist psi and never train. Take every one offered while S.E.L.F. is not hostile; put them in front. Hybrids only for a declared psi cadre (01 demolishes the Psi-Gym otherwise).
- **Readiness** is checked on the equip screen after delivery: a loaded lethal primary, two spare clips, armour by value, a medi-kit. In December 86% of loadout orders bought nothing, nearly all because one line came from a taken-over maker (H-1): no kit rule is in force until step B of 05 is done.

## 9. Precedence

When orders compete: base defence and ML-28 > EMERGENCY > E1 and E3 recoveries > DISPATCH > interception of a dropper > Cult raid > other sweeps > hiring and training.

Hold speed 3 or less while an alien craft is in the city, a squad is out, or the ladder is at DISPATCH or above.

## 10. What to measure first

Nothing in this file is measured. By what a result would change:

1. **Land and leave** (3.5): does the building clear, is N zero on entry, what does it cost.
2. **The Government baseline on this build**: takeovers with no containment, and peak readings against 2.2. If it survives anyway, containment ranks below the income pillars.
3. **One Cult raid**: loot, soldiers lost, clips, armour value lost, the Wolfhound's road access, the stun arm.
4. **Squad fits**: win rate by drop type and lethal kits carried (BM-13), to replace the starting values of 5.4 and 6.2.
5. **Air**: hits per array, bikes lost, building hits per engagement and the relation they cost.
6. **Stacked Senate drops** within 48 hours, and landings on a base per week.

Binary leads that would change a rule here: which units the original's abort box lists; whose relation the post-sweep tier moves (F10); the original's incursion rate (F6, static only).

