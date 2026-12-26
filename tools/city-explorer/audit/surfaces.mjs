// Lists every original picture and how Enhanced decides what it is made of.
// It reads the game's own tables, not the screen: a missing name falls back to
// the old colour rules and still draws, so a screenshot would not show it.
//   uv run audit/pictures.py path/to/cd.iso
//   node audit/surfaces.mjs [02POLICE/14/5 ...] [--write]
import {readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {pathToFileURL} from 'node:url';
import {gunzipSync} from 'node:zlib';
import {chairRuns} from '../ground/chairs.js';
import {families} from '../ground/props.js';
import {kinds} from '../ground/props/enhanced/index.js';
import {packed} from '../ground/packed.js';
import {surfaces} from '../ground/surfaces.js';
import {cityPictures} from '../citysurfaces.mjs';
import {root} from './browser.mjs';

const LAYERS = ['ground', 'left', 'right', 'feature', 'animate'];
export const props = new Set([...Object.values(chairRuns).flat().flatMap(run => run.slice(1)), ...families.flatMap(f => Object.keys(f.tags)),
    ...[...kinds.values()].flatMap(kind => (kind.copies ?? []).flatMap(copy => Object.keys(copy.cells)))]);

// The same picture in the same layer and palette counts once, however many maps
// repeat it. `sheets` comes from pictures.py, and `tagOf` names a map part.
export function report(sheets, tagOf, named, models = new Set()) {
    const found = new Map(), tags = new Map(), seen = new Set();
    for (const [set, rows] of Object.entries(sheets)) for (const [layer, i, hash] of rows) {
        const tag = tagOf(set, layer, i);
        if (tag) tags.set(`${layer}:${hash}`, tag);
        seen.add(tag);
    }
    // Damaged and spare parts are in no web pack. Native battles draw them too, and
    // bake_battle3d.py names each after its first set and number.
    for (const [set, rows] of Object.entries(sheets)) for (const [layer, i, hash] of rows)
        if (layer < 4 && i < 256 && !tags.has(`${layer}:${hash}`)) tags.set(`${layer}:${hash}`, `${set.slice(0, 2)}${'GLRF'[layer]}${i}`);
    for (const [set, rows] of Object.entries(sheets)) {
        const hashes = new Map(rows.map(([layer, i, hash]) => [`${layer}:${i}`, hash]));
        const city = set === 'CITY' || set === 'ALIEN', palette = city || set === '35TUBES' ? set : 'TACTICAL';
        for (const [layer, i, hash, state, placed, owner] of rows) {
            // Two parts can share a still picture and play different loops. A frame of a
            // loop belongs to the map part that plays it.
            const tag = city ? `${set} ${i}` : tagOf(set, ...(owner ?? [layer, i])) ?? tags.get(owner ? `${owner[0]}:${hashes.get(owner.join(':'))}` : `${layer}:${hash}`);
            const id = [city ? set : '', layer, hash, palette].join('|');
            const status = state === 'unused' ? 'unused' : named.has(tag) ? 'named' : models.has(tag) ? 'model' : 'guess';
            if (tag) seen.add(tag);
            const entry = found.get(id) ?? {hash, kind: city ? set.toLowerCase() : LAYERS[layer], palette, tag, status, states: new Set(), placed: 0, at: []};
            if (entry.status === 'unused') Object.assign(entry, {status, tag});
            entry.states.add(state);
            entry.placed += placed;
            entry.at.push(`${set}:${LAYERS[layer]}:${i}`);
            found.set(id, entry);
        }
    }
    const pictures = [...found.values()].map(p => ({...p, states: [...p.states]}));
    // A name whose picture no longer exists would otherwise be lost silently.
    for (const tag of named.keys()) if (!seen.has(tag)) pictures.push({tag, kind: 'name', status: 'missing', states: [], placed: 0, at: []});
    return pictures;
}

// Runs of consecutive atlas numbers with consecutive tags, as in props.js.
export function runs(parts, named) {
    const list = Object.values(parts).filter(p => named.has(p[3])).map(p => [p[0], p[3]]).sort((a, b) => a[0]-b[0]), out = [];
    for (const [sprite, tag] of list) {
        const last = out.at(-1), n = Number(tag.slice(3));
        if (last && last.prefix === tag.slice(0, 3) && sprite === last.sprite+last.count && n === last.from+last.count) last.count++;
        else out.push({sprite, prefix: tag.slice(0, 3), from: n, count: 1});
    }
    return out.map(({sprite, prefix, from, count}) => `${sprite}:${prefix}${from}${count > 1 ? `-${from+count-1}` : ''}`).join(' ');
}

function main(args) {
    const data = join(root, 'build/ground-explorer'), json = file => JSON.parse(readFileSync(file));
    const {sets} = json(join(data, 'catalog.json')), {sheets, other, unread} = json(join(root, 'build/pictures.json'));
    const packs = Object.fromEntries(sets.map(({id}) => [id, JSON.parse(gunzipSync(readFileSync(join(data, `${id}.gz`))))]));

    const rows = sets.map(({id}) => [id.slice(0, 2), runs(packs[id].parts, surfaces)]).filter(([, text]) => text);
    if (args.includes('--write')) {
        const file = join(root, 'ground/packed.js'), head = readFileSync(file, 'utf8').split('{')[0];
        writeFileSync(file, `${head}{\n${rows.map(([set, text]) => `    '${set}':'${text}'`).join(',\n')}\n};\n`);
    } else if (JSON.stringify(Object.fromEntries(rows)) !== JSON.stringify(packed)) throw Error('ground/packed.js is out of date. Run this again with --write.');

    // Names like "street" stand for sheets that the City's models paint themselves.
    const named = new Map([...[...surfaces].filter(([, {main}]) => main), ...[...cityPictures].filter(([id]) => Number(id)).map(([id, picture]) => [`CITY ${id}`, picture])]);
    const pictures = report(sheets, (set, layer, i) => packs[set]?.parts[layer*256+i]?.[3], named, props);
    writeFileSync(join(root, 'build/surfaces.json'), JSON.stringify(pictures));
    const kinds = [...LAYERS, 'city', 'alien', 'name'], states = ['named', 'model', 'guess', 'missing', 'unused'], table = {};
    for (const kind of kinds) {
        const some = pictures.filter(p => p.kind === kind);
        table[kind] = Object.fromEntries(states.map(s => [s, some.filter(p => p.status === s).length]));
        table[kind]['placements named'] = `${(100*some.filter(p => p.status === 'named' || p.status === 'model').reduce((n, p) => n+p.placed, 0)/Math.max(1, some.reduce((n, p) => n+p.placed, 0))).toFixed(1)}%`;
    }
    console.table(table);
    console.log(`Unclassified: ${Object.values(other).reduce((a, b) => a+b, 0)} pictures on ${Object.keys(other).length} other sheets, and ${unread.join(', ')}, which has no index.`);
    for (const p of pictures.filter(p => p.status === 'missing')) console.log(`Missing: ${p.tag} has a material but no picture`);

    for (const place of args.filter(a => a.includes('/'))) {
        const [id, key, floor] = place.split('/'), pack = packs[id], {size: [w, h], records} = pack.sectors[key], use = new Map();
        for (const cell of new Uint32Array(new Uint8Array(Buffer.from(records, 'base64')).buffer)) {
            if (Math.floor((cell >>> 10)/(w*h)) !== floor-1) continue;
            const tag = pack.parts[cell & 1023][3];
            use.set(tag, (use.get(tag) ?? 0)+1);
        }
        const open = [...use].filter(([tag]) => !surfaces.has(tag) && !props.has(tag));
        console.log(`${place}: ${use.size-open.length} of ${use.size} pictures have a material${open.map(([tag, n]) => `\n  guessed: ${tag}, placed ${n} times`).join('')}`);
    }
}
if (import.meta.url === pathToFileURL(process.argv[1]).href) main(process.argv.slice(2));
