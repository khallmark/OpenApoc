# Battle collapse, falling parts and rubble

BOUND: `TACP.EXE` file `0xE2A0C` (collapse), `0xDF2E8` (falling), `0xE0160` (landing), `0xE2280` (support).

How the original decides what falls when a wall, floor or feature breaks, what a falling part hits,
and what it leaves behind. File offsets are for the ISO non-4 `TACP.EXE`. Add `0x5AAA4` to a virtual
address to get one.

`Battle::updateCollapse`, `BattleMapPart::updateOriginalFalling`, `BattleMapPart::land` and
`isBattleMapPartSupported` implement these rules behind `OpenApoc.NewFeature.OriginalCollapse`, which
is on by default. A battle reads the option when it begins and saves the answer.

## What falls

| Rule | Offset |
| --- | --- |
| Every break queues its cell, unless the part is an independent structure | `0xBDB44` |
| Each tick takes up to 64 queued cells, the newest first, and checks all four parts of the 27 cells around each | `0xE2A0C` |
| A part that comes loose queues its own cell for the next tick, so a collapse spreads one ring at a time | `0xE2A0C` |
| At most 112 parts fall at once. The rest wait in the queue | `0xE2E6C` |
| Nothing checks support when a battle begins, so a floating ring of floors stays up until something near it breaks | none calls it |

A **ground** stands if any of these holds (`0xE2280`):

- it is on level 0, on the edge of the map or floating;
- a wall or a supporting feature stands under it, or a wall stands under its east or south edge;
- at least three of the four floors around it exist, not counting one that hangs from it;
- two of them exist, and unbroken floors in two of the four directions reach one that rests on
  something (`0xE1F7C`);
- the part named by its "gets support from" code exists (`0xE18A0`).

With fewer than two neighbours only the first two rules apply. The code is not read.

A **wall** stands on a floor on either side of it, on a wall or supporting feature below, by its
code, or between two walls of its own line that rest on something within 12 steps (`0xE2520`,
`0xE2700`). A **feature** stands on a floor, on a supporting feature below or by its code
(`0xE2818`).

## How it falls and what it hits

After `t` ticks a part has fallen `124 * t² / 2048` of the 40 units in a level (`0xDF2E8`). It passes
through walls and features. A ground within 3 units, or a unit, stops it.

It never hits the unit that stood on it. The unit falls in the same tick but moves after the part,
so the part is always below its feet (`0xBE340`, `0xE2E6C`). A battle with these
rules gives a falling unit the same gravity, and skips one that began at the part's own height.

Damage is `speed * size * 4`, times 80% to 120%, where `speed` is `max(1, t * 124 / 512)`
(`0xE0160`). It goes in full to each of these:

- the unit, on the helmet if it is running and otherwise on the body;
- the ground it lands on;
- the feature in that cell.

A part breaks when the damage reaches its constitution. What is left hits its damaged version
(`0xBDF28`). Constitution 255 never breaks.

It looks for a unit at every second unit of height it passes in a tick, so how tall the unit is decides
how far the part has fallen when it hits. Damage from a size 6 floor at a 100% roll, by how many
levels above the unit's feet it began:

| Unit height | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- |
| 24 | 96 | 168 | 216 | 264 |
| 28 and 32 | 72 | 168 | 216 | 264 |
| 36 (X-COM android) | 48 | 144 | 216 | 264 |
| 36 in OpenApoc's battle, mean of 200 falls | 47 | 144 | 217 | 262 |

## Rubble

The part's own tileset lists five heaps for each kind. A landing leaves heap `size / 2`, plus the
size of the heap already there, up to the largest (`0xE30F8`). Any other part in that place leaves no
room. Grounds leave a feature heap.

## How it was compared

The original's own routines ran in an emulator, on the same cells and part strengths as OpenApoc's
battle. Both used a 100% damage roll in the original and OpenApoc's own dice here.

| Comparison | Recovered rules | OpenApoc's rules |
| --- | --- | --- |
| 205 sectors from the original's own maps with one storey of walls cut: same parts lost | 191 | 108 |
| Parts that fell in only one of the two games, of 6,984 lost in the original | 28 | 3,049 |
| 40 random buildings: same parts lost above ground | 39 | 1 |
| Support of 282,806 parts on 1,500 random maps without parts on the edge | no differences | not run |

Parts on the edge of a map differ in 954 of 226,919 cases. The original seems to read across the
end of a row there.

Landing smoke still uses OpenApoc's hazard, not the original's amounts.
