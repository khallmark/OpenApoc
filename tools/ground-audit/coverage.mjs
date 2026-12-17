// Run against a fresh extraction and a separate pair of baked distributions.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {gunzipSync} from 'node:zlib';

const [viewer, source, full, reduced] = process.argv.slice(2).map(p => resolve(p));
const {prepare} = await import(`${viewer}/ground/model.js`);
const {decode} = await import(`${viewer}/ground/decode.js`);
const packs = `${viewer}/build/ground-explorer`;
const {palette} = JSON.parse(readFileSync(`${packs}/catalog.json`));
const report = JSON.parse(readFileSync(source));

function increment(counts, key) {
    counts[key] = (counts[key] ?? 0) + 1;
}

// Rebuild slots from the checked source records, without calling scene().
function expected(pack, key, parts, counts) {
    const layout = key.startsWith('plan') ? pack.layouts[Number(key.slice(4))] : null;
    const size = layout ? pack.size.map((n,i) => n*pack.chunk[i]) : pack.sectors[key].size;
    const [w,h,d] = size, slots = new Uint16Array(w*h*d*4), occupied = new Uint8Array(w*h*d);
    for (const [sector, dx, dy, dz] of layout ?? [[key,0,0,0]]) {
        const {size:[a,b,c], records} = pack.sectors[sector];
        const [x,y,z] = [dx,dy,dz].map((n,i) => n*pack.chunk[i]);
        assert(x>=0 && y>=0 && z>=0 && x+a<=w && y+b<=h && z+c<=d);
        function place(i) {
            return x+i%a + w*(y+Math.floor(i/a)%b + h*(z+Math.floor(i/(a*b))));
        }
        for (let i=0; i<a*b*c; i++) occupied[place(i)]++;
        for (const r of records) {
            const part = r & 1023, cell = place(r>>>10), slot = cell*4+(part>>8);
            assert(!slots[slot]);
            slots[slot] = part;
            const p = parts[part];
            if (!layout) {
                p.hits++;
                p.first ??= [key,cell%w,Math.floor(cell/w)%h,Math.floor(cell/(w*h))];
            }
        }
    }
    assert(occupied.every(n => n===1), 'gap or overlap');
    // Read the full artwork sequence, not just occupancy. A single CD variant
    // repeats F200 where F204 normally sits. Work bays reuse the same sprites.
    const complete = new Set();
    if (parts[988]?.tag==='25F220') {
        for (let i=3; i<slots.length; i+=4) {
            if (slots[i]!==988 || (i>>2)%w+4>w || Math.floor(i/(4*w))%h+8>h) continue;
            const footprint = Array.from({length:32},(_,j)=>i+4*(j%4+w*Math.floor(j/4)));
            if (footprint.every((s,j)=>slots[s]===988-j || (j===16 && slots[s]===968))) {
                for (const s of footprint) complete.add(s);
            }
        }
    }
    const loose = new Set();
    for (let i=0; i<slots.length; i++) if (slots[i]) {
        const part = slots[i];
        if (!complete.has(i) && pack.meshes[pack.parts[part][1]].loose!==undefined) loose.add(i);
        increment(counts,loose.has(i) ? 'loose' : parts[part].route);
    }
    const lifts = pack.tube === undefined ? null : liftClaims(slots,w,h,pack);
    return {slots,size,loose,lifts};
}

// A shared shaft keeps its source sprite but moves its draw to the NW corner.
// Index those draws by destination, and still consume each source slot once.
function liftClaims(slots,w,h,pack) {
    const shafts = new Map(), variants = new Map(), floor = 4*w*h;
    const tag = s => pack.parts[slots[s]]?.[3];
    const mesh = s => pack.meshes[pack.parts[slots[s]]?.[1]];
    const field = s => mesh(s)?.field || ['15F60','15F61','15F62','15F64'].includes(tag(s));
    for (let pad=0; pad<slots.length; pad+=4) {
        const cap = pad+3;
        if (mesh(pad)?.onPad !== undefined) {
            if (['06F31','06F32'].includes(tag(cap))) variants.set(pad,mesh(pad).underColumn);
            else if (slots[cap]) variants.set(cap,mesh(pad).onPad);
            const east=pad+5, south=pad+4*w+2;
            if ((pad/4)%w+1<w && mesh(east)?.onPad!==undefined) variants.set(east,mesh(east).onPad);
            if (pad%floor+4*w<floor && mesh(south)?.onPad!==undefined) variants.set(south,mesh(south).onPad);
        }
        if (tag(pad)!=='01G131') continue;
        let gap;
        for (let base=pad+floor; base<slots.length && tag(base)!=='01G131'; base+=floor) {
            const cells = [base,base+4,base+4*w,base+4*w+4];
            const caps = cells.map(c=>c+3).filter(field);
            // Left and right walls live on the cell just inside each far edge
            // and just outside each near edge. Never wrap into the next row.
            const sides = [];
            for (const offset of [0,1]) {
                const left=base+offset*4*w+1, right=base+offset*4+2;
                if (field(left)) sides.push(left);
                if (field(right)) sides.push(right);
                if ((base/4)%w+2<w && field(left+8)) sides.push(left+8);
                if (base%floor+8*w<floor && field(right+8*w)) sides.push(right+8*w);
            }
            if (caps.length<3 && sides.length<8) {
                if (gap || cells.some(c=>slots.subarray(c,c+4).some(Boolean))) break;
                gap=base;
                continue;
            }
            const claims=caps.concat(sides);
            shafts.set(base,claims.shift());
            if (gap) shafts.set(gap,claims.shift());
            gap=undefined;
            for (const s of claims) variants.set(s,pack.joined);
        }
    }
    for (const slot of shafts.values()) variants.set(slot,pack.tube);
    return {shafts,variants};
}

function check(view, {slots,size,loose,lifts}, pack, classic) {
    assert.deepEqual(view.size,size);
    const [w,h,d] = size;
    if (classic) {
        let j=0;
        for (let i=0; i<slots.length; i++) if (slots[i]) {
            const [sprite,,alpha] = pack.parts[slots[i]], cell = i>>2;
            assert(view.classic[j++]===cell%w && view.classic[j++]===Math.floor(cell/w)%h &&
                view.classic[j++]===Math.floor(cell/(w*h)) && view.classic[j++]===sprite*8+alpha*4+(i&3),
                `sprite mismatch ${view.key} slot ${i}`);
        }
        assert.equal(j,view.classic.length);
    }
    const left = slots.slice(), data = view.instances;
    for (const batch of view.batches) {
        let j = batch.offset/2;
        for (let i=0; i<batch.copies; i++) {
            const x=data[j++], y=data[j++], z=data[j++], code=data[j++];
            const base = ((z*h+y)*w+x)*4;
            const shaft = batch.effect==='shaft';
            const slot = shaft ? lifts.shafts.get(base) : base+(code&3);
            assert(x<w && y<h && z<d && z===batch.z && left[slot], `unexpected or duplicate ${view.key} ${slot}`);
            assert.equal(slot&3,code&3);
            const [sprite,index,alpha] = pack.parts[left[slot]];
            const model = loose.has(slot) ? pack.meshes[index].loose : index;
            const mesh = pack.meshes[lifts?.variants.get(slot) ?? model];
            assert(mesh.start===batch.start && mesh.count===batch.count, `wrong mesh ${view.key} ${slot}`);
            assert.equal(batch.effect,mesh.effect);
            assert.equal(Boolean(batch.glass),Boolean(mesh.glass));
            const cutout = alpha || mesh.field === true;
            assert.equal(code>>2,mesh.texture ? mesh.texture.sprite*2 : sprite*2+Number(cutout));
            left[slot]=0;
        }
    }
    assert(!left.some(Boolean), `missing geometry claim ${view.key}`);
}

for (const [id,row] of Object.entries(report)) {
    const pack = JSON.parse(gunzipSync(readFileSync(`${packs}/${id}.gz`)));
    const {vertices,atlas,rotor} = prepare(pack,palette);
    const parts = row.parts = {};
    for (const [key,[sprite,index,alpha,tag]] of Object.entries(pack.parts)) {
        const mesh = pack.meshes[index];
        const route = mesh.texture ? 'vehicle' : index>=pack.shapes.length ? 'detail' : row.routes[key];
        assert.equal(!mesh.count,route==='plane',`${id} ${tag}`);
        parts[key] = {tag,sprite,alpha,route,triangles:mesh.count/3,hits:0};
    }
    delete row.routes;
    row.source = {};
    row.assembled = {};
    const keys = Object.keys(pack.sectors).filter(k=>!k.startsWith('cap'));
    const plans = pack.layouts.map((_,i)=>`plan${i}`);
    row.layouts = plans.length;
    const bins = [full,reduced].map((dir,i)=>{
        const bytes = gunzipSync(readFileSync(`${dir}/ground-${id.slice(0,2)}.bin`));
        const bin = decode(bytes.buffer.slice(bytes.byteOffset,bytes.byteOffset+bytes.length));
        assert.equal(bin.set.id,id);
        assert.deepEqual(bin.rotor,rotor);
        assert.deepEqual(bin.vertices,vertices);
        if (!i) assert.deepEqual(bin.atlas,atlas);
        assert.deepEqual(bin.views.map(v=>v.key).sort(),[...plans,...(keys.length>1 ? keys : [])].sort());
        return new Map(bin.views.map(v=>[v.key,v]));
    });
    for (const key of [...keys,...plans]) {
        const ref = expected(pack,key,parts,key.startsWith('plan') ? row.assembled : row.source);
        bins.forEach((views,i)=>check(views.get(key) ?? views.get('plan0'),ref,pack,!i));
    }
}
console.log(JSON.stringify(report));
