# 02 - Research, captures and the alien-dimension chain (Superhuman)

What to research and in which lab, how to staff it, which UFOs to recover, what to capture, and how to take the ten alien buildings. Baseline: develop `874a5700`, checked 2026-12-21; data values are from that build's `data/mods/base/base_gamestate` and `data/tilesets`. Rules are numbered `RS-n`.

**Nothing here has won a campaign.** No run has crossed to the alien dimension under these rules. Hours, costs and tile counts are read from data; everything about how a battle goes is arithmetic or a guess, and is tagged. **Dates come only from `08-integrated-schedule.md`**; where a Day appears here it is that file's milestone (variant a, default inputs) or a Monday fixed by the game's own weekly step.

## Summary

1. **The path is short in man-hours and long in events.** Victory needs 168,000 Physics, 390,000 Biochemistry and 35,000 Engineering man-hours. No item or specimen gates it. Four events do: E1 (a won ground mission at a manned UFO), E3 (a won Transporter mission), a nine-midnight Advanced Workshop build, and a craft in the alien city at a day rollover.
2. **One Quantum lab does the whole Physics path.** The two extra Quantum labs are not ordered (08 section 4). All three 2x2 facilities go to base 2, Advanced Workshop first.
3. **The Advanced Biochemistry Lab is speed for the chain, and the gate for Toxigun.** No alien-building topic needs a large lab. Biological Warfare and Toxin B do.
4. **A raid is won by destroying the building's objective tiles, then leaving.** Killing every alien does not win it. On eight of the ten maps every objective tile has constitution 82: the Auto Cannon, the Plasma Gun and the AP grenade cannot destroy one. Marsec High Explosive, the Heavy Launcher HE missile, the Vortex Mine and one Devastator shot in three can.
5. **Entry to the alien dimension is gated on that kit**, not on Disruptor armour and not on Toxin B (RS-31).
6. **Cult raids feed research.** Cult guards carry Heavy Launchers from the start, Disruptor Guns from the Monday of week 5, Devastators from week 7, Vortex Mines and Personal Shields from week 8. Those are the specimens for every weapon topic worth doing.
7. **Engine today, harder than the original:** raids get four reinforcements per interval instead of one (TD12).
8. **Engine today, softer than the original:** a Probe or Scout wreck unlocks the three alien-system topics, and so does a lost manned landing (RR-12, RR-13).
9. **Engine today, different at raid 6:** UFO growth stops at the Organic Factory, raid 8, not the Control Chamber, raid 6, and the retaliation wave does not exist (UFO_GROWTH_STOP, VC-10).

## 1. Conventions

- **Day N** is the harness day: Day 1 starts at 12:00 on a Tuesday; Mondays are Days 7, 14, 21. Superhuman is UI button 5, engine difficulty 4.
- **Tags.** `[EXE id]` original binary, by validation key; `[ENGINE path symbol]` code or generated data at the baseline; `[GUIDE name url]` community source; `[DERIVED]` arithmetic shown here; `[MEASURE]` unknown until a run reports it; `[UNBOUND]` no evidence in the original binary. Evidence order for original rules: `evidence/adjudications.md`, then `evidence/resolved-facts.md`, then `evidence/validation_register.md`.
- **Lab rate.** A lab or workshop makes the sum of its seated staff's skill in man-hours per game hour. Skill is 60 to 100 and never grows, so plan 400 an hour for 5 seats and 800 for 10 [ENGINE game/state/city/research.cpp `Lab::getTotalSkill`, `Lab::update`]. Only staff standing in their home building count. Progress belongs to the topic, so moving a topic to another lab keeps it.
- **E1** = the first won ground mission at a manned UFO, with the three alien-system topics listed afterwards. **E3** = a won ground mission at an Alien Transporter, with UFO type 3 listed. One battle can be both.
- **Raid numbers** are the fixed order of the chain (section 6.1). The Control Chamber is raid 6; the Organic Factory is raid 8.
- Other files: 01 owns cash, the spending rule, selling and the tactical-score cap; 03 owns squads, kit tables and battle tactics; 04 owns engine fixes; 08 owns every date.

## 2. The victory path

Hours, prerequisites and scores are the generated `research.xml`; tests/test_city_rules.cpp `alien_building_exe_rows` and `alien_raid_research_chain` lock the chain rows to the original's [EXE VC-2, VC-3, RR-14].

| Step | Item | Lab | Man-hours | Needs | Score |
| --- | --- | --- | --- | --- | --- |
| a | Bio-Transport Module (research) | Biochemistry, 5 seats | 9,000 | nothing | 80 |
| b | Bio-Transport Module (manufacture), two | Workshop, 5 seats | 4,000 each, 700 each | step a | - |
| 1 | **E1** | - | - | a manned UFO on the ground, a squad, a recovery craft | event |
| 2 | Alien Propulsion / Energy Source / Control System | Quantum, 5 seats | 25,000 / 25,000 / 30,000 | E1 | 150 each |
| 3 | Dimension Probe | Quantum, 5 seats | 12,000 | all three of step 2 | 80 |
| 4 | Advanced Workshop topic, then the facility (12,000, 9 midnights, 2x2) | Quantum, 5 seats | 24,000 | step 3 | 80 |
| 5 | Advanced Quantum Physics Lab topic, then the facility (25,000, 8 midnights, 2x2) | Quantum, 5 seats | 16,000 | any one of step 2 | 80 |
| 6 | **E3** | - | - | one of six Transporters | event |
| 7 | UFO type 3 | Quantum, 5 seats | 12,000 | E3 | 100 |
| 8 | Bio-Transport (research) | Quantum, **10 seats** | 18,000 | steps 3 and 7 | 100 |
| 9 | Bio-Transport hull (12,000) | Workshop, **10 seats** | 35,000 | step 8 | - |
| 10 | Crossing: the hull in the alien city at a day rollover | - | - | step 9 | event |
| 11 | The Alien Dimension | Quantum, 5 seats | 6,000 | step 10 | 50 |
| 12 | Alien building topic for raid k = 1..10 | Biochemistry, any size | 28,000 + 2,000k | k = 1: step 11; later: raid k - 1 won | 280 + 20k |

- **Totals:** Physics 168,000; Biochemistry 390,000 for the chain plus 9,000 for the module; Engineering 35,000 plus 8,000 for two modules [DERIVED].
- **Cash on the path:** Advanced Workshop 12,000, Advanced Quantum Lab 25,000, hull 12,000, two modules 1,400, three Passenger Modules 1,200 = 51,600. The Advanced Biochemistry Lab (20,000) and base 2 (20,000 and its shell and garrison) are in 08.
- **One lab is enough for Physics.** Steps 2 to 5 and 7 are 144,000 man-hours: 360 hours, 15 days, in the starting Quantum lab. The systems cannot start before E1 and step 9 cannot start before a nine-midnight build, so extra Quantum labs gain nothing that base 2 and cash do not take back (08 section 9: with the pair, victory is eleven days later).
- **The chain is where the time goes.** 390,000 man-hours is 487 hours in a 10-seat lab and 975 hours in a 5-seat lab. 08 puts a raid cycle at about 4.4 days with 48 hours of preparation; without the Advanced Biochemistry Lab victory is 19 days later (08 section 9).
- Research score counts toward funding only. It does not arm the aliens: alien infantry gear follows lifetime tactical-mission score, and guard kit follows the week [EXE SCORE-EQLEVEL, TD6].

> **Engine today (RR-12, RR-13; softer).** Every UFO type carries the three system unlocks [ENGINE tools/extractors/extract_vehicles.cpp]. Recovering a Probe or Scout wreck completes them with no battle [ENGINE game/ui/tileview/cityview.cpp `UfoRecoveryBegin`], and a manned recovery completes them whatever the result [ENGINE game/state/battle/battle.cpp `exitBattle`, case `UfoRecovery`]. In the original only a won manned mission does. Rule: research the topics when they are listed, never plan on the shortcut, never abort a landing to farm it, and log which event listed them so 06 can separate the runs. 08 does not use it.

## 3. Research order, labs and staff

### 3.1 Standing rules

| ID | When | Do | Why |
| --- | --- | --- | --- |
| RS-1 | Always | Sweep every lab at least every 3 game hours. A staffed lab with a startable topic is never idle. | A day of idle lab is a day on the path; on the chain it repeats ten times. |
| RS-2 | A lab frees | Take the first startable line of its list in 3.2 that is not running elsewhere. A 10-seat topic goes only to a 10-seat lab. | One topic runs in one lab. |
| RS-3 | A critical-path topic is listed and a filler is running in the only suitable lab | Preempt the filler. Its progress is kept. | [ENGINE research.cpp `Lab::setResearch`]; confirm once in a run (section 8, item 1). |
| RS-4 | A 2x2 facility's topic completes | Order the facility that hour if base 2 exists and 01's spending rule passes. Order: Advanced Workshop, Advanced Quantum Lab, Advanced Biochemistry Lab. | Nine midnights is the longest wait on the path. 08 section 4. |
| RS-5 | A topic needs an item or a specimen | The item must be in the stores of the lab's own base. Home the recovery craft at that base or transfer the item a day ahead. | [ENGINE research.cpp `ItemDependency::satisfied`] reads the lab's base. |
| RS-6 | A life-form topic can start | Start it only if you accept losing the specimen: starting consumes it, and completing a live topic leaves the dead one for the autopsy. Never sell the last unit of an item an open topic needs. | One live specimen feeds two topics [ENGINE research.cpp `produceRemains`]. |
| RS-7 | Building or hiring | Hold to the original's caps: six 5-seat and four 10-seat labs or workshops per base, 50 people per technical class, 180 people in all. | [EXE F-M12, RR-09]. **Engine today:** no cap exists; the harness limits itself. |

### 3.2 Queues

**Quantum labs** (the starting lab; from 08's Day 34 the Advanced Quantum Lab at base 2):

| Rank | Topic | Starts when | Note |
| --- | --- | --- | --- |
| 1 | Alien Control System, Propulsion, Energy Source | E1 | Control first: it is the longest. With one lab they run in series, 200 hours. |
| 2 | Dimension Probe, then Advanced Workshop | all three systems done | 90 hours back to back. Never build the Probe craft: it has no seats. |
| 3 | Advanced Quantum Physics Lab | any one system done | After rank 2: its build is a midnight shorter and its first job waits for the hull's research anyway. |
| 4 | UFO type 3 | E3 | Costs the path nothing if done before the Advanced Quantum Lab is staffed. |
| 5 | Bio-Transport | ranks 2 and 4 done, Advanced Quantum Lab staffed | 22.5 hours with 10 seats. |
| 6 | The Alien Dimension | the crossing | 15 hours with 5 seats, 7.5 with 10. Rank 1 the moment it is listed. |
| 7 | Fillers, section 3.4 | lab free | Dimension Gates (5,000) is startable on Day 1 and is the only Physics work before E1 besides UFO-type topics. |

**Biochemistry labs** (the starting lab; from 08's Day 41 the Advanced Biochemistry Lab at base 2):

| Rank | Topic | Starts when | Note |
| --- | --- | --- | --- |
| 1 | Alien building topic for the next raid | listed | Always first, in the fastest Biochemistry lab, within 3 hours of the win (RS-26). |
| 2 | Bio-Transport Module | Day 1 | 22.5 hours. |
| 3 | The cheapest first-specimen topic in stores | one body or pod at this base | Any of 27 species topics opens the Advanced Biochemistry Lab topic. Cheapest: Hyperworm, Spitter or Popper autopsy and Brainsucker Pods (6,000 each). |
| 4 | Advanced Biochemistry Lab | rank 3 done | 16,000. Then RS-4. |
| 5 | Toxin line and species fillers, section 3.4 | specimens in stores | |

**Workshops.** (1) Two Bio-Transport Modules as soon as the module research is done (10 hours each with 5 engineers). (2) The gate hull the hour the Advanced Workshop is staffed and the Bio-Transport topic is done (43.75 hours with 10 engineers). (3) Raid kit the next raid needs (section 6.4). (4) Hulls for sale: 01 owns selling, 08 books the line at 3.8 hulls a week. Kit for the next raid goes ahead of a hull for sale; a Devastator is 12,000 man-hours, a third of a hull.

### 3.3 Facilities and staff

08 section 4 decides where and when; this is what research needs from it.

- **Base 1** keeps its three starting 5-seat rooms. Its Quantum lab does the whole small-lab Physics path. Its five engineers build the modules, then move to the Advanced Workshop.
- **Base 2** holds all three 2x2 facilities. It is bought when a 2x2 topic is within 48 hours, its garrison exists with lethal kit and the spending rule passes (08, Day 23). A declared alternative, not the default: the starting-base planner on Warehouse One, Lovecraft or Thomas More holds everything in one base (01).
- **Staff: 40 technicians at peak** (08): 5 physicists and 5 biochemists at base 1; 10 physicists, 10 biochemists and 10 engineers at base 2.
- **Each technician costs soldiers.** Under the original's roster rule staff dilute the garrison: 30 technicians at base 2 mean 17 soldiers present to field 10 (08 section 2.2) [EXE BD04]. That is the real price of a second 10-seat lab, and why no lab is added that the path does not need.

| ID | When | Do |
| --- | --- | --- |
| RS-8 | A 2x2 facility is within three midnights of finishing | Hire its ten staff at that base, best skill first. No skill floor for a critical seat: a seat empty for a day costs more than ten points of skill. Needs beds at that base and the spending rule. |
| RS-9 | An applicant is 15 or more points better than the weakest member of a critical-path lab | Hire, seat, dismiss the weakest when the running topic ends. The fee is one week's pay. |
| RS-10 | Always | Technicians do not fly, fight or transfer while their lab has work. A technician away from the home building produces nothing; a moved one loses a day. |
| RS-11 | A lab has no startable topic for three days | Move its staff to a lab with work. Do not dismiss unless 01's cut ladder says so. |

Applicant supply is 2.57 per technical class a day at start relations, and a third of the unhired leave each day (08 section 2.1). **Engine today (RR-10; mixed):** supply depends on relations and stops from hostile or taken-over organisations; the original's is flat [EXE RR-10].

> **Engine today (BD14a+BD16; harsher).** A lost base defence kills everyone present, lab staff included, even when another base stands. The research campus is as safe as its garrison (03).

### 3.4 Fillers: kit first, then score

08 leaves this lab time free: the Quantum lab before E1 and after the path's small topics; the base-1 Biochemistry lab from the Advanced Biochemistry Lab topic until the chain starts; the Advanced Quantum Lab after Bio-Transport; and the Advanced Biochemistry Lab for about 60 hours of each raid cycle.

**Where the specimens come from.** Every weapon topic needs the item in the lab's base, and the item is not consumed. Guard kit is drawn from the organisation's tech level, which rises by one every Monday [ENGINE game/state/gamestate.cpp `updateEndOfWeek`; `equipment_sets.xml`]. The Cult of Sirius starts at level 2 [ENGINE `organisations.xml`], so a Cult raid meets:

| From | Cult level | Share of guards carrying |
| --- | --- | --- |
| Day 1 | 2 | Heavy Launcher 1 in 10 |
| Day 28 | 6 | Disruptor Gun 2 in 10 |
| Day 35 | 7 | Disruptor Gun 3 in 10 |
| Day 42 | 8 | Devastator Cannon 1 in 10 |
| Day 49 | 9 | Vortex Mine 1 in 8 grenade draws; Personal Disruptor Shield appears |

With a mean of 9.55 guards a raid, at least one Disruptor Gun turns up in 88% of raids at level 6 and at least one Devastator in 63% at level 8 [DERIVED 1 - 0.8^9.55, 1 - 0.9^9.55]. Alien infantry carry Disruptor Guns once lifetime tactical-mission score reaches 1,000 and Devastators from 4,000 [ENGINE game/state/shared/agent.cpp; difficulty-4 `equipment_sets.xml`]; 01's score cap decides whether that source opens. **Engine today (T10; softer):** a taken-over organisation's guards should be three levels higher; the engine omits it.

| Rank | Line | Lab | Man-hours | Gate | What it buys |
| --- | --- | --- | --- | --- | --- |
| 1 | Disruptor Gun, then Devastator Cannon | Quantum, any | 40,000 + 38,000 | one of each item | The Devastator is the only gun that breaks objective tiles (6.3) and the best researchable answer to armour. Manufacture 12,000 man-hours and 1,200 each. |
| 2 | Vortex Mine | Quantum, any | 46,000 | the item | The widest objective breaker (6.3). Manufacture 5,000 man-hours and 250 each. |
| 3 | Toxin line: Multiworm autopsy, Genetic Structure, Biological Warfare | Biochemistry; the last needs 10 seats | 9,000 + 25,000 + 26,000 | a Multiworm, Hyperworm or Egg body | Toxigun and Toxin A. Manufacture 3,000 man-hours and 1,200 a gun, 800 and 200 a clip. |
| 4 | Toxin B: the Multiworm, Hyperworm and Chrysalis topics, live and autopsy, that rank 3 has not done; The Alien Life Cycle; Toxin B | Biochemistry; the last needs 10 seats | 50,000 + 30,000 + 15,000 | one live specimen of each, and rank 3 | Faster kills on Skeletoids and worms; almost nothing against a Megaspawn today (03's table). |
| 5 | Personal Disruptor Shield | Quantum, any | 60,000 | the item | Manufacture 14,000 man-hours and 2,000 each. |
| 6 | Species topics by score per man-hour: 6,000-hour autopsies first | Biochemistry | 6,000 to 26,000 | the specimen | Score only. Megaspawn, Psimorph and Queenspawn topics need 10 seats. |
| 7 | UFO-type topics; Light Disruptor Beam (36,000, a beam item) then Advanced Security Station (18,000) | Quantum, any | - | the wreck or item | Score; the station is optional (03). |

- The Toxin B prerequisites that fit a 5-seat lab are 114,000 man-hours, 12 days: they fit the base-1 Biochemistry lab's free weeks if the Transporter set is home (section 4.2). The two 10-seat topics are 41,000 man-hours, 51 hours: one raid cycle's free time in the Advanced Biochemistry Lab. So Toxigun cannot exist before that lab does, and it is not an entry condition.
- **Disruptor armour is not planned.** It needs the Disruptor Gun, the Personal Shield and the Small Disruption Shield topics (the last needs Light and Medium Beam topics, a 10-seat Quantum lab and a shield item from a wreck): 327,000 man-hours before the first piece.
- **Toxin C is not planned either.** It needs Toxin B and The Real Alien Threat, which needs twelve species each live and dead; the Micronoid, Psimorph and Megaspawn come only from raids 1, 2 and 4 or late UFOs. Do not divert a raid for it.
- **Never:** the Dimension Probe craft; Personal Teleporter (130,000), Personal Cloaking Field (100,000), Teleporter (150,000), Cloaking Field, Large Disruption Shield; Boomeroid; the Dimension Missile pair; Alien Gas. Do not sell an artifact before its topic is done.

## 4. Specimens and capture

### 4.1 How capture works

| Rule | Evidence |
| --- | --- |
| Every alien alive on the map when a battle is won and not retreated from becomes a live specimen. Eggs and Chrysalises need no stun. Dead ones become bodies. | [ENGINE battle.cpp `finishBattle`]; [EXE TD15-TD17] |
| Live aliens and bodies are stored only if a craft in the mission carries a Bio-Transport Module (alien space 20). Equipment loot needs a Cargo Module. A base defence needs neither if the base has containment and stores. | [ENGINE battle.cpp `isBioCarrierPresent`, `isBaseDefenseWithStorage`]; [EXE TD19] |
| For a UFO recovery the original tests only the dispatched craft. | [EXE TD19] |
| Unloading needs a finished Alien Containment at the base where the craft lands; without one the bio cargo stays aboard. One containment holds 20 units; the start base has one. | [ENGINE game/state/city/vehicle.cpp]; `facility_types.xml` |
| Units per specimen, live or dead: Anthropod, Brainsucker, Hyperworm, Micronoid, Popper, Skeletoid, Spitter 1; Chrysalis, Egg 2; Multiworm 5; Psimorph 5 live, 12 dead; Megaspawn 12; Queenspawn 20. | [ENGINE `agent_equipment.xml` `store_space`] |
| The module is not sold. Research 9,000, then manufacture 4,000 man-hours and 700 each. Cargo and Passenger Modules are on the market from week 1 (300 and 400). A manufactured Bio-Transport hull arrives with four Cargo and four Bio-Transport Modules. | [ENGINE `research.xml`, `economy.xml`, `vehicle_types.xml`] |

> **Engine today (TD19, softer).** For a UFO recovery the engine pools every X-COM craft within 5 tiles of the wreck (`OpenApoc.NewFeature.AllowNearbyVehicleLootPickup`, default on), so a second craft parked nearby saves the specimens; the original does not. Fit both modules to the craft that lands.

### 4.2 What to capture

| Goal | Specimens | Units | Source |
| --- | --- | --- | --- |
| Open the Advanced Biochemistry Lab topic | any one body, live alien or Brainsucker pod | 1 | the first alert mission flown with a module (08's "first alien body" input) |
| Toxigun | one Multiworm, Hyperworm or Egg body | 1 to 5 | Transporter crash |
| Toxin B | one live Multiworm, Hyperworm and Chrysalis | 5 + 1 + 2 | Transporter crash; Hyperworms as below |
| Score fillers | Anthropod, Spitter, Popper, Egg, Brainsucker | 1 or 2 each | Transporter crash; alert missions |

- **The Transporter crash is the one battle that supplies most of it.** Its crash crew is 15: Anthropod 4, Spitter 4, Chrysalis 2, Multiworm 2, Egg 2, Popper 1 [ENGINE `vehicle_types.xml` `crew_downed`]. It is also the only source of UFO type 3.
- **Hyperworms.** No UFO crew holds one. A Multiworm that dies by damage spawns up to four on the tiles around it [ENGINE game/state/battle/battleunit.cpp `BattleUnit::die`, `useSpawner`; `agent_equipment.xml` Spawn Hyperworms]. So kill one Multiworm, keep the other alive, and keep one hatched Hyperworm alive. Not observed in a run [MEASURE]. The fallback is the Sleeping Chamber (six Hyperworms), which is raid 1.
- The whole Transporter set is 8 live units plus bodies. One containment holds it if bodies are researched or sold promptly; a second containment is 7,000 and four midnights.

### 4.3 Carriers

A craft holds one 2x2 module per four general-equipment tiles [ENGINE `vehicle_types.xml` `equipment_layout_slots`].

| Craft | Modules | Seats | Fit |
| --- | --- | --- | --- |
| Valkyrie | 3 | 8 | Passenger + Cargo + Bio-Transport: 12 seats. The recovery craft until the hull exists. |
| Hawk Air Warrior | 4 | 10 | Two Passenger + Cargo + Bio-Transport: 18 seats. Not in 08's budget. |
| Phoenix | 1 | 4 | One module: a second carrier for building missions only. |
| Wolfhound APC | - | 14 | Cult raids (08). A ground craft cannot recover a UFO [ENGINE vehiclemission.cpp `canRecoverVehicle`]. |
| Bio-Transport | 8 | 4 | Raid fit: Passenger Modules for the squad, one Cargo, one Bio-Transport. Three Passenger Modules seat 16; six seat 28. |

### 4.4 Capture rules

| ID | When | Do |
| --- | --- | --- |
| RS-12 | Day 1 | Start the module research. When it completes, manufacture two modules; fit one to the Valkyrie and read alien capacity above 0 on its equipment screen. Keep one spare. No benchmark run has manufactured anything, so this is the first thing to prove. |
| RS-13 | An alert arrives before a module exists | Fly it anyway (03 decides). Waiting costs infiltration; not waiting costs only that mission's bodies. |
| RS-14 | Any mission that can yield specimens is about to launch | Check: the landing craft has a Bio-Transport Module and a Cargo Module; its home base has a finished containment with room; every base keeps its garrison (03). |
| RS-15 | The Transporter battle | Squad A with lethal kit (03). Kill Anthropods, Spitters and the Popper. Leave both Chrysalises and one Egg untouched. Kill one Multiworm, stun or spare the other, keep one Hyperworm alive. Win; do not retreat. If the squad cannot both win and capture, win. |
| RS-16 | The craft lands with bio cargo | Read the containment screen. Start the live topics that day, largest specimen first (Multiworm 5 units). |
| RS-17 | A base defence is won at a base with containment | The bodies and live aliens are stored with no module. Do not retreat from one. |

How to stun each species is 03's. Two facts bound it here: stun is reduced by armour like any damage in the engine, and a stunned alien that wakes before the battle ends is not captured.

## 5. UFO recovery

### 5.1 The ten types

Hit points, crash point, crash crew and kill score are `vehicle_types.xml`; counts are the weekly growth lists, which the engine extracts from the original [ENGINE `ufo_growth_lists.xml`]. Growth runs each Monday; week 2's list arrives on Day 7.

| Type | Hit points / crashes below | Ground battle | Crash crew | Kill score | Ever added | Equipment of note |
| --- | --- | --- | --- | --- | --- | --- |
| 1 Probe | 80 / 15 | none | - | 50 | 14, weeks 1-4 | Light Disruptor Beam |
| 2 Scout | 120 / 35 | none | - | 100 | 25, weeks 1-13 | Light Beam, Small Disruption Shield |
| 3 **Transporter** | 400 / 150 | yes | 15 | 150 | **6: three on Day 7, two on Day 14, one on Day 21** | Light Beam, Small Shield |
| 4 Fast Attack Ship | 500 / 150 | yes | 11 | 200 | 9, weeks 2-13 | Medium Disruptor Beam, Small Shield |
| 5 Destroyer | 600 / 200 | yes | 14 | 250 | 5, weeks 4-7 | Bomb Launcher, Small Shield, Teleporter |
| 6 Assault Ship | 850 / 200 | yes | 18 | 300 | 8, weeks 3-11 | Medium Beam, Small Shield, Teleporter, Cloaking Field |
| 7 Bomber | 700 / 100 | yes | 15 | 300 | 7 by week 12, then weekly from 16 | Light Beam, Multi-Bomb, Large Shield |
| 8 Escort | 500 / 80 | yes | 13 | 250 | 6 by week 14, then weekly | Stasis Launcher, Large Shield |
| 9 Battleship | 1,800 / 300 | yes | 30 | 500 | 5 by week 15, then weekly | Heavy Beam, Bomb Launcher, Large Shield |
| 10 Mothership | 2,800 / 350 | yes | 25 | 700 | 3 by week 14, then weekly | Heavy Beam, Multi-Bomb, Stasis, Large Shield |

Caps on the standing fleet: Probe and Scout 15 each, types 3 to 8 six each, Battleship 4, Mothership 2. A destroyed UFO is replaced only by growth. Shields, cloaks and teleporters appear on UFOs, and in their wrecks, only after lifetime UFO-kill score passes 1,000, 2,000, 4,000 and 8,000 [EXE SCORE-UNLOCK-CRAFT, F9].

A wreck destroys itself after a random time: Probe and Scout 10 to 90 minutes, types 3, 4, 5 and 8 15 to 120, Bomber 10 to 120, Assault Ship 15 to 180, Battleship and Mothership 60 to 240 [ENGINE vehiclemission.cpp `selfDestructTimer`; the original's values are UNBOUND].

### 5.2 Rules

| ID | When | Do | Why |
| --- | --- | --- | --- |
| RS-18 | From Day 1 | Keep the Valkyrie fitted (4.3) with at least one soldier aboard. | A recovery order is refused for an X-COM craft with no soldier on it [ENGINE vehiclemission.cpp `canRecoverVehicle`]. |
| RS-19 | The first Monday has passed and a UFO that is not a Probe or Scout is on the map | Squad A is ready to fly in addition to the garrison (08 rule 6). Bring the UFO down (03), stop firing when it falls, land, win. That is E1. | No system topic can start before E1, so every day E1 slips is a day on the hull. |
| RS-20 | A Transporter is on the map | It is a recovery target first. One of the six must be won on the ground or the campaign cannot be won: UFO type 3 gates the only troop craft that crosses. After Day 21 no more are added. | [ENGINE `research.xml`, `ufo_growth_lists.xml`] |
| RS-21 | A manned landing is about to launch | Launch only if 03's minimum squad is aboard. A lost or abandoned landing removes the wreck: in the original it unlocks nothing [EXE RR-13]. | Six Transporters. |
| RS-22 | A ground mission at a UFO ends | Read the Physics project list within a game hour and log: result, UFO type, topics newly listed. | It is the only proof of E1 and E3, and the check on RR-12 and RR-13. |
| RS-23 | A Probe or Scout wreck is down | Recover it only with a spare craft and a spare soldier. In the original it gives its own type topic and nothing else [EXE RR-12]. | See the callout in section 2. |
| RS-24 | A wreck exists | Send the nearest crewed craft at once; a Probe or Scout wreck can be gone in ten minutes. Bring UFOs down away from buildings (03). | |
| RS-25 | After E1 and E3 | Further manned recoveries are optional. Take one when 03's squad test passes and the crew offers a specimen or item on a filler line: a Fast Attack Ship for the Medium Beam, any wreck after the 1,000 mark for a Small Disruption Shield. | Tactical score from extra battles arms the aliens (01's cap). |

**Engine today.** The first incursion attempt comes between 22:00 and 24:00 on Day 1 and then every 24 to 72 hours [ENGINE game/state/gamestate.cpp; gametime.h]; in the original both are probably twice as fast (F6, not observed in the running original). UFOs withdraw by a role table, not the original's per-type table (F7). Escort and attack-list UFOs launch without the gear gate, and wreck loot is fixed at launch, not filtered at recovery (F9). A falling craft that ploughs through buildings is charged to X-COM (SCORE-C6; 03).

## 6. The alien-dimension chain

### 6.1 The ten buildings

A building can be raided only when its topic is complete [ENGINE game/ui/city/buildingscreen.cpp]. Winning it completes the hidden unlock of the next topic [ENGINE battle.cpp `exitBattle`, case `RaidAliens`; `buildings.xml` `researchUnlock`]. The order is fixed [EXE VC-2, VC-3].

| Raid | Building | Topic | Man-hours | Hours, 10 seats | Topic score | Raid score |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Sleeping Chamber | `RESEARCH_ALIEN_BUILDING_4` | 30,000 | 37.5 | 300 | 300 |
| 2 | Food Chamber | `_2` | 32,000 | 40 | 320 | 300 |
| 3 | Alien Farm | `_6` | 34,000 | 42.5 | 340 | 250 |
| 4 | Maintenance Factory | `_8` | 36,000 | 45 | 360 | 300 |
| 5 | Incubator Chamber | `_0` | 38,000 | 47.5 | 380 | 400 |
| 6 | **Control Chamber** | `_7` | 40,000 | 50 | 400 | 350 |
| 7 | Spawning Chamber | `_1` | 42,000 | 52.5 | 420 | 400 |
| 8 | Organic Factory | `_5` | 44,000 | 55 | 440 | 250 |
| 9 | Megapod Chamber | `_3` | 46,000 | 57.5 | 460 | 500 |
| 10 | **Dimension Gate Generator** | `_9` | 48,000 | 60 | 480 | 500 |

Winning raid 10 wins the game; there is no all-buildings test. Raid score is credited to "Alien Buildings Destroyed" on top of what the battle earns.

### 6.2 The crossing and the sortie

- **Craft.** Only craft flagged to enter a gate cross: the Bio-Transport, Dimension Probe, Explorer, Retaliator and Annihilator [ENGINE `vehicle_types.xml` `canEnterDimensionGate`; EXE VC-6]. The Bio-Transport has 600 hit points and needs no engine.
- **Never send any other craft to a gate.** `OpenApoc.NewFeature.CrashingDimensionGate` is on by default and crashes it. 04 turns it off for benchmark runs; the rule holds either way.
- **The unlock is a midnight, not the crossing.** The Alien Dimension becomes startable when a day rolls over while an X-COM craft is in the alien city: the view switches and the city's unlock fires [ENGINE cityview.cpp, the "Switch dimension" block of `update`; gamestate.cpp `setCurrentCity`]. A craft that goes in and out within one day unlocks nothing. Whether the original waits for midnight is [UNBOUND].
- **So every sortie is quantised to a midnight.** Send the craft through a gate in the evening, land on the target after the view switches, fight, and the craft is ordered back to a gate when the battle ends [ENGINE battle.cpp `exitBattle`]. Hours from gate to landing, and how patrolling UFOs treat the craft on the way, are [MEASURE] (section 8, item 3).
- **Raid fit.** 08 flies 16. The hull arrives with all eight bays full (4.1), so three Passenger Modules replace three of its stock modules; keep at least one Cargo and one Bio-Transport. Buy the Passenger Modules when the Bio-Transport topic completes.

| ID | When | Do |
| --- | --- | --- |
| RS-26 | A raid is won | Start the next building topic in the fastest Biochemistry lab within 3 game hours. Rearm and replace casualties while it runs. |
| RS-27 | A building topic is complete | Launch when the entry gate of 6.4 is met and not before. |
| RS-28 | The hull exists and The Alien Dimension is not listed | Token crossing: send it with one soldier through the nearest gate before midnight and bring it back after the view switches. Then rank 6 of the Quantum list, then the Sleeping Chamber topic. |
| RS-29 | In the alien city | Land on the building whose topic is complete. Never fire on a building from the air: a destroyed building cannot be raided and its unlock never fires [ENGINE buildingscreen.cpp, "Cannot raid as building destroyed"]. |
| RS-30 | A raid ends without the objectives destroyed | The building stands and its topic stays complete. Rebuild the squad to the entry gate before trying again. |

### 6.3 Winning a raid

**Rule** [EXE VC-1; ENGINE battle.cpp `tryDisableBuilding`, `checkMissionEnd`, `exitBattle`]. The raid succeeds when no objective tile stands at the moment the battle ends. Then the building collapses, the next topic unlocks and the raid score is credited, whoever is still on the map. A squad that destroys the last objective and walks to the exits has won. A squad that kills every alien has not: the battle does not end while objectives stand. Loot and specimens are kept only if X-COM also holds the field and did not retreat.

**The Spawning Chamber (raid 7) has no objective tiles.** Its objective is the Queenspawn and the six Multiworm Eggs: each must be dead or unconscious when the battle ends, and one that wakes reopens the raid [ENGINE battle.cpp `tryDisableBuilding`; EXE TACP `FUN_00025740`].

**What breaks an objective tile** [DERIVED from the tilesets and ENGINE game/state/battle/battlemappart.cpp `applyDamage`, battleexplosion.cpp `expand`]. A tile is destroyed by one hit strictly greater than its constitution; damage does not accumulate. A shot rolls 50% to 150% of its power. An explosion applies its full power on its own tile and loses its depletion rate per orthogonal step, one and a half times that per diagonal step, and twice the block value of a feature it passes through. A destroyed objective tile then explodes itself, whatever destroyed it (`die`): that is the chain in the table below. Incendiaries, gas and stun do no damage to tiles.

| Weapon | Power | Against constitution 82 |
| --- | --- | --- |
| Auto Cannon AP, HE or IN; Plasma Gun; Disruptor Gun; Lawpistol, M4000, Laser Sniper | 21 to 42 | Never: the best roll is 63 |
| AP grenade, Proximity Mine, Boomeroid, Minilauncher HE | 40 to 75 | Never |
| **Heavy Launcher HE missile** (40 each; launcher 800, 2 to 4 a week from week 2) | 90, loses 11 a step | The tile it hits only |
| **Marsec High Explosive** (800 each, 8 to 16 a week from week 1) | 120, loses 15 a step | Its tile and those within two orthogonal steps |
| **Vortex Mine** (research and manufacture, 3.4) | 150, loses 19 a step | Within three orthogonal steps |
| **Devastator Cannon** (3.4) | 70 | About one shot in three; no blast of its own |

| Raid | Map | Crew [ENGINE `buildings.xml`] | Reinforcement interval, pad sites | Objective tiles | When one is destroyed | Fewest hits |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 43sleep | Anthropod 6, Hyperworm 6, Micronoid 2, Skeletoid 6, Spitter 2 (22) | 40 s, 12 | 12 | explodes at 255: takes objective tiles within two steps | 4 |
| 2 | 41food | Anthropod 12, Psimorph 2, Skeletoid 6 (20) | 35 s, 9 | 7 | bursts into fire at 255; no chain | 7 |
| 3 | 45farm | Anthropod 6, Popper 6, Psimorph 2, Skeletoid 12 (26) | 12 s, 12 | 44 | explodes at 100; no chain | 44, or 14 charges |
| 4 | 47maint | Anthropod 6, Megaspawn 2, Popper 6, Skeletoid 6 (20) | 30 s, 10 | 78 | 255: chain within two steps | 10 |
| 5 | 39incub | Anthropod 6, Multiworm 4, Skeletoid 12, Spitter 2 (24) | 20 s, 10 | 111 | 255: chain within two steps | 10 |
| 6 | 46contrl | Anthropod 12, Skeletoid 12, Spitter 2 (26) | 10 s, 15 | 32 | 50; no chain | 32, or 14 charges |
| 7 | 40spawn | Anthropod 6, Megaspawn 3, Egg 6, Psimorph 2, Queenspawn 1, Skeletoid 6 (24) | 18 s, 12 | none: Queen and eggs | - | - |
| 8 | 44organ | Anthropod 12, Psimorph 2, Skeletoid 12, Spitter 2 (28) | 20 s, 12 | 210 | 200: chain to the next tile | 10 |
| 9 | 42megapd | Anthropod 12, Megaspawn 2, Psimorph 2, Skeletoid 12, Spitter 2 (30) | 10 s, 8 | 156 | 255: chain to the next tile; the pods soak the blast | 23 |
| 10 | 48gate | Megaspawn 6, Psimorph 6, Skeletoid 18 (30) | 5 s, 16 | 98, **constitution 23** | 100: chain within three steps | 36 |

- Tile counts are summed over the map's sectors, each used once [ENGINE `battle_maps`, `data/maps`]. **Fewest hits** is how many separate blows, each destroying one tile, clear the map when the chains are followed from the tiles' positions [DERIVED, a best case: walls ignored, every blow on an objective tile; MEASURE, section 8, item 2]. A blow is a Heavy Launcher missile, a charge, or a Devastator shot that rolls high.
- A 255 blast next to the squad is the main way to lose soldiers to one's own success, and a Devastator shot sets it off as surely as a charge: break objectives from range or from behind cover.
- The Gate's tiles (constitution 23) fall to almost any gun: an Auto Cannon AP round destroys one on most hits. Raid 10 is a fight to reach about 36 groups of them, not a demolition.
- Pads are not objectives. As placed, their tiles have constitution 120 on nine maps and 255 at the Gate. Only a Vortex Mine exceeds 120, on its own tile and one step out; nothing breaks the Gate's. Remove pads only when it is on the way.

> **Engine today (TD12; harsher).** Each interval the engine spawns up to four reinforcements on free pad tiles, drawn from Anthropod, Spitter and Skeletoid, until 36 aliens stand [ENGINE battle.cpp `spawnReinforcements`]. The original spawns one. At the Control Chamber that is up to 24 a minute. With the objective rule landed and this one open, a raid on develop is harder than the original's, and it cannot be ended by killing. Every plan here is to break objectives fast and leave.

> **Engine today.** Aliens have 16% more health and 64% more natural armour at this difficulty. Since [#148](https://github.com/khallmark/OpenAIpoc/pull/148) that armour wears, as in the original. An Auto Cannon AP or Plasma hit does no damage to a Megaspawn's fresh body armour (60 against best rolls of 60 and 52), but it wears it: about 24 and 29 body hits kill. 03 has the hits-to-kill table before and after.

### 6.4 Entry gate

**RS-31. Launch raid k only when all of these hold.** Disruptor armour is not a condition; Toxin B is not a condition.

1. The topic is complete and the hull has seats for the squad, one Cargo Module and one Bio-Transport Module.
2. Every raider carries lethal kit as 03 defines it (Auto Cannon AP or Plasma Gun, with AP grenades), with clips for the battle.
3. **Objective breakers are aboard for that building.** A starting allowance, to be replaced by the first measurement: half again the fewest hits of 6.3, never fewer than six, split between at least three carriers. Where one blow takes one tile or starts a chain (raids 1, 2, 4, 5, 8, 9) a Heavy Launcher HE missile does a charge's work: 6, 11, 15, 15, 15 and 35 missiles, with a launcher for each carrier. Raids 3 and 6 take 21 Marsec High Explosive each, because only a charge takes more than one tile there. Devastators may replace part of either. Raid 10 needs none.
4. **Raids 4, 7, 9 and 10 hold Megaspawns.** The squad carries something that hurts one: Heavy Launcher HE, Marsec High Explosive, Vortex Mines or Devastators. The plan is still to avoid them and break objectives.
5. **Raid 7:** enough of the same to put down the Queenspawn (696 health, armour 49) and six Eggs (92 health, armour 8), or to stun them and end the battle before one wakes.
6. Both squads of 08 are complete, and every base keeps its garrison with lethal kit while they are away (03).
7. Before raid 6 only: RS-33.

What the allowance costs: a missile is 40 and a charge 800, so raids 3 and 6 are 16,800 each and the rest 1,400 or less. Missiles sell 5 to 20 a week from week 2 and charges 8 to 16: buy the missile row out every Monday, and the charge row from the week the hull is ordered. Raid 9 is the least certain: 23 is a best case. 08 books that cost; it does not check that the market stocks the pieces.

Log at every launch: kit by soldier, charges carried and used, tiles destroyed per charge, minutes to the building-disabled message, aliens alive at exit, soldiers lost.

### 6.5 What two raids change

**Raid 2, the Food Chamber** [EXE T4, F14]. In the original a won Food Chamber raid frees the Mutant Alliance: its takeover is cleared, its infiltration set to zero and its relation with X-COM restored. **Engine today (T4/F14; harsher):** nothing happens; `takenOver` is only ever set [ENGINE game/state/shared/organisation.cpp `takeOver`]. Do not count on the Alliance coming back.

**Raid 6, the Control Chamber** [EXE UFO_GROWTH_STOP, VC-10, F5]. In the original, winning it stops weekly UFO growth for good and arms one wave: at the next incursion timer up to 20 ships are gathered from the nine types other than the Probe, and if fewer than 10 can be gathered nothing launches. Wave ships do not withdraw and go to buildings not allied to the aliens, X-COM bases included.

> **Engine today (UFO_GROWTH_STOP, VC-10; harsher on growth, softer on the wave).** Growth stops when the Organic Factory, raid 8, is destroyed [ENGINE game/state/rules/city/ufogrowth.cpp `craftFactoryIntact`; gamestate.cpp `updateUfoGrowth`, the `spawnsUfos` test], so the fleet refills for two raids longer. There is no wave. No victory is claimed for the plan until both are fixed together (04).

| ID | When | Do |
| --- | --- | --- |
| RS-32 | Every Monday | Keep a count of the alien fleet by type: add the week's growth up to the caps (5.1), subtract every UFO destroyed. It tells how big the wave can be once the fix lands, and it is the incursion forecast now. |
| RS-33 | Before launching raid 6, once the wave exists | Interceptors home, repaired and armed; every base garrisoned with its Security Stations built; cash for a week of repairs (01); no other squad in the field. |
| RS-34 | Raid 6 is won, once the wave exists | Hold that posture until the wave has come and every ship of it is dead, or 72 game hours pass with none (the longest incursion timer). Kill wave ships; they never leave. |

Until the fix lands RS-33 and RS-34 have nothing to react to. What the ships do at a building is [UNBOUND].

### 6.6 Escort

Not on the path. Log hull damage and UFOs engaged on every sortie. If a sortie costs more than half the hull's hit points, or a hull is lost, then in order: shorten the exposure (cross later in the evening, land at once); fit a Small Disruption Shield if one is in stores; build two Dimension Probes as decoys (25,000 man-hours and 6,000 each); only then the Explorer line (it needs UFO type 5, 24,000 research and 55,000 manufacture). A lost hull is replaced in 44 hours by the line that is already running.

## 7. What 08 schedules from this file

This file's rules produce 08's milestones from First alien body to Victory; 08 section 11 has their conditions and Days.

What 08's one-at-a-time table says about research choices (variant a):

| Choice | Effect on victory |
| --- | --- |
| Two extra Quantum labs ordered Day 3 | 11 days later |
| No Advanced Biochemistry Lab | 19 days later |
| Preparation per building 0 h / 105 h instead of 48 h | 13 days sooner / 24 days later |
| No Cult raids | 38 days later with the air budget still paid |
| E1, E3 and first body on Days 15, 22, 15 with the other late inputs | victory Day 130 instead of Day 84 |

The preparation row is the one this file can move: 48 hours per building is a guess, and RS-26 with the kit log of 6.4 is how it gets measured. 08 books the cost of objective breakers (RS-31). It does not schedule any filler line of 3.4 or any workshop time for raid kit; each takes hours from the hull line.

## 8. To measure first, and what stays unknown

In order of how much rides on it:

1. **One lab, one day.** Seated skill against progress per hour for a 5-seat lab and the 10-engineer workshop; move a topic between labs and confirm progress is kept; confirm modules can be manufactured and fitted at all.
2. **One objective, one charge.** From a battle save in front of an objective cluster on the Sleeping Chamber map: tiles destroyed by one Marsec High Explosive, one Heavy Launcher missile, a Devastator magazine; whether the chain runs; the blast's reach on soldiers. It sets the allowance in RS-31.
3. **One sortie, timed.** Hours from the gate to the view switch, to landing, to the battle's end, to the craft home; hull damage on the way. It sets the raid cycle.
4. **A Multiworm death.** Count the Hyperworms and whether one can be kept alive to the end.
5. **The Physics list after each recovery**, by UFO type and result (RS-22).
6. **Reinforcements per interval** in one raid, to confirm four and to see what the 36 cap does to a squad that stays.

Unknown in the original and not needed to act: whether research pauses while the view is in the alien dimension; the return delay from the dimension; wreck lifetimes; what wave ships do at a building. Capture methods by species rest on community guides [GUIDE UFOpaedia ufopaedia.org/index.php/Capturing_Live_Aliens_(Apocalypse)] and on 03's engine arithmetic.
