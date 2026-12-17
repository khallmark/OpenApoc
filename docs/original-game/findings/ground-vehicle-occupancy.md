# City vehicle movement and civilian traffic: road vehicles, flyers and ATVs

Binary `canonical/UFO2P.EXE` (ISO non-4), Ghidra project
`OpenApoc-og-research/ghidra_projects/OpenApocOG`, image base 0. Ghidra 12.1.4 was run with
`-noanalysis -readOnly`. Receipts are in the sibling lab's `export/`:

- `traffic_01..03.stdout.log`: `FUN_000395E4`'s helpers (`0x41d80`, `0x3c694`, `0x3de08`,
  `0x409e0`, `0x4087c`, `0x40e54`, `0x3f704`, `0x58280`, `0x41644`, `0x386f8`, `0x38678`,
  `0x41ef8`) and its listing `0x39f40-0x3a4d0`.
- `traffic_04..08.stdout.log`: callers of the slot allocator `FUN_0005d68c`, the park counters
  `DAT_00170ec0`, the vehicle array `0x160FD8`, and the vehicle initializer `FUN_0005d6e4`.
- `traffic_09..13.stdout.log`: the city frame loop `FUN_00010908` around `0x10f0d`, the road
  vehicle update `FUN_000303e4` and everything it calls.
- `traffic_14..17.stdout.log`: the traffic generators `FUN_00034860`, `FUN_0007a730` and
  `FUN_0003280c`, their scheduler `FUN_0006d384`, the cap `FUN_00034b14`, and the tables
  `0x2FB40`, `0xD6A00` and `0xE6A30` (`DumpRoadTables.java`, `DumpWords.java`).

An earlier version of this note described `FUN_000395E4` as the road-vehicle mover. It is not:
road vehicles never run it.

## Vehicle kinds

The vehicle initializer copies the type's `vehicle_data.movement_type` into the slot's `+0x02`
(`FUN_0005d6e4`, `0x5d70e-0x5d775`: `MOV DX,[0x1285e8 + type*0x7e + 2]; MOV [EBP+2],DX`). The
extractor reads that field as 0 = Road and 1 = Flying or UFO
(`tools/extractors/extract_vehicles.cpp:158,191`); its remaining branch is ATV. Every update
below dispatches on `+0x02`. EXE type indices follow the name table at string `0x1495a2`: 0-9 the
alien craft, 10 Police Hovercar, 11 Airtaxi, 12 Rescue Transport, 13 Construction Vehicle,
14 Airtrans, 15 Space Liner, 16 Phoenix Hovercar, 17 Hoverbike, 18 Valkyrie, 19 Hawk, ...,
25 Autotaxi, 26 Autotrans, 27 Police Car, 28 Civilian Car, 29 Stormdog, 30 Wolfhound APC,
31 Blazer Turbo Bike, 32 Griffon AFV.

The city frame loop `FUN_00010908` runs `FUN_000303e4`, the road vehicles (kind 0), at `0x10f0d`.
It then runs `FUN_000395E4`, kinds 1 and 2, at `0x10f12`.

## Road vehicles (kind 0)

`FUN_000303e4` walks the 80 slots and takes kind 0 in the current city. For each it runs
`FUN_00033818` (the step), `FUN_00032428` (stuck handling) and `FUN_000325a8` (position).

1. **Movement.** A car moves tile to tile along the road tile's `connection[dir]`. The road
   record is `DAT_00153068 + scenery*0x34`: byte 0 = road, byte 1 = junction, bytes 2-5 = NESW
   connections. At a junction the car takes the next direction of its stored route
   (`+0x72[+0xce]`); elsewhere it takes the one exit that is not back. Inside a tile it follows a
   trajectory chosen by entry side and exit heading: `+0x62 = entry + exit*4`, plus 0x10 or 0x20
   for slopes. The trajectories are in the table at `0xD6A00`: 8-byte entries of a point list,
   length and speed, with points (dx, dy, dz, facing) in a 32-unit tile.
2. **Two lanes, right-hand traffic.** The straight trajectories run at a fixed off-centre line.
   Northbound (2) is at x = 20 and southbound (8) at x = 11. Eastbound (7) is at y = 20 and
   westbound (13) at y = 11. That is ±4.5 about 15.5, to the right of the way of travel.
   Trajectories 0, 5, 10 and 15 are U-turns within the tile.
3. **Same tile** (`FUN_00031a4c`). Another road vehicle blocks me only if it is on my tile with
   **my heading** (`+0x66`) and ahead of me in progress (`+0x64`). I take its speed and set the
   blocked flag `+0x104`.
4. **Next tile** (`FUN_00031be0`). A road vehicle on my next tile caps my speed if its heading is
   my next heading (`+0xfa`): I queue behind it. One with any other heading holds me up only on
   a **junction** tile. There it does so only where the 16×16 trajectory table `DAT_000e6a30`
   (`[mine*16 + theirs]`) says the two ways cross. For example, northbound straight (2) clears
   southbound straight (8), the left turn W→S (11) and the right turn N→W (12).
5. **Two cars entering the same junction tile** (`FUN_00031f1c`). Priority goes to the faster car,
   then the one farther along, then the lower slot. The same conflict table applies.
6. **Opposite-direction cars on ordinary road never block each other.** One vehicle per road tile
   is not the road rule.
7. **Stuck breaker** (`FUN_00032428`). While speed `+0x6e` is 0, the count `+0x70` gains half the
   speed setting a frame. At `0x3d` (61), on a straight trajectory (2, 7, 8, 0xd), the car turns
   round. Its heading goes ±2 and its trajectory becomes the same-side U-turn (8→0, 0xd→5, 2→10,
   7→0xf). It also sets path index `+0xce = 0x31`. The clock gains the whole setting a frame, so
   61 counts is 122 vanilla ticks, 488 OpenApoc ticks. Any movement resets the count.
   The ISO non-4 listing at VA `0x324b9` / file `0x94b5d` rejects road-record byte 1 equal to 2
   (terminal), then tests the trajectory ID. The bytes `80 78 01 02 0f 84 d6 00 00 00` are the compare and conditional
   jump. It does **not** reject junction records (byte 1 equal to 1): a straight
   trajectory through a T junction or crossroads is eligible. `traffic_11.stdout.log` retains
   that predicate; `traffic_15.stdout.log` retains the U-turn point lists, which cross to the
   opposite lane within the current tile. Road topology and sprite facing alone do not
   reconstruct this trajectory state.
8. **No road to the destination.** A road vehicle whose route request fails is deactivated:
   `FUN_00034860` calls `FUN_00058280` at `0x34af2` when `FUN_0004dd14` fails at `0x34a4b`.

Inferences: the tile `FUN_00031be0` tests for "junction" is the mover's next tile, and
`+0xce = 0x31` makes the route be planned again at the next junction. Neither is verified.

## Flyers and ATVs (kinds 1 and 2): `FUN_000395E4`

The update covers the 0x50 slots at `0x160FD8`, stride `0x276`, and skips kind 0.

1. **Prospective box.** Before stepping to the next path node, the vehicle builds a box over the
   current tile and the next node, plus its size (`+0x40/+0x42/+0x44`; `0x3a039-0x3a08f`).
2. **Occupancy scan** (`0x3a093-0x3a133`). The box is checked against the reserved box
   (`+0x56..+0x60`) of every other active kind-1 or kind-2 slot in the city. On overlap the scan
   calls `FUN_00041d80(me, other)` at `0x3a11d`.
3. **Self-overlap exemption.** `FUN_00041d80` returns 1 iff the other's reserved box overlaps my
   *current* tile box, and then I am not blocked.
4. **Stationary blocker on my destination** (`0x3a142-0x3a1a4`). `FUN_000409e0` spiral-searches
   for a free nearby target.
5. **Local replan.** The kind-1 call is `FUN_0003c694`, a 26-direction 3D planner. The kind-2 call
   is `FUN_0003f704(me, blocker)` at `0x3a210`.
   - It builds a ±8-tile grid and marks impassable the non-road, out-of-map and gate cells, and,
     with a blocker, every other vehicle's reserved box.
   - It tries up to 26 greedy walks of up to 8 cardinal steps. Each step takes the first direction,
     from a row of the table `DAT_00182a64` (via `FUN_000386f8`), whose next cell is free,
     unvisited and passes `FUN_00041ef8`.
   - Walks are scored by the distance `FUN_00038678` (`h = 2·max(dx,dy) + min(dx,dy)`, folded the
     same way with `2·dz`), less `0x18` for ending on the target. The lowest score wins, even one
     farther than the start.
   - The whole walk becomes the path, and the step is retried once (`0x3a25e`).
6. **Boxed in → wait.** The path resets to the current position (`0x3a21e-0x3a257`). Then
   `0x3a290` sets `+0x70 = 0xc`, a 12-count wait (96 OpenApoc ticks), and shrinks the reserved box
   to the current tile.
7. **Slot deactivation.** `FUN_00058280` deactivates a slot when a *blocker-less* replan fails
   after the path is exhausted (`0x3a016`).

## Civilian traffic

`FUN_0006d384`, in the human city only, counts `DAT_000d508c` down by the speed setting each
frame. At 0 it reloads the count with `0x438` (1080 vanilla ticks, 4320 OpenApoc ticks) and calls
`FUN_00034860`, which **spawns fresh vehicles**.

The fresh allocation call is at VA `0x34a07` / canonical file `0x970ab`, targeting
`FUN_0005d68c` (VA `0x5d68c` / file `0xbfd30`); its bytes are `e8 80 8c 02 00`.
The dispatcher starts at file `0x96f04`. These offsets are for ISO non-4 `UFO2P.EXE`,
SHA-256 `99f8787d5f1cb532e2620af2130bffb2558a869f9d4540d7fcf1b7487833d00f`.

- **Batch size.** It requests `B/2 + rand(0..B)` vehicles. B is from the 24-word table at
  `0x2FB40` (`4 2 2 2 2 2 4 8 12 8 6 4 10 8 6 4 4 12 12 8 4 4 4 4`), indexed by the word at
  `0xD4D68`. Both ISO builds use the **current hour**, starting at midnight. The clock
  advances this word after 60 minutes and wraps at 24 (`UFO2P.EXE` / `UFO2P4.EXE` file
  `0xAD34B` / `0xAD03B`). The tables at `0x921E4` / `0x925A4` match. At `0x96F5A` the
  non-4 build reads a dword starting two bytes early and shifts right 16 bits, so the
  apparent `-2` is not a previous-hour adjustment. At `0x971D0` the 4 build reads the
  word directly at `table + 2 * hour`. At noon B changes from 4 to 10.
- **Cap** (`FUN_00034b14`). The batch is cut to the free slots less a reserve of 45 minus X-COM's
  vehicles (25 once X-COM has 20). The resulting threshold of about 35 other vehicles limits
  ambient admissions. It does not cap trips from other sources, such as passenger pickups.
  The slot scans (`0x971CA` / `0x97434`) check for mode −1, not visibility. The three parked
  police hovercars and three road patrols therefore leave 29 slots at noon before any other
  traffic. Count dispatched police even in a building, but not the hundreds of parked vehicles
  in OpenApoc's commercial inventories that have no counterpart in the original slot list.
- **Type** (`FUN_0005d1d8(16)` at `0x348ff`, a roll of 0-16):

  | roll | share | vehicle |
  |---|---|---|
  | 0-5 | 6/17 | Civilian Car |
  | 7-9 | 3/17 | Autotaxi |
  | 14-16 | 3/17 | Blazer Turbo Bike |
  | 6 | 1/17 | Construction Vehicle |
  | 10 | 1/17 | Airtaxi |
  | 11 | 1/17 | Airtrans |
  | 12 | 1/17 | Autotrans |
  | 13 | 1/17 | Rescue Transport |

- **Source and owner.** The vehicle starts at a random building with road data and is owned by
  that building's owner, at least org 2 (`0x349ca-0x349d7`). It is sent to a random building.
- **Alien gate.** While an alien vehicle is about in the human city, only an owner whose relation
  to the aliens exceeds 74 sends any (`FUN_00091de4`, `0x349ec`). The matrix `DAT_0016ec28` holds
  the same -100..100 relations as OpenApoc.
- **Taxis on demand.** `FUN_0003280c`, the people update, calls `FUN_0007a730`. That spawns an
  Autotaxi, or an Airtaxi when the person's `+0x22 == 6`, to carry a person who needs to travel.
  The selector is at file `0xDCE28` in ISO `UFO2P.EXE` and `0xDCD87` in `UFO2P4.EXE`.
  `traffic_14.stdout.log` shows both directions of the relation check with organisation 9,
  then a direct allocation at the passenger's building without the ambient batch limiter.
  On arrival, service mode 5 calls the passenger helper (`0xC1D6C` / `0xC18B4`) before
  releasing the slot: road `0xC1EA2`, `0xC1EDF` / `0xC19F9`, `0xC1A32`; air `0xC2024`,
  `0xC2061` / `0xC1B67`, `0xC1BA0`.
  **The selector is rank.** In the non-4 ISO pair, `UFO2P.EXE` file `0x10F37E` copies
  `+0x22` to transfer byte `+0x25`. `TACP.EXE` `0x6F8AD` copies that to `+0x2F`, the
  promotion switch input at `0x10ECD0` (last promotion at `0x10EE5D–0x10EE88`). The reverse
  copies are at `TACP.EXE` `0x6FFB0` and `UFO2P.EXE` `0x114940`. Six is Commander. This
  does not imply a random share of ordinary residents should request an Airtaxi.
  The movement words at vehicle table `0x189C8C` / `0x18AA8C`, stride `0x7E`, offset `+2`,
  put types 11–14 (including Construction Vehicle) in the air. The ambient switch therefore
  has four air and thirteen road outcomes. These are draws, not counts of vehicles on screen.
- **Freight.** The purchase path in `traffic_06.stdout.log` (`FUN_00090d68`) selects type 14
  (Airtrans) before calling `FUN_0005d68c` at VA `0x90E5E`. The type load is at ISO `UFO2P.EXE`
  file `0xF34F7`; the corresponding load and call in `UFO2P4.EXE` start at `0xF376D`.
  Autotrans has four cargo modules in the extracted loadout. That establishes carrying capacity,
  not a rule for assigning transfers to road vehicles.
- **Megapol.** ISO `UFO2P.EXE` / `UFO2P4.EXE` file offsets respectively: `0xF44C0` / `0xF4794`
  initializes five of each type in stock (`DS:A0FA0`, `DS:A0FC2`). New game adds three
  pending requests per mode (`0x11BBB0` / `0x11C850`). `FUN_00010380` checks stock and a
  source building, allocates type 10 (`0x72A84` / `0x72894`) or 27 (`0x72B3B` / `0x7294B`)
  for org 3. Removal adds a request if fewer than five are pending (`0xBA99E` / `0xBA55E`).
  The hourly call (`0xAD519` / `0xAD209`) processes outstanding requests, not three new ones.
  Neither ambient nor taxi dispatch sends Phoenix Hovercars or Hoverbikes. Building defence
  (`FUN_0005ca04`) is separate.
- **Flight limits of this evidence.** Non-4 `UFO2P.EXE` sets the hovercar role to 6 at
  `0x72AA0`. The initializer `0xC05C0` sets a 10% withdrawal threshold and mode zero
  (`0x18F36A` word 0, `0x18F36C` byte 10). The shared allocator initially sets `+0x107`
  at `0xC0180`; the flyer mover skips that state at `0x9BCF1`. A building launch needs
  additional state (`0xC254E` checks `+0x100`). Allocation alone proves neither immediate
  flight nor a patrol duration. The coordinate stop at `0x9D747` requires order 2, so it
  cannot establish how the ordinary order-0 building trips finish.
- **Building arrivals.** The order-0 flyer enters the landing queue (`0x9D2C0` / `0x9D410`).
  Completion calls `0xC1F38` / `0xC1A84` from `0xC2834` / `0xC23A8`. Non-player type 10
  stays allocated; type 14 handles cargo then releases. Other civilian flyers release without
  an automatic return to the owner. Ordinary road cars also release; type 27 reroutes.

### What keeps aircraft in the air?

Pairs below are bound ISO file offsets in `UFO2P.EXE` / `UFO2P4.EXE` order.

**Police can respond from inside buildings.** A building allocation starts with order byte
`+0xCF = -1` (`0xC0098` / `0xBF9C6`). The routine that attempts launch each movement update
skips that order (`0x9BCB5` / `0x9BE37`). The police dispatcher sets role 6 (`0x72AA0` /
`0x728B0`), not a route length. The nearby comparison against ten counts **all** org 3
flyers in 80 slots and rejects further requests when the count exceeds ten (`0x72BED` /
`0x72A05`). It does not count waypoints.

The periodic AI check makes an exception for org 3 even with a building in `+0x10A`
(`0xB9E43` / `0xB9A18`). It staggers checks by vehicle slot modulo 18, then calls the
decision routine at `0xB9F3A` / `0xB9B10`. Role 6's first byte is 1 (`0x18F2DA` /
`0x1900DA`), enabling a vehicle search (`0xBB375` / `0xBAF13`). A qualifying candidate
can change the order to 0 and trigger launch (`0xBB640` / `0xBB1B4`). The mode-zero
arrival branch stops the vehicle and sets `+0x107` unless it is a liner (`0x9D787` /
`0x9D8A6`). These are conditional transitions, not evidence of a timed patrol.

**A hostile owner alone does not trigger launch.** Immediately before issuing the
order, `0xBB634` / `0xBB1A8` passes the candidate (ESI), not the parked responder
(EDI), to `0xC2BC4` / `0xC2744`. Zero skips launch. The helper counts nonempty
equipment indices at `+0x11A`, `+0x11C`, `+0x11E`, with a special case for type 33
outside the 0–32 extracted roster. Three DOSBox slot snapshots showed three −1s
on sampled civilian cars, bikes, Autotaxis and Rescue Transports, unlike police
hovercars. OpenApoc uses `canDefend()` when selecting a parked police response.
This does not change airborne behaviour or reproduce the original scoring order.

**Ten Easy openings in DOSBox.** At quadruple speed, sample all 80 slots at ISO non-4
`UFO2P.EXE` second rollover (`0xAD317`). Each fresh campaign contributed 298 snapshots
two game seconds apart, starting at 12:00:04 or :05 and ending at 12:09:58 or :59.
These are the first ten complete traces, excluding interrupted runs, including a base
alert. Match those timestamps to OpenApoc Easy seeds 1–10 in completion order. The
random streams differ. Count non-player vehicles citywide outside buildings with
nonnegative Z in DOSBox and live map objects in OpenApoc, regardless of motion or camera.

| Opening | Mean air | Mean road | Samples without aircraft |
| --- | ---: | ---: | ---: |
| DOSBox | 1.463 | 24.716 | 27.2% |
| OpenApoc before stock, taxi retirement and one-way trips | 3.387 | 27.691 | 9.9% |
| OpenApoc with those changes and parked hovercars | 1.998 | 27.030 | 16.8% |
| OpenApoc with civilian cruise and pad timing | 1.678 | 27.033 | 24.5% |
| Also reserve parked police slots | 1.639 | 24.784 | 22.7% |
| Also check response eligibility | 1.539 | 24.816 | 24.0% |

For types 11–14, count each uninterrupted sequence of observations of the same
slot/type or vehicle ID as one appearance. DOSBox had 278 appearances averaging 24.4
seconds. OpenApoc went from 281 averaging 32.8 seconds to 303 averaging 25.6 seconds.
Space Liners went from 51.9 to 35.4 seconds (original 36.6). Including original aircraft
still assigned to a building at nonnegative Z gives 1.633 total aircraft and 26.9 seconds
for types 11–14. Appearances can be clipped by the window or miss a quick slot reuse.
Before the two police corrections OpenApoc averaged 0.116 police hovercars vs zero
in DOSBox, and 89 Rescue Transport appearances vs 64. Spawn weights did not change.

Autotaxis averaged 5.21 vs 9.50 after flight timing, with 223 vs 444 appearances.
Replaying `49d2e135` with owner, occupancy and mission logging reproduced all ten
per-second XY traces. Ambient taxis averaged 5.107 (236 appearances); non-ambient
taxis carrying passengers added 4.394 (208 appearances). No original slot showed
passenger service mode 5 in these openings. The extra demand is an OpenApoc
reconstruction, not evidence for changing the original 3/17 taxi draw.

At `49d2e135` all 19 police hovercar response starts targeted PSYKE-owned ambient traffic:
eight civilian cars, five bikes, three Autotaxis and three Rescue Transports.
These were responses, not scheduled patrols.
Road police averaged 2.504 outside vs 3.000 in DOSBox. Rescue Transports averaged
25.35 vs 23.56 observed seconds. Their median horizontal displacement per second
over consecutive two-second samples was 2.06 tiles in both games. This measures
the chord between samples, not instantaneous speed or an identical route.

With both police corrections the same seeds had no hovercar launches. The
positive control still launches against an eligible hostile. Rescue Transports
made 86 appearances averaging 23.93 seconds vs 64 averaging 23.56 seconds in DOSBox.
The excess is in observed trips, not prolonged flight. Different random draws and
paths prevent attribution to dispatch weights. Autotaxis averaged 4.799 ambient
plus 4.375 with passengers. Road police averaged 2.571 outside; unlike the original
they enter buildings between legs. A matching road total hides these differences.

In a separate ten-seed control, skipping only `requestCivilianTrip` brought the
Autotaxi mean to 5.288 vs 5.210 in DOSBox. Road traffic fell to 23.773, not by the
full number of hires: other trips can fill freed slots and the RNG stream changes.
This control is not a game setting. The branch retains civilian passengers.

### Replaying traffic in the 3D explorers

[Reference trajectories](traffic-reference.csv) contain selected observations,
not assets or saves. Choose Easy (`citymap2`), group by source, run and ID, and use
game seconds since noon. DOSBox run 1 records integer tiles every two seconds;
plot tile centres as `(32x + 16, 32y + 16, 16z + 8)` for orientation only. Hide
`parked` rows (negative Z); `pad` means assigned to a building at nonnegative Z,
not necessarily visible. Slot 12 leaves building 51 and reaches building 41;
slot 14 turns onto a road at Y=44. Slot 5 is a parked negative control.

OpenApoc rows are fractional positions from `49d2e135`, difficulty 1, RNG seed
equal to run, six ticks per update, sampled every 144 ticks. Subtract the native
map border and first floor, then scale: `(32(x−20), 32(y−20), 16(z−1))`. Keep the
fractional part. A negative transformed Z on launch isn't a parked sentinel.
Seed 1 vehicle 319 rises from below a pad, crosses the skyline and is landing at
second 42 (absent at 43). Compare ambient 318 and occupied 327. Seed 2 hovercar
317 responding to bike 439 is a pre-fix example that should no longer trigger
launch. Do not extrapolate past an excerpt or join across IDs.

The browser explorer (`prototype/city-3d` at `9e2ddcc3`) and native preview
(`integration/viewers` at `5ea4c25c`) use a separate four-actor encounter.
On a flat height field with downtown `[50,50]`, RNG returning 0.37 and bike rider,
600 iterations of `advance(0.1, null, false)` then `drawPatrol(600)` sent 1,800
calls to `fleet.place`: Valkyrie, Hawk and Scout each frame. Native `CityFlight`
and `CityGL::patrol` likewise skip the rider in flight. Neither encounter consumes
the campaign traffic list. These are model submissions before depth testing, not
visible pixels or a count of vehicles drawn by the ordinary campaign tile view.

With native seed 1 and its matching 32-bit LCG in the browser, the same flat map
and 600 updates of 0.1 seconds gave 2,400 actor positions matching within 0.001
voxel. This checks encounter motion independently of campaign simulation.

**Fixed-camera control, not rendered pixels.** Project the above campaign samples
through `jump('center')` on Easy at 1280×720: centre `(896,1088,54)`, yaw 33°,
pitch 31°, scale 720/620. Count centres in the viewport before depth testing.

| Source | Aircraft | Road | No aircraft in frame | Road police | All Autotaxis |
| --- | ---: | ---: | ---: | ---: | ---: |
| DOSBox tile centres | 0.357 | 7.508 | 70.6% | 0.704 | 1.518 |
| OpenApoc `49d2e135` | 0.410 | 5.963 | 69.1% | 0.128 | 2.345 |
| OpenApoc with both police corrections | 0.409 | 5.416 | 66.3% | 0.105 | 2.100 |
| Control without synthetic passenger requests | 0.361 | 4.988 | 70.5% | 0.157 | 1.367 |

The downtown road deficit persists despite similar citywide totals. Compared
with DOSBox the corrected branch projects 0.89 fewer bikes, 0.85 fewer civilian
cars and 0.60 fewer police cars, despite 0.58 more Autotaxis. Inspect route
coverage and time spent in stations before increasing the global population.

### Event probes and flight timing

**Separate event probes.** Hiring one agent produced a Transtellar Autotaxi (slot 11,
type 25, owner 9, service 5) at seconds 1–65. The game reported the recruit's arrival.
The slot was vacant at 67 and held an unrelated Airtaxi at 89. This tests hiring,
not a base-to-base transfer. All three police hovercars stayed parked throughout the
2,980 opening samples and in 51 samples over 100 seconds after a 23:05 UFO sighting.
The closest observed UFO was 16.8 tiles from a parked hovercar in XY. This does not
establish the launch threshold or response duration for a closer incident.

**Aircraft accelerate.** Types 10–15 have zero hull speed in both vehicle tables (record
`+0x1A`). The engine supplies speed with a bonus of four below weight 350, matching
`VehicleType::getSpeed` for these craft. The original also divides engine power by weight
and clamps acceleration to 1–10 (`0xD98E6` / `0xD9829`; engine records `0x18B534` / `0x18C334`).
The mover ramps current speed `+0x6E` toward requested speed `+0x102` (`0x9BEFE` /
`0x9C070`). Its normal step adds two or three times current speed per original tick according
to direction parity, consuming 384 units per step (`0x9C085–0x9C133` / `0x9C1F3–0x9C29F`).
The ordinary cruise branch requests two thirds of maximum speed, rounded down
(`0xBC3CB–0xBC3E0` / `0xBBECE–0xBBEE3`), with a minimum of one. Other AI branches
can request full speed. In a separate DOSBox trace, maximum/requested speeds at
`+0x100`/`+0x102` were 12/8 for Airtrans and Construction Vehicle, 13/8 for Rescue
Transport and 15/10 for Space Liner. A speed-8 flight takes 16 original ticks straight
or 24 diagonally at cruise. The original can change altitude on the same step.

**Pad travel has its own clock.** The shared takeoff and landing queue initializes
24 counts (`0xC2732` / `0xC22A6`). The update decrements on alternate ticks at normal
speed or by three at multiplier six (`0xC27B1–0xC27FB` / `0xC2329–0xC2371`). This
gives 48 original ticks, about 1.33 game seconds, per transition once admitted. It
excludes waiting for a free pad. At zero the queue separates landing from launch
(`0xC2806–0xC2855` / `0xC237C–0xC23C9`).

`FlyingVehicleMover` applies these timings to generated civilian flights and liners.
It converts joined goals into straight and diagonal steps, keeps the speed ramp and
does not add a second turn-speed penalty. The pad animation spans the existing path
instead of using engine speed. OpenApoc still chooses its own paths, turns and pad
positions. Turbo skips use straight-step cost. Player vehicles, permanent fleets
and UFOs keep their existing movement rules.

**Liners have separate arrival and departure timers.** The city loop calls the scheduler
after the ambient check (`0xCFF0C` / `0xCFD50`). Initialization rolls 0–10,000 ticks twice
(`0xC5838` / `0xC5424`). Each expired timer independently resets to 7,500 + rand(0..5,000)
ticks (`0xC57C0` / `0xC53A4`), even if allocation fails. At 36 ticks per game second
(`0xAD30D` / `0xACFFD`) that is about 208–347 seconds per direction. Both original branches
allocate type 15 directly: inbound without a source building (`0xC5926` / `0xC5513`), outbound
from the port (`0xC5B62` / `0xC573A`). OpenApoc now generates both flights independently and
retires empty arrivals. Existing saves keep the next scheduled time; the original 120–360
second OpenApoc pattern uses the new interval on its next execution.

## OpenApoc

- **Road vehicles** (`VehicleMission::advanceAlongPath`, `roadBlocker`, `roadUTurn`) follow events
  3, 4, 6 and 7 approximately through tile goals:
  - a car is held up only by a road vehicle on, or entering, its next tile that leaves it the same
    way, or, on a junction tile, one whose way across crosses its own (`DAT_000e6a30`, transcribed);
  - while held up it keeps its route and tries again every `QUEUE_WAIT_TICKS`;
  - after `ROAD_UTURN_TICKS` (488) it attempts to drive back to the last junction, where the
    route is planned again. Connected opposite directions on a nonterminal tile permit this
    recovery through a junction. The earlier degree-two guard was more restrictive than the
    original straight-trajectory predicate; a captured twenty-car queue exposes that difference;
  - a road vehicle's goal is `ROAD_LANE_OFFSET` (4.5/32 tile) right of the tile centre.

  A queue wait keeps a known outgoing route heading for conflict checks. Reverting to the
  sprite's old approach facing held two cars on adjacent T junctions for more than 22 game
  hours in a coarse-update diagnostic. The real-map regression uses their observed poses and
  reciprocal next tiles with explicitly inferred straight continuations; both complete after
  the correction. Entering cars retain the entry/exit conflict check. This is an OpenApoc
  departure approximation, not a reconstruction of the original point-by-point trajectories.

  Recovery branches must not immediately return through the junction they just left. A
  rejected candidate created a reciprocal T-junction/corner pair that waited more than 23
  game hours. The branch filter prevents that loop, and ordinary road movement repairs a
  persisted leading current-tile excursion before its obsolete admission check. Adjacent
  normal-route duplicates are normalized; Land and TakeOff preserve their entrance goals.
  The saved twenty-car and twenty-seven-car queues both complete their captured first targets
  after the correction. See the head-specific observations and retained negative candidates
  in [the traffic evidence](../../solutions/2026-10-07-civilian-traffic-replenishment.md).

  Other vehicle kinds do not hold road cars up, as the EXE's road scans see only kind 0.
- **ATVs** keep the kind-2 rules: occupancy, `planAroundVehicles` (`FUN_0003f704`), and the 12-count
  wait. A head-on pair passes, a deliberate deviation measured below.
- **Civilian traffic** is `City::dispatchAmbientTraffic`, run every `AMBIENT_TRAFFIC_TICKS` while the
  human city is current. It uses the batch size, cap, type mix and alien gate above. The
  hand-written per-organisation patterns that sent only cars and bikes are gone from the
  extractor, and `GameState::initState` drops them from older saves. One of them named
  `VEHICLETYPE_AIRRANS`, a type that does not exist. Megapol's road patrols and Transtellar's
  space liners remain.
- **Police dispatch.** New games track stock separately from allocated vehicles and save
  pending requests by type. Losses queue replacements; landing does not. Hourly checks retry
  outstanding requests. Existing saves keep their vehicles without replaying startup.
  Road cars start on a reachable station route. Hovercars wait for nearby hostiles on a
  staggered 18-tick cycle. The stations, response ranges and road patrol schedules still
  approximate the original. A failed source search preserves stock in OpenApoc.

Generated trips are marked `ambientTraffic` in saves. New trips have one destination regardless
of ownership. They retire silently when the queue finishes, including any return leg already
saved by an older build. Unmarked vehicles and permanently purchased fleets retain the default
false marker. Traffic does not satisfy organisation fleet purchase quotas. An intact road
entrance or landing pad is required; a pending generated trip releases its slot if its source
access is destroyed.
An empty generated vehicle outside a building also releases its slot if the active trip's
destination loses its last usable entrance. Player ownership, cargo and passengers protect it.
Coarse human-city updates advance between every ambient boundary; Speed 5 previously used
the ten-interval count as a boolean and dispatched only once per five-minute frame.

Deviations:

- **Reachable destinations only.** Road trips go only where the cached road route reaches, and air
  trips only between buildings with landing pads. A road car with no route is removed (event 8).
- **The cap counts this city's map and pending generated trips**, not 80 slots across both cities.
- **Passenger trips.** `Building::updateCargo` services `AwaitPickup` separately from ambient
  traffic. With `CallExistingFerry` on, available existing taxis can reserve seats first.
  Unserved requests allocate a taxi at the pickup. Hired taxis retire after the last delivery;
  the daily park update no longer buys permanent replacements for them.
  `Building::taxiFor` uses commander rank (`+0x22 == 6`) and also selects
  air when the road route fails but both pads work (OpenApoc fallback).
- **Civilian demand is a reconstruction.** The people update shows taxi requests during travel
  and path failure, but does not establish a commuter schedule. Each human-city traffic interval
  can request one trip between staffed non-player buildings, even when ambient slots are full.
  The hourly batch value limits concurrent civilian trips (2–12). Residents travel again from
  their last stop. New requests pause during alien activity or while a player waits. Unserved
  civilians abandon the request after the existing three-hour pickup timeout.
- **Freight dispatch is a reconstruction.** Prefer Autotrans for ordinary transfers and Airtrans
  for purchases. Both need access at each end. Only Airtrans can carry biological cargo.
  `tests/test_ambient_traffic_lifecycle.cpp` exercises both fleet and temporary dispatch.
- **Crossing motion and entrant priority.** OpenApoc holds at tile goals rather than reproducing
  the original speed-2 creep within a crossing trajectory. The original speed/progress/slot
  arbitration between simultaneous entrants (`FUN_00031f1c`) is not reconstructed.

### Measured: head-on passing for ATVs, and how road cars fared before

Before road cars had their own rules, they used the kind-2 rules above. On a long learner game
(130-150 ground vehicles on one map, against the EXE's 80 across both cities), cars gave way, came
back and gave way again on single-lane stretches; one Blazer Turbo Bike reversed 363 times on one
tile pair. Variants measured on the same save, 60,000 ticks at Speed4:

| Head-on response | Moves that undid the one before | Worst car, reversals on one tile pair |
|---|---|---|
| replan every block (EXE kind-2 event 5) | 26.8% | 363 |
| one of the pair, by name, waits; the other replans | 19.9% | 363 |
| + a boxed-in car moves as soon as its way clears | 15.0% | 108 |
| + the car that gave way waits for the other to clear its way back | 10.8-13.3% | 16-17 |
| **pass** | **0.6%** | **2** |

That is why ATVs pass head-on. For road cars, passing is the EXE's own rule.

Regression test: `tests/test_ground_vehicle_traffic.cpp`. It checks:

- a head-on pair passes;
- a road car keeps right;
- a car queues behind a stopped one and turns round after `ROAD_UTURN_TICKS`;
- the dispatcher sends Autotaxis, Airtaxis, Construction Vehicles and Rescue Transports as well
  as cars and bikes, and no organisation still schedules civilian trips itself;
- six hours of replenishment without purchased organisation vehicles, completed-trip retirement,
  bounded pending population and intact building references;
- permanent fleet purchases remain independent of generated traffic;
- destroyed pads reject new flyers and release pending generated trips;
- the transient marker survives a packed save, with the false default for older records.

The unstocked regression fixture stops before `fillOrgStartingProperty`. A normal new game
through the UI calls that method and stocks the parks immediately; the fixture is a test of
inventory independence, not evidence that every real new game starts without organisation cars.
`tests/traffic_census.cpp` resumes a real save without reseeding or modifying missions, records
movement and confirmed arrivals, and checks actual clock advancement. See the measured comparison
in `docs/solutions/2026-10-07-civilian-traffic-replenishment.md`.
