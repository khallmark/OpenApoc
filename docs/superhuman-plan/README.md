# Beating X-COM: Apocalypse on Superhuman: strategy, AI and engine plan

**Status, 2026-12-21.** The plan is written against develop `874a5700` (clean build, 80 of 80 tests). **Nothing here has won a campaign, and no campaign has been run on this build.** Every date is arithmetic from one model. Superhuman is UI button 5, engine difficulty 4. Day N is the harness day: Day 1 starts at 12:00, and Mondays are Days 7, 14, 21.

## The plan in twelve lines

1. **Keep the Government.** Hold its displayed infiltration at 49% or less. Above that a takeover roll can succeed, funding ends for good at the next Monday, and nothing reverses it.
2. **Keep Megapol next.** It makes most of the guns, armour and clips. Once an organisation is taken over it sells nothing.
3. **Clear infested buildings early.** By the code, a squad that lands and leaves alive clears the building as well as a win does. This has never been run; it is the first probe.
4. **Buy guns, not extra buildings, first.** The market sells about four Auto Cannons a week. Lawpistols, M4000s and laser rifles do almost nothing to armoured targets today.
5. **Day 1:** one committed list, 72,440 left in the bank. No second base, no extra labs, no technicians.
6. **Raid the Cult of Sirius from Day 15,** twice a week, with a cargo craft, and sell the loot. Without raids victory moves 18 to 38 days later, depending on how much air budget is still paid.
7. **Buy base 2 when it is needed and garrisoned** (Day 23 in the model). It holds the three advanced facilities.
8. **Build and sell Bio-Transport hulls** once the first one has crossed: about 3.8 a week at 22,000 margin each, slightly more than the Government pays.
9. **Recover a manned UFO, then a Transporter.** Those two wins open the whole research path. The starting Quantum lab does all of it but one topic, which needs the advanced lab.
10. **Never leave a base without armed soldiers standing in it,** and never walk out of a base defence.
11. **Win alien-building raids by breaking the objective, then leave.** Killing everyone does not end the raid. On eight of the ten maps the Auto Cannon and Plasma Gun cannot break the tiles; bring Heavy Launcher missiles or Marsec High Explosive.
12. **Ten buildings in fixed order,** each won raid unlocking the next. The tenth is victory.

## When

From [08](08-integrated-schedule.md), which books cash, beds, soldiers, guns, clips, labs and raids against each other:

| Case | Base 2 | First hull | Raid 1 | Victory |
| --- | --- | --- | --- | --- |
| Original funding (100,000, then 80,000 a week) | Day 23 | 38 | 44 | **84** (68 to 130) |
| Engine before fix G4 (180,000, then 10,000 a week), with cuts | 26 | 44 | 55 | **97** |
| Original funding, lost at the third Monday, with cuts | 30 | 48 | 62 | **102** |

In the last two cases the Cult raids carry the payroll. If a raid brings in 15,000 instead of the assumed 30,000, neither case finishes; stopping the raids early costs a month in the first and months, or the campaign, in the second. Trust the order of events more than any single date: even with full funding, small policy changes move victory by about ten days. The inputs that matter most are guesses: loot per raid, casualties, clips per battle, and when the first UFO is recovered.

## What is still wrong in the engine

The opening economy (G4) is fixed in [#151](https://github.com/khallmark/OpenAIpoc/pull/151): a new game opens with 100,000 and 80,000 a week. Natural armour on aliens and guards wears away hit by hit since [#148](https://github.com/khallmark/OpenAIpoc/pull/148). The December work fixed the takeover rule, alien stat scaling, raid objectives, the alien-building research order, alien spread and detection. What remains, in fix order, is in [04](04-engine-fidelity.md). The ones that change play most:

| Fix | Today | Original |
| --- | --- | --- |
| **BD14a+BD16** | A lost base kills everyone and every craft in it | People and craft move to the next base |
| **BD08, BD04** | Organisation raids on bases need a reload; staff do not dilute the garrison | Both apply, so fixing them makes the game harder |
| **UFO_GROWTH_STOP + VC-10** | UFO growth stops at raid 8 and there is no retaliation | Growth stops at raid 6, then a mass assault |

A victory on today's engine is not yet a victory over the 1997 game. 04 names the endgame fixes that must land before that claim.

## What the harness does wrong today

From the December batch of 24 runs on an older build ([05](05-harness-ai.md), [06](06-benchmark.md)):

- **It disarms itself.** A kit order with one item from a taken-over maker is cancelled whole, and it retries for ever. 86% of loadout orders bought nothing. Megapol was lost in 13 of 14 runs, most by Day 12.
- **It buys an empty second base on Day 1,** in every run.
- **It cannot execute the plan's pillars.** No action raids the Cult, builds for sale or staffs a second base, and none breaks a raid objective, so it cannot finish the game.
- **It reads things a player cannot see,** such as exact alien counts. 05 lists each read and its replacement.

Survival in those runs did not improve on October. The takeover rule has since changed, so the figures do not carry over.

## Do next

1. Run the baseline: 18 runs, up to 18 hours one at a time. The commands are in [06 section 2.2](06-benchmark.md). The checkout needs the CD image at `data/cd.iso`.
2. Fix the harness survival defects: split kit orders by maker, stop the Day-1 base, stop holding fire (05 steps A and B).
3. Probe land-and-leave from one save, then run it as experiment 1.
4. Probe one Cult raid and one hull sale. They replace the largest guesses in 08.
5. Give the harness raid objectives, then the second base and manufacture (05 steps E and F).
6. Land the engine fixes that make the game harder, with a new baseline after each group. The learner comes last.

## Decisions for the owner

| Question | Recommendation |
| --- | --- |
| May the benchmark run several games at once? | Yes, if the machine is free. One experiment is 1.5 to 3 days one at a time, or 3 to 5 hours with 16 at once |
| The five reward changes in 06 section 4.2 | Accept all five. Today the reward mostly fines the harness for sweeping its own building |
| Turn off the two non-original options (crashing at gates, nearby loot pickup) for benchmarks? | Yes, in one harness commit after the first baseline |
| Allow the starting-base planner? | Only as a labelled comparison. It is not an original rule and changes the seeds |

## Files

| File | Owns |
| --- | --- |
| [01 Opening, economy, bases](01-opening-economy-bases.md) | Cash, the spending rule, bases, Cult raids, manufacture, score bands (`EC-n`) |
| [02 Research and endgame](02-research-and-endgame.md) | Research path, captures, the ten raids (`RS-n`) |
| [03 Military doctrine](03-military-doctrine.md) | Containment, squads and kit, air war, base defence (`ML-n`) |
| [04 Engine fidelity](04-engine-fidelity.md) | Every difference from the original, and the fix order (validation keys) |
| [05 Harness AI](05-harness-ai.md) | Work steps A to G, defects and hidden reads (`H-n`) |
| [06 Benchmark](06-benchmark.md) | Protocol, metrics, first experiments, reward (`BM-n`) |
| [07 Ownership matrix](07-ownership-matrix.md) | Rule to harness step to engine key to metric; retired IDs |
| [08 Integrated schedule](08-integrated-schedule.md) | Every date. Model: [`evidence/schedule_model.py`](evidence/schedule_model.py) |

If two files disagree: 08 wins on dates, the owning file wins on its rules, and code at the baseline wins on what the engine does.

**Evidence.** For the original's rules, trust [adjudications](evidence/adjudications.md), then [resolved facts](evidence/resolved-facts.md), then the [validation register](evidence/validation_register.md). Of the register's 193 findings 58 match the original; the [findings summary](evidence/findings-summary.md) lists them all. Only resolved facts is kept current on engine status; the other three are as of October 2026. Upstream OpenApoc's own December reading of the same binaries agrees almost everywhere; 04 section 5 has the three exceptions.

Raw research (guide digests, October failure analysis, Ghidra exports) is outside git, in the sibling lab `OpenApoc-og-research` under `export/strategy-plan-2026-10-08/`. Citations of the form `name.md section n` with no path point there. Original binaries, game data and Ghidra databases are never committed.
