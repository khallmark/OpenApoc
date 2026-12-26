# 05 - Harness AI: what plays today, and steps A to G

Baseline: develop `874a5700`, checked 2026-12-21. Tool paths are under `tools/`. Day N is the harness day (Day 1 starts 12:00; Mondays are Days 7, 14, 21). Superhuman is UI button 5, engine difficulty 4; runners take the button number.

**Nothing here has won a campaign, and no campaign has been run on this build.** The statistics in section 1.5 come from an older binary and show what the harness does, not how this engine treats it.

In short: keep the loop that plays today (`oa_victory`), make its runs attributable, fix the defects that leave soldiers unarmed and bases empty, put its timers on game time, then move decisions behind the `tools/voyager` process boundary, where the player sees only what a person sees. Raid objectives and the three income pillars (second base, manufacture and sell, Cult of Sirius raids) follow, each behind a probe. The learner comes last.

Tags: [ENGINE path symbol] code or data at the baseline; [EXE id] original rule by validation key (04); [MEASURE] not yet measured.

---

## 1. What exists

### 1.1 The loop that plays: `oa_victory`

`oa_victory.py` is the only campaign player. `Victory._run` polls the game every 0.8 s and dispatches by stage: `city_turn` for the city, `dimension_turn` for the alien dimension, `fight` for battles, and an inline AlertScreen branch. It calls verbs in `oa_play.py`: hire, buy, build, research, raid, intercept, recover. `oa_loadouts.py` plans and buys kit; `oa_ai.py` is a pure tactical decision module; `oa_strategy.py` holds 15 parameters ("genes"); `oa_learn.py` launches batches of `oa_victory` runs and scores `final.json`.

What that loop is:

- **Wall-clock.** Every cadence in `city_turn` is a `time.time()` gate: research 90 s, hiring 180 s, facilities 90 s, arming 240 s, loot sale 420 s, craft weapons 300 s. Machine load changes the decisions.
- **One base.** Every helper acts on the current base. A second base is bought on the first affordable pass and never visited again.
- **No arbitration.** Sweeps, recoveries, garrison and raids take soldiers without a shared claim; a literal 40,000 reserve appears at six sites.
- **No memory across a restart.** The alert queue lives in the `Driver` object only.
- **Decisions discarded.** `RESPONSES` in `oa_play.py` quits the compensation offer and the bribe screen, and acknowledges the weekly funding screen and notifications, all unread.
- **Hidden reads.** Exact alien crew counts, the global enemy count in a battle, the exact Government relation (section 5).

### 1.2 Validation mode and provenance

`oa_victory.py --validation --single-campaign` is a working evidence mode:

- `run_provenance` (`oa_play.py`) records git head, the source binary's SHA-256, seed, argv, Python and platform.
- `RunReceipt` writes `provenance.json`, an append-only `events.jsonl` and an atomic `terminal.json`; the run fails if the binary cannot be copied and hashed.
- Battle results are typed (`BattleOutcome`: resolved, lost, returned, wrong mode, timeout). A game death, a lost connection or an undecided battle ends a validation run instead of restarting it.
- `tools/test_oa_run_results.py` covers this in CI.

Gaps: `final.json` (`Victory.build_final`) carries seed, difficulty and parameters but no build identity. Provenance has no dirty-tree flag and no hash of the extracted game data or of `tools/`. `oa_learn.py` launches without `--validation` and reads only `final.json`, so it can mix binaries. Runs end on a wall-clock `--hours` limit, not a game day.

### 1.3 `tools/voyager`: a process boundary

Five files, 666 lines, on develop and in CI (`tools/voyager/test_boundary.py`, 7 tests).

| Piece | What it does |
| --- | --- |
| `observer.py` | `Guarded(Harness)` refuses, unsent, any command its predicate rejects. `visible()` builds a public record per stage and `monitor()` appends it to `events.jsonl`. |
| `watch_city.py` | The trusted controller. It holds the socket and runs the policy in a fresh interpreter sealed before it executes (macOS sandbox, Linux x86_64 seccomp; other platforms exit). One JSON frame in; one reply of at most 64 bytes out. |
| `player.py` | 18 lines, four replies: advance, continue, review, ack_delivery. It guards the clock and makes no squad, alert or purchase decision. |
| `diagnostics.py` | The privileged judge: reads saves and hidden queries, writes only to a private folder outside the run folder. |

Enforced and tested: the sealed policy cannot open files or sockets; the controller acts only on exact reply tokens; the private folder is outside the run. Not enforced:

- **What the trusted side reads.** `read_only` admits any two-word `gs <query>`, including `gs infiltrated` and the camera-moving `centre_on_*` queries. Human-visibility is a convention in two hand-written dictionaries (`observer.visible`, the frame in `watch_city.watch`), with no key-level check.
- **Form reads beyond one shape.** Only the three-word `control <id> get` passes; `controls <id>` and list-item reads are refused.
- **A richer protocol.** The reply is one line of 64 bytes, and the sealed child cannot write, so player memory dies with the process.
- **The decision path.** Voyager does not drive `oa_victory`; attaching its observer to an `oa_victory` run is untried.

### 1.4 The coach (branch `kevinhallmark/strategic-coach` only)

`coach.py` (290 lines), `test_coach.py` (19 tests) and an observer change that publishes the alert building's name without its alien count are on that branch. The coach merges the public and private logs, never connects to the game, and writes findings (rule, evidence, visible signal, proposal) to the private folder. It is a diagnostic for people: free-text proposals, hand-set constants, no measured effect.

### 1.5 What the last batch showed

One batch on `dad57abd`, 2026-12-14: 24 Superhuman runs, 16 with default parameters (8 seeds twice). That binary had the old takeover rule, so its survival rates do not carry to the baseline; 06 owns them. These harness facts, counted from that batch's logs and last saves, stand until re-measured:

| Observed | Count |
| --- | --- |
| Loadout orders that bought nothing | 1,055 of 1,227 (86%); cause in A1 |
| Loaded weapon holders across the last saves | 81 for 147 soldiers |
| Second base bought on Day 1; agents of any class in it | 24 of 24 runs; 0 in 19 of 19 two-base saves |
| Labs idle at the last checkpoint; manufacture orders | 59 of 72; 0 |
| "Base defence" battles | 38: 29 the harness sweeping its own building, 8 raised by the engine (2 held, 3 lost, 3 undecided), 1 re-entry |
| Raid polls refused for lack of an armed transport | 1,131 of 2,450 |

A campaign whose soldiers hold no loaded weapon measures nothing else, so the purchase failure is the first fix.

---

## 2. Working rules

1. **No hidden information.** The player may read live state a person can read on a named screen, and static rules from the UFOpaedia or a published guide. It may not read exact alien crew counts, raw infiltration, the aliens' knowledge of X-COM bases, market stock limits, or the global enemy count in a battle. Measurement code may read anything and writes only outside the run folder.
2. **Game time decides, wall time only guards.** Cadences and deadlines are in game hours; wall time is for stage-wait timeouts and the watchdog.
3. **Read back.** An action succeeded when the game state shows its result, not when the click returned OK.
4. **A fix is one commit with a test that fails without it.** The test targets a seam that exists on the parent commit (`Victory.city_turn`, the alert branch, `buy_named`, `build_final`, `oa_learn.reward`) and fails there on an assertion.
5. **One thing differs per comparison.** A behaviour change ships behind a default-off switch on one binary. An engine fix is its parent and child binaries with one harness. 06 owns run counts and endpoints.
6. **No tuning before step A.** Until runs carry build identity and stop on a game day, `oa_learn` output sets no value in files 01 to 03.
7. **Launch at difficulty 5.** The runner defaults disagree (`oa_victory` 1, `oa_campaign` 1, `oa_play` 3, `oa_learn` 5); every run passes the value and records it.

---

## 3. Steps A to G

Order across the plan: A and B, alongside 06's baseline; then D (C can land any time after A); then E and F; then the softer-engine fixes, re-baselined; then G.

### Step A - Attributable runs

No behaviour change except logging and stop conditions.

**A1. The loadout purchase failure (H-1): cause found, mechanism to confirm.** The December logs joined to each run's save give the cause: one line from a hostile maker cancels the whole order. Of the 1,018 loadout orders that can be dated, those with only makers not taken over went through 140 times in 146; those with at least one taken-over maker failed 810 times in 812, and 258 of those also held goods from makers still willing to sell [DERIVED; 60 orders within a day of a takeover left out]. In code a hostile maker's row is reset and a MessageBox is raised [ENGINE game/ui/general/transactioncontrol.cpp `TransactionControl::updateValues`], after which `buy_named` (`oa_play.py`) fails its test `reserve <= projected < funds_before` and drops the order. Why one refused row defeats a mixed order is inferred: the box on top takes the form events, so the funds label under it is not refreshed and the order looks free. The original refuses too [EXE F-M5]: the refusal is right, the all-or-nothing order and the endless retry are the defects.

Under December's rules 13 of the 14 default runs with a save had lost Megapol, most between Days 7 and 12, and Megapol makes most of the kit. The baseline's takeover rule is far milder, so expect a lower cancel rate there; BM-11 says. Work: log the raw `TEXT_FUNDS` reply, `funds_before` and the top stage at the cancel site, and record one refused order; then a fixture test in `tools/test_oa_loadouts.py` that replays the recording and fails on the parent commit.

**A2. Build identity in every `final.json`.** Reuse `run_provenance`; add to `provenance.json` a dirty-tree flag with a hash of the diff, the sha256 of the `base_gamestate` the binary loads, a hash of `tools/`, the difficulty, and the Day-1 opening balance and weekly income read from `gs funds`. `build_final` copies it into every `final.json`, validation or not. `oa_learn` keys its history on git head, binary hash and data hash, and refuses to compare across keys. Tests: two finals that differ in binary hash never share a champion table; a run with no provenance is rejected.

**A3. A game-day budget.** Add `--until-day N` to `Victory.run`, which already samples `gs time` every pass: at the first CityView poll at or after Day N 00:00 it saves and exits `day_budget`. Reuse only `TICKS_PER_DAY`; `advance()` in `oa_play.py` is a rival main loop. Add a default-off early stop that exits `decisive` at the first of Government takeover, funding cut or last base lost; one `timeline.jsonl` row per game day; and a save kept as `monday-DD.save` on Days 7, 14, 21 and 28. 06 section 2.4 defines the row; no decision code may read it. Read endpoints from state, not counters: the day the Government is taken over, the Monday funding was cut, bases in `gs bases`, base defences entered through BaseDefenseScreen. Tests: the run stops before the first turn of Day N+1; samples on Days 6, 8, 13, 15, 22, 30 yield saves 7, 14, 21, 28 in order.

**A4. Counters that lie.** H-10, H-22, H-24, H-25 and H-31 (section 6).

Acceptance for A: each A4 counter has a seam test; a two-seed run to Day 7 writes provenance into `final.json`, one timeline row per day and the Day-7 save; the learner refuses a mixed history; the A1 fixture test is red. Engine keys: none.

### Step B - Survival defects, fixed in place

Edits in `oa_victory.py`, `oa_play.py` and `oa_loadouts.py`, each with a seam test.

| Defect | Change | Test asserts |
| --- | --- | --- |
| H-1, H-8 | Before ordering, drop every row whose maker reads Hostile (the UFOpaedia label, or the refusal box once seen) and remember it; choose kit from what the rest sell and from loot; answer the box, then place the remaining rows. Buy guns, armour and clips while Megapol still sells. `ready` means kit seen on the soldier after delivery, not in the call that orders it | an order with one refused row still buys the others, and the refused row is not retried that day; `ready` is false until the delivery notice |
| H-2 | Stop buying a second base on the first affordable pass. Buy only when the [integrated schedule](08-integrated-schedule.md)'s Base 2 conditions hold; until step F2 can stage a garrison, that means never | switch on: no `build_second_base` call on Day 1 with cash in hand |
| H-3 | Choose speed after reading the alert queue in both branches | queued alert, no UFO in the city: speed is the hold speed, not 5 |
| H-4 | Never hold fire on a relation reading once the Government is taken over or funding has ended | `intercept_ufos` is called in both states |
| H-5 | Read the compensation offer before answering: `control TEXT_ORGANISATION get` and `control TEXT_OFFER get` on DiplomaticTreatyScreen. Accept under 01's EC-32: the Government or one of the four suppliers, at a price inside EC-2 | the read precedes the click; a Government offer inside the rule is accepted |
| H-6 | Retry a queued sweep on a game-time interval, not every pass | two passes one second apart issue one raid call |
| H-7 | Test "squad already en route" before planning loadouts | no `prepare_loadouts` call while en route |
| H-9 | An alert in an X-COM building is a sweep target. Record how each battle was entered; only one entered through BaseDefenseScreen counts as a base defence | a sweep of an own building is logged as a sweep |

**Engine today:** a battle inside an X-COM base building is built as a base defence, staff drafted, however it was started [ENGINE game/state/rules/battle/battlemap.cpp `createBattle`]. So H-9 changes the bookkeeping and the dispatch priority, not the battle.

Operational acceptance, four runs to Day 14 on one binary (counts from logs and checkpoint saves; the thresholds are proposals): fewer than 1 in 10 loadout orders that contain a sellable row buy nothing; every soldier counted toward the garrison holds a loaded weapon at the Day-7 and Day-14 checkpoints; no base owned without armed people present; no offer dismissed unread.

Engine keys: **G4** has landed (04), so the schedule's default, variant a, applies. On a build before it the campaign opens at 180,000 with 10,000 a week and variant b applies; A2 records both numbers per run.

**Baselines.** 06 runs one on `874a5700` as it stands. The harness with the loadout fix is the control arm from then on. 06 compares H-2 as its experiment 2 and G4 as a parent and child pair, whose child arm becomes the baseline after.

### Step C - Game-time cadence

Add one helper, `due(name, game_hours)`, keyed on `gs time` ticks, and replace each wall-clock gate in `city_turn` with it. Initial intervals are the median game-time gaps in the baseline timelines, so the step changes timing variance, not policy. The Sunday and Monday routines of 01 hang on the same helper. It has no benchmark arm; 06 tests seed pairing only after it.

Tests: advancing `time.time` by 3,600 s with ticks unchanged causes no hire, buy, research or sell call; one game day later the calls happen. Acceptance: two same-seed runs under different machine load give the same (tick, action) sequence up to the first alert. Engine keys: none.

### Step D - Containment decisions behind the voyager boundary

This step makes 03's containment rules executable without hidden reads. The control arm is the existing loop.

**D1. Merge** `coach.py`, `test_coach.py` and the name-only AlertScreen observer from `kevinhallmark/strategic-coach`.

**D2. An explicit gate.** Replace "any `gs <query>`" with three explicit lists: public observer, controller, diagnostics. Add a frame-key registry that names the screen and control behind every key. Form reads must check `visible=1`, because `control <id> get` does not test visibility. Tests: a hidden query is refused unsent on the public gate; a frame with an unregistered key fails; `controls <id>` and item reads pass only for registered forms.

**D3. Grow the frame** to the containment inputs, each from a human surface (section 4): alert building and owner; the Government's displayed infiltration percent and relation label; balance and funding notices; soldiers at base with a loaded weapon; craft at home with seats; UFOs on screen; notification text.

**D4. Grow the reply** from a 64-byte token to one JSON line carrying an order and an opaque memory blob that the controller stores in the checkpoint and returns in the next frame. First vocabulary: `sweep <building>`, `land_and_leave <building>`, `hold`, `speed <n>`, `accept_offer`, `decline_offer`, `ack`. Tests: an unknown order causes no action; memory survives a restart; a reply size cap still holds.

**D5. Executor.** The controller carries out orders by calling `oa_play` verbs. Those verbs contain the hidden reads, so the boundary alone removes nothing: section 5 lists each read, and a ratchet test fails if the list grows or if a read is deleted from code while still listed. The crew-size gate goes first, by editing `raid_infiltrated_building`.

**D6. The trigger ladder.** The player implements 03's ladder (ML-1 to ML-5) from frame values and its own memory of successive readings: WATCH at any Government reading above 0; DISPATCH to located targets when the projected time to 50% is under 48 h or the reading is 15% or more; EMERGENCY when the projection is under 24 h or the reading is 35% or more, sweeping Government buildings without a located target, Senate first. Blind sweeps stop at ML-5: the player counts its own empty Government sweeps and stops at three (each is -9), sooner if X-COM fire has hit Government buildings, and never starts one while the Government's label reads below Friendly. The label is the visible form of the relation floor of 25: Friendly is 25 to 74 [ENGINE game/state/shared/organisation.cpp `Organisation::isRelatedTo`]. Displayed 49% or less is safe; a displayed 50% may already roll [ENGINE organisation.cpp `takeOver`]. 03 owns the numbers.

**D7. Land-and-leave: capability and first probe.** Aliens placed in a building mission are removed whatever the result, so a squad that enters and leaves alive clears the building as a win does; 03 states the rule and its costs (ML-8). No contact is needed, and no city time passes: the clock is set back to the moment the battle began. The mechanics exist: `leave_battle` (`oa_play.py`) opens the options menu and presses `BUTTON_EXIT_BATTLE`, which shows "Units Lost: N" on a Yes/No box; today it answers Yes without reading N, and the battle loop calls it only for a decided battle with unreachable enemies or a badly outnumbered squad. A unit is lost when a hostile that sees it is closer than three times its distance to the nearest exit tile; on a map with no exit tile every unit is lost [ENGINE game/state/battle/battle.cpp `Battle::killStrandedUnits`]. The capability follows 03 section 3.3: enter, do not move, open the abort box, read N, confirm only when N is 0; otherwise cancel, move the listed soldiers out of sight or toward the exits, and re-read. Never used on a base defence, a UFO recovery or a Cult raid (03 ML-9), except to save a Cult-raid squad (ML-24). The work includes H-42 and deleting two stale comments that say a retreat hands the aliens back (`raid_infiltrated_building`; `withdraw` in `oa_capabilities.py`).

Probe: one building with a located crew, played twice from one save, with and without the capability. It needs only existing verbs and a default-off switch in the current loop, so it is built first, ahead of the rest of D; 06's experiment 1 then measures it over campaigns, and the switch stays off until that result. The fact sheet records N on entry, whether the building's marker and the Government reading fell, soldiers lost, relation label before and after, score delta, and wall and game time used. Its campaign value is [MEASURE].

Acceptance for D: boundary and ratchet tests green; the probe fact sheet exists; then 06's comparison of the D player against the existing loop on one binary. Engine keys: none. Each of NA-WEAR, BD14a+BD16, F02+F05 and BD03 that lands is a new binary and needs a new baseline before the next comparison.

### Step E - Raid objectives and the crossing

An alien-building raid does not end while its objectives stand [ENGINE game/state/battle/battle.cpp `Battle::checkMissionEnd`, `Battle::tryDisableBuilding`; tests/test_battle_original_rules.cpp]. The harness reads the verdict (`building_disabled`) but no action attacks an objective (H-32): `oa_ai.py` has no ground-fire or throw action, and `force_fire_ground` and `throw_at` in `oa_play.py` are called only from `verify_battle_capabilities`. A building whose objectives are units can fall by accident, because the squad shoots what it sees; one whose objectives are tiles cannot.

Work: use the objective table of 02 section 6.3 (only raid 7 has unit objectives); add `oa_ai` actions to fire at and throw at a visible objective tile; target visible units only; once the objectives are gone, leave with the D7 exit read (03 ML-25). Acceptance, from a saved raid: the squad wins after destroying the objectives with hostiles alive, and a control that kills every hostile without touching them does not end the battle. 02's entry gate (RS-31) decides what destroys each tile type.

02's chain also needs, and nothing does today:

- Build and fit a Bio-Transport Module and read the craft's alien capacity before a capture mission.
- Read the Physics list within a game hour of every UFO ground mission; log result, UFO type and topics newly listed (RS-22).
- The token crossing (RS-28) must span a midnight; `dimension_turn` paces it on a 60 s wall timer.
- Never order a craft that cannot cross to a gate: `CrashingDimensionGate` is on by default [ENGINE framework/options.cpp].
- The lab sweep every 3 game hours (RS-1), checking the item a topic needs at the lab's base (H-23); it rides on step C.

Engine keys: none to build it. No victory claim before the endgame group lands (T4/F14, the growth stop and wave together, BD02).

### Step F - Income pillars, each behind a probe

Conditions are the [integrated schedule](08-integrated-schedule.md)'s milestones, in its order.

**F1. Cult of Sirius raid** (milestone First Cult raid). Nothing in `tools/oa_*.py` names the Cult or a temple, and the only code that presses `BUTTON_RAID` is `raid_alien_building`. Capability: pick an unflagged temple by name, send 8 raiders kitted per 03 ML-24 on the kept Wolfhound (14 seats, Cargo Module, road only), press RAID (not EXTERMINATE), fight, read the loot at debriefing, sell it, and write 01's EC-22 record. Stop rules are 01's, from visible reads: no raid at a lifetime Tactical Missions total of 4,000 or more on the Score screen while funding lasts (EC-17; the cap is lifted once funding is cut or opens at 10,000, as it does today), and none unless the Cult's displayed infiltration is 49% or less (EC-18), read the same way as the Government's. Probe, one raid: the EC-22 record, whether the Wolfhound reached the temple by road, the relation label before and after, and what is lost without cargo space. Those replace the schedule's loot, casualty and ammunition inputs.

**F2. Second base** (milestone Base 2; 01 EC-11, EC-12). Capabilities: select a base, stage a garrison at the site, buy, read back armed people in every base before the clock advances, build by position, hire the best listed applicant into a named base, transfer staff, and hold to the original's lab and staff caps as a harness limit (02 RS-7) while RR-09+RR-10+F-M12 is open. The schedule keeps the garrison in the new base as visitors for three midnights until quarters finish; whether the harness can hold them there is [MEASURE] and is this pillar's probe.

**F3. Manufacture and sell** (milestones Hull 1, First hull sold). Capabilities: queue a hull in a named workshop, read progress, sell the craft, confirm the cash delta. Probe: one hull built and sold, and the price shown the following Monday. The sell and dismiss verbs of 01's cut ladder (EC-39) belong here too; no verb dismisses staff today.

Each pillar is accepted on its probe fact sheet plus 06's comparison against the step-D player. Engine keys: G8, BD08, the BD04 bundle, RR-12+RR-13 and the market keys (F-M1+F-M2+F-M3, F-M7) change what these arms are worth; when one lands, re-run the baseline and the arm.

### Step G - Learner last

`oa_learn.reward` still pays game days reached inside a wall budget and a bonus for owning a second base. Replace it with 06's endpoints at a fixed game day, launch every run with `--validation`, and score a failed restart as infrastructure (06 section 4, pending the owner's ruling). Search only parameters that survived A to F and change the action trace before the budget day. A coach finding becomes a rule only if it names a visible signal, is computable from frame keys and machine-checkable, and holds on seeds it was not derived from.

---

## 4. Reads and capabilities, by step

Read the open form before adding a C++ query: `control <id> get` returns Label text, checkbox state, scrollbar value and list size [ENGINE forms/harness_actions.cpp]; `controls <id>` lists a container's children with the first label of each row. A multi-column row needs `control <list> item N item K get` and depends on child order, so every form parser ships with a fixture test.

| Step | Fact needed | Read from | New C++ |
| --- | --- | --- | --- |
| B | Compensation offer: organisation, price | DiplomaticTreatyScreen `TEXT_ORGANISATION`, `TEXT_OFFER` | no |
| B, D | Weekly funding result | WeeklyFundingScreen `FUNDING_CURRENT`, `FUNDING_ADJUSTMENT`, `FUNDING_NEW`, `SENATE_RATING`, read before the ack | no |
| D, F1 | An organisation's infiltration percent and relation label | UFOpaedia organisation page `ORG_VALUE_4` ("N%"), `ORG_LABEL_1` [ENGINE game/ui/ufopaedia/ufopaediacategoryview.cpp]; cost per read [MEASURE] | no |
| D | Alert building and owner | AlertScreen detail, name only | no (branch observer) |
| D | Takeover and other notices | NotificationScreen `TEXT_NOTIFICATION` | no |
| D, F1 | Score this week and total; lifetime Tactical Missions | ScoreScreen `TOTAL_W`, `TOTAL_T`, `TACTICAL_T` | no |
| D | Is the alien marker drawn on a building | the `detected` flag the city view draws [ENGINE game/ui/tileview/citytileview.cpp] | yes: one boolean per named building |
| D | Units lost if the squad leaves now | "Units Lost: N" box after `BUTTON_EXIT_BATTLE` | maybe: the box text has no named label |
| D | Soldiers at base with a loaded weapon | equip screen per soldier, or one query limited to what it shows | decide in D3 |
| E | Objective tiles in view | battle view | yes: visible objective tiles only |
| F | Loot at debriefing, market price and owned count, recruit rows, lab and workshop rows | the open form's list rows | no, if the row parsers hold |
| F | Free cells in a base | base screen grid | yes: the grid as drawn |

Verbs: `leave_battle`, `force_fire_ground`, `throw_at`, `manufacture` and `sell_named` exist but are not used as steps D to F need; `visit_ufopaedia` only opens the screen. Every other capability in steps A to F is absent; `tools/` has no base-select click.

---

## 5. Hidden-information reads and their removal

All are present at the baseline; D5's ratchet test lists them.

| ID | Read | Where | Used for | Replacement | Removed in |
| --- | --- | --- | --- | --- | --- |
| H-34 | Exact alien count in a building (`crew=N`) | `raid_infiltrated_building` (odds gate, `RAID_MAX_ODDS`); `gs centre_on_building` | go / no-go by odds | squad floor by mission type from 03; no count | D5, first |
| H-35 | Whether that count is zero | `raid_infiltrated_building`; AlertScreen branch in `Victory._run` (`"crew=0"`) | skip a building the aliens left | the drawn alien marker (one boolean); re-checked at dispatch | D5 |
| H-36 | Global enemies alive in a battle (`foes_alive`) | `_fight_battle`, from `gs battle` | withdraw and finish | hostiles now visible, as `oa_ai.Observation` holds | E |
| H-37 | Exact Government relation; exact score margin to the funding cutoff | `city_turn` (`gs infiltrated` `gov_relation`; `gs funds` `margin_to_cutoff`) | hold-fire, warnings | relation label from the UFOpaedia page; ScoreScreen totals against 01's bands and the -2,400 cutoff [EXE G2] | D3 |
| H-38 | List of infested buildings with crew sizes | `raid_infiltrated_building`, after a raid (`gs infiltrated`) | logging | diagnostics only | D2 |
| H-39 | Which wrecks have no crew (`centre_on_free_crash`) | `recover_crash_sites` | wreck choice | static rule: Probes and Scouts are unmanned | F |
| H-40 | `building_disabled` read during a raid | `_fight_battle` | when to stop a raid | the debriefing result; mid-battle, the visible objective tiles | E |
| H-41 | `centre_on_infiltrated` (finds the most infested building) | [ENGINE game/ui/tileview/cityview.cpp]; no Python caller | nothing | delete the query | D2 |

Kept: which alien buildings can be raided (completed research topics, shown on the research screen), and "this alert is near a base" (the alert's map position).

Never to be added: temple crew counts, market stock limits, raw infiltration or the taken-over flag, whether the aliens know a base, pending raids by hostile organisations. Takeover is read from the notification.

Removing these lowers sweep success until 03's squad floors are fitted.

---

## 6. Defect list

Status at the baseline. Bare line numbers are `oa_victory.py`.

| ID | Defect | Where | Status | Step |
| --- | --- | --- | --- | --- |
| H-1 | One row from a hostile maker cancels the whole loadout order, and it is retried for ever | `buy_named`, `oa_play.py:4969` | open | A1, B |
| H-2 | Second base bought on the first affordable pass, never garrisoned | `city_turn` :709; `build_second_base` | open | B |
| H-3 | Speed forced to 5 when no UFO is in the city, sweeps pending or not | `city_turn` :940 | open | B |
| H-4 | Hold-fire keys on a relation that stays low after takeover | `city_turn` :883-891 | open | B |
| H-5 | Compensation offers and bribes quit unread | `RESPONSES`, `oa_play.py:111-112` | open | B |
| H-6 | No retry interval while an alert is queued | `city_turn` :692 | open | B |
| H-7 | Loadouts planned before the en-route test | `raid_infiltrated_building`, `oa_play.py:2297` | open | B |
| H-8 | Kit "verified" in the call that orders it; deliveries arrive later | `verify_loadout`, `oa_loadouts.py:258` | open | B |
| H-9 | Sweeps of own buildings counted as base defences | alert branch :1281 | open | B |
| H-10 | A failed restart wipes `progress`; the run is scored valid (2 runs, the best two rewards of 16) | `restart` :348 | open; unreachable under `--validation` | A4 |
| H-11 | Every cadence is wall-clock | `city_turn` :609-940 | open | C |
| H-12 | Alerts served in arrival order; the alert branch and the raid path use different odds rules | `Driver.note_alert`, `oa_play.py:1426`; alert branch :1281 | open | D |
| H-13 | Squad picked before any garrison is reserved; garrison shrinks with the roster | `Driver.select_armed_squad`, `oa_play.py:1380`; `squad_size` :5112 | open | D |
| H-14 | Two minimum squad sizes (4 and 6) | `oa_play.py:5050`; :118 | open | D |
| H-15 | "Armed" is any weapon, loaded or not; "fit" is health above 0 | [ENGINE game/state/gamestateintrospect.cpp `describeAgents`] | open | D3 |
| H-16 | Hiring takes the first applicant; lab hiring waits for a skill sum to fall below a threshold | `hire_staff`, `oa_play.py:4781`; `city_turn` :735-756 | open | F2 |
| H-17 | The only Living Quarters builder is unreachable; no bed check before hiring | `base_upkeep`, `oa_play.py:5593` | open | F2 |
| H-18 | Workshops never used | `PRIORITY_MANUFACTURE`, `oa_play.py:2048` | open | F3 |
| H-19 | Loot sold on a wall timer from a substring list | `sell_surplus_loot`, `oa_play.py:4545`; :855 | open | F1, F3 |
| H-20 | The Cult is never raided; the building raid presses EXTERMINATE | `raid_infiltrated_building` | open | F1 |
| H-21 | Air: cheapest craft per weapon, two fighters per sortie, one craft re-armed per pass | `buy_interceptor` `oa_play.py:4602`; `intercept_ufos` :3307; `equip_craft` | open | after F, with 03's air rules |
| H-22 | Recoveries counted at dispatch; the selection poll after a stage change is unguarded | `city_turn` :669-672; `recover_crash_sites`, `oa_play.py:5486` | open | A4 |
| H-23 | Research order ignores the items a topic needs | `PRIORITY_RESEARCH`, `oa_play.py:1910` | open; the alien-building order follows the engine's unlock chain | E |
| H-24 | Harness "bankrupt" rule fired at +2,669 and +3,970 while other runs played on below -40,000. The original's rule is a balance below -5,000 after a Monday [EXE G8] | `bankrupt` :984; `BANKRUPT_FLOOR` :104 | open | A4 |
| H-25 | A battle that outlasts its wall budget is re-entered and counted again | `fight` :403-404; `_fight_battle`, `oa_play.py:4311` | part fixed: base defences counted once; validation ends undecided | A4 |
| H-26 | Weekly funding screen and notifications acknowledged unread | `RESPONSES`, `oa_play.py:116-117` | open; voyager reads the notification | B, D3 |
| H-27 | Armoury sized as soldiers plus 6, ignoring bases | `armoury_size` :465 | open | F2 |
| H-28 | Reward pays game days inside a wall budget and a bonus for a second base | `reward`, `oa_learn.py:112` | open | G |
| H-29 | Literal 40,000 reserve at six sites | `oa_loadouts.py:14`; `oa_play.py:4652, 4663, 4683, 4970, 5144` | open | B, with 01's spending rule |
| H-30 | Equip pass runs from whatever stage the game pushed | `arm_squad` and `prepare_loadouts`, `oa_loadouts.py:278` | not re-checked | check during A1 |
| H-31 | `infil_raids` counts lost raids as well as won | `infiltration_raid` :458-463 | part fixed: no longer a poll counter; untested | A4 |
| H-32 | No action attacks a raid objective | `oa_ai.py`; `_fight_battle` | open | E |
| H-33 | Runner difficulty defaults disagree | :1432; `oa_campaign.py:324`; `oa_play.py:5886`; `oa_learn.py:773` | open | A2 |
| H-42 | The decision layer's `withdraw` presses `BUTTON_OK`, not the abort control, so it never reaches `leave_battle` | `withdraw`, `oa_capabilities.py:231`; `oa_executor.py:296` | open | D7 |

H-34 to H-41 are the hidden reads of section 5.

---

## 7. Not planned, limits, open measurements

**Not planned.** A separate planner with its own executor; engine-profile switches in the harness; new learner parameters; a query for every screen; training, craft servicing and pause-to-act verbs until a rule in 01 to 03 needs them.

**Limits.** The voyager seal covers macOS and Linux x86_64 only. A validation run ends on any game death; 3 of 24 games in the last batch died, so plan for losses of that order.

**Engine today:**

- Nearby-craft loot pickup and crashing at gates are on by default and are not original rules (TD19, VC-8); 06 leaves both on for the first baseline (04 section 7). Provenance records the argv either way.
- A Probe or Scout wreck also lists the three alien-system topics (RR-12+RR-13). The harness logs which recovery listed them and does not count an unmanned unlock toward the E1 milestone.

**Open measurements.** Game hours per wall second at each speed (A timeline rows); the probes of D7, F1, F2 and F3; sweeps per week and their losses under the ladder (D timeline). 07 lists them with their owners.
