// Bake the viewer models at the engine's fixed isometric projection. Only the
// build machine needs the trusted viewer source, private inputs and EGL.
import {execFileSync} from 'node:child_process';
import {existsSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {pathToFileURL} from 'node:url';
import {gunzipSync} from 'node:zlib';

const [, , exe, root, output, roster] = process.argv;
if (!output) throw Error('Usage: node bake_tile_models.mjs OpenApoc_Explorer VIEWER_ROOT models.dat [ROSTER]');
const run = (args, input) => execFileSync(exe, args, {input, maxBuffer: 96*1024*1024});
const index = new Map(), images = [];
let offset = 0;

function store(key, sheet, stride, x, y, side, dx, dy) {
    const at = (u,v) => 4*((y+v)*stride+x+u);
    let left=side, top=side, right=0, bottom=0;
    for (let v=0; v<side; v++) for (let u=0; u<side; u++) {
        if (!sheet[at(u,v)+3]) continue;
        left=Math.min(left,u); right=Math.max(right,u+1);
        top=Math.min(top,v); bottom=Math.max(bottom,v+1);
    }
    if (!right || index.has(key)) return;
    if (!left || !top || right===side || bottom===side) throw Error(`Clipped model: ${key}`);
    const rgba=Buffer.alloc((right-left)*(bottom-top)*4);
    let i=0;
    for (let v=top; v<bottom; v++) for (let u=left; u<right; u++) {
        const p=at(u,v), alpha=sheet[p+3];
        // Multisample resolves store coverage-weighted colour. The game
        // compositor expects straight alpha, including at transparent edges.
        for (let c=0; c<3; c++) rgba[i++]=alpha ? Math.min(255,Math.round(sheet[p+c]*255/alpha)) : 0;
        rgba[i++]=alpha;
    }
    index.set(key, `${key} ${offset} ${right-left} ${bottom-top} ${dx+left} ${dy+top}\n`);
    images.push(rgba);
    offset+=rgba.length;
}

const names=['HOVERBIKE','VALKYRIE_INTERCEPTOR','HAWK_AIR_WARRIOR','ALIEN_SCOUT'];
// The five game states use the settled angles of CityFlight's turns and climbs.
const attitudes=[['',0,0],['Left',.35,0],['Right',-.35,0],['Ascending',0,.24],['Descending',0,-.24]];
const craft=[], commands=[];
for (const [i,name] of names.entries()) for (let f=0; f<8; f++) {
    for (const [pose,bank,pitch] of attitudes) {
        commands.push(`${i} ${f} ${bank} ${pitch}\n`);
        craft.push(`VEHICLETYPE_${name}:${f}:${pose}`);
    }
}
const fleet=run(['--fleet-sheet'],commands.join(''));
for (const [i,id] of craft.entries()) store(id,fleet,128,0,128*i,128,-64,-64);
if (index.size!==craft.length) throw Error('Incomplete vehicle sheet');

if (roster) {
    const models=JSON.parse(readFileSync(join(roster,'catalog.json')));
    for (const {key,parts,poses,clip,group} of models) {
        if (group==='City') continue;
        // Multi-tile actors and alternate animations sharing the same packs
        // cannot be uniquely placed from the static one-cell descriptor.
        if (poses.Idle.size>48 || models.some(m=>m.key!==key && m.parts.join()===parts.join())) continue;
        const frames=[], jobs=[];
        const path=join(roster,'rigs',key+'.json');
        const rig=existsSync(path)?JSON.parse(readFileSync(path)):null;
        if (rig && !Number.isFinite(rig.floor))
            throw Error(`Rebuild ${key} with bake_character_studies.mjs to register its feet`);
        // Match JS's square standing comparison at original sprite scale. Keep
        // the same scale and ground contact even for a wider stride sheet.
        const scale=rig?.extent?poses.Idle.size/Math.max(...rig.extent):1;
        for (const pose of ['Idle','Kneeling','Prone','Cycle']) {
            const walk=pose==='Cycle';
            if (walk ? !poses.Stride || !clip || clip.pulse : !poses[pose]) continue;
            const data=walk?poses.Idle:poses[pose];
            const fitted=rig && (walk || pose==='Idle');
            const surface=fitted?(walk?'Articulated':'Standing'):'Neural';
            const extent=fitted ? rig.extent??(walk?[28,38]:data.extent) : walk?clip.extent:data.extent;
            const zoom=2*Math.max(...extent)*(fitted?scale:1)/128;
            const base=Math.round((fitted?rig.floor*scale:data.base)*Math.cos(Math.PI/6));
            for (const [column,f] of data.ids.entries()) {
                // assemble.py starts at south-east. The plugin ABI starts at north.
                const facing=(f+3)%8;
                const count=walk?(clip.facingLengths?.[column]??clip.length):1;
                for (let step=0; step<count; ++step) {
                    const state=walk?`Walk${count}.${step}`:pose;
                    jobs.push(`${key} ${pose} ${surface} ${45*f} 30 ${zoom} ${step/count} 0 128 128\n`);
                    frames.push([`BATTLEUNITIMAGEPACK_${parts.join('+')}:${facing}:${state}`,base]);
                }
            }
        }
        const sheet=run(['--character-frames',roster],jobs.join(''));
        if (sheet.length!==frames.length*128*128*4) throw Error(`Incomplete unit sheet: ${key}`);
        for (const [i,[id,base]] of frames.entries())
            store(id,sheet,128,0,i*128,128,-64,-64+20+base);
    }
    console.log(index.size-craft.length,'character poses and facings');
}

const {prepare}=await import(pathToFileURL(resolve(root,'ground/model.js')));
const source=join(root,'build/ground-explorer');
const {sets,palette}=JSON.parse(readFileSync(join(source,'catalog.json')));
for (const {id} of sets) {
    const pack=JSON.parse(gunzipSync(readFileSync(join(source,id+'.gz'))));
    const {vertices,atlas}=prepare(pack,palette);
    const parts=Object.entries(pack.parts).filter(([, [, shape]])=>{
        const mesh=pack.meshes[shape];
        return mesh.count && !mesh.texture && !mesh.effect;
    });
    if (!parts.length) continue;
    const cols=24, rows=Math.ceil(parts.length/cols), size=2*cols+4*rows;
    const batches=[], data=[];
    for (const [i,[n,[sprite,shape,cutout]]] of parts.entries()) {
        // Isolate pieces in a diamond. (+2,-2) moves right 96 pixels and
        // (+4,+4) moves down 96. Each cell origin projects to (48,44).
        const a=2*(i%cols)+1-cols, b=4*Math.floor(i/cols)+1-2*rows+size/2;
        data.push(b+a,b-a,0,8*sprite+4*cutout+(n>>8));
        const {start,count,glass}=pack.meshes[shape];
        batches.push([start,count,1,0,!!glass]);
    }
    const meta=Buffer.from(JSON.stringify({views:[{key:id,label:id,size:[size,size,1],batches}]}));
    const header=new Uint32Array([0x32444e47,vertices.length,atlas.pixels.length/4,meta.length]);
    const cells=new Uint16Array(data);
    const bytes=[header,vertices,atlas.pixels,cells,cells].map(a=>Buffer.from(a.buffer,a.byteOffset,a.byteLength));
    const sheet=run(['--ground-sheet',String(cols*96),String(rows*96)],Buffer.concat([...bytes,meta]));
    for (const [i,[n]] of parts.entries()) {
        const kind=['GD','LW','RW','FT'][n>>8];
        const name=`BATTLEMAPPART_${id.toLowerCase()}_${kind}_${n&255}:0:`;
        // Source art uses (24,40), the extractor's image offset is (23,34).
        store(name,sheet,cols*96,(i%cols)*96,Math.floor(i/cols)*96,96,-47,-38);
    }
    console.log(id,parts.length);
}
writeFileSync(output,Buffer.concat([Buffer.from(`OAM1\n${[...index.values()].join('')}\n`),...images]));
console.log(index.size,'model images,',offset,'RGBA bytes');
