# Ground release audit

Run from OpenApoc with the browser reference in `tools/city-explorer`.
Use a fresh private work directory per revision and the non-4 CD. Use Node 24+,
uv, Python 3.10+ (assertions enabled), jq, agent-browser with WebGL2, and gh.
Keep the CD, generated packs, CSV with coordinates, and bake directories private.
Never serve the work directory or commit captures or derived scenes.

```sh
set -e
# Set ISO to the CD image.
V=$PWD/tools/city-explorer
A=$PWD/tools/ground-audit
D=$PWD/.amp/in/orb-backup/release-audit
mkdir -p "$D/web"
uv run "$V/ground/assemble.py" "$ISO" "$PWD"
node "$V/ground/validate.mjs"
gh release download viewer-ground-v3 -R khallmark/OpenApoc -p ground-full.tar -D "$D"
echo "fd19152508145724b4a3b08bc8251b6f18f99d2519b79782d7493983ea3de82a  $D/ground-full.tar" | sha256sum -c -
mkdir "$D/web/full"
tar xf "$D/ground-full.tar" -C "$D/web/full"
REDUCED=$V/scenes
```

For a candidate, change `V` and `D`, repeat extraction and validation and replace
the release download through `REDUCED` assignment with:

```sh
REDUCED=$D/reduced
node "$V/ground/bake.mjs" "$D/web/full" --full
node "$V/ground/bake.mjs" "$REDUCED"
```

Run these checks for both. The loopback service is temporary and has no portal.
Use the same Chrome version and GPU for both captures.

```sh
uv run "$A/source.py" "$ISO" "$V/build/ground-explorer" > "$D/source.json"
node "$A/coverage.mjs" "$V" "$D/source.json" "$D/web/full" "$REDUCED" > "$D/coverage.json"
cp "$V/study.js" "$D/web/"
for module in renderer decode effects arms battle; do
    cp "$V/ground/$module.js" "$D/web/"
done
{ echo "import './study.js';"; cat "$A/probes.js"; } > "$D/web/probes.js"
mkdir "$D/web/reduced"
cp "$REDUCED"/ground-*.bin "$D/web/reduced/"
amp orb service start audit-web --command "python3 -m http.server 37218 --bind 127.0.0.1 --directory '$D/web'"
trap 'amp orb service stop audit-web' EXIT
bash "$A/rooms.sh" 37218 "$D/rooms" "$D/source.json"
bash "$A/capture.sh" 37218 "$D/run" "$D/source.json"
python3 "$A/families.py" "$V/build/ground-explorer" "$D/components"
python3 "$A/plates.py" 37218 "$D/components" "$D/plates" > "$D/plates.log"
amp orb service stop audit-web
trap - EXIT
python3 "$A/report.py" "$V/build/ground-explorer" "$D/coverage.json" "$D/run/masks" > "$D/run/report.csv"
uv run "$A/assemblies.py" "$D/components" "$D/run/masks" "$D/coverage.json" "$D/run/families"
```

Compare with `python3 tools/ground-audit/compare.py BEFORE/run AFTER/run`.
Nonzero means stop for review: source drift, a lost draw, a detailed model
falling back, a new plane or a whole-object overlap drop above two percentage
points. Review improvements too. A solid box can score well. CSV coordinates
are zero-based, viewer floors start at 1. `turn` counts 45° steps. Columns in
each PNG: original sprite composite, shaded mesh with cutouts, point-sampled
projection without lighting, stock final. Sprites stay fixed on turns. The
projection probe intercepts only a second WebGL context. Check the shader hook
against `ground/renderer.js` on upgrades. No DOS screenshots are synthesized.

## Match a DOS deployment

Use the private Steam XCOMA install with the CD mounted as D: under DOSBox
0.74-3, S3, 32 MB, dynamic core, pentium_slow, 65000 cycles, no aspect
correction or scaler. The Cultivator Two reference uses TACP.EXE SHA-256
`b2cd9782ec812caed4d24efade8e27dcfe5af9ae2575942acdaa55808a02c430`.
Keep STRTGAME.01 and TACTGAME.01 together (hydro turn one). Capture the
640×480 client before moving any units. The floor selector changes the
vertical origin by 40 px. Re-register after loading or opening menus.

```sh
uv run tools/ground-audit/match_dos.py "$V/build/ground-explorer/18HYDRO.gz" "$D/deploy2.png" 2 0 35 280 202
```

The matcher ranks each sector by peak normalized RGB correlation in a
terrain-only crop. Avoid agents, black borders and the HUD. Check a second
floor and the runner-up before accepting a match. For `deployment1/2/3/5`
expect sector 01, origin x=80, y=-164/-124/-84/-4. Compare the identical
crop in each 480-wide strip panel, without scaling. Do not score hidden
terrain as missing. The projection probe stops before lift cutouts in
snapshot `10e6297cd9eed40c`; inspect the final pass for transparency.

For the floor 2 lift compare the mean absolute horizontal RGB step in
the 34×22 patch at (87,103) to the same patch at (87,189) on the brace.
Subtract in floating point, average over all channels and adjacent pairs.
Shift both x coordinates by the measured origin delta on repeat captures.
This measures local contrast, not shape or overall fidelity.

Two additional deployments on integration `5b46a04` use the following native
DOS crops. Each origin moves down 40 px per floor. The camera in `views.json`
includes the horizontal offset of the 480-wide viewer panel.

| Deployment | Set/sector | Floors | Match crop x,y,w,h | Floor 1 origin | Viewer left edge in DOS |
| --- | --- | --- | --- | --- | --- |
| Atlantis Apartments | 14/05 | 1, 2 | 90,174,290,83 on 1; 180,125,110,155 on 2 | 200,-56 | 0 |
| Cityclean Two | 19/19 | 1–4 | 258,166,240,155 | 776,-128 | 160 |

Run `uv run tools/ground-audit/check_truss.py "$D/run/cityclean1.png" "$D/run/slums1.png"`.
This deliberately flags `5b46a04`: the two gaps between posts lose all 95
bright brace pixels. The sprite matches DOS in those gaps. Review either
gap below 25% intersection over union in projection or final. This catches
blank gaps and filled panels, but changes in lighting or alignment can
also trigger review. The Slums 28/04 holdout at (37,11) loses all 44 bright
pixels in the first opening. Inspect the upper 02F222 on `slums2` separately.

Use `energen3` and `energen4` (32/02) to check that both fan housings stay
round and open. Hold out the right fan. In `utopia1` through `utopia3`
(15/01), preserve the posts, keep them visible through the three blue forms
on floor 2 and reject a solid blue bar on floor 3. Native DOS floor 1 origins
are (-232,-560), (104,-32) and (440,-344) for Slums, Energen and Utopia.
The corresponding DOS left edges are 0, 0 and 80. Exclude fog and agents.

### Base defense

On a private campaign copy, advance at maximum speed without assigning
agents to ordinary alerts. A takeover is not a deployment. Wait for Base
Attack, accept the briefing in turn-based mode and confirm the squad.
Keep a separate tactical save: the alert sequence can change on reload.
At the initial camera, page down to floor 1 and step up through floor 5.
Use `match_dos.py` on each native frame with crop `10 70 240 180`.
The `defense1` through `defense5` views match Base 1 sector 37/17 at
origin (56,-56) on floor 1, moving down 40 pixels per floor, left edge 0.
Re-register other starting positions. Check the bed ends on floors 1–2,
the yellow lights on 3–4 and the roof seams on 5. Ignore occupants and
do not score adjacent rooms against this isolated sector.

## Compare full and reduced rooms

`rooms.sh` samples one view per set at native scale and time zero. It uses
the middle feature in painter order in the sector with the most placements,
or the middle record when there are no features. Single-sector sets use
plan0. WebP panels show sprites, full and reduced. `rooms.jsonl` records
camera centers and mean absolute premultiplied RGB differences against full
over the union of visible pixels, before compression. `alphaDisagreement`
counts pixels visible in just one frame. Rank for inspection, not pass rate:
lighting changes RGB and matching alpha cannot rule out interior omissions.
These are viewer consistency samples, not original DOS comparisons.

Use the checker from integration with the shared lift support in `141028e8`
for cylinder builds. Do not infer a shaft's geometry from an isolated sprite.
The room comparison uses both builds. The isolated sprite sweep below uses full.

Source checks read SMP slots independently, including the 47MAINT patch and
derived earth caps. Layout checks use the supplied arrangements, not a second
random mission generator. Counts distinguish source sectors from reused sectors
in plans. The decoder checks both distributions against prepared meshes, plus
the full atlas and painter order. A lift can combine several field sprites into
one cylinder. The audit checks its destination and accounts for each original
slot, including the spare slot used to bridge a gap. Only full scenes get the WebGL sweep.
The 96-pixel grid tests one placement per local sprite. Alpha ≥128 counts as
covered; verify source area against the extracted 49×65 art before scoring.
IoU is intersecting pixels divided by union pixels. Below 0.5 is a triage flag,
not a missing-object verdict. Vehicle footprints count source pieces, not exact
shape matches. Generator templates are directional. Split, stacked and unusual
assemblies need the room views. A new variant needs a source fixture first.

## Read the family ledger

Keep fixtures identical between revisions (`diff -qr BEFORE/components AFTER/components`).
`families.json` assigns shared tags to review groups. Other tags link only when
each occurrence has the same directional neighbor and vice versa, in the same
channel at least twice. The remaining tags stand alone. A recurring tag or group
has at least two sector placements. Filter `groups.csv` on `clusters >= 2` to
require separate instances. Within a sector we join face neighbors in the same
channel and co-located members of named groups. Touching objects may merge;
detached pieces and joins across sector boundaries may split. Pattern IDs ignore
translation, retaining set, channel, local sprite and relative coordinates.

`art.csv` keeps tag-level examples and second occurrences, preferring another
set. RGB errors average absolute differences on common opaque pixels weighted
by placements, per channel (0–255). Missing pixels do not contribute. `groups.csv`
counts member slots in flagged patterns, not damaged objects. `patterns.json`
stores source and four mesh areas (0/90/180/270°), then per-floor cumulative
IoU, Solo IoU and Solo mesh area in `cuts`. These are unions of isolated masks
at integer offsets, not depth or color renders. The comparison flags a new blank
view or Solo layer and a drop over two points on any cut or Solo layer.

For direct draws, append quoted family names from `groups.csv` to `plates.py`
with a fresh output directory while the server runs. Without names it draws the
47 curated groups and eight discovery examples. The log records pattern index,
set, sector, zero-based bounding origin and slot count. Review the room as well:
isolating a group removes unrelated geometry, including possible occluders.

## Build the ranked atlas

After generating the ledger, start the same loopback service again. Keep the
private fixture directory and the resulting display directory separate.

```sh
cp -r "$D/components" "$D/web/components"
amp orb service start audit-web --command "python3 -m http.server 37218 --bind 127.0.0.1 --directory '$D/web'"
trap 'amp orb service stop audit-web' EXIT
python3 "$A/plates.py" 37218 "$D/web/components" "$D/thumbs" --atlas
uv run "$A/atlas.py" "$D/run" "$D/thumbs" "$D/atlas" "$(git -C "$V" rev-parse HEAD)" 37218 "$D/web/components"
amp orb service stop audit-web
trap - EXIT
python3 -m zipfile -c "$D/atlas.zip" "$D/atlas"
```

Use a clean viewer checkout or explicitly label a private snapshot with its
hashes instead of HEAD. Never reuse thumbnails across builds. Open `index.html`
in the extracted atlas folder. Room links go to the live explorer, which can
change independently. Keep the archive private. `backlog.csv` locations are
set/sector/x/y/z, with zero-based coordinates. Family ranks change with scores.

The strip shows the most frequently placed pattern by member slots, preferring
extents of ten cells or less. Near-empty panels trigger a larger lossless capture.
Scores use native-scale ledger measurements, never compressed thumbnails. A
blank angle counts once per affected slot; otherwise sub-half overlap counts the
missing fraction of the union. High unlit color differences (≥40) contribute
at most half a point per slot and weak isolated fragments a quarter. Take the
largest total, not the sum, to avoid counting overlapping signals twice.
The score orders review, not confirmed bugs. In particular, the shared palette
in 0a88cc2 affects both sides of the People Tubes comparison.
