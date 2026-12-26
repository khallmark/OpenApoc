# 04 - Engine fidelity: where the engine still differs from the 1997 game, and the order to fix it

**Baseline.** develop `874a5700`, checked 2026-12-21: clean build, 80 of 80 ctest cases, `data/mods/base/base_gamestate` freshly extracted. "Superhuman" is UI button 5, engine difficulty 4. Every number below is the Superhuman value.

**Know first.**

1. The opening economy (`G4`) landed after this baseline, in [#151](https://github.com/khallmark/OpenAIpoc/pull/151): a new game opens with 100,000 and 80,000 a week, as the original does. 06 measures it as a parent and child pair. The other large difference that made the engine *harder*, armour that never wore on aliens and guards, landed in [#148](https://github.com/khallmark/OpenAIpoc/pull/148) (`NA-WEAR` part 1).
2. Nothing here is measured in a campaign at this baseline. Statuses come from reading code, data and tests.
3. An original value that is not bound in the binary is never written into the engine; it goes to section 6.

**Tags.** [EXE id] original binary; [ENGINE path symbol] code or data at the baseline; [DERIVED] arithmetic shown; [MEASURE] unknown until measured; [UNBOUND] original evidence missing. Evidence order: `evidence/adjudications.md`, `resolved-facts.md`, `validation_register.md`.

---

## 1. Status of every key

### 1.1 Landed (the rule is in the engine; no switch turns it off)

The rules reached develop on 2026-12-17 in three squashed commits: `405dff46` (city and campaign state), `5be53782` (battle), `5fd29c6b` (extractors and patch data). "Fix commit" is the single-fix commit on local branch `kevinhallmark/strategic-coach`, not an ancestor of develop.

| Key | Rule now in the engine | Engine | Test | Fix commit | Left over |
| --- | --- | --- | --- | --- | --- |
| `BD01` | Alien movement and detection never start a base defence. | `game/state/city/building.cpp` `Building::detect`, `alienMovement` | `test_city_rules` `aliens_reaching_a_base_do_not_start_a_defence` | `879d0d73` | The test forces a detection and checks only that the base survives. |
| `G2` (`G1`, `G3`, `G9`, `SCORE-C7`) | Monday funding: old income credited; cut for good if the Government is hostile or earlier weeks sum below -2,400; score tier; stored cap at half the Government balance. | `game/state/gamestate.cpp` `GameState::weeklyPlayerUpdate` | `test_weekly_funding` `credit_cap_and_debit`, `cutoff_uses_the_previous_weeks`, `cutoff_boundaries` | `879d0d73` | None. |
| `G4` | A new game keeps the difficulty's opening balance and weekly income: 100,000 and 80,000 (140,000 - 10,000 x difficulty and 92,000 - 3,000 x difficulty). Nothing is paid or charged before the first Monday. [EXE `FUN_000b94c0`, file `0x11BC47` and `0x11BC5D`; resolved-facts 3.3] | `game/state/gamestate.cpp` `GameState::updateEndOfWeek` | `test_starting_base` `checkNewGameFunding`, all five difficulties | [#151](https://github.com/khallmark/OpenAIpoc/pull/151) | The original's two quiet Government debits are not reproduced: a new game leaves the Government 2,319,503 (observed), so its cap does not bind. Saves from older builds keep their old balance and income. |
| `F-M1+F-M2+F-M3` (`F-M4`) | Weekly market: the row's first week picks the rule, not its maker. Unsold loot and X-COM goods decay by whole-number steps, and the standing stock cuts their price; city goods move 1% for each unit from the middle stock, at most 3%. | `game/state/city/economyinfo.cpp` `EconomyInfo::update` | `test_economy` | AI-1694 | Stock and price run row by row instead of in two passes. Only the order of random numbers differs. |
| `G8` (`VC-14`) | X-COM is closed down when its balance is below -5,000 after the weekly bills. [EXE `FUN_00060ea4`, file `0xC3548`] | `gamestate.cpp` `GameState::weeklyPlayerUpdate` | `test_weekly_funding` `bad_debts_end_the_game` | AI-1695 | The harness still ends a run by its own rule (`tools/oa_victory.py` `bankrupt`). |
| `SCORE-C1`, `SCORE-C4`, `SCORE-C6` | Research and incident points are booked in the simulation. A downed craft scores once. A falling craft is not charged for the buildings it hits. | `research.cpp` `Lab::update`; `building.cpp` `Building::detect`; `vehicle.cpp` `adjustRelationshipOnDowned`, `updateFalling` | `test_starting_base` `checkLabWork`; `test_city_rules` `detection_ufo2p_rules`, `downed_craft_scores_once`, `falling_craft_costs_no_city_damage` | AI-1695 | An X-COM craft lost to a crash without an attacker costs nothing. The original's only callers are in its projectile code, so this probably matches. |
| `SCORE-C0` (`TD17`, `TD18`) | Killing anyone who is not hostile costs their value. The leadership bonus is 0 once 30 times the casualty points exceed 1,000. Stunned enemies, eggs and chrysalises score with or without storage. A brainsucked agent costs three times its value, once. Only equipment left behind in a lost battle counts as lost. | `battle.cpp` `BattleScore`, `Battle::finishBattle`; `battleunit.cpp` `BattleUnit::die`; `battleunitmission.cpp` | `test_battle_score` | AI-1696 | Not done: points for enemies still standing after a forced win in the Alien Dimension (Part D2, not decoded), and a Corporate Boss worth 0. |
| `F02+F05` (`F01`, `F06`, `T13`), `F15b`, `BD09`, `F17` | Relations are whole numbers with the original's ripple. An aimed hit on a building costs 5, or 25 if it destroys the part; a stray one 0 or 5. A craft destroyed costs 10, a UFO forced down 20. A rift treaty adds 25. A relation of -50 is hostile, except for the funding cut. Bribes follow the original's price. | `organisation.cpp` `adjustRelationTo`, `isRelatedTo`, `costOfBribeBy`, `signTreatyWith`; `scenery.cpp` `handleCollision`; `vehicle.cpp` `adjustRelationshipOnDowned` | `test_org_relations`; `test_diplomacy`; `test_organisation`; `test_city_rules` `building_hits_offend_by_intent` | AI-1699 | A building that holds only Eggs or Chrysalises still starts a battle (`F08`). |
| `T1` | Takeover only if `rand(0..100) < raw - 100`; raw is twice the displayed percentage. Nothing flips at raw 100 or less: "displayed 49 or less" is safe. | `game/state/shared/organisation.cpp` `Organisation::takeOver` | `test_organisation` `takeover_roll_ufo2p_rules` | `dc0a0409` | No rate check at raw 200; nothing at 0, 1, 50. |
| `T2` | Each organisation is tested once every 5 hours. | `organisation.h` `TICKS_PER_TAKEOVER_ATTEMPT` | same | `dc0a0409` | Random phase per organisation instead of the original's slot order; not limited to the human city. Fidelity only; no fix planned. |
| `SCORE-C2` (`BD07`, `T12`) | The original's detection roll; crew weight x100 on Day 1 before 16:00; no forced detection of X-COM buildings. | `building.cpp` `Building::detect`, `updateDetection` | `test_city_rules` `detection_ufo2p_rules`, `detection_weights_from_exe` | `bc4bf2c5` | A timer per building (110 minutes at Superhuman) instead of five buildings every 5 minutes. |
| Growth order | Hourly alien growth in species order, in place. | `building.cpp` `Building::alienGrowth` | `test_city_rules` `alien_growth_ufo2p_rules` | `43ee41b4` | Slot 13 (Brainsucker Pod) is not modelled. |
| `BD06` | Spread needs 3 or more movers; chance 15 + 3 per mover, +20 if the source owner is taken over or allied to the Aliens; target among the first 15 intact buildings within 14 tiles. | `building.cpp` `Building::alienMovement`, `rankNearbyIntact` | `test_city_rules` `alien_movement_ufo2p_rules`, `nearby_intact_buildings` | `76ae28fb` | The gate is on the crew present this hour; growth or a deposit can take a crew of 4 past it. Also runs straight after a UFO deposit. |
| `T8` (`T16`) | The seed building starts with 1 to 4 Brainsuckers and 1 to 5 Anthropods. | `tools/extractors/extract_agent_types.cpp`; `GameState::startGame` | `test_city_rules` `new_game_seed_and_first_incursion` | `b9d95564` | Tested at difficulty 0 only. |
| `F6` first timer | First incursion attempt 10 h plus 0 to 7,200 s after the noon start: Day 1, 22:00 to 24:00. It launches only if a wave fits the alien stock. | `game/state/gametime.h` `vanillaInitialInvasionDelayTicks` | same (timer only) | `b9d95564` | Reset timer and drain rate: `F6`, 3.2. |
| `TD1+TD2+TD3` | Every unit that is not X-COM is scaled at creation: health, time units, stamina, reactions x1.16; natural armour x1.64; inaccuracy x0.84. | `game/state/shared/agent.cpp` `Agent::applyBattleDifficulty` | `test_battle_original_rules` `battle_units_scale_with_difficulty` | `122fba8e` | The test calls the function directly; the five call sites are untested. Type-id exemption: trap 4.1. |
| `VC-1` | An alien-building raid succeeds when the objective is destroyed, not when every alien is dead; the battle stays open until then. | `game/state/battle/battle.cpp` `Battle::checkMissionEnd`, `tryDisableBuilding`; `tools/extractors/extractors.cpp` | `test_battle_original_rules` `alien_raid_waits_for_objectives`, `gate_victory_requires_last_generator`, `spawn_objectives_can_recover`, `stunned_objective_unit_is_neutralised`; `test_city_rules` `alien_building_objectives_from_exe` | `d1dc14fe`, `bce143fa`, `c5e0657f` | Unlock, collapse and score credit are not asserted. The Spawning Chamber objective is units: the Queenspawn and every egg dead or stunned. An objective tile breaks on one hit above its constitution, with no accumulation [ENGINE `battlemappart.cpp` `BattleMapPart::applyDamage`]; the original's tile rule is [UNBOUND]. |
| `VC-2+VC-3+RR-14` | Topics bind by building function; each won raid unlocks the next: Sleeping, Food, Farm, Maintenance, Incubator, Control, Spawning, Organic Factory, Megapod, Gate. | `tools/extractors/extract_buildings.cpp`; `data/common_patch/gamestate/research.xml` | `test_city_rules` `alien_raid_research_chain`, `alien_building_exe_rows` | `c4d00155` | The Alien Dimension topic appears at the first midnight with a player craft in the alien city (`game/ui/tileview/cityview.cpp`), not at the crossing; untested. |
| Post-battle aliens | Aliens that spawn into a building battle are deleted whatever the result; the crew beyond the 36 that spawn moves to one neighbour. | `battle.cpp` `Battle::finishBattle`; `building.cpp` `Building::relocateAliens` | `test_battle_original_rules` `building_battle_aliens_do_not_return` | `77e30ed7` | Tested for a lost battle only. Raids differ: `RAID-UNITS`. |
| Worn-armour wear | A worn piece loses `3 x hit / armour` on every hit of a type that damages armour and is destroyed when the loss reaches its value. A collapsing shield lets the whole hit through. | `game/state/battle/battleunit.cpp` `BattleUnit::applyDamage` | `test_battle_original_rules` `armour_wears_on_hits_it_stops`; `test_battle_disruptor_shield` | `9c234392` | None. |
| `NA-WEAR` part 1 | Natural armour wears per unit and body part by `3 x hit / armour`, tested against its value before the hit. Saves keep the remaining value. | `game/state/battle/battleunit.cpp` `BattleUnit::applyDamage`, `getNaturalArmour` | `test_battle_original_rules` `natural_armour_wears` | [#148](https://github.com/khallmark/OpenAIpoc/pull/148) | None. |
| Reinforcement pad guard | No crash when the reinforcement pads run out. | `battle.cpp` `Battle::spawnReinforcements` | `test_battle_reinforcements` | `d6be90a5` | Count per expiry: `TD12`. |

### 1.2 Open

"Harsher": the engine is harder on the player than the original; "softer": the reverse. Keys in brackets are settled by the same fix.

| Engine is | Keys, in fix order | Blocks |
| --- | --- | --- |
| harsher | `BD14a+BD16`; `BD03` (`BD05`); `F11b` (`F12`) | 3.1 |
| softer | `BD08` (`BD10`, `BD11`); `BD04+TD10+TD8+TD9` (`BD18`); `RR-12+RR-13`; `V-AG-01` (`V-AG-02`, `V-AG-04`); `RR-09+RR-10+F-M12`; `F-M7`; `T10`; `F9`; `F6` reset; `BD13`; `BD14b` (`F-M13`, `F10`) | 3.2 |
| harsher, endgame | `TD12` (`TD13`); `T4/F14` (`F21`, `VC-11`); `BD02` | 3.3 |
| pair, endgame | `UFO_GROWTH_STOP+VC-10` (`RR-15`, `VC-9`, `F4`, `F5`): the stop is late (harsher) and the wave is missing (softer) | 3.3 |
| neutral or mixed | `F11`; `F7`; `RAID-UNITS` (new key); `V-AG-14` (do not port) | 3.4 |

Findings that match, or are low-impact with no action, are in `evidence/findings-summary.md` (193 rows).

---

## 2. How a fix lands

1. **One fix, one commit,** which adds or rewrites the named test. Stage by path.
2. **The test fails first.** Run the new test against the parent commit and see it fail. Where the original defines an order (which pass runs first), the test asserts the order, not only the result.
3. **No runtime switches.** There are no `OpenApoc.Fidelity.*` options and none will be added. A benchmark arm is two binaries: the fix commit and its parent. For landed rules the pairs are the fix commits of 1.1 on `kevinhallmark/strategic-coach` (`T1` and `T2` share one). Before and after on develop compares the whole December bundle, not one rule.
4. **Data fixes are fixes.** `base_gamestate` is generated and untracked. A change in `tools/extractors/` or a patch file needs a fresh extraction, and its test must fail on stale data. A benchmark run records the hash of the game state it loaded as well as the engine commit. For a rule that lives only in data (the research chain), the control arm is the same binary on older data.
5. **Keep upstream's design:** its names, data model and APIs. Depart only with binary evidence or a proven bug, stated in the commit message (section 5).
6. **Re-baseline** after the first group (3.1) and again after each softer fix that changes fights or cash (`BD08` with the roster bundle). 06 owns the protocol.

---

## 3. Open fixes, in order

Each block has up to six parts. **Original:** the 1997 rule. **Engine:** what develop does. **Change:** the edit. **Test first:** the case that must fail before it. **Play:** what changes for the strategy files. **Risk:** what can go wrong.

### 3.1 First group: the engine is harsher than the original

Order: `BD14a+BD16`, `BD03`, then the three small ones. Then re-baseline.

#### `NA-WEAR` - natural armour wears, and hits on limbs are capped

- **Original.** The damage routine handles armour in one of two ways, chosen by the unit's kind byte (unit +0x45). [EXE TACP `FUN_0005f860`; listing archived at `validate/r_v_tactical_difficulty_1_0_work/g1.txt` in the research archive]
  - *Kind 0 (X-COM agents, civilians, the Micronoid):* the word for the body part is the index of a worn armour item, or -1 for none. This is the landed worn-armour rule. [`0x5f9e1` to `0x5fadf`]
  - *Any other kind (aliens, human guards, the base turret):* the word is that unit's own natural armour for the part. With N the armour before the hit and H the hit after the unit's damage modifier: the armour loses `3 x H / N` (integer division), or drops to 0 if that loss is N or more; the unit takes `H - N` if H is larger than N, else nothing. A hit below a third of the armour wears nothing. The value is per unit, so the scaled x1.64 value is what wears. [`0x5fae4` to `0x5fb7f`]
  - *Cap:* for kinds below 2, a hit on the legs (part 0) or an arm (2 and 3) is cut to a third of maximum health (word +0x62). Kind 0 is X-COM, civilians and the Micronoid; kind 1 is human guards, Anthropod, Skeletoid, Spitter, Megaspawn and Psimorph; kind 2 is the turret and the other aliens. [`0x5fc40` to `0x5fc74`; kinds from `agent_type_data` +0x45; part numbers from hit location `0x63b34`]
  - *Own modifier:* what passes a worn piece is scaled by the wearer's own damage modifier. [`0x5fac2`, then `0x5fb8d`]
- **Engine.** Natural armour wears since [#148](https://github.com/khallmark/OpenAIpoc/pull/148). The own modifier and the cap follow the original too. [ENGINE `game/state/battle/battleunit.cpp` `BattleUnit::applyDamage`, `getNaturalArmour`] Guards wear no armour items; their armour is natural (body: Cultist 16, Building Security 20, Police 25, Gangster 22, each x1.64).
- **Change.** Three parts, all landed.
  1. *Wear.* Landed in #148. Each battle unit saves what remains of its natural armour per body part. A hit is tested against the value before it. Old saves start from the scaled type value.
  2. *Own modifier after worn armour.* Scales what passes a worn piece by the unit type's damage modifier.
  3. *Cap.* Cuts a hit on the arms or legs to a third of maximum health, by `AgentType::hitLayout`.
- **Tests.** `natural_armour_wears` in `tests/test_battle_original_rules.cpp` covers part 1, `wearer_modifier_applies_behind_worn_armour` part 2 and `limb_hits_are_capped` part 3.
- **Play.** Wear decides what counts as a lethal kit. Mean hits to kill at Superhuman, every hit on the body:

| Weapon and target (health, scaled body armour) | Before #148 | Original rule, now in the engine |
| --- | --- | --- |
| Lawpistol on a Cultist (46 to 58, 26) | 22 to 28 | 7 to 8 |
| M4000 on a Cultist | 70 to 87 | 9 |
| Auto Cannon AP on a Cultist | 4 to 5 | 3 to 4 |
| Lawpistol on Building Security (46 to 58, 32) | 117 to 148 | 10 |
| M4000 on Building Security | never | 12 to 13 |
| Lawpistol on a Skeletoid (39, 26) | 19 | 6 to 7 |
| Lawpistol on an Anthropod (69, 9) | 5 | 4 |
| Megapol Plasma Gun on a Megaspawn (301, 60) | never | 29 |
| Auto Cannon AP on a Megaspawn | never | 24 |

  [DERIVED: 20,000 simulated kills per row; roll 50 to 150% of the clip's damage (Lawpistol 24, M4000 21, Auto Cannon AP 40, Plasma 35); "never" means the largest roll does not exceed the armour. Hits spread over body parts wear each part more slowly, so the right-hand column is a best case.] Pistols and rifles are now slow but workable against guards and Skeletoids, and sustained fire can bring down a Megaspawn. 03's minimum lethal kit (Auto Cannon AP or Plasma Gun, plus AP grenades) stands until the build is re-baselined. The cap makes a one-hit kill through an arm or the legs impossible.
- **Risk.** Which damage types wear natural armour in the original is not mapped; keep the engine's "damages armour" set. The cap also makes human-shaped aliens and guards tougher against one large hit on a limb.

#### `BD14a+BD16` - losing a base does not kill its people

- **Original.** A base is lost when a defence ends without success, a retreat included. Nobody dies for that reason: every employed agent and every craft homed there is re-homed to the next active base in turn. Losing the last base ends the game. [EXE `FUN_000b32ac` type 2, `FUN_000b3114`, `FUN_000b3270`; that survivors of a retreat come back alive is inferred]
- **Engine.** `Base::die` kills every agent and craft in the building, hands the building to the Government and collapses it. Units away from the base keep a home that no longer has a base. [ENGINE `game/state/city/base.cpp` `Base::die`; called from the base-defence branch of `Battle::finishBattle`]
- **Change.** In the defence-lost path, when another player base exists: re-home every living agent and craft homed here to the next base in turn, move the ones present, and skip the kill loops. Keep the cargo refund, the owner change and `GameLost` at zero bases. Leave the death by building collapse as it is until `BD13`.
- **Test first.** In `tests/test_base_die.cpp`: `base_die_rehomes_with_second_base` (three agents and a craft present, two agents away; after the loss all are alive and homed at the other base) and `base_die_last_base_ends`.
- **Play.** Today: never lose or retreat from a defence; everyone and every craft in the building dies. After the fix a second base saves the people; a retreat still loses the building and its stores.
- **Risk.** Which base receives them, and whether quarters can overflow, is [UNBOUND]; allow overflow.

#### `BD03` - who attacks in a UFO base defence

- **Original.** The attackers are the UFO's own crew without eggs, chrysalises and Queenspawn, at most 36 aliens and 60 units in all. Residents of the building do not fight and nothing is deposited. Attackers by type: Probe 4, Scout 10, Transporter 15, Fast Attack 10, Destroyer 17, Assault 22, Bomber 8, Escort 9, Battleship 15, Mothership 19. [EXE crew table at file `0x13E790`; resolved-facts 6.2; upstream's independent reading agrees]
- **Engine.** The UFO deposits its whole crew into the base building; the battle then takes the building's whole crew, eggs and earlier residents included, up to 36. [ENGINE `game/state/city/vehiclemission.cpp` (the infiltration landing); `game/state/rules/battle/battlemap.cpp` `BattleMap::createBattle`]
- **Change.** Build the attacker list from the vehicle type's crew minus the three species, apply the 36 and 60 caps, and do not deposit into a base. Drop the engine-only 5% exposure roll after a landing (`BD05`).
- **Test first.** New `tests/test_base_defence_force.cpp`, `ufo_attackers`: the ten types give the counts above; residents neither join nor leave.
- **Play.** Garrison sizing in 03 can then use 4 to 22 attackers instead of "up to 36".
- **Risk.** The cap code is shared with the roster bundle (3.2).

#### `F11b` - a victim is not its own ally

- **`F11b`. Original:** the victim's organisation is left out of the "allies of the victim" loop; a kill by the victim's own organisation changes nothing. [EXE TACP `FUN_00060720`] **Engine:** the loop leaves out only the attacker's organisation and Civilians, so the victim's organisation, which is allied to itself, pays 5 twice: 35 instead of 30, or 10 instead of 5. [ENGINE `battleunit.cpp` `BattleUnit::die`] **Change:** exclude the victim's organisation; skip the block when attacker and victim share one. The stun block further down the same file has the same loop; fix both. **Test first:** `kill_victim_not_own_ally` in `test_org_relations.cpp` (Government 60 ends at 30, not 25). **Play:** none.

### 3.2 Softer group: the engine is easier than the original

Land these after the re-baseline; each makes the game harder. Order: `BD08`, the roster bundle, `RR-12+RR-13`, `V-AG-01`, then the rest in any order.

#### `BD08` - organisation raids on X-COM bases (with `BD10`, `BD11`)

- **Original.** Once a game day each hostile pair (relation -50 or lower) may trigger an incident against a random live building of the target. Only Raid and Storm attack a base, and on any other X-COM building they do nothing. Per trigger on a base: Cult and most corporations Raid 25.0%; Megapol Raid 36.8% and Storm 25.0%. [EXE `FUN_00092060`, file `0xF4704`; resolved-facts 6.3]
- **Engine.** The target comes from `Organisation::buildings`, filled only by `City::initCity`. Buying a base, or receiving the start base, changes the owner but not that list, so X-COM's bases are not raid targets until a reload rebuilds it. Also: the timer resets before the missing-target check; no cap of 10 pending incidents; flat odds (Cult Raid 10%); one line overwrites the shared low-manpower table. [ENGINE `organisation.cpp` `pickRandomBuilding`, `setRaidMissions`, `RaidMission::execute`; `tools/extractors/extract_organisations.cpp`]
- **Change.** Pick targets by scanning the city's buildings by current owner; make Raid and Storm on a non-base X-COM building a no-op; check the target before resetting the timer; add the 10-slot cap; extract the two tables of odds; stop writing through the table reference.
- **Test first.** `raid_reaches_defend_the_base_without_save_load` on the `test_city_rules` fixture: buy a base, make the Cult hostile, advance to a Raid or Storm, see `DefendTheBase` with no reload. Plus `raid_on_non_base_is_noop`, `incident_histogram`.
- **Play.** Base raids by a hostile Cult, Government or Megapol are original-only today. Runs restarted from saves face them and continuous runs do not, which confounds any garrison measure (06).
- **Risk.** The share of Raid and Storm triggers that fall on a base (half or all) is [UNBOUND]. Land it with the roster bundle, so more defences do not meet a lenient roster.

#### `BD04+TD10+TD8+TD9` - base-defence roster, station slots, turrets

- **Original.** Defenders are the people at the base plus agents in craft docked there. The budget is 36 minus 4 per finished Security Station, at most 12 off; over budget, each of the four staff classes is cut by the same factor. Each station adds 4 turrets, with no cap of three stations. The turret is unit record 5: health 500, armour 35, scaled to 580 and 57; the plain station carries a Megapol Plasma Gun, the advanced one a Disruptor Gun. [EXE `FUN_000ac7d0`, TACP `FUN_00024110`; resolved-facts 6.4]
- **Engine.** Soldiers are already drafted by presence. Staff are drafted by home base even when away. There is no station budget and no class cut: soldiers go first, up to 36. Turrets are two patch types with armour 0 and invented guns; scaling gives them health 580. They belong to X-COM, so that scaling helps the player. [ENGINE `battlemap.cpp` `BattleMap::createBattle`; `data/common_patch/gamestate/agent_types.xml`, `agent_equipment.xml`]
- **Change.** Draft staff by presence; apply the budget and the class cut; give the turret types armour 35 and the two original weapons. Read trap 4.1 first. A station has three numbers: facility type `0x17`/`0x18` in the binary, map sector file "23"/"24", and `FacilityType::sector` 38/39 in the engine; the code tests the last.
- **Test first.** In `test_base_defence_force.cpp`: `roster_by_presence`, `budget_with_stations` (three stations leave 24 slots; a fourth changes nothing), `class_dilution` (10 soldiers and 40 staff with three stations field 4 soldiers), `turret_record` (a turret created through `createBattle` at difficulty 4 has health 580 and armour 57).
- **Play.** 01 and 03 size the garrison by soldiers fielded after this cut. Today all soldiers present are fielded, which flatters a staff-heavy base; the net direction is [MEASURE].
- **Risk.** Turret shot counts, and turrets when the 60 unit slots run out, are [UNBOUND] (section 6).

#### `RR-12+RR-13` - which UFO recoveries unlock research

- **Original.** Recovering a Probe or Scout sets only that type's own topic: no loot and none of the three alien-system topics. Those three are set only by a manned recovery that was won. [EXE `FUN_000b300c`, `FUN_000ac08c`, `FUN_000b32ac`; resolved-facts 7.3]
- **Engine.** All ten UFO types carry the three unlocks; a Probe or Scout wreck completes them and hands over its equipment; a manned recovery unlocks them whether or not the battle was won. [ENGINE `tools/extractors/extract_vehicles.cpp`; `cityview.cpp` (the recovery handler); `vehicle.cpp` `loadUnmannedUfoLoot`; `battle.cpp`, the `UfoRecovery` case of `exitBattle`]
- **Change.** Emit the three unlocks only for types with a battle map; remove the unmanned loot; put the unlock loop behind `playerWon`.
- **Test first.** `ufo_recovery_unlocks` in `test_city_rules.cpp`; `unmanned_ufo_loot` there asserts the loot handover and must be inverted.
- **Play.** 08 schedules alien-system research from the first manned recovery won; today a Probe or Scout wreck, or a lost manned recovery, also unlocks it.
- **Risk.** Whether a retreat after the fight counts as won is [UNBOUND].

#### `V-AG-01` - training (with `V-AG-02`, `V-AG-04`)

- **Original.** A trainee at the home base earns one roll set per midnight; full rate up to 10 trainees per facility; wounded agents heal instead and do not count; psi gains are clamped. [EXE `FUN_0006bf04`, `FUN_0006c058`; resolved-facts 9.1]
- **Engine.** Six roll sets a day; wounded agents train and count; psi unclamped; stamina +2 a roll. [ENGINE `agent.cpp` (the training accrual and `trainPhysical`, `trainPsi`); `base.cpp` `Base::getCapacityUsed`]
- **Change.** Accrue hourly, roll once at midnight, gate on full health, clamp psi. The starters' combat assignment already matches; leave it.
- **Test first.** New `tests/test_agent_training.cpp`: at most one roll set per midnight; wounded agents neither train nor count.
- **Play.** Training is 2 to 6 times faster than the original over the first two months [DERIVED in the register]. Battle experience is unaffected.

#### The rest of the softer group

- **`RR-09+RR-10+F-M12`. Original:** caps of 100 soldiers and 50 per technical class inside 180 people; a daily pool that removes up to a third of applicants and adds 0 to 3 per class from any organisation, hostile or not; at most 6 small and 4 large labs or workshops per base. [EXE `FUN_0007a474`, `FUN_00069270`] **Engine:** no caps; hostile organisations supply nobody; arrivals rise with relation. [ENGINE `organisation.cpp` `updateHirableAgents`; `base.cpp` `Base::canBuildFacility`] **Change:** one daily pass per class; refuse hires past the caps; a `TooManyLabs` build error. **Test first:** new `tests/test_personnel_caps.cpp`. **Play:** 08's peak of 45 soldiers and 40 technicians fits the caps.
- **`F-M7`. Original:** a craft sells for (hull price minus default equipment) x health / maximum health, plus installed equipment; ammunition adds nothing. [EXE `FUN_0008da9c`] **Engine:** no health term; loaded ammunition is paid for. [ENGINE `game/ui/general/transactioncontrol.cpp`] **Test first:** `craft_sale_value`. **Play:** 08's Day-1 sales count the Stormdog at the engine price, 10,830 (01, EC-1); the original formula gives 6,000.
- **`T10`. Original:** guard equipment tier +3 when the organisation is taken over. [EXE `FUN_000b46c4`] **Engine:** no takeover term in the guards' `EquipmentSet::getForType` call. [ENGINE `agent.cpp`] **Test first:** `taken_over_guard_tier`. **Play:** raiding a taken-over organisation meets better guns.
- **`F9`. Original:** every incursion craft, escorts and attackers included, carries the gear unlocked by the lifetime UFOs-shot-down score (1,000, 2,000, 4,000, 8,000). [EXE `FUN_00097b90`] **Engine:** `GameState::invasion` equips only the primary ships. **Change:** call `equipDefaultEquipment` in the escort and attack loops. **Test first:** `escort_gear_gate`. **Play:** the later air war is harder than engine logs show.
- **`F6` reset.** The reset timer (24 to 72 h) matches the binary, but the binary drains the counter in two places, per frame and per 5 game minutes. At normal speed that would halve every interval: first UFO about 17:00 to 18:00 on Day 1, then one every 12 to 36 h. [EXE `FUN_0006d384`, `FUN_0004ab04`; read statically only] The engine drains once. **Do not change** until the original is watched running (section 6). **Play:** plan air cover for the engine's rate; twice the rate is the risk case.
- **`BD13`. Original:** a building is dead when its remaining tiles are worth less than a tenth of the original sum. **Engine:** dead only when no building tile remains. [ENGINE `building.cpp` `Building::buildingPartChange`, `isAlive`] **Change:** port the value test; it needs a baseline per building (section 6). **Test first:** new `tests/test_base_collapse.cpp` (91% lost is dead, 89% alive). **Play:** bombardment destroys a base sooner than the engine shows.
- **`BD14b` with `F-M13` and `F10`. Original:** the mission record carries `worth`, the number of map parts destroyed in the battle, counted each time a part is replaced by its damaged form, so one tile can count more than once. After a won base defence X-COM pays 50 x worth. After a building mission in the human city the building's owner pays 50 x worth whatever the result, and a relation step follows: nothing up to 69 events, then -1 per 20 events to -10 at 250, then -1 per 50 to a floor of -50. [EXE TACP `FUN_000630a0`, `FUN_00087f68`; UFO2P `FUN_000b32ac`; record offset +0xA4] **Engine:** no counter, no charge. **Change:** count part replacements in the battle and debit afterwards. Hold the relation step until its call's arguments are decoded. **Test first:** `destroyed_parts_are_billed`. **Play:** a won defence costs 50 per part destroyed; on a Cult raid the money falls on the Cult; explosives in a friendly owner's building will cost relation once the step lands. **Risk:** no test of who fired was found, so alien explosives probably count.

### 3.3 Endgame group: before any victory claim

Order: `TD12`, `T4/F14`, then the growth stop and the wave in one commit, then `BD02`.

#### `TD12` - one reinforcement per expiry (with `TD13`)

- **Original.** In alien buildings each timer expiry spawns exactly one unit, of a species already present among Anthropod, Skeletoid, Spitter and Popper, on an intact pad. [EXE TACP `FUN_000243c0`; resolved-facts 5.2]
- **Engine.** Up to four per expiry, drawn from a fixed list (Anthropod, Spitter, Skeletoid), up to 36 hostiles alive. [ENGINE `battle.cpp` `Battle::spawnReinforcements`]
- **Change.** One spawn per expiry; choose among species present. Keep the engine's intervals; the original's are [UNBOUND].
- **Test first.** In `tests/test_battle_reinforcements.cpp`: N expiries give N units, not 4N; the type is always a species present.
- **Play.** With `VC-1` landed a raid can no longer be ended by killing everything, yet reinforcements still arrive four at a time: alien-building raids are harder today than in the original. 02 and 03 plan for four per interval until this lands.

#### `T4/F14` - the Food Chamber frees the Mutant Alliance

- **Original.** A won Food Chamber raid clears the Mutant Alliance's taken-over flag, lifts its relation with X-COM to at least 100, sets its view of the Aliens to -100 and zeroes its infiltration. It applies even if the Alliance was never taken over. No other takeover is ever reversed. [EXE `FUN_000b32ac`, function 2 branch at file `0x1159E9`]
- **Engine.** `takenOver` is only ever set to true. [ENGINE `organisation.cpp` `Organisation::takeOver`]
- **Change.** In the raid-success branch of `exitBattle`, when the building is the Food Chamber, apply the four writes with no ripple.
- **Test first.** `food_chamber_frees_mutant_alliance` next to the takeover tests in `tests/test_organisation.cpp`; a Government takeover stays permanent in the same test.
- **Play.** Until the fix a taken-over Alliance is lost for the campaign.

#### `UFO_GROWTH_STOP+VC-10` - the Control Chamber stops UFO growth and arms a wave

- **Original.** Weekly UFO growth is skipped once a flag byte is set; its only absolute-address write is in the routine run when the **Control Chamber**, the sixth raid, is won. The Organic Factory, the eighth, has no effect. That win also arms a mass assault: at the next incursion timer expiry up to 20 ships of types 1 to 9 (no Probes) are gathered; with fewer than 10 nothing launches and the flag clears; otherwise each attacks a random building whose owner is neither allied to the Aliens nor taken over, and never withdraws. [EXE `FUN_0006edac`, file `0xD1450`; `FUN_000b4538` case 7, file `0x116C21`; `FUN_0006cfb4` to `FUN_00070938`; bytes re-read in December; resolved-facts 8.4 and 8.5]
- **Engine.** Growth stops when the Organic Factory dies, through two gates: this fork's `UFOGrowth::craftFactoryIntact` and upstream's `spawnsUfos` building-function flag, both read in `GameState::updateUfoGrowth`. Nothing reads the Control Chamber. There is no wave. [ENGINE `game/state/rules/city/ufogrowth.cpp`; `gamestate.cpp`; `data/common_patch/gamestate/building_functions.xml`]
- **Change.** Replace both gates with one test: growth runs until `RESEARCH_UNLOCK_ALIEN_BUILDING_1` is complete. The Control Chamber win completes that topic [ENGINE `extract_buildings.cpp`, `nextFunction`], so it mirrors the original's flag, needs no new saved field, and tile damage outside a raid cannot trip it. Add `GameState::massAssaultArmed`, set at the same moment, and in `invasion()` the gather-and-launch above. One commit for both: the stop alone makes the late game easier than the original, the wave alone harder.
- **Test first.** Rewrite `organic_factory_gates_ufo_growth` in `test_city_rules.cpp` and the two Organic Factory lookups in `tests/test_gamestate_ufo_growth_wiring.cpp`: growth continues with the Organic Factory dead and stops from the next weekly pass once the topic is complete. New `mass_assault_gate`: 12 ships launch 12 and clear the flag; 9 launch none and clear it; 25 launch exactly 20, none a Probe.
- **Play.** Today neither the stop nor the wave happens at the sixth raid; growth stops at the eighth, so garrisons stay at strength two raids longer. 02's wave rules (RS-33, RS-34) are dormant until this lands; after it, fewer than 10 alien ships of types 1 to 9 at the sixth raid means no wave.
- **Risk.** The wave's target filter and stock decrement are [UNBOUND]; label the interim in code. This departs from upstream on evidence (section 5).

#### `BD02` - Overspawn ships start no base defence

- **Original.** An Overspawn UFO spawns the Overspawn and counts as arrived; it deposits nothing. [EXE incursion role 5; resolved-facts 6.1]
- **Engine.** The Overspawn primary gets `infiltrateOrSubvertBuilding`, which deposits crew and, over a base, starts a defence or destroys an unmanned base. [ENGINE `gamestate.cpp` `GameState::invasion`]
- **Change.** Give the Overspawn primary no deposit (interim: fly to the target and idle; a faithful version needs the Overspawn actor). Ships on the attack list of that package use `attackBuilding` like any other.
- **Test first.** `overspawn_invasion` in `test_city_rules.cpp` requires the infiltration mission today; rewrite it to assert no deposit and no `DefendTheBase`.
- **Play.** Overspawn slots enter the mission list in the seventh week [ENGINE `ufo_mission_preference.xml`]. From then an Overspawn ship can start a base defence on today's engine, or destroy a base with nobody in it.

### 3.4 Neutral keys: any time, each proven by its test alone

- **`F11`. Original:** per-kill relation changes scale with the victim's score value S (humans 10): -3S or -S/2 for the victim's organisation, -S/2 for its allies, +S/4 for its enemies. [EXE TACP `FUN_00060720`] **Engine:** constants right only for S = 10. [ENGINE `battleunit.cpp` `BattleUnit::die`] **Test first:** `per_kill_constants` (a Queenspawn kill gives +12, not +2). Lands with `F11b`.
- **`F7`. Original:** a UFO breaks off when its health is between crash health and constitution x the package slot's percentage. [EXE `FUN_0006da88`] **Engine:** the percentage comes from `UFO_WITHDRAW_HEALTH_PERCENT_BY_ROLE`; the original's formula exists as `VehicleMission::incursionTypeThreshold`, called only by tests. **Test first:** `withdrawal_band_per_hull`.
- **`RAID-UNITS`. Original:** the Raid button fields X-COM and the owner's guards only, no aliens and no civilians, and afterwards moves the building's whole alien crew to one neighbour. [EXE `FUN_000ac348` kind 3, file offsets `0xac5e1` to `0xac5f5`; `FUN_000b32ac` call at `0xb3792`; static reading; upstream #1738 agrees] **Engine:** a `RaidHumans` battle takes the building's crew into the fight and deletes it. [ENGINE `battlemap.cpp` `BattleMap::createBattle`, the raid branch; `battle.cpp` `Battle::finishBattle`] **Change:** spawn no aliens in that branch; leave the crew for `relocateAliens`. **Test first:** `raid_fields_no_aliens` in `test_battle_original_rules.cpp` (an infested building: no alien unit in the battle; afterwards its crew is in one neighbour). **Play:** today a Cult raid on an infested temple also fights its aliens, and clears them; after the fix it meets guards only and clears nothing (01, EC-16 to EC-23). Mixed for the player.
- **`V-AG-14`.** The original's battle AI refits a model after each battle; the engine uses fixed heuristics. Do not port (section 5).

---

## 4. Traps

1. **The Corporate Boss exemption is the turret record.** `Agent::applyBattleDifficulty` skips the type `AGENTTYPE_CORPORATE_BOSS`. That record (record 5, image id 0x15) *is* the base turret: the data gives it health 500, armour 35 and the gun-emplacement damage modifier. In the original the tactical program creates and scales turrets, so the exemption never reaches them. Today it does nothing: no code spawns that type, and turrets are separate patch types. If the turret fix spawns record 5 as the turret, turrets will skip scaling and stay at 500 and 35. Keep distinct turret type ids, or remove the exemption, and let `turret_record` prove it; the existing scaling test leaves that type out and would not notice.
2. **Bankruptcy at new game.** The test for bad debts is the last line of `weeklyPlayerUpdate`, which does not run at new game. Keep it inside that function: `updateEndOfWeek(true)` still runs at new game for the market.
3. **Tests that assert the wrong rule.** Each passes today and must change with its fix:

| Test | File | Asserts | Fix |
| --- | --- | --- | --- |
| `organic_factory_gates_ufo_growth` | `test_city_rules.cpp` | Killing the Organic Factory stops growth | `UFO_GROWTH_STOP+VC-10` |
| Organic Factory lookups | `test_gamestate_ufo_growth_wiring.cpp` | The same gate | same |
| `overspawn_invasion` | `test_city_rules.cpp` | The Overspawn ship must infiltrate | `BD02` |
| `unmanned_ufo_loot` | `test_city_rules.cpp` | An unmanned wreck hands over loot | `RR-12+RR-13` |
| `ufo_withdraw_band`, role-table cases | `test_city_rules.cpp`, `test_ufoincursion.cpp` | The role table as the source | `F7` |

4. **Thin tests behind "landed".** No test takes a raid win through to "the next topic is startable"; the scaling and post-battle tests are narrow (1.1). Add the missing cases with the neighbouring fix.
5. **A raid as a sweep is engine-only** (`RAID-UNITS`, 3.4). Do not build doctrine on raids clearing infestations.
6. **Reloads change base-raid exposure** until `BD08` lands. **Stale data** restores old rules silently (section 2, rule 4).

---

## 5. Relation to upstream OpenApoc

Upstream's December specifications were written from the same binaries (SHA-1 `6be861d6...` for `UFO2P.EXE`, `af32ccc3...` for `TACP.EXE`). They are an independent reading, so agreement is confirmation.

| Pull request | State, 2026-12-21 | What develop has | What to do |
| --- | --- | --- | --- |
| #1730 UFO growth stops with the Organic Factory | merged, in develop | Its `spawnsUfos` gate beside this fork's older gate | The binary says Control Chamber. Replace both gates (3.3), state the evidence, offer it upstream. |
| #1738 first infestation, incursions, building battles | open | The same rules for seeding, first timer, growth, movement, detection, takeover and post-battle aliens. Not taken: target picker (`BD15`), base attackers (`BD03`), the 60-unit cap, raid units (`RAID-UNITS`), battle-map size by unit count | Agreement on every shared rule but three. Do not port its hunk that makes the raided owner's view of X-COM a lasting -60. |
| #1740 learning battle AI | open | Nothing | Confirms `V-AG-14`. Do not port. If it arrives, the benchmark must reset its learning directory for every run. |
| #1741 damage to battle units | open | Worn-armour wear (cherry-picked); the shield rule was already here | None; all of `NA-WEAR` has landed. |
| #1752 organisation raid launches | open | Only "destroyed buildings launch nothing" | Take the rest when upstream merges. |
| #1756 objectives before a raid ends | open | Landed and extended (`VC-1`) | None. |

The three disagreements with #1738, as settled here:

1. **Countdown rate.** Upstream gives later incursions 24 to 72 h apart; the binary has a second drain it does not mention (`F6`). Neither reading is checked against the running game.
2. **Direction of the raid's -60.** Upstream reads it as the owner's view of X-COM and makes it permanent. The write is to X-COM's own row, and the mirror at the end of the battle overwrites it (`F-M11`). The engine is transient too: `finishBattle` rewrites X-COM's row.
3. **Species slots 12 and 13.** Upstream labels them Overspawn and Micronoid; the name table and the spawn code give Micronoid Aggregate (12) and Brainsucker Pod (13, folded into Brainsuckers at battle start). The engine follows the latter.

Upstream's starting-base planner (#1732, merged) is in develop behind two options, off by default; 01 treats it as a declared arm.

---

## 6. Reverse-engineering backlog

Ordered by what the answer would change. "Blocks" is the fix that waits for it.

| # | Question | Decides | Blocks | Next lead |
| --- | --- | --- | --- | --- |
| 2 | Incursion double drain | 3.5 or 7 incursions a week; first UFO at 22:00 or 17:00 | `F6` reset | Time the first incursion in the original under DOSBox at normal speed |
| 3 | Arguments of the relation call in the `worth` branches; whether the counter tests who fired | Whose relation moves after a destructive mission | relation step of `BD14b` | The two `FUN_0005faf0` calls in `FUN_000b32ac`; TACP `FUN_0007d67c`, `FUN_000856bc`, `FUN_00063014` |
| 4 | Which damage types wear armour | Whether fire and stun gas wear it | none | The per-type branches before `0x5F9E1` |
| 5 | Mass-assault targets and stock decrement | Size and aim of the sixth-raid wave | part of `VC-10` | `FUN_00070acc`, `FUN_00070a2c`; writes to VA `0x143D40` |
| 6 | Share of Raid and Storm triggers that fall on a base | How often bases are raided | none | Owner remap at VA `0x1017C` |
| 7 | Turret shot counts; turrets when the 60 unit slots run out | Value of a station beyond the third | turret weapons | `FUN_00059f54` slot argument |
| 8 | Success flag on a retreat; which base receives re-homed people | Whether a retreat after the fight unlocks research | `RR-13` edge, `BD14a` choice | TACP `FUN_000aff9c`; `FUN_000b3270` |
| 9 | Loot recovery and cargo capacity | Whether a raid craft needs a Cargo Module in the original (the engine discards loot without one) | none | TACP `FUN_00011A90`, `FUN_00014008` |
| 11 | Smaller: reinforcement intervals (TACP VA `0x1ED344`); objective-tile damage; battle kind 4 and its lasting -60 (`FUN_000ac348`); guard composition tables; accuracy direction; alien tier handicap; attack-incursion targets; battle-map size by unit count; whether days in the alien dimension advance the calendar | Minor | none | The register's "Validator RE leads" |
| 12 | Data work, not RE: intact-value baseline of every building on all five maps | The 90% rule | `BD13` | Derive from the original map files (done for two maps) |

Closed: what `worth` counts and how it travels between the two programs; the Food Chamber reversal; the alien-building unlock order; the Spawning Chamber's unit objective (TACP `FUN_00025740`).

---

## 7. Low-impact findings that carry an action

| Key | Engine is | Action |
| --- | --- | --- |
| `BD15` | mixed | The infiltration target picker uses a diamond of 30 tiles; the original uses `2 x max + min` of the offsets up to 60 and needs 10% of the building intact. |
| Unit caps | softer | The original caps a battle at 60 units in all; the engine caps each side at 36. Goes with `BD03`. |
| `F08` | softer | Start no battle in a building that holds only Eggs or Chrysalises. |
| `RR-02`, `RR-08`, `V-AG-11` | softer | Gate lab staff on full health; cap repair at 12 per bay per hour per vehicle; halve the post-battle speed gain. |
| `SCORE-C4`, `SCORE-EQLEVEL` | softer, harsher | Charge a craft lost with no attacker; emit all 10 alien equipment tiers (inert below a tactical score of 1,000). |
| `TD19`, `VC-8` | settings | `AllowNearbyVehicleLootPickup=0` and `CrashingDimensionGate=false` match the original. The first baseline keeps the defaults (both on); switching is a harness change between batches (06 section 2.3). |

---

## 8. Corrections other documents, comments and tests still need

Each goes with the fix named, or in a documentation commit.

| Where | Wrong today | Correct |
| --- | --- | --- |
| `docs/campaign-plan.md`, body text (a banner at its top lists the errors) | Takeover every 125 minutes at any infiltration; stations inert; Organic Factory stops growth | `T1`/`T2`; 4 turrets a station; Control Chamber (3.3) |
| `ufogrowth.h`; `ufoincursion.h` | Gate justified from UFOpaedia prose; threshold "is NOT type_percent" | `FUN_0006edac`, `FUN_000b4538` case 7; the threshold is the package slot's percentage |
| `agent.cpp`, comment in `applyBattleDifficulty` | "UFO2P skips record 0x15" | 0x15 is the image id; the record is 5, the base turret |
| `docs/original-game/findings/O2-cargo-seize-pass2.md`; `evidence/validation_register.md` rows `F-M13`, `F10` | `worth` is always zero, or unbound | Bound: the `BD14b` refuter row and 3.2 |
| `evidence/adjudications.md`, `VC-1` and `F-M11` | "Queen check"; no mention of upstream's reading | The check covers eggs too; #1738 reads the -60 the other way (section 5) |
