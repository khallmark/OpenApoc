# 07 - Ownership matrix: rule, harness step, engine key, metric

Baseline: develop `874a5700`, checked 2026-12-21. This is a join table. It says, for each strategy rule, which harness step makes it executable, which open engine fix changes what it is worth, and which metric shows whether it worked. It assigns nothing to a person, and a row here is not evidence that the capability exists: [05](05-harness-ai.md) section 4 gives each capability's status.

Who owns what:

| File | Owns | IDs |
| --- | --- | --- |
| [01](01-opening-economy-bases.md) | opening, cash, bases, income pillars | `EC-n` |
| [02](02-research-and-endgame.md) | research path, recovery, endgame | `RS-n` |
| [03](03-military-doctrine.md) | containment, squads, kit, air, base defence | `ML-n` |
| [04](04-engine-fidelity.md) | engine fixes and their order | validation keys (G4, NA-WEAR, ...) |
| [05](05-harness-ai.md) | harness steps, capabilities, defects | steps `A` to `G`, `H-n` |
| [06](06-benchmark.md) | protocol and metrics | `BM-n` |
| [08](08-integrated-schedule.md) | every date | milestone names |

Rows cite rule numbers from the owning file. "Engine keys" lists only fixes still open at the baseline. Landed rules (the takeover roll, unit scaling, raid objectives, the alien-building chain, building-battle cleanup) are simply the rule and are not listed.

Code that carries a row, by role: the **loop** (`tools/oa_victory.py`, `tools/oa_play.py`) plays today; the **player** is the sealed policy of `tools/voyager`, the **controller** is its trusted side that acts, the **observer** builds what the player may see; **diagnostics** and the coach read hidden state and write only outside the run; the **recorder** writes the timeline and receipts; the **learner** is `tools/oa_learn.py`.

## Opening, cash and bases (01, `EC`)

| Rule | Harness step and capability | Engine keys | Metric |
| --- | --- | --- | --- |
| EC-1 to EC-3: Day-1 list, floor and reserve, what a short week gives up | B: purchases that commit (H-1, H-8); the literal 40,000 reserve replaced by the rule (H-29) | G4 | BM-9, BM-11; balance at each roll (timeline) |
| EC-33 to EC-38: score bands, Government relation check | B, D3: read the funding screen before the ack (H-26); score from ScoreScreen totals (H-37) | SCORE-C1, SCORE-C6, F02+F05, F11b | BM-3 by cause |
| EC-30 to EC-32: paying the Government or a supplier back, settlement offers | B: read organisation and price, then answer (H-5) | F15b, F17 | BM-3; offers read and accepted (log) |
| EC-6 to EC-10: soldiers, technicians, beds first | F2: hire into a named base, best applicant, bed check (H-16, H-17) | RR-09+RR-10+F-M12 | soldiers and busy labs per day (timeline) |
| EC-11, EC-12: base 2 at its milestone, never Day 1 | B: purchase switched off (H-2). F2: select base, stage garrison, buy, confirm presence, build, hire | BD08, BD14a+BD16, BD04+TD10+TD8+TD9, BD13 | BM-12, BM-6 (06 experiment 2) |
| Starting-base planner (declared arm of 01, no rule number) | not built: no runner sets `OpenApoc.NewFeature.ChooseStartingBaseLocation` or `CustomStartingBaseLayout` (both default off), and `new_game` cannot answer their screens; A2 records engine argv so such a run cannot be mixed in | none | BM-9 with argv |
| EC-13 to EC-15: garrison after dilution, two Security Stations, never empty | D: garrison reserved before a squad is picked (H-13); loaded weapons counted, not weapons (H-15). F2 for base 2 | BD04+TD10+TD8+TD9, BD03, BD14a+BD16 | BM-10, BM-7, BM-6 |
| EC-16, EC-18, EC-19, EC-21 to EC-23: Cult of Sirius raids (pillar) | F1: raid a named temple with RAID, cargo craft, loot read and sold (H-20); window read from the Cult's displayed infiltration | NA-WEAR, T10, F-M1+F-M2+F-M3; RAID-UNITS | BM-19, BM-18; probe fact sheet |
| EC-17, EC-20: score cap and raid pace | F1: tactical score read from ScoreScreen before and after each raid | none | BM-19; tactical score per raid (probe) |
| EC-24: never raid a sponsor or supplier | F1: the raid verb takes a temple by name and nothing else | F11 | relation labels of the eight (log) |
| EC-25, EC-26: manufacture and sell (pillar): the hull line, the product test | F3: queue in a named workshop, sell craft, confirm cash (H-18) | F-M7, F-M1+F-M2+F-M3 | BM-17, BM-18 |
| EC-27 to EC-29: selling | F1, F3: sell on the rule, not a wall timer (H-19) | F-M1+F-M2+F-M3 | BM-18 |
| EC-4, EC-39: Sunday check, and the ladder after a cut | C for the Sunday trigger; F3 for the ladder's dismiss and sell-craft verbs | G8 | BM-3; balance per roll |
| EC-5: which economy is this | A2: opening balance and first weekly income recorded | G4 | BM-9 (06 experiment 3) |

## Research and endgame (02, `RS`)

| Rule | Harness step and capability | Engine keys | Metric |
| --- | --- | --- | --- |
| RS-1 to RS-3, RS-5, RS-6: lab sweep, queue order, item at the lab's base | loop: `assign_research` exists; item needs are ignored (H-23). C: the 3-hour sweep on game time | RR-12, RR-13 | busy labs per day (timeline); milestones Three systems, Bio-Transport researched |
| RS-4, RS-7 to RS-11: 2x2 facilities, caps, staff | F2: build by position, hire into a named base, best skill first (H-16) | RR-09+RR-10+F-M12 | milestone days; BM-12 |
| RS-12 to RS-17: module, capture, containment | not scheduled: no capture action and no module check; the module itself needs F3's manufacture verb | TD17 | milestone First alien body |
| RS-18 to RS-25: UFO recovery (E1, E3) | loop: `recover_crash_sites` exists; counted at dispatch (H-22), reads which wrecks are unmanned (H-39), two squad minimums (H-14). RS-22 needs a read of the Physics project list | RR-12, RR-13, F7 | BM-13 by mission type; which recovery unlocked the systems (log) |
| RS-28: hull and token crossing | F3 for the hull; `dimension_turn` exists for the crossing | none | milestones Hull 1, Crossing |
| RS-31: entry gate by kit, not by armour research | E, with the kit rule of 03 | NA-WEAR | BM-13 for alien-building raids |
| RS-26, RS-27, RS-29, RS-30: raids 1 to 10, destroy the objectives | E: fire at and throw at visible objective tiles (H-32); stop on the debriefing, not a live flag (H-40); visible enemies only (H-36) | T4/F14, BD02 | BM-13; milestones Raid 1 through Raids 7-9, then Victory |
| RS-32 to RS-34: fleet count and the wave after raid 6 | E; garrison rows above for the wave | UFO_GROWTH_STOP + VC-10 | BM-7 after raid 6 |
| Victory | E, all of the above | the endgame group | victory screen; no claim before the group lands |

## Military doctrine (03, `ML`)

| Rule | Harness step and capability | Engine keys | Metric |
| --- | --- | --- | --- |
| ML-1 to ML-7: containment ladder, blind-sweep order, relation floor, after a takeover | D3: infiltration percent and relation label from the UFOpaedia page (H-37). D4: player memory for the projection. D6: the ladder in the player | none | BM-1, BM-2, BM-4 |
| ML-8, ML-9: land and leave, and where never to leave | D7: enter, read units lost, leave only at 0 (H-42). Built first, as a switch in the loop | none | BM-14, BM-1 (06 experiment 1) |
| ML-22: sweeps, one record each | D5: one triage path (H-12); crew-count gate removed (H-34), marker boolean (H-35) | none | BM-14, BM-13 |
| ML-17, ML-18: lethal kit; armour judged by remaining value | B: purchases commit and are verified after delivery (H-1, H-8). Reading armour value on the equip screen is not built | NA-WEAR | BM-10, BM-11 |
| ML-19 to ML-21: one sortie a day, real time with pause, target order | tactical module `tools/oa_ai.py`; pause on contact and target order are not scheduled | none | BM-13 |
| ML-32: aliens in an X-COM building are a sweep target | B: classify by how the battle was entered (H-9) | BD03 | BM-8 against BM-7 |
| ML-27, ML-28, ML-30, ML-31: garrison, never empty, two stations, base 2 | as EC-11 to EC-15 above | BD04+TD10+TD8+TD9, BD03, BD14a+BD16 | BM-10, BM-12, BM-7, BM-6 |
| ML-29: never leave a base defence | loop: leaving is already refused for base defences; a budget expiry re-enters (H-25) | BD14a+BD16, BD14b | BM-7, BM-6 |
| ML-10 to ML-16: air war, fire discipline, no hold-fire gate | B: hold-fire removed (H-4). Fleet choice, sortie size and rearming not scheduled (H-21) | F02+F05, F11b, SCORE-C6, F9, F7 | weekly score (timeline); no BM yet |
| ML-23: UFO recoveries | as RS-18 to RS-25 above | RR-12, RR-13 | BM-13 |
| ML-24: Cult raids, military conditions | F1, as EC-16 above | NA-WEAR, T10 | BM-19 |
| ML-25: alien-dimension buildings | E, as RS-26 to RS-31 above; leave after the objectives fall, with the D7 exit read | UFO_GROWTH_STOP + VC-10 | BM-13 |
| ML-26: capture | not scheduled | TD17 | milestone First alien body |
| ML-33 to ML-36: roster, training, healing, androids | F2 for hiring (H-16). Training assignment not planned. Wounded soldiers are not excluded from dispatch today (H-15) | V-AG-01, V-AG-02, V-AG-04 | soldiers per day (timeline); BM-10 |

## Across all files

| Rule | Harness step and capability | Engine keys | Metric |
| --- | --- | --- | --- |
| Speed in the city follows the alert queue | B: speed chosen after reading the queue (H-3). C: game-time cadence (H-11) | none | BM-15 |
| Every run is attributable | A2: build, data and tools identity in `final.json`, difficulty stated on every launch (H-33); learner keyed on it. A4: a failed restart is not scored as a valid run (H-10) | none | BM-9, BM-16 |
| Dates are conditions, read per game day | A3: `--until-day`, timeline, Monday saves | none | 08 milestone days; BM-5 |
| No hidden information | D2: per-role query lists, frame-key registry. D5: ratchet over H-34 to H-41 | none | ratchet count (test) |
| Engine fix lands | new binary: parent and child pair, then a new baseline | the fix | BM-4 and the fix's own check |
| Learner | G: reward from 06 at a fixed game day (H-28) | none | 06 section 4 |

## Open evidence and who closes it

| Open item | Closed by |
| --- | --- |
| How often loadout orders still fail on this build (the cause is known: 05 step A1) | BM-11 in the 06 baseline |
| What a land-and-leave sweep costs and whether it holds the Government | 05 D7 probe, then 06 experiment 1 |
| Loot, losses, clips and relation change per Cult raid; road access for the carrier | 05 F1 probe |
| Whether the harness can hold a garrison in a new base as visitors. The engine half is read from code: soldiers standing in the building and agents aboard docked craft are drafted, but only people in the building stop it counting as empty [ENGINE game/state/rules/battle/battlemap.cpp; game/state/city/building.cpp] | 05 F2 probe |
| Hull price after a sale | 05 F3 probe |
| Sweeps per week and losses under the ladder; game hours per wall second | 05 step D and step A timelines |
| Raid worth debit (BD14b), base-defence capture, reinforcement timing | 04; no harness rule depends on them yet |

## Retired identifiers

Older text and commit messages use other series. None is live, and a retired label that looks like a live one is not it.

- **Matrix and harness.** `SO-01` to `SO-30` are the rows above by topic. The harness standing orders `SV-`, `PR-`, `OP-` and the earlier harness use of `EC-01` to `EC-07` are gone: the rules live in 01 to 03, and `EC-n` now means a rule of 01 only. `CAP-01` to `CAP-20` and `Q1` to `Q14` are the capabilities and reads of 05 section 4.
- **Defects** `C-01` to `C-32` are now `H-n`: C-01 is H-11, C-02 H-6, C-03 H-7, C-04 H-31, C-05 H-12, C-06 and C-27 H-13, C-07 H-14, C-08 H-15, C-09 and C-10 H-16, C-11 H-2, C-12 H-17, C-13 H-18, C-14 H-19, C-15, C-16 and C-18 H-21, C-17 H-4, C-19 H-22, C-20 H-23, C-21 H-24, C-22 H-25, C-23 H-26, C-24 H-8, C-25 H-3, C-26 H-27, C-28 H-28, C-29 H-5, C-30 H-29, C-31 H-20, C-32 H-30.
- **Hidden reads** H1a, H1b, H2, H3, H5, H7 and H4 are H-34, H-35, H-36, H-37, H-38, H-39 and H-41; H6 and H8 are the two reads 05 section 5 keeps.
- **Harness milestones.** `M0` and `M1` are step A; `M2` is step C; `M3` is steps B and D; `M4` is D2 and D3; `M5`, `M6`, `M7` are F2, F3, F1; `M8` is step E; `M9` is not planned; `M10` is the new-baseline rule.
- **01.** `ST-`, `BS-`, `DEF-`, `G-C`, `SELL-`, `DP-`, `RG` and `SO-F`/`SO-R` became `EC-1` to `EC-39`.
- **02.** `F-`, `H-1` to `H-6` (hull rules, not today's harness defects), `R-0`, the `P-`, `B-` and `E-` ranks, `K-`, `U-`, `G-`, `W-`, `SP-`, `I-1` and `HR-1` to `HR-19` became `RS-1` to `RS-34`. Its measurement labels (`M1` to `M11`, `M-S2-n`, `R1` to `R15`, `U1` to `U4`, `A2`, `A3`, `D1`) are the numbered list in 02 section 8.
- **03.** `INF-`, `AIR-`, `GND-`, `BASE-`, `AGT-`, `TIME-`, `SCORE-` and its `HR-` rules became `ML-1` to `ML-36`.
- **04.** Step labels `A0` to `A10`, `AL1` to `AL4`, `B1` to `B16`, `C0` to `C8`, `CD` and `GA`, Gate A, the HEAD and LIVE source names, fidelity vectors `F0` to `Fn` and harness shims have no successor. The baseline is a commit, a fix is named by its validation key, and an engine comparison is a parent and child binary. Valid keys are those of 04 section 1; `NA-WEAR` and `RAID-UNITS` are the new ones.
- **06.** The lettered metric and milestone IDs (G, E, R, U, C, B, V, HH) are replaced by `BM-1` to `BM-19`; `P1` to `P11`, `FP1` to `FP9`, `RUL-n` and `DEC-n` are plain numbered lists there. E1 and E3 now mean only the schedule's two recovery inputs.
