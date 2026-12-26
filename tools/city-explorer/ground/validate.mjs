// Run after assemble.py. No game data or pre-rendered fixtures live in Git.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {isDeepStrictEqual} from 'node:util';
import {gunzipSync} from 'node:zlib';
import {prepare, scene} from './model.js';
import {chairPose, chairRuns, placeChair} from './chairs.js';
import {allModels, bindings, bodyOf, copyOf, families, fittedModel, fixtures, inks, objects, piecesOf, propModels, shapeOf, styles, wholes} from './props.js';
import {groups, kinds} from './props/enhanced/index.js';
import {place} from './shapes.js';
import {loadModels} from './library.js';
import {lampSprites} from './lamps.js';
import {damagedInstances, liftSpans, rearFinishes, windowSprites} from './renderer.js';
import {stage, sample as battleFrame} from './battle.js';
import {armourMesh} from './effects.js';

const root = new URL('../build/ground-explorer/', import.meta.url);
await loadModels(allModels(),inks,{pictures:false,
    get:id=>new Uint8Array(readFileSync(new URL(`../models/glb/${id}.glb`,import.meta.url))).buffer});
const {sets, palette} = JSON.parse(readFileSync(new URL('catalog.json', root)));
assert.equal(sets.length, 48);
assert.equal(palette.length, 768);

function checkShafts(map,vertices,label) {
    const spans=liftSpans(map);
    const panels=map.batches.filter(b=>b.field && b.effect!=='shaft');
    for (const {z,top,offset,copies} of spans) for (let n=0;n<copies;n++) {
        const i=offset/2+4*n, x=map.instances[i], y=map.instances[i+1];
        // Adjacent pads can share a boundary. Each must cover the full
        // circle on its own, with no overlapping faces or interior walls.
        const sides=new Set();
        for (const b of panels) {
            if (b.z<z || b.z>=top) continue;
            for (let j=b.offset/2;j<b.offset/2+4*b.copies;j+=4) {
                const dx=map.instances[j]-x, dy=map.instances[j+1]-y;
                const kind=map.instances[j+3]&3;
                if (dx<0 || dx>(kind===1?2:1) || dy<0 || dy>(kind===2?2:1)) continue;
                assert.equal(kind,3,`${label}: stray wall on shaft at ${x},${y},${b.z}`);
                assert.equal(b.z,z,`${label}: stray field inside shaft at ${x},${y},${b.z}`);
                for (let k=b.start*8;k<(b.start+b.count)*8;k+=48) {
                    if (vertices[k+6]!==-251) continue;
                    const a=Math.atan2(vertices[k+4],vertices[k+3]);
                    const side=Math.floor(a*24/Math.PI);
                    assert(!sides.has(side),`${label}: duplicate cone face at ${x},${y},${z}`);
                    sides.add(side);
                }
            }
        }
        assert.equal(sides.size,48,`${label}: incomplete cone at ${x},${y},${z}`);
    }
    const sections=map.batches.filter(b=>b.effect==='shaft').reduce((n,b)=>n+b.copies,0);
    assert.equal(spans.reduce((n,s)=>n+(s.top-s.z-1)*s.copies,0),sections,`${label} disconnected beam`);
    return spans;
}

// Two separated posts in one mask: the short one's reverse side must not
// project from the tip of the long one when looking into the room.
const posts = Buffer.alloc(24*24*20/8);
posts[0] = 0b00000111;
posts[3*7] = 0b11110000;
const sample = {shapes: [posts.toString('base64')], parts: {}, sectors: {}, art: Buffer.alloc(49*65, 1).toString('base64')};
const {vertices: faces} = prepare(sample, palette);
const backs = [];
for (let i = 0; i < faces.length; i += 48) {
    if (faces[i+3] === -1) backs.push([faces[i+1], faces[i+6], faces[i+7]]);
}
assert.deepEqual(backs, [[0, 27, 41.5], [7, 25, 47.5]]);

// A sloped plate checks winding, unit normals and the packed paint channel
// shared with the held item's shader. Positions already use Ground z units.
const plate = armourMesh({
    update(pose, triangle) { triangle([1,2,3], [3,2,3], [1,5,7], 0x33ccff); },
    dispose() {}
});
const finish = [0,-.8,.6, .2,.8,1,0];
assert.deepEqual(plate, [1,2,3,...finish, 3,2,3,...finish, 1,5,7,...finish]);

// Rails, panels and plain walls can share a mask. Only matching artwork
// gets the continuous handrail, and changing the model must preserve Sprites.
const wall = {
    shapes: [posts.toString('base64')], sectors: {},
    parts: {264:[0,0,false,'02L8'], 265:[1,0,false,'02L8'], 266:[2,0,false,'01L1'], 267:[3,0,false,'01L6']},
    art: Buffer.alloc(4*49*65, 1).toString('base64'),
};
const {vertices: rails} = prepare(wall,palette);
assert.deepEqual(Object.values(wall.parts).map(([sprite,shape]) => [sprite,shape]), [[0,1],[1,1],[2,2],[3,0]]);
const rail = wall.meshes[1];
let continuous = false;
for (let i = rail.start*8; i < (rail.start+rail.count)*8; i+=48) {
    const ys = Array.from({length:6}, (_,j) => rails[i+8*j+1]);
    if (rails[i+5]===1 && rails[i+2]===10 && Math.min(...ys)===0 && Math.max(...ys)===24) continuous = true;
}
assert(continuous, 'missing full-length handrail');

// Check the baked indices against the source art tags, including reused
// sprites that have different indices in another building.
const panes = new Set([
    '01L71','01L72','01R55','01R56','03L1','03L2','03R1','03R2',
    '04L21','04L33','04R22','04R23','05L14','05R14','07L32','07R33',
    '10L16','10R16','12L28','12R26','15L78','15L80','15R61','15R63',
    '20L19','20R19','20L30','20L31','20R30','20R31','26L31','26R33',
    '32L19','32R17','35L21','35R21'
]);
const chairTags=new Set(Object.values(chairRuns).flat().flatMap(run=>run.slice(1)));
assert.equal(chairTags.size,37);
const propTags=new Set([...chairTags,...families.flatMap(f=>Object.keys(f.tags))]);
assert.equal(propTags.size,37+families.reduce((n,f)=>n+Object.keys(f.tags).length,0),'a tag has two models');
assert.equal(propTags.size,415);
// `over` is how far a kind may reach past the sides of its tile.
function checkVertices(data,tag,bottom=0,over=0) {
    for (let i=0;i<data.length;i+=8) {
        const [x,y,z,u,v,w,ink,row]=data.slice(i,i+8);
        assert(x>=-over && x<=24+over && y>=-over && y<=24+over && z>=bottom && z<20,`${tag}: outside its cell at ${[x,y,z]}`);
        assert(Math.abs(Math.hypot(u,v,w)-1)<1e-5,`${tag}: bad normal`);
        assert(ink<0 ? -ink in inks : ink<49 && row>=0 && row<65,`${tag}: unknown ink ${-ink}`);
    }
}
// Undo each copy's yaw and position. What is left must be one chair.
let referenceChair;
for (const tag of chairTags) {
    const mesh=[], points=[];
    placeChair(mesh,tag);
    checkVertices(mesh,tag,2);
    const yaw=Math.atan2(mesh[9]-mesh[1],mesh[8]-mesh[0]);
    const c=Math.cos(yaw), s=Math.sin(yaw);
    for (let i=0;i<mesh.length;i+=8) {
        const x=mesh[i]-mesh[0], y=mesh[i+1]-mesh[1];
        points.push(c*x+s*y,c*y-s*x,mesh[i+2]);
    }
    referenceChair ??= points;
    assert.equal(points.length,referenceChair.length,tag);
    assert(points.every((v,i)=>Math.abs(v-referenceChair[i])<1e-5),`${tag}: different chair geometry`);
}
// Copies move, turn and recolor a shared shape, so only their poses can be wrong.
for (const family of families) for (const tag of Object.keys(family.tags)) {
    const parts=place(shapeOf(copyOf(tag)),copyOf(tag));
    assert.equal(parts[0].motion,null,tag);
    for (const {data,motion} of parts) {
        assert(data.length && data.length%24===0,`${tag}: empty part`);
        if (motion) assert(['spin','screen','lamp','beam'].includes(motion.kind),tag);
        checkVertices(data,tag,0,kinds.get(family.name)?.over);
    }
}
// `more` is set when the object goes on in the storey above, or is cut off there.
// `rises` counts the storeys it stands into above its tile.
function checkEnhanced(parts,tag,more=false,over=0,rises=0) {
    const top=20*(1+rises);
    for (const {data} of parts) for (let i=0;i<data.length;i+=8) {
        const [x,y,z,,,,look,packed]=data.slice(i,i+8);
        assert(x>=-over && x<=24+over && y>=-over && y<=24+over && z>=0 && (z<top || more && z===top),`${tag}: enhanced copy outside its cell at ${[x,y,z]}`);
        assert(packed>=128 && packed<2**22+128 && Math.abs(look)<2**22,`${tag}: bad enhanced surface`);
        assert(look>0 || (-look&255) in inks,`${tag}: unknown enhanced ink ${-look&255}`);
    }
}
// The enhanced set keeps every tag inside the same cell, and every moving part. A
// library model joins its screens into one part, and its lamps into another.
for (const tag of propTags) {
    const plain=styles.vanilla(tag), rich=styles.enhanced(tag);
    const [want,have]=[plain,rich].map(parts=>parts.map(p=>p.motion?.kind));
    assert.deepEqual(have,fittedModel(tag) ? [...new Set(want)] : want,`${tag}: enhanced parts differ`);
    checkEnhanced(rich,tag,false,kinds.get(copyOf(tag)?.family.name)?.over);
}
// Objects cut from one body: the pieces put back together have the surface of
// the body, so no face is lost, doubled or left hanging out of the tiles.
// A kind may say how much of it lies where the maps have no tile to draw it.
const large=[...kinds.values()].filter(k=>k.copies), objectTags=new Set(objects.flatMap(o=>o.tiles.flatMap(t=>t.tags)));
assert.equal(large.length,groups.flatMap(g=>g.kinds).length,'two objects share a name');
const surface=triangles=>triangles.reduce((sum,[a,b,c])=>{
    const u=[0,1,2].map(k=>(b[k]-a[k])*(k===2 ? 1.633 : 1)), v=[0,1,2].map(k=>(c[k]-a[k])*(k===2 ? 1.633 : 1));
    return sum+Math.hypot(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])/2;
},0);
// The cell would cut off whatever a library model sticks out of it.
for (const tag of propTags) if (fittedModel(tag)) {
    const kind=kinds.get(copyOf(tag)?.family.name ?? 'Cantilever chair'), pose=copyOf(tag) ?? chairPose(tag);
    const {faces}=bodyOf({...pose,model:fittedModel(tag),family:kind,span:[1,1,1]}), {over=0}=kind;
    for (const {corners} of faces) for (const {at:[x,y,z]} of corners)
        assert(x>=-over && x<=24+over && y>=-over && y<=24+over && z>=0 && z<20,`${tag}: ${fittedModel(tag)} outside its cell at ${[x,y,z]}`);
}
for (const object of objects) {
    const {family:{name,trim=0,over=0},tiles}=object;
    assert(!over || tiles.length===1,`${name}: only an object of one tile can lie over its edge`);
    assert(tiles.some(t=>!t.optional),`${name}: every tile is optional`);
    assert.equal(new Set(tiles.map(t=>t.origin.join())).size,tiles.length,`${name}: two sprites in one tile`);
    for (const k of [0,1,2]) assert.equal(Math.min(...tiles.map(t=>t.origin[k])),0,`${name}: offsets must start at 0`);
    let pieces=0;
    for (const [i,parts] of piecesOf(object).entries()) {
        const {tag,tags,origin:[x,y,z]}=tiles[i];
        for (const t of tags) assert(!propTags.has(t),`${t}: also a shared prop`);
        const {tile,size=object.family.size}=object, above=tile && size && tile[2]+z+1<size[2];
        checkEnhanced(parts,tag,trim>0 || above || tiles.some(({origin:c})=>c[0]===x && c[1]===y && c[2]===z+1),over,z+1===object.span[2] ? object.rises : 0);
        for (const {data} of parts) pieces+=surface(Array.from({length:data.length/24},(_,f)=>[0,8,16].map(j=>data.slice(f*24+j,f*24+j+3))));
    }
    const {family}=object, scale=object.scale ?? 1;
    const drawn=family.build ? surface(shapeOf(object,'enhanced').flatMap(p=>p.faces.map(f=>f.points)))*scale*scale : 0;
    const model=object.model ? surface(bodyOf(object).faces.map(f=>f.corners.map(c=>c.at))) : 0, body=drawn+model;
    assert(pieces/body<1+1e-6 && pieces/body>1-trim-1e-6,`${name}: the pieces cover ${pieces/body} of the body`);
}
const placedObjects={}, loose={};
let props=0;
// Every ramp and hill, by the edge it climbs to, read from the original art.
// The upper half of each climb is listed second.
const ramps={
    '08PORT':{'y-':[[74,84,127],[76,86,128]],'x-':[[125],[126]],'x+':[[78,88,132],[77,87,131]],'y+':[[130],[129]]},
    '12SHOPS':{'y-':[[50],[51]],'x-':[[52],[53]],'y+':[[55],[54]],'x+':[[57],[56]]},
    '27CONSTR':{'y-':[[135],[136]],'x-':[[134],[133]],'y+':[[130],[129]],'x+':[[131],[132]]},
    '35TUBES':{'y-':[[21],[22]],'x-':[[24,44],[26]],'y+':[[28],[27]],'x+':[[41],[]]},
};
// Climbs away from the original camera, and the ramp of the same kind that
// faces it. Port and People Tubes each hold several kinds.
const paintedBy={'08F77':'08F76','08F78':'08F74','08F87':'08F86','08F88':'08F84','08F129':'08F126',
    '08F130':'08F125','08F131':'08F128','08F132':'08F127','35F27':'35F26','35F28':'35F24','35F41':'35F44'};
const brass=new Set([18,94,95,114,116,119,137,143,148,171,175]);
let sectors = 0, layouts = 0, total = 0, decals = 0, detailed = 0, parts = 0, pads = 0;
for (const {id, count} of sets) {
    const pack = JSON.parse(gunzipSync(readFileSync(new URL(`${id}.gz`, root))));
    const windows = Object.values(pack.parts).filter(part=>panes.has(part[3])).map(part=>part[0]);
    assert.deepEqual(windowSprites[id] ?? [], windows, `window art: ${id}`);
    const {vertices, atlas, rotor, finishes, tops} = prepare(pack, palette);
    const swapped=propModels({set:{id},vertices,atlas});
    const sprites=new Map(Object.values(pack.parts).filter(p=>propTags.has(p[3])).map(p=>[p[0],p[3]]));
    assert.deepEqual(bindings(id.slice(0,2)),[...sprites].sort((a,b)=>a[0]-b[0]),`prop bindings: ${id}`);
    const own=new Map(Object.values(pack.parts).filter(p=>objectTags.has(p[3])).map(p=>[p[0],p[3]]));
    assert.deepEqual(bindings(id.slice(0,2),'enhanced'),[...sprites,...own].sort((a,b)=>a[0]-b[0]),`object bindings: ${id}`);
    if (own.size) {
        const rich=propModels({set:{id},vertices,atlas},'enhanced'), fixed=lampSprites(id);
        // Every slot of a large object, with whether it is drawn as a new model.
        const drawnNew=(map,shown)=>new Map(shown.batches.flatMap(b=>Array.from({length:b.copies},(_,n)=>b.offset/8+n)
            .filter(s=>(map.instances[4*s+3]&3)===3 && own.has(map.instances[4*s+3]>>3)).map(s=>[s,b.start*8>=vertices.length])));
        const broken=new Set();
        for (const key of Object.keys(pack.sectors).filter(k=>!k.startsWith('cap'))) {
            const map=scene(pack,key), shown=rich.scene(map), slots=drawnNew(map,shown), whole=wholes(map,own), tagAt=s=>own.get(map.instances[4*s+3]>>3);
            // A traced lamp counted here would take light from the props beside it.
            for (const {cell} of shown.glows) assert(!fixed.has(map.instances[cell+3]>>3),`${id} ${key}: a traced lamp also lights the room as a prop`);
            for (const [s,fresh] of slots) {
                assert.equal(fresh,whole.has(s),`${id} ${key}: ${tagAt(s)} drawn with the wrong model`);
                if (!fresh) loose[tagAt(s)]=(loose[tagAt(s)] ?? 0)+1;
            }
            for (const {object,tile} of whole.values())
                if (tile===object.tiles.findIndex(t=>!t.optional)) placedObjects[object.family.name]=(placedObjects[object.family.name] ?? 0)+1;
            // A lamp hangs on its wall once, and the wall is still drawn behind it.
            const slotsOf=list=>list.flatMap(b=>Array.from({length:b.copies},(_,n)=>b.offset/8+n)).sort((a,b)=>a-b);
            const hung=slotsOf(shown.batches.filter(b=>b.fixture));
            assert.deepEqual(hung,[...Array(map.instances.length/4).keys()].filter(s=>(map.instances[4*s+3]&3)!==3 && fixtures.has(tagAt(s))),`${id} ${key}: fixtures`);
            const kept=new Set(slotsOf(shown.batches.filter(b=>!b.fixture && b.start*8<vertices.length)));
            assert(hung.every(s=>kept.has(s)),`${id} ${key}: a fixture took the place of its wall`);
            for (const s of hung) { const {name}=fixtures.get(tagAt(s)).family; placedObjects[name]=(placedObjects[name] ?? 0)+1; }
            // Repeat one tile in place of another: that object goes back to its old shape.
            for (const [s,{object,tile}] of whole) {
                const {optional,tags:allowed}=object.tiles[tile], trial=objects.indexOf(object)+'/'+tile;
                const other=[...own].find(([,tag])=>!allowed.includes(tag) && object.tiles.some(t=>t.tags.includes(tag)));
                if (optional || !other || broken.has(trial)) continue;
                const wrong={...map,instances:map.instances.slice()};
                wrong.instances[4*s+3]=other[0]<<3 | map.instances[4*s+3]&7;
                const after=wholes(wrong,own), count=found=>[...found.values()].filter(f=>f.object===object && f.tile===tile).length;
                assert(count(after)<count(whole),`${id} ${key}: accepted a wrong piece`);
                broken.add(trial);
            }
        }
    }
    assert(vertices.length > 0 && vertices.length % 24 === 0, id);
    if (id==='01SENATE' || id==='15ACPOSH') {
        // Each row is a lower/upper runner pair and its flanking stone steps.
        // Across a double-width flight both edges must have the same finish.
        for (const [axis,sign,...parts] of [[1,-1,100,102,111,113],[0,-1,103,105,115,117],
                                            [1,1,107,106,121,119],[0,1,109,108,124,123]]) {
            for (const [i,n] of parts.entries()) {
                const stone=i>=2, base=i%2 ? 10 : 0;
                const tag=stone && id==='15ACPOSH' ? `15F${n+100}` : `01F${n}`;
                const [,model]=Object.values(pack.parts).find(p=>p[3]===tag);
                const {start,count}=pack.meshes[model];
                const treads=new Set();
                for (let j=start*8;j<(start+count)*8;j+=8) {
                    const z=vertices[j+2], edge=vertices[j+1-axis];
                    if (vertices[j+5]!==1 || (edge!==0 && edge!==24)) continue;
                    assert.equal(vertices[j+6],stone ? -18 : -163,`${id} ${tag}: backing on tread`);
                    const run=sign>0 ? vertices[j+axis] : 24-vertices[j+axis];
                    treads.add(`${edge}:${z}:${Math.round(run*5/24)}`);
                }
                for (const edge of [0,24]) for (let step=1;step<=5;step++) {
                    for (const x of [step-1,step])
                        assert(treads.has(`${edge}:${base+2*step}:${x}`),`${tag}: misaligned step ${step}`);
                }
            }
        }
    }
    // Sides the original never drew: a plain wall may borrow the paint of
    // another plain wall on the same axis. Doors and windows keep their own.
    const drawn=new Map(Object.values(pack.parts).map(([sprite,,,tag,door])=>[sprite,{tag,door}]));
    for (const key of [...Object.keys(pack.sectors).filter(k=>!k.startsWith('cap')).slice(0,3),'plan0']) {
        const map=scene(pack,key), rear=rearFinishes(map,finishes,windowSprites[id],tops);
        assert.equal(rear.length,map.instances.length/4);
        const plain=new Set(finishes), used=new Set();
        rear.forEach((back,i)=>{
            const own=map.instances[4*i+3]>>3, kind=map.instances[4*i+3]&3;
            if (kind===3) assert.equal(back,plain.has(own) ? 65535 : tops.includes(own) ? 65534 : own,`${id} ${key}: object`);
            if (kind===0 || kind===3 || back===own) return;
            assert(plain.has(own) && plain.has(back) && !drawn.get(own).door && !drawn.get(back).door,`${id} ${key}: ${own} took ${back}`);
            assert.equal(drawn.get(back).tag[2],'LR'[kind-1]);
            assert(!windowSprites[id]?.includes(own),'window lost its rear');
            used.add(back);
        });
        // Older packs carry no finishes, so nothing about them changes.
        rearFinishes(map,[]).forEach((back,i)=>{
            const c=map.instances[4*i+3];
            assert.equal(back,(c&3)===3 ? 65535 : c>>3);
        });
        if (id==='28SLUMS' && key==='01') assert(used.size>0,'no rear brick');
    }
    function backs(key,kind,x,y,z) {
        const map=scene(pack,key), rear=rearFinishes(map,finishes,windowSprites[id],tops);
        const found=[...rear].filter((_,i)=>{
            const [a,b,c,cell]=map.instances.subarray(4*i,4*i+4);
            return (cell&3)===kind && a>=x[0] && a<=x[1] && b>=y[0] && b<=y[1] && (z<0 || c===z);
        }).map(back=>drawn.get(back).tag);
        assert(found.length>0,`${id} ${key}: no such wall`);
        return found;
    }
    // This room has no ceiling, but it is still a room.
    if (id==='06OFFICE') assert.deepEqual(backs('plan0',2,[37,37],[32,32],2),['06R29']);
    // This building runs off the map, but its whole rear is brick.
    if (id==='28SLUMS') for (const tag of backs('04',1,[2,2],[0,49],-1)) {
        assert(['28L23','28L44','28L46','28L48','28L98'].includes(tag),`rear shows ${tag}`);
    }
    // Only the ends of this wall have other walls beyond them on three sides.
    if (id==='21APPL') for (const tag of [0,1].flatMap(z=>backs('plan0',1,[24,24],[68,81],z))) {
        assert(['21L25','21L26'].includes(tag),`rear shows a band of ${tag}`);
    }
    // Both walls face a room across an open floor. Tiles that miss it match.
    if (id==='21APPL') for (const x of [[25,38],[42,55]]) {
        assert.equal(new Set(backs('plan0',2,x,[41,41],2)).size,1,'rear changes finish');
    }
    // The recesses in this facade are open to the sky, so they match the front.
    if (id==='07CORPHQ') for (const x of [[8,10],[15,18],[23,24]]) {
        for (const tag of backs('plan0',2,x,[2,2],5)) assert.equal(tag,'01R31','recess lost its front');
    }
    // Two stairwells behind this wall are gaps in the roof, not open air.
    if (id==='10ASTRO') for (const tag of backs('plan0',1,[64,64],[0,49],0)) {
        assert(['10L5','10L6','10L47','10L51'].includes(tag),`rear shows ${tag}`);
    }
    // This staircase reaches the top of its wall along one edge only.
    if (id==='01SENATE') assert(tops.some(sprite=>drawn.get(sprite).tag==='01F102'),'wall shows through the stairs');
    // Walls and floors drawn as a checkerboard are see-through in the game.
    const sheets=Buffer.from(pack.art,'base64');
    for (const [sprite,model,,tag] of Object.values(pack.parts)) {
        if (tag[2]==='F') continue;
        const image=sheets.subarray(sprite*3185,(sprite+1)*3185);
        let inked=0, dots=0;
        for (let y=1;y<64;y++) for (let x=1;x<48;x++) {
            const i=y*49+x;
            if (!image[i]) continue;
            inked++;
            if ([1,49].every(d=>!image[i-d] && !image[i+d]) && [48,50].some(d=>image[i-d] || image[i+d])) dots++;
        }
        if (dots>60 && dots>.4*inked) assert(pack.meshes[model].glass,`${id}: ${tag} is see-through in the original`);
    }
    if (id==='40SPAWN') for (const tag of ['40L6','40R6']) {
        const [,model]=Object.values(pack.parts).find(p=>p[3]===tag);
        assert.equal(pack.meshes[model].count,4*36,'nest fence bars');
    }
    const models = pack.meshes.slice(pack.shapes.length);
    assert(models.length > 0, `${id} has no matching scenery`);
    const vehicleParts = { '02POLICE':67, '12SHOPS':32, '23ROBOTS':43, '25FLYER':38 };
    if (id in vehicleParts) assert.equal(models.filter(m=>m.texture?.width>49).length,vehicleParts[id]);
    // Cityclean Two, sector 19: both the short foot and its extension
    // have open X braces on all four sides, absent from the solid mask.
    if (id==='19SEWAGE') for (const tag of ['02F221','02F222']) {
        const [sprite,shape]=Object.values(pack.parts).find(p=>p[3]===tag);
        const {start,count}=pack.meshes[shape];
        // Project the braces into the two 13x25 openings from the DOS audit.
        // Compare with the source sprite before shading or antialiasing.
        const art=Buffer.from(pack.art,'base64');
        const u=i=>24+vertices[i]-vertices[i+1];
        const v=i=>40+(vertices[i]+vertices[i+1])/2-2*vertices[i+2];
        for (const left of [7,28]) {
            let overlap=0, union=0;
            for (let y=14;y<39;y++) for (let x=left;x<left+13;x++) {
                const ink=art[sprite*49*65+y*49+x];
                const bright=ink && palette.slice(3*ink,3*ink+3).reduce((a,b)=>a+b)>3*145;
                const edge=(a,b)=>(u(a)-x-.5)*(v(b)-y-.5)-(v(a)-y-.5)*(u(b)-x-.5);
                let hit=false;
                for (let i=start*8;i<(start+count)*8&&!hit;i+=24) {
                    const sides=[edge(i,i+8),edge(i+8,i+16),edge(i+16,i)];
                    hit=Math.min(...sides)>=0 || Math.max(...sides)<=0;
                }
                if (hit && bright) overlap++;
                if (hit || bright) union++;
            }
            assert(overlap/union>.55,`${tag}: brace at ${left} overlaps ${overlap}/${union}`);
        }
        for (const axis of [0,1]) for (const side of [0,24]) {
            const slopes=new Set();
            for (let i=start*8;i<(start+count)*8;i+=48) {
                if (Math.abs(vertices[i+1-axis]-side)>3) continue;
                for (const j of [i+8,i+40]) {
                    const dx=vertices[j+axis]-vertices[i+axis];
                    if (Math.abs(dx)<18) continue;
                    const slope=(vertices[j+2]-vertices[i+2])/dx;
                    assert(Math.abs(slope)>.5,`${tag}: panel across truss opening`);
                    slopes.add(Math.sign(slope));
                }
            }
            assert.equal(slopes.size,2,`${tag}: missing cross brace on ${axis}/${side}`);
        }
    }
    if (id==='01SENATE') {
        // Rejoin the four independent meshes. Spokes on tile boundaries
        // must share one lamp, with no missing or double-width seam.
        const lamps=new Set(), corners=new Set(), lip=new Set();
        for (let q=0;q<4;q++) {
            const {start,count}=pack.meshes[pack.parts[128+q][1]];
            for (let i=start*8;i<(start+count)*8;i+=8) {
                const x=vertices[i]-(q&1?24:0), y=vertices[i+1]-(q&2?24:0), z=vertices[i+2];
                const r=Math.hypot(x,y), a=Math.atan2(y,x);
                if (z>1.5) assert.equal(vertices[i+7],-1-q,'discontinuous lift finish');
                if (Math.abs(x)===24 && Math.abs(y)===24 && z>2) corners.add(q);
                if (Math.abs(r-19.5)<1e-5 && Math.abs(z-3.6)<1e-5)
                    lip.add((Math.round(a*24/Math.PI)+48)%48);
                if (r>10 && z>3.65 && vertices[i+6]===-216) {
                    assert(Math.abs(r-17.3)<1e-5);
                    lamps.add((Math.round(a*6/Math.PI)+12)%12);
                }
            }
        }
        assert.equal(corners.size,4,'missing square apron');
        assert.equal(lip.size,48,'rim must meet the entire field');
        assert.equal(lamps.size,12,'missing emitter crown');
        // The blades sweep inside the fixed lens bezels at every angle.
        assert(rotor, 'missing lift fan');
        const blades=new Set();
        for (let i=rotor.start*8;i<(rotor.start+rotor.count)*8;i+=8) {
            const x=vertices[i]-24, y=vertices[i+1]-24;
            const r=Math.hypot(x,y);
            assert(r<17.3-2.2,'fan touches a lens');
            if (r>14 && vertices[i+2]>2.7)
                blades.add((Math.round(Math.atan2(y,x)*6/Math.PI)+12)%12);
        }
        assert.deepEqual(blades,lamps,'fan must align with the lamps at rest');
    }
    for (const [,shape,,tag] of Object.values(pack.parts)) {
        const {start,count,glass}=pack.meshes[shape];
        if (id==='15ACPOSH' && panes.has(tag)) assert(glass && count===6,`${tag}: opaque truss wall`);
        if (['03L1','03L2','03R1','03R2'].includes(tag)) {
            assert(glass && count===6, `${tag}: one two-sided pane`);
            for (let i=start*8;i<(start+count)*8;i+=8) {
                const [x,y,z,,,,u,v]=vertices.subarray(i,i+8);
                assert.deepEqual([u,v],[24+x-y,40+(x+y)/2-2*z],`${tag}: shifted checkerboard`);
            }
        }
        if (['22F158','22F159','22F162','22F165','21F13','21F14'].includes(tag)) {
            const top=tag==='22F165'?10:20;
            const lid=[];
            for (let i=start*8;i<(start+count)*8;i+=8) {
                if (vertices[i+5]===1 && vertices[i+2]>top-1 && vertices[i+6]>=0) lid.push(vertices[i+6]);
            }
            assert(Math.max(...lid)-Math.min(...lid)>30,`${tag}: missing lid artwork`);
        }
        if (['01F147','01F148','01F149'].includes(tag)) {
            const axis=tag==='01F148'?0:1, drawers=new Set();
            // Count broad, upright textured quads, excluding handles and trim.
            for (let i=start*8;i<(start+count)*8;i+=48) {
                if (vertices[i+3+axis]!==1 || vertices[i+6]<0) continue;
                const opposite=i+16;
                if (Math.abs(vertices[i+6]-vertices[opposite+6])>10 &&
                    Math.abs(vertices[i+2]-vertices[opposite+2])>3) drawers.add(vertices[i+2]);
            }
            assert.equal(drawers.size,3,`${tag}: missing drawer fronts`);
        }
        if (tag==='01F126') {
            // Both the maskless Senate and the solid Space Port variants
            // must sample the entire diamond from above the lift pad.
            assert(glass && count===6);
            const corners=new Set();
            for (let i=start*8;i<(start+count)*8;i+=8) {
                const [x,y,z,,,nz,u,v]=vertices.subarray(i,i+8);
                assert.deepEqual([z,nz,u,v],[20,1,24+x-y,(x+y)/2]);
                corners.add(`${x},${y}`);
            }
            assert.deepEqual(corners,new Set(['0,0','0,24','24,0','24,24']));
        }
        if (['15F228','20F217','10F1'].includes(tag)) {
            const top=[];
            for (let i=start*8;i<(start+count)*8;i+=8) if (vertices[i+5]===1) top.push(vertices[i+7]);
            assert.equal(Math.min(...top),tag==='10F1'?19:9,`${id} ripple diamond`);
        }
    }
    if (id==='06OFFICE') {
        // Marble and bronze shafts repeat. The gilt halves alternate.
        // Compare the outline at each join, ignoring the cap centers.
        function profile(n,h) {
            const {start,count,effect}=pack.meshes[pack.parts[768+n][1]];
            if (n===31 || n===32) assert.equal(effect,'bronze');
            if (n===39 || n===40) assert.equal(effect,'gilt');
            const ring=new Set();
            for (let i=start*8;i<(start+count)*8;i+=8) {
                if (vertices[i+2]===h && Math.abs(vertices[i+5])<1) ring.add(`${vertices[i]},${vertices[i+1]}`);
            }
            return ring;
        }
        for (const [below,above] of [[24,25],[25,25],[31,32],[32,32],[39,40],[40,39]]) {
            const seam=profile(below,20);
            assert(seam.size>=8);
            assert.deepEqual(profile(above,0),seam,`06F${below}/06F${above}: open pillar seam`);
        }
    }
    if (id==='35TUBES') {
        // A painted pixel in the long smoked wall uses the map's 8-bit
        // palette, not the pink entry at the same index in TACTICAL.PAL.
        const [sprite]=pack.parts[256+21];
        const tile=Buffer.from(pack.art,'base64').subarray(sprite*3185,(sprite+1)*3185);
        const i=tile.indexOf(184);
        assert(i>=0);
        const x=(sprite%32)*64+8+i%49, y=(sprite>>5)*80+16+Math.floor(i/49);
        const p=4*(x+y*atlas.width);
        assert.deepEqual([...atlas.pixels.slice(p,p+4)],[77,71,83,255]);
        for (let n=89;n<=96;n++) {
            const pane=pack.meshes[pack.parts[768+n][1]];
            assert(pane.glass && pane.count===6);
            for (let j=pane.start*8;j<(pane.start+6)*8;j+=8) {
                const step=n-89+vertices[j]/24;
                assert.equal(vertices[j+2],5*Math.min(step,8-step));
            }
        }
    }
    if (id==='15ACPOSH' || id==='18HYDRO') {
        // Match the apartment canopy and both tiers of the greenhouse.
        const joins=id==='15ACPOSH' ? [[31,23],[32,24]] : [[163,144],[164,143]];
        for (const [corner,side] of joins) {
            const edge=(n,x)=>{
                const {start,count,glass}=pack.meshes[pack.parts[768+n][1]];
                assert(glass);
                const points=new Set();
                for (let i=start*8;i<(start+count)*8;i+=8) {
                    if (vertices[i]===x) points.add(`${vertices[i+1]},${vertices[i+2]}`);
                }
                return points;
            };
            const rim=edge(corner,24);
            assert(rim.size>2);
            assert.deepEqual(rim,edge(side,0));
        }
    }
    // Reassemble the Power Station cutaway and lid in CD order. Both
    // rims must span the full circle, including all four corner tiles.
    if (id==='32POWER') for (const [first,z] of [[137,20],[210,0]]) {
        const sectors=new Set();
        for (let x=0;x<5;x++) for (let y=0;y<5;y++) {
            const {start,count}=pack.meshes[pack.parts[768+first-5*x-y][1]];
            for (let i=start*8;i<(start+count)*8;i+=8) {
                const u=24*x+vertices[i]-60, v=24*y+vertices[i+1]-60;
                const r=Math.hypot(u,v);
                assert(r<60,`32F${first}: square housing corner`);
                if (vertices[i+2]===z && r>58)
                    sectors.add((Math.round(Math.atan2(v,u)*24/Math.PI)+48)%48);
            }
        }
        assert.equal(sectors.size,48,`32F${first}: incomplete fan rim`);
    }
    // A mirrored pose must not turn the crown inside out. The renderer
    // culls downward-facing surfaces when inspecting a floor from above.
    if (id==='23ROBOTS') for (const n of [64,65,66,67]) {
        const {start,count}=pack.meshes[pack.parts[768+n][1]];
        for (let i=start*8;i<(start+count)*8;i+=8) {
            if (vertices[i+2]===20) assert(vertices[i+5]>0, `23F${n}: inverted robot crown`);
        }
    }
    // Sector 11 repeats the rear generator sections. Sector 01 uses
    // middle sections instead. Both must meet the same front rim.
    if (id==='23ROBOTS') {
        function rim(n,y) {
            const {start,count}=pack.meshes[pack.parts[768+n][1]];
            const points=new Set();
            for (let i=start*8;i<(start+count)*8;i+=8) {
                if (vertices[i+1]===y) points.add(`${vertices[i]},${vertices[i+2]}`);
            }
            return points;
        }
        for (const front of [76,79]) {
            const join=rim(front,0);
            assert(join.size>2);
            for (const section of [front+1,front+2]) {
                assert.deepEqual(rim(section,24),join);
                const back=rim(section,0);
                for (const point of join) assert(back.has(point),`23F${section}: open generator seam`);
            }
        }
    }
    // Both viewers draw the solid Offices floors with the first mesh, which
    // has to be the full slab.
    if (id==='06OFFICE') {
        const slab=[0,1,2].map(k=>new Set(Array.from({length:36},(_,i)=>vertices[8*i+k])));
        assert.deepEqual(slab,[new Set([0,24]),new Set([0,24]),new Set([0,2])],'06OFFICE: the first mesh is not the floor slab');
        assert(pack.meshes.some(m=>m.start===0 && m.count===36),'06OFFICE: the first mesh is not a plain box');
    }
    // Each two-cell Office bench must meet its other half with the same
    // seat and backrest section. 11+12 stand 0.5 units back to match art.
    if (id==='06OFFICE') for (const [a,b,axis,at] of [[11,12,1,23.5],[13,14,1,24],[15,16,0,24]]) {
        const edge=(n,at)=>{
            const {start,count}=pack.meshes[pack.parts[768+n][1]];
            const points=new Set();
            for (let i=start*8;i<(start+count)*8;i+=8) {
                if (vertices[i+axis]===at) points.add(`${vertices[i+1-axis]},${vertices[i+2]}`);
            }
            return points;
        };
        const join=edge(a,at);
        assert(join.size>2);
        assert.deepEqual(edge(b,at-24),join,`06F${a}: open bench seam`);
    }
    parts += Object.values(pack.parts).filter(([,index]) => index>=pack.shapes.length).length;
    // The Church reuses the Office bench art, so find it by tag.
    const backBench=new Set(Object.values(pack.parts).filter(p=>p[3]==='06F11' || p[3]==='06F12').map(p=>pack.meshes[p[1]].start));
    for (const {start,count,texture,field,effect} of models) {
        const {width,height,sprite}=texture ?? {width:49,height:65};
        assert.equal(count % (texture ? 3 : 6),0);
        if (texture) {
            assert((sprite%32)*64+width+15<=atlas.width);
            assert(8+(sprite>>5)*80+height+15<=atlas.height);
        }
        for (let i=start*8; i<(start+count)*8; i+=8) {
            const [x,y,z,nx,ny,nz,u,v] = vertices.subarray(i,i+8);
            // Wall slots on the positive edges of a landing slope into
            // the preceding cell, ending on the circular rim at z=3.6.
            if (effect==='shaft') {
                assert(z===0 || z===20);
                assert(Math.abs(Math.hypot(x-24,y-24)-24)<1e-5);
                assert((x-24)*nx+(y-24)*ny>0 && nz===0 && u===-251);
            } else if (field && u===-251 && (x<0 || y<0)) {
                assert(z===20 || Math.abs(z-3.6)<1e-5);
                assert(Math.min(x,y)>= (z===20 ? -7.03 : -10.22));
                if (z!==20) assert(Math.min(x,y)<=-4.5);
                assert(Math.max(x,y)>=0 && Math.max(x,y)<=24);
            } else {
                const low=backBench.has(start) ? -.5 : 0;
                assert(x>=low && x<=24 && y>=low && y<=24 && z>=0 && z<=20, `${id} outside tile: ${x},${y},${z}`);
            }
            if (u<0) {
                assert(!texture && Number.isInteger(u) && u>=-255 && Number.isInteger(v) && v>=-4 && v<=1, `${id} invalid swatch`);
                const pixel=(-8*u+4)*4;
                assert.deepEqual([...atlas.pixels.slice(pixel,pixel+4)],[...palette.slice(-3*u,-3*u+3),255]);
            } else assert(u<=width-1 && v>=0 && v<=height-1, `${id} outside sprite`);
            assert(Math.abs(Math.hypot(nx,ny,nz)-1)<1e-5, `${id} bad normal`);
        }
    }
    assert.equal(atlas.pixels.length, atlas.width * atlas.height * 4);
    const keys = Object.keys(pack.sectors).filter(k => !k.startsWith('cap'));
    assert.equal(keys.length, count, id);
    if (id === '05RESCUE') assert(!keys.includes('04') && keys.includes('05'));
    if (id === '37BASE') assert.equal(pack.layouts.length, 16);
    if (id==='07CORPHQ' || /^5[1-8]UFO/.test(id)) {
        const byTag=new Map(Object.values(pack.parts).map(p=>[p[3],pack.meshes[p[1]]]));
        const hill=tag=>id==='07CORPHQ' ? /^07F(159|16\d|17[0-4]|17[89]|18[0-5])$/.test(tag) : /^51F(119|1[23]\d|14[0-2])$/.test(tag);
        const corners=new Map();
        for (const [tag,{start,count,texture}] of byTag) if (hill(tag)) {
            const top=[0,0,0,0];
            for (let i=start*8;i<(start+count)*8;i+=8) {
                const [x,y,z]=vertices.subarray(i,i+3);
                if (x%24===0 && y%24===0) top[x/24+y/12]=Math.max(top[x/24+y/12],z);
            }
            assert(top.every(z=>z===2 || z===12) || top.every(z=>z===12 || z===20),`${tag}: slope does not span its half level: ${top}`);
            // Ground facing away from the original camera needs a borrowed sprite.
            if (Math.max(top[0],top[1],top[2])<top[3]) assert.equal(texture?.height,130,`${tag}: no paint for its far side`);
            corners.set(texture?.sprite ?? Object.values(pack.parts).find(p=>p[3]===tag)[0],top);
        }
        assert.equal(corners.size,{'56UFO6':12,'57UFO7':21}[id] ?? 24,`${id}: hill tiles`);
        const gaps=[];
        for (const key of keys) {
            const {instances}=scene(pack,key), placed=new Map();
            for (let i=0;i<instances.length;i+=4) {
                const [x,y,z,w]=instances.subarray(i,i+4), top=corners.get(w>>3);
                if (top) placed.set(`${x},${y},${z}`,top);
            }
            for (const [at,top] of placed) {
                const [x,y,z]=at.split(',').map(Number);
                for (const [dx,dy,mine,theirs] of [[1,0,[1,3],[0,2]],[0,1,[2,3],[0,1]]]) {
                    const other=placed.get(`${x+dx},${y+dy},${z}`);
                    if (other && mine.some((c,n)=>top[c]!==other[theirs[n]])) gaps.push(`${id} ${key} ${at} ${dx ? 'x+' : 'y+'}`);
                }
            }
        }
        // The original maps have the wrong hill tile in these places, listed
        // with the edge that does not meet. Nearly all are out of the original
        // camera's sight, such as the row at y=52 buried along the hull in 51.
        // Any other direction for a tile breaks many more of its edges.
        const known={
            '07CORPHQ':['00 21,6,1 y+','12 4,9,0 y+','14 4,8,0 x+','14 4,8,0 y+'],
            '51UFO1':['01 22,52,0 x+','01 22,52,0 y+','01 28,50,0 x+','01 29,49,0 y+','01 29,50,0 y+','01 33,52,0 x+',
                '01 34,52,0 x+','01 34,52,0 y+','01 35,52,0 x+','01 35,52,0 y+','01 36,52,0 y+',
                '01 39,52,0 x+','01 39,52,0 y+','01 40,52,0 x+','01 40,52,0 y+','01 41,52,0 y+'],
            '57UFO7':['01 21,10,3 x+','01 21,10,3 y+'],
            '58UFO8':['01 10,4,1 x+','01 10,4,1 y+','01 11,5,1 x+','01 13,5,1 x+','01 13,5,1 y+','01 15,57,0 x+',
                '01 5,22,1 x+','01 6,21,1 x+','01 6,22,1 x+','01 6,22,1 y+'],
        };
        assert.deepEqual(gaps.sort(),(known[id] ?? []).map(at=>`${id} ${at}`),`${id}: slopes do not meet`);
    }
    const modelOf=tag=>pack.meshes[Object.values(pack.parts).find(p=>p[3]===tag)[1]];
    const spriteOf=tag=>Object.values(pack.parts).find(p=>p[3]===tag)[0];
    for (const [edge,halves] of Object.entries(ramps[id] ?? {})) for (const [upper,list] of halves.entries()) for (const n of list) {
        const tag=`${id.slice(0,2)}F${n}`, {start,count,texture}=modelOf(tag), ends=[new Set(),new Set()];
        const high=edge[1]==='+' ? 24 : 0, top=new Map();
        for (let i=start*8;i<(start+count)*8;i+=8) {
            const [x,y,z]=vertices.subarray(i,i+3), run=edge[0]==='x' ? x : y;
            if (x%24===0 && y%24===0) top.set(`${x},${y}`,[run,Math.max(top.get(`${x},${y}`)?.[1] ?? 0,z)]);
        }
        for (const [run,z] of top.values()) ends[Number(run===high)].add(z);
        assert.deepEqual(ends,upper ? [new Set([12]),new Set([20])] : [new Set([2]),new Set([12])],`${tag}: not a smooth ramp to ${edge}`);
        // Shade the slope as steep as it looks: a level is 1.633 times as tall as its mask.
        let sloped=0;
        for (let i=start*8;i<(start+count)*8;i+=24) {
            const [nx,ny,nz]=vertices.subarray(i+3,i+6);
            if (nz<.1 || nz>.99) continue;
            sloped++;
            for (const j of [i+8,i+16]) {
                const [dx,dy,dz]=[0,1,2].map(k=>vertices[j+k]-vertices[i+k]);
                assert(Math.abs(nx*dx+ny*dy+1.633*nz*dz)<1e-3,`${tag}: slope lit at the wrong angle`);
            }
        }
        assert(sloped>0,`${tag}: no sloping surface`);
        if (edge[1]==='+') assert.equal(texture?.height,130,`${tag}: no paint for its far side`);
    }
    for (const [tag,lender] of Object.entries(paintedBy)) if (tag.startsWith(id.slice(0,2))) {
        const {sprite}=modelOf(tag).texture, from=spriteOf(lender);
        const pixel=(s,u,v)=>4*((s%32)*64+8+u+((s>>5)*80+16+v)*atlas.width);
        for (let v=0;v<65;v++) for (let u=0;u<49;u++) {
            const a=pixel(sprite,u,65+v), b=pixel(from,u,v);
            if (atlas.pixels[b+3]) assert.deepEqual(atlas.pixels.slice(a,a+4),atlas.pixels.slice(b,b+4),`${tag}: not painted by ${lender}`);
        }
    }
    assert(models.filter(m=>m.texture?.height===130).length<=32,`${id}: borrowed sprites overflow their row`);
    if (id==='08PORT') {
        // Both rails of a ramp run unbroken from tile to tile and floor to
        // floor, on the brass pixels of the art and clear of the ramp.
        const sheet=Buffer.from(pack.art,'base64');
        const rail=(tag,axis,inset,least=17)=>{
            const {start,count}=modelOf(tag), points=[];
            for (let i=start*8;i<(start+count)*8;i+=8) {
                if (Math.abs(Math.abs(vertices[i+1-axis]-inset)-.9)<1e-3) points.push([vertices[i+axis],vertices[i+2]]);
            }
            assert(points.length>0,`${tag}: missing handrail`);
            const runs=points.map(p=>p[0]), low=Math.min(...runs), high=Math.max(...runs);
            const middle=run=>{
                const heights=points.filter(p=>p[0]===run).map(p=>p[1]);
                return (Math.min(...heights)+Math.max(...heights))/2;
            };
            let on=0;
            for (let k=1;k<20;k++) {
                const run=low+(high-low)*k/20, z=middle(low)+(middle(high)-middle(low))*k/20;
                const [x,y]=axis ? [inset,run] : [run,inset], u=Math.floor(24+x-y), v=Math.floor(40+(x+y)/2-2*z);
                if ([v-1,v,v+1].some(row=>brass.has(sheet[spriteOf(tag)*3185+row*49+u]))) on++;
            }
            assert(on>=least,`${tag}: handrail misses the art at ${19-on} of 19 points`);
            return {at:run=>new Set(points.filter(p=>p[0]===run).map(p=>p[1].toFixed(3))),
                level:z=>new Set(points.filter(p=>Math.abs(p[1]-z)<1e-5).map(p=>p[0].toFixed(3)))};
        };
        const far=[rail('08F74',1,4),rail('08F76',1,4)], back=[rail('08F78',0,4),rail('08F77',0,4)];
        // Behind each far rail, a thin panel in one color of the ramp's own art.
        for (const [tag,axis] of [['08F74',1],['08F76',1],['08F78',0],['08F77',0]]) {
            const {start,count}=modelOf(tag), paint=new Set();
            let area=0;
            for (let i=start*8;i<(start+count)*8;i+=24) {
                const tri=[i,i+8,i+16];
                if (tri.some(j=>Math.abs(vertices[j+1-axis]-3.3)>1e-3)) continue;
                const [[a,b],[c,d],[e,f]]=tri.map(j=>[vertices[j+axis],vertices[j+2]]);
                area+=Math.abs((c-a)*(f-b)-(e-a)*(d-b))/2;
                for (const j of tri) paint.add(`${vertices[j+6]},${vertices[j+7]}`);
            }
            assert(area>90,`${tag}: missing ramp panel`);
            assert.equal(paint.size,1,`${tag}: ramp panel is not one color`);
            const [u,v]=[...paint][0].split(',').map(Math.floor), ink=sheet[spriteOf(tag)*3185+v*49+u];
            assert(ink && !brass.has(ink),`${tag}: ramp panel samples the wrong pixel`);
        }
        // 08L47 is a short stub whose brass bends away from the rail at its foot.
        const near=[rail('08L45',1,1),rail('08L47',1,1,12),rail('08L46',1,1)];
        for (const [join,next] of [[far[0].at(0),far[1].at(24)],[back[0].at(24),back[1].at(0)],
                                   [near[0].at(0),near[1].at(24)],[near[1].level(20),near[2].level(0)]]) {
            assert.equal(join.size,2,'open handrail');
            assert.deepEqual(next,join,'handrail breaks between tiles');
        }
    }
    if (pack.faces) {
        // A straight rock face replaces only the rock, never the ground or wall in its cell.
        const straight=new Set(Object.values(pack.faces).map(m=>pack.meshes[m].start));
        const map=scene(pack,'01'), shapes=new Map();
        let faces=0;
        for (const {start,offset,copies} of map.batches) for (let i=offset/2;i<offset/2+4*copies;i+=4) {
            const [x,y,z,cell]=map.instances.subarray(i,i+4);
            if ((cell&3)===3) shapes.set(`${x},${y},${z}`,start);
            if (!straight.has(start)) continue;
            assert.equal(cell&3,3,`${id}: rock face replaced the floor or wall at ${x},${y},${z}`);
            faces++;
        }
        assert(faces>0,`${id}: no straight rock faces`);
        if (id==='52UFO2') {
            // The run along y=16 ends at x=33, where 52F107 turns it south.
            assert.equal(shapes.get('32,16,1'),pack.meshes[pack.faces['y+']].start,'rock run is not straight');
            assert.equal(shapes.get('33,16,1'),modelOf('51F108').start,'rock corner was flattened');
        }
    }
    // Loose rocks need their own shape. Their collision is a square pillar.
    for (const [,model,,tag] of Object.values(pack.parts)) if (/^51F(9[4-9]|10[01])$/.test(tag)) {
        assert(model>=pack.shapes.length,`${id}: ${tag} is a collision pillar`);
    }
    if (id==='58UFO8') {
        // Seen from behind, the plateau's far edge is one straight rock face.
        const map=scene(pack,'01'), edge=[];
        for (const {start,offset,copies} of map.batches) for (let i=offset/8;i<offset/8+copies;i++) {
            const [x,y,z]=map.instances.subarray(4*i,4*i+3);
            if (x===23 && z===1 && y<9 && (map.instances[4*i+3]&3)===3) edge.push(start);
        }
        assert.deepEqual(edge,Array(9).fill(pack.meshes[pack.faces['x+']].start),'plateau edge is not one face');
    }
    if (id==='51UFO1') for (const tag of ['51F94','51F95','51F96','51F97','51F98','51F99','51F100','51F101']) {
        const {start,count}=pack.meshes[Object.values(pack.parts).find(p=>p[3]===tag)[1]];
        let volume=0;
        for (let i=start;i<start+count;i+=3) {
            const [[a,b,c],[d,e,f],[g,h,k]]=[0,1,2].map(n=>vertices.subarray((i+n)*8,(i+n)*8+3));
            volume+=(a*(e*k-f*h)+b*(f*g-d*k)+c*(d*h-e*g))/6;
        }
        assert(volume>20,`${tag}: rock is inside out`);
    }
    for (const key of keys) {
        const map = scene(pack, key);
        assert(map.batches.some(b => b.count > 0), `${id} ${key} has no geometry`);
        assert.equal(map.instances.length, pack.sectors[key].records.length * 4);
        const drawn=swapped.scene(map);
        assert.equal(drawn.instances,map.instances);
        assert.equal(drawn.classic,map.classic);
        let offset=0;
        for (const batch of drawn.batches) {
            assert.equal(batch.offset,offset);
            for (let n=0;n<batch.copies;n++,offset+=8) {
                const cell=map.instances[offset/2+3];
                const prop=(cell&3)===3 && sprites.has(cell>>3);
                assert.equal(batch.start*8>=vertices.length && batch.count>0,prop,`${id}/${key}: ${cell>>3}`);
                if (prop) props++;
            }
        }
        assert.equal(offset,map.instances.byteLength);
        if (['43SLEEP','44ORGAN','45FARM'].includes(id)) {
            // The orange quarters share the ordinary floor mask and its replay slots.
            const sprites = [208,209,210,211].map(n=>pack.parts[n][0]);
            const floor = pack.parts[1][1];
            const plain = {...pack, parts:{...pack.parts}};
            for (const n of [208,209,210,211]) plain.parts[n]=[pack.parts[n][0],floor,false,'floor'];
            assert.deepEqual(map.instances,scene(plain,key).instances,`${id} ${key} pad reordered cells`);
            let quarters=0;
            for (const {start,count,offset,copies} of map.batches) {
                for (let j=offset/2;j<offset/2+copies*4;j+=4) {
                    const q=sprites.indexOf(map.instances[j+3]>>3);
                    if (q<0) continue;
                    quarters++;
                    let area=0;
                    for (let i=start*8;i<(start+count)*8;i+=24) {
                        if (vertices[i+5]!==1) continue;
                        const x=vertices[i], y=vertices[i+1];
                        area+=Math.abs((vertices[i+8]-x)*(vertices[i+17]-y)-(vertices[i+16]-x)*(vertices[i+9]-y))/2;
                        for (let k=i;k<i+24;k+=8) {
                            assert.equal(vertices[k+2],2,'pad clips boots');
                            const u=vertices[k+6]-24, v=vertices[k+7]-36;
                            if (!(q&1)) assert(v+u/2<18,'pad exposes the X seam');
                            if (!(q&2)) assert(v-u/2<18,'pad exposes the Y seam');
                        }
                    }
                    assert.equal(area,24*24,'incomplete pad');
                }
            }
            assert.equal(quarters,16);
        }
        const lifts=map.batches.filter(b=>b.effect==='lift');
        const spans=checkShafts(map,vertices,`${id} ${key}`);
        if (id==='18HYDRO' && key==='01') assert.deepEqual(spans.map(s=>[s.z,s.top]),[[0,10]]);
        if (id==='02POLICE' && key==='13') {
            assert.deepEqual(spans.map(s=>s.top),[2],'beam through roof');
            const shaft=map.batches.find(b=>b.effect==='shaft');
            const battle=stage(map,{level:2,seed:8,atlas,vertices});
            const at=t=>liftSpans({...map,instances:damagedInstances(map.instances,battleFrame(battle,t).removed)});
            assert.equal(shaft.z,1);
            assert(battleFrame(battle,18.28).removed.has(shaft.offset/8));
            assert.deepEqual(at(18.28).map(s=>s.top),[1],'beam through destroyed landing');
            assert.deepEqual(at(18.25),spans,'landing did not return on rewind');
        }
        if (id==='01SENATE' && key==='13') assert(spans.some(s=>s.top===5),'missing wall-only floor');
        if (id==='20WATER' && key==='08') {
            assert.deepEqual(spans.map(s=>s.top),[9],'empty eighth floor interrupted the shaft');
            const [w,h]=map.size;
            const gap=7*w*h+9*w+9;
            const {records}=pack.sectors[key];
            const roof=records.find(r=>(r>>>10)===gap+2*w*h && (r&1023)<256);
            assert(roof);
            const blocked={...pack,sectors:{[key]:{size:map.size,records:[...records,roof-2*w*h*1024]}}};
            assert.deepEqual(liftSpans(scene(blocked,key)).map(s=>s.top),[7],'bridged a solid floor');
        }
        if (id==='27CONSTR' && key==='05') {
            // Two stacked fans share a column, unlike the adjacent full-height shafts.
            const at=[];
            for (const {z,top,offset,copies} of spans) for (let n=0;n<copies;n++) {
                const j=offset/2+n*4;
                if (map.instances[j]===23 && map.instances[j+1]===18) at.push([z,top]);
            }
            assert.deepEqual(at,[[0,2],[2,6]]);
        }
        for (const {copies,offset} of lifts) {
            const floor=new Set(Array.from(pack.sectors[key].records).filter(r=>(r&1023)<256)
                .map(r=>`${r>>>10}:${pack.parts[r&1023][3]}`));
            const [w,h]=map.size;
            for (let j=0;j<copies;j++) {
                const i=offset/2+j*4, [x,y,z]=map.instances.subarray(i,i+3);
                for (const [d,n] of [[0,131],[1,130],[w,129],[w+1,128]])
                    assert(floor.has(`${(z*h+y)*w+x+d}:01G${n}`),`${id} ${key} light without pad`);
                pads++;
            }
        }
        if (id==='06OFFICE' && key==='04') {
            // Four pillars reuse a single pad tile as flooring on two
            // levels. Only the two actual lifts have raised emitters.
            const quarter=pack.meshes[pack.parts[98][1]];
            const pads=map.batches.filter(b=>b.start===quarter.start && b.count===quarter.count);
            assert.deepEqual(pads.map(b=>[b.z,b.copies]),[[0,2]]);
            assert.equal(map.classic.filter((v,i)=>i%4===3 && v===pack.parts[98][0]*8).length,10);
        }
        if (id==='01SENATE' && key==='11') {
            const field=pack.parts[768+126][0]*8+3;
            const atPad=list=>list.filter((_,i)=>i%4===3 && list[i-3]===12 && list[i-2]===12 && !list[i-1]);
            assert(atPad(map.classic).includes(field));
            assert(atPad(map.instances).includes(field|4));
            // The sides must meet both the fan lip and the circular cap.
            const foot=new Set(), mouth=new Set(), cap=new Set();
            for (const {z,field,start,count,offset,copies} of map.batches) {
                if (z || !field) continue;
                for (let n=0;n<copies;n++) {
                    const cell=offset/2+4*n;
                    for (let j=start*8;j<(start+count)*8;j+=8) {
                        const [x,y,h,nx,ny,,ink]=vertices.subarray(j,j+7);
                        const a=(map.instances[cell]-12)*24+x, b=(map.instances[cell+1]-12)*24+y;
                        const r=Math.hypot(a,b);
                        if (ink!==-251) {
                            assert.equal(h,20,'duplicate lower collar over the pad');
                            if (!r) continue;
                        } else assert(a*nx+b*ny>0,'inward facing curtain');
                        assert(Math.abs(r-(h===20 ? 24 : 19.5))<1e-5,'lift cone radius');
                        const ring=ink!==-251 ? cap : h===20 ? mouth : foot;
                        ring.add((Math.round(Math.atan2(b,a)*24/Math.PI)+48)%48);
                    }
                }
            }
            assert.equal(foot.size,48,'open lift perimeter');
            assert.deepEqual(mouth,foot);
            assert.deepEqual(cap,mouth);
            for (const {start,count,effect} of map.batches) if (effect==='shaft') {
                const rings=[new Set(),new Set()];
                for (let i=start*8;i<(start+count)*8;i+=8) {
                    const a=Math.atan2(vertices[i+1]-24,vertices[i]-24);
                    rings[vertices[i+2]/20].add((Math.round(a*24/Math.PI)+48)%48);
                }
                assert.deepEqual(rings,[mouth,mouth]);
            }
        }
        if (id==='25FLYER') {
            // Both disassembled flyers in 10 keep their own local paint
            // except for the two intact nose sections. 03 repeats F200.
            const copies=z=>map.batches.filter(b=>b.texture && b.z===z).reduce((n,b)=>n+b.copies,0);
            if (key==='10') {
                assert.equal(copies(3),16);
                assert.equal(copies(0),5*32);
                const seat=pack.parts[768+211][0]*8+3;
                const seats=list=>list.filter((n,i)=>i%4===3 && n===seat && list[i-1]===3).length;
                assert.equal(seats(map.instances),2);
                assert.equal(seats(map.classic),2);
            }
            if (key==='03') assert.equal(copies(1),32);
        }
        if (id==='02POLICE' && key==='07') {
            // Two interceptors: 34 body and four roof parts each. The
            // roof must not be painted onto the lower floor in cutaways.
            const cars=map.batches.filter(b=>b.texture);
            assert.equal(new Set(cars.map(b=>b.texture.sprite)).size,2);
            for (const [z,expected] of [[1,68],[2,8]]) {
                const layer=cars.filter(b=>b.z===z);
                assert.equal(layer.reduce((sum,b)=>sum+b.copies,0),expected);
                const exterior=layer[0].texture.sprite*8+3;
                assert.equal(map.instances.filter((n,i)=>i%4===3 && n===exterior).length,expected);
                assert(!map.classic.some((n,i)=>i%4===3 && n===exterior));
            }
        }
        total += map.instances.length / 4;
        for (const b of map.batches) {
            if (b.effect==='joined') continue;
            if (!b.count) decals += b.copies;
            else if (b.start>=models[0].start) detailed += b.copies;
        }
        sectors++;
    }
    for (const [i, plan] of pack.layouts.entries()) {
        const map = scene(pack, `plan${i}`);
        checkShafts(map,vertices,`${id} plan${i}`);
        if (id==='02POLICE' && i===0) {
            const original=map.instances.slice();
            const battle=stage(map,{level:2,seed:7,atlas,vertices});
            const before=battleFrame(battle,3.73), after=battleFrame(battle,3.75);
            const tiles=frame=>[...frame.removed].map(slot=>[...original.slice(4*slot,4*slot+4)]);
            assert.deepEqual(tiles(before),[[8,8,1,1747],[9,9,1,1963]]);
            assert.deepEqual(tiles(after),[...tiles(before),[18,2,1,1274]],'wrong wall');
            const expected=original.slice();
            for (const slot of after.removed) expected[4*slot+2]=65535;
            const hit=damagedInstances(map.instances,after.removed);
            assert.deepEqual(hit,expected);
            assert.deepEqual(liftSpans({...map,instances:hit}),liftSpans(map));
            assert.deepEqual(damagedInstances(map.instances,battleFrame(battle,0).removed),original);
            assert.deepEqual(battleFrame(battle,3.75,[0,20]).removed,after.removed,'cut lost damage');
            assert.equal(battleFrame(battle,3.75,[0,20]).beams.length,0,'laser leaked through cut');
        }
        if (id==='19SEWAGE' && i===0) {
            const battle=stage(map,{level:3,seed:7,atlas,vertices});
            const loss=battle.removals.find(r=>r.part===9192).t;
            const eyes=t=>battleFrame(battle,t).units.map(u=>u.at[2]);
            assert.deepEqual(eyes(loss),[51,51,51,51]);
            assert(Math.abs(eyes(loss+.2)[0]-42.6)<1e-6);
            assert.deepEqual(eyes(loss+.5),[11,51,51,11]);
            assert.deepEqual(battleFrame(battle,loss+.5,[0,20]).units.map(u=>u.visible),[true,false,false,true]);
            assert.deepEqual(eyes(loss+1.1),[11,51,11,11]);
            assert.deepEqual(battleFrame(battle,loss+1.1,[0,20]).units.map(u=>u.visible),[true,false,true,true]);
            assert.deepEqual(eyes(loss-.01),[51,51,51,51]);
        }
        if (id==='53UFO3' && i===0) {
            const battle=stage(map,{level:2,seed:42,atlas,vertices});
            const held=battleFrame(battle,20.89);
            assert(held.removed.has(9281) && !held.removed.has(5095));
            assert.equal(held.units[3].at[2],31,'surviving feature still supports the actor');
            assert.equal(battleFrame(battle,21.3).units[3].at[2],11);
        }
        if (id==='51UFO1' && i===0) {
            const battle=stage(map,{level:4,seed:18,atlas,vertices});
            assert.equal(battleFrame(battle,17.62).units[1].at[2],71);
            // This ramp rises 10 over 24. The uphill boot touches before the centre.
            const eye=40+17+3.2*10/24+9;
            assert(Math.abs(battleFrame(battle,22).units[1].at[2]-eye)<.01,'land on the feature under the boots');
        }
        const [w,h,d] = map.size, covered = new Uint8Array(w*h*d);
        let expected = 0;
        for (const [key, dx, dy, dz] of plan) {
            const sector = pack.sectors[key];
            expected += sector.records.length;
            const [a,b,c] = sector.size;
            const x0 = dx * pack.chunk[0], y0 = dy * pack.chunk[1], z0 = dz * pack.chunk[2];
            assert(x0+a <= w && y0+b <= h && z0+c <= d, `${id} ${key} out of bounds`);
            for (let z = z0; z < z0+c; z++) for (let y = y0; y < y0+b; y++) {
                for (let x = x0; x < x0+a; x++) covered[(z*h+y)*w+x]++;
            }
        }
        assert(covered.every(n => n === 1), `${id} plan ${i} contains gaps or overlaps`);
        assert.equal(map.classic.length, expected * 4);
        assert.equal(map.batches.reduce((n,b) => n+b.copies, 0), expected);
        if (id==='15ACPOSH' && i===0) {
            // Reverse the draw slots and their meshes. Only the renderer-facing
            // removal indices may change, even for delayed collapses.
            const instances=map.instances.slice();
            for (let j=0;j<instances.length;j+=4)
                instances.set(map.instances.subarray(j,j+4),instances.length-j-4);
            const batches=map.batches.slice().reverse().map(b=>({...b,offset:instances.byteLength-b.offset-8*b.copies}));
            const options={level:3,seed:1,atlas,vertices};
            const battle=stage(map,options);
            const reversed=stage({...map,instances,batches},options);
            assert(battle.removals.some(r=>r.cause==='collapse'));
            for (const r of reversed.removals) r.part=instances.length/4-1-r.part;
            // Functions never compare equal, so compare what each act draws.
            const drawn=tl=>({...tl,acts:tl.acts.map(({draw,...act})=>[.1,.5,.9].map(k=>{
                const out={sprites:[],beams:[],lights:[],items:[]};
                draw(act.life*k,out,act.at);
                return {...act,out};
            }))});
            assert(battle.acts.length>0);
            assert(isDeepStrictEqual(drawn(reversed),drawn(battle)),'mesh batching changed the replay');
        }
        layouts++;
    }
}
assert.equal(sectors, 446);
assert.equal(layouts, 63);
assert.equal(pads,273);
assert.equal(props,27077);
assert.deepEqual(placedObjects,Object.fromEntries(large.map(k=>[k.name,k.placed])));
// Sprites of an object that the maps also place on their own keep their old shape.
assert.deepEqual(loose,Object.assign({},...large.map(k=>k.loose ?? {})),'sprites left over from objects');
console.log({tilesets: sets.length, sectors, layouts, total, decals, parts, detailed, props, objects:placedObjects});
