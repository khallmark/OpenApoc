// What the game's surfaces are made of, one file per material. Each holds:
//   finish  roughness, mirror at the center, metal, velvet edge
//   grain   GLSL that places the grain inside a solid, see detailGLSL in ../surface-light.js
//   detail  GLSL for fine detail, see the same
//   inks    the palette entries that mean this material on plain City shapes
//   ground  Battlescape pictures by art tag, see ground/assemble.py
//   lamps   the lit inks of Battlescape pictures whose wall may belong to another file
//   city    City pictures by CITY number, or a sheet such as "street"
// The first name in a rule covers the whole picture, and the rest gives another
// material to some of its inks. "209-217:light" lists palette entries. In Ground,
// "10:wood" is one block of 16 entries, here 160 to 175, and listed entries win over
// their block. Ground's "glass/paint" is a pane in a painted frame: clear texels are
// glass, and every ink that isn't listed is frame. A picture belongs to the file of
// its first name.
import stone from './stone.js';
import wood from './wood.js';
import metal from './metal.js';
import glass from './glass.js';
import paint from './paint.js';
import cloth from './cloth.js';
import plants from './plants.js';
import light from './light.js';
import alien from './alien.js';

const files=[stone,wood,metal,glass,paint,cloth,plants,light,alien];
// The baked files hold these numbers, so only add at the end. 0 is unknown. The
// props use the same list up to the painted lights.
export const names=[null,'matte','paint','chrome','steel','wood','fabric','leather','plastic','glaze','glass',
    'stone','paper','gold','leaf','marble','foliage','light',
    'basalt','magma','crystal','flesh','fungus','crosswood',
    'tissue','chitin','bone','water'];
export const number=name=>{
    const n=names.indexOf(name);
    if (n<1) throw Error(`Unknown material ${name}`);
    return n;
};
export const gather=kind=>files.flatMap(file=>Object.entries(file[kind] ?? {}));

/** Turns [picture, rule] pairs into a map. Two files must not name the same picture. */
export function once(pairs) {
    const map=new Map();
    for (const [key,value] of pairs) {
        if (map.has(key)) throw Error(`Two materials claim ${key}`);
        map.set(key,value);
    }
    return map;
}
