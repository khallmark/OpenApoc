# Seating fit audit

Offline checks for the ground viewer's seating models in an independent
checkout of `khallmark/xcomapoc-3d-map`. Each tool rasterizes `detail()`
output in the original isometric projection and compares it with the
tile's sprite from the private pack build. Keep the build and any images
private.

```sh
# V is the viewer checkout, P its build/ground-explorer directory.
node survey.mjs "$V/ground/scenery.js" "$P" > seating.json   # every seating tile, worst first
node survey.mjs "$V/ground/scenery.js" "$P" 02F49 --png out  # sprite | model, magenta extra, yellow missing
node where.mjs "$P" 02POLICE 02F47 02F48                     # sector placements for captures
```

`survey.mjs` reports outline overlap with the sprite (dithered floor shadow
excluded) and the share of visible pixels whose colour differs from the sprite
by more than 60 RGB units. The colour check uses z-buffered front faces, so a
flat swatch counts against it and projected sprite paint does not.

The fitters print the tables used in `scenery.js`: `chairfit.mjs` (cantilever
chairs), `tierfit.mjs` (Astrodome tiers, one design for all 20 tiles),
`benchfit.mjs` (pews), `loungefit.mjs` (Park loungers) and `platfit.mjs`
(Police electric chairs). Each runs bounded coordinate descent on the outline
overlap. One view cannot fix depth, so check every fit in the viewer from the
default and two turned angles before keeping it.
