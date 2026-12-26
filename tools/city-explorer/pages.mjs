import {execFileSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {existsSync,mkdirSync,readdirSync,readFileSync,writeFileSync} from 'node:fs';
import {dirname,join} from 'node:path';
import {gunzipSync} from 'node:zlib';
import {decode as ground} from './ground/decode.js';
import {repairStairs} from './ground/stairs.mjs';
import {repairSlopes} from './ground/slopes.mjs';
import {change,history} from './models/versions.mjs';
import {cityParts} from './cityparts.js';

// Build from the viewer sources and checked render files only. A
// private offline page must never be an input to the Pages assembly step.
const [, , scenes,output,fullDirectory,spriteDirectory,characterDirectory,originalDirectory]=process.argv;
if(!scenes||!output)throw Error('Usage: node pages.mjs scenes output [full-ground-directory] [city-sprites-directory] [characters-directory] [originals-directory]');

// A missing or changed archive must never silently publish the reduced viewer.
async function releaseScenes(tag,name,digest){
 if(process.env.GITHUB_ACTIONS!=='true' && process.env.FULL_VIEWER!=='1')return;
 const url=`https://github.com/khallmark/OpenAIpoc/releases/download/${tag}/${name}.tar`;
 const response=await fetch(url);
 if(!response.ok)throw Error(`${name} release: HTTP ${response.status}`);
 const input=Buffer.from(await response.arrayBuffer());
 if(createHash('sha256').update(input).digest('hex')!==digest)throw Error(`${name} release checksum mismatch`);
 const dir=`build/${tag}-${name}`;
 mkdirSync('build',{recursive:true});
 mkdirSync(dir);
 execFileSync('tar',['-xf','-','-C',dir],{input});
 return dir;
}
const source=file=>readFileSync(new URL(file,import.meta.url),'utf8');
const decode=Function(source('decode.js')+'\nreturn decodeScene;')();
const files=new Map();

// Link crawlers read the initial HTML without running the WebGL viewer.
function addPage(path,html,title,description,alt){
 const url=`https://khallmark.github.io/OpenAIpoc/${path}`;
 const image=`${path}preview.jpg`;
 files.set(image,readFileSync(new URL(image,import.meta.url)));
 files.set(`${path}index.html`,html.replace(/<title>.*?<\/title>/,`<title>${title}</title>
    <meta name="description" content="${description}">
    <meta property="og:type" content="website">
    <meta property="og:url" content="${url}">
    <meta property="og:title" content="${title}">
    <meta property="og:description" content="${description}">
    <meta property="og:image" content="${url}preview.jpg">
    <meta property="og:image:type" content="image/jpeg">
    <meta property="og:image:width" content="1200">
    <meta property="og:image:height" content="630">
    <meta property="og:image:alt" content="${alt}">
    <meta name="twitter:card" content="summary_large_image">`));
}

const sprites=spriteDirectory || await releaseScenes('viewer-assets-v1','city-sprites',
 'a7996f25b43267ab2f0c3adfa131dd01ecefc5444b6c7092443883a46e47eff9');
// MPD3 drops model names. Match the actual packed corners of each cap once at
// build time, ignoring atlas coordinates. The vent adds its blades after the cap.
const caps=Array.from(cityParts([readFileSync(new URL('models/city-wall.glb',import.meta.url))]))
 .filter(([name])=>name.endsWith('-top'));
const wallShapes={};
for(let i=1;i<=5;i++){
 const name=`city-${i}.bin`,data=readFileSync(join(scenes,name));
 const raw=gunzipSync(data,{maxOutputLength:96*1024*1024});
 const {instances,views}=decode(raw.buffer.slice(raw.byteOffset,raw.byteOffset+raw.byteLength));
 const tags=wallShapes[i]={};
 for(const {vertices:v,id} of new Set(instances.map(item=>item.shape))){
  for(const [name,quads] of caps){
   if(v.length<48*quads.length)continue;
   if(quads.every(({corners},q)=>corners.every((point,k)=>point.every((x,j)=>
    Math.round(x*128)===128*v[48*q+[0,8,16,40][k]+j])))){
    tags[id]=v.length>48*quads.length?'vent':name.split('-')[1];
    break;
   }
  }
 }
 for(const kind of ['straight','bent','vent'])if(!Object.values(tags).includes(kind))throw Error(`Missing ${kind} wall in ${name}`);
 if(instances.length<1000)throw Error('Incomplete scene');
 console.log(`${name}: ${instances.length} placements, ${Object.keys(views).length} landmarks`);
 files.set(name,data);
 files.set(`materials-${i}.bin`,readFileSync(join(scenes,`materials-${i}.bin`)));
 if(sprites){
  const file=`sprites-${i}.bin`,picture=readFileSync(join(sprites,file));
  const size=2048+6400*3360;
  if(gunzipSync(picture,{maxOutputLength:size}).length!==size)throw Error(`Invalid ${file}`);
  files.set(file,picture);
 }
}
// The Alien Dimension is one fixed map. Its original picture is optional,
// and without it the page leaves out Sprites and Compare.
const alienSprites=spriteDirectory || await releaseScenes('viewer-alien-v1','alien-sprites',
 'd1b95db43b20324c824141d5ced628fa7f53b6b42c2ba9973365992e92adbbe4');
let alienPicture=false;
{
 const name='city-alien.bin',data=readFileSync(join(scenes,name));
 const raw=gunzipSync(data,{maxOutputLength:96*1024*1024});
 const {instances,views,sites}=decode(raw.buffer.slice(raw.byteOffset,raw.byteOffset+raw.byteLength));
 if(instances.length<10000 || sites?.length!==10)throw Error('Incomplete Alien Dimension');
 console.log(`${name}: ${instances.length} placements, ${sites.length} sites, ${Object.keys(views).length} views`);
 files.set(name,data);
 const file='sprites-alien.bin';
 if(alienSprites && existsSync(join(alienSprites,file))){
  const picture=readFileSync(join(alienSprites,file)),size=2048+6400*3360;
  if(gunzipSync(picture,{maxOutputLength:size}).length!==size)throw Error(`Invalid ${file}`);
  files.set(file,picture);alienPicture=true;
 }
 console.log(`Alien Dimension sprite comparison: ${alienPicture?'enabled':'disabled'}`);
}
// Character art stays outside Git like the other renders. Without it the
// roster and its links are left out of the site.
const roster=characterDirectory || await releaseScenes('viewer-assets-v1','characters',
 'fa3a7d45ea67b1209b0eb4c0eace5f6f0c9fa5017ec2ff0c1c7112aaaf37a7d4');
if(roster){
 const catalog=JSON.parse(readFileSync(join(roster,'catalog.json'),'utf8'));
 const need=new Set(['catalog.json','alloy.png','weave.png','hide.png','dermis.png','chitin.png']);
 for(const {key,group,poses,clip} of catalog){
  for(const {path} of Object.values(poses))for(const end of ['.bin','.png','-4.png','-neural.webp'])need.add(path+end);
  if(clip)need.add(key+'-cycle.png');
  const alien=group==='Alien' && key!=='gun';
  const plate=alien && !['antrp','bsk','skel'].includes(key);
  const subject=plate ? key.replace(/[12]$/,'') : key;
  if(alien || ['xcom2','xcom3','xcom4','over'].includes(key))
   for(const end of ['-paint.webp','-turn.webp','-fit.bin','-art.png'])need.add(subject+end);
  else for(const end of ['-painted.bin','-painted.webp'])need.add(key+end);
  if(plate)for(const end of ['-painted.bin','-painted.webp','-plate.bin','-plate.webp','-back.webp'])
   need.add((end.startsWith('-painted')?key:subject)+end);
 }
 if(new Set(catalog.map(item=>item.key)).size!==52 || need.size!==743)throw Error(`Incomplete character catalog: ${need.size} assets`);
 let bytes=0;
 for(const name of need){
  if(!/^[\w-]+\.(bin|png|webp|json)$/.test(name))throw Error(`Unexpected character file ${name}`);
  const data=readFileSync(join(roster,name));
  if(!data.length)throw Error(`Empty character asset ${name}`);
  bytes+=data.length;
  files.set('characters/'+name,data);
 }
 for(const file of ['viewer.js','style.css'])files.set('characters/'+file,source('characters/'+file));
 files.set('characters/index.html',source('characters/index.html'));
 console.log(`Characters: ${catalog.length} appearances, ${need.size} files, ${(bytes/1048576).toFixed(1)} MiB`);
}else console.log('Characters: disabled');
// The original sprites and UFOpaedia pictures of every model, and the old
// vehicle hulls painted with them, for the comparisons on the model page.
const originals=originalDirectory || await releaseScenes('viewer-originals-v1','originals',
 '0dd5808350f13e2905cb83d464cc05c8aaa3f55aa0001f5e843920ad69ac2d18');
if(originals){
 const pack=readFileSync(join(originals,'sprites.json')),{format,models,plates}=JSON.parse(pack);
 const looks=Object.keys(models).length,paintings=Object.keys(plates).length;
 if(format!==1||looks!==195||paintings!==162)throw Error(`Incomplete originals: ${looks} models, ${paintings} UFOpaedia pictures`);
 files.set('models/sprites.json',pack);
 const catalog=readFileSync(join(originals,'vehicles/catalog.json')),{vehicles,items}=JSON.parse(catalog);
 const need=new Set(JSON.stringify([vehicles,items]).match(/[\w-]+\.(?:png|bin)(?=")/g));
 if(vehicles.length!==33||need.size!==407)throw Error(`Incomplete old vehicles: ${vehicles.length} vehicles, ${need.size} files`);
 files.set('vehicles/data/catalog.json',catalog);
 for(const name of need)files.set('vehicles/data/'+name,readFileSync(join(originals,'vehicles',name)));
 console.log(`Originals: sprites of ${looks} models, ${paintings} UFOpaedia pictures, ${vehicles.length} old vehicles`);
}else console.log('Originals: disabled');
files.set('scene-light.js',source('scene-light.js'));
files.set('lava.js',source('lava.js'));
files.set('ground/burning.js',source('ground/burning.js'));
files.set('fields.js',source('fields.js'));
files.set('surface-light.js',source('surface-light.js'));
for(const file of readdirSync(new URL('materials/',import.meta.url)))files.set(`materials/${file}`,source(`materials/${file}`));
// The Lighting button loads these on the first press.
for(const file of ['lab.js','undither.js','trace.js','pathtrace.js','citytrace.js'])files.set(file,source(file));
for(const file of ['player.js','tour.js','city.js','ground.js','showcase.json'])files.set('tour/'+file,source('tour/'+file));
for(const file of ['city','ground','controls','shot','ordnance','sound'])files.set(`playground/${file}.js`,source(`playground/${file}.js`));
// The model library, its page with every version side by side, and the viewer
// code that draws the old ones.
const shelf=readdirSync(new URL('models/glb/',import.meta.url)).filter(f=>f.endsWith('.glb'));
for(const file of ['legacy-weapons.glb','legacy-craft.glb','effects.glb'])files.set('models/'+file,readFileSync(new URL('models/'+file,import.meta.url)));
for(const file of ['index.html','stage.js','live.js','tiers.js','effects.js','old.js','old-craft.js','spec.json','checklist.json',...readdirSync(new URL('models/vendor/',import.meta.url)).map(f=>'vendor/'+f)])files.set('models/'+file,source('models/'+file));
for(const file of readdirSync(new URL('models/shots/',import.meta.url)).filter(f=>f.endsWith('.webp')))files.set('models/shots/'+file,readFileSync(new URL('models/shots/'+file,import.meta.url)));
for(const file of shelf)files.set('models/glb/'+file,readFileSync(new URL('models/glb/'+file,import.meta.url)));
files.set('models/dances.js',source('models/dances.js'));
for(const file of readdirSync(new URL('models/dances/',import.meta.url)).filter(f=>f.endsWith('.glb')))files.set('models/dances/'+file,readFileSync(new URL('models/dances/'+file,import.meta.url)));
// The suits cut to ten bodies. The page fetches one only when its wearer is chosen.
const fitted=readdirSync(new URL('models/humans/glb/',import.meta.url)).filter(f=>f.endsWith('.glb'));
for(const file of fitted)files.set('models/humans/glb/'+file,readFileSync(new URL('models/humans/glb/'+file,import.meta.url)));
// First finished versions come from Git history, and only where they differ.
const firsts=JSON.parse(source('models/versions.json')),before=history(Object.values(firsts).map(v=>v.blob));
for(const [id,version] of Object.entries(firsts)){
 const glb=before(version.blob);
 version.change=change(glb,files.get(`models/glb/${id}.glb`));
 if(version.change!=='none')files.set(`models/first/${id}.glb`,glb);
}
files.set('models/versions.json',JSON.stringify(firsts));
for(const file of ['characters/three.module.min.js','characters/three.LICENSE.txt','characters/studies.js','characters/rig.js','characters/aliens.js','characters/ground.js',
 'vehicles/index.html','vehicles/loadouts.json','vehicles/equipment.js','vehicles/hull.js','ground/arms.js','ground/battle.js','ground/looks.js'])files.set(file,source(file));
console.log(`Models: ${shelf.length} files, ${fitted.length} for fitted bodies, ${[...files.keys()].filter(f=>f.startsWith('models/first/')).length} earlier versions`);
console.log(`City sprite comparisons: ${sprites?'enabled':'disabled'}`);
let page=source('explore.template').replace('/*private*/',()=>source('decode.js')+source('public.js').replace('WALL_SHAPES',JSON.stringify(wallShapes)))
 .replace('/*curtain*/',()=>source('curtain.js').replace('CURTAIN_FILE','models/curtain.glb'))
 .replace('/*toronto*/',()=>source('toronto.js'))
 .replace('/*nav*/',()=>source('nav.js'))
 .replace('/*study*/',()=>source('study.js'))
 .replace('/*scene-light*/',"const {cityLight,nearbyGLSL,bindNearby}=await import('./scene-light.js');const {lavaGLSL,lavaTerrainGLSL}=await import('./lava.js');const {draft,flameGLSL}=await import('./ground/burning.js');")
 .replace(' data-only="city"','')
 .replace('/*landmarks*/','').replace(/<button class="source"[^>]*>[^<]*<\/button\s*>/g,'')
 .replace('original sampling','point sampling');
if(page.includes('data-only="'))throw Error('City page layout changed');
if(alienPicture)page=page.replace('const alienPicture=false','const alienPicture=true');
if(!sprites)page=page.replace(/<button id="(sprites|compare)"[^>]*>[^<]*<\/button\s*>/g,'');
for(const name of ['geometry','lighting','renderer','craft','physics','flight','sprites','reflections','murk','storm','battle','portals','sites','camera'])page=page.replace(`/*${name}*/`,()=>source(`${name}.js`));
files.set('models/curtain.glb',readFileSync(new URL('models/curtain.glb',import.meta.url)));
for(const file of ['wasteland.js','ruins.js'])files.set(file,source(file));
// The cells of the ruins, for ruins.js. The game reads the same file.
files.set('models/toronto/cells.bin',readFileSync(new URL('scenes/toronto.bin',import.meta.url)));
for(const file of ['shared','map-1','map-2','map-3','map-4','map-5'])files.set(`models/toronto/${file}.glb`,readFileSync(new URL(`models/toronto/${file}.glb`,import.meta.url)));
if(/atob\(|CITY_CATALOG|CITY_MAPS|class="source"|\/\*private\*\//.test(page))throw Error('Unexpected source in public build');
addPage('',page,'X-COM: Apocalypse | Explore Mega-Primus in 3D',
 'Fly a Hoverbike through Mega-Primus, follow the people tubes and explore all five city maps in your browser.',
 'Blue glass buildings and elevated people tubes in a 3D view of Mega-Primus.');
files.set('.nojekyll','');
const full=fullDirectory || await releaseScenes('viewer-ground-v4','ground-full',
 'b17fc5f85657b410dbb554eda5690033ceb44db74e5f6a3450fabdbb60d660d6');
const sets=[];
let plans=0;
for(let i=1;i<=58;i++){
 if([9,13,16,17,24,29,31,34,38,49].includes(i))continue;
 const id=String(i).padStart(2,'0'),name=`ground-${id}.bin`;
 const data=readFileSync(join(full || scenes,name));
 const raw=gunzipSync(data,{maxOutputLength:96*1024*1024});
 const pack=ground(raw.buffer.slice(raw.byteOffset,raw.byteOffset+raw.byteLength));
 const {set,views}=pack;
 if(set.id.slice(0,2)!==id)throw Error(`Wrong tileset in ${name}`);
 if(!!views[0].classic!==!!full)throw Error(`Unexpected texture format in ${name}`);
 plans+=views.filter(v=>v.key.startsWith('plan')).length;
 const file=full ? `full-${id}.bin` : name;
 sets.push({...set,file});
 // Each upgrade starts from the published file, so no tileset may need both.
 const stairs=repairStairs(raw,pack),slopes=repairSlopes(raw,pack);
 if(stairs&&slopes)throw Error(`${set.id} needs both the stair and slope upgrades`);
 files.set('ground/'+file,stairs ?? slopes ?? data);
}
const sectors=sets.reduce((n,s)=>n+s.count,0);
if(sets.length!==48||sectors!==446||plans!==63)throw Error('Incomplete ground catalog');
console.log(`Ground (${full ? 'full' : 'reduced'}): ${sets.length} tilesets, ${sectors} sectors, ${plans} layouts`);
files.set('ground/catalog.json',JSON.stringify({sets,full:!!full}));
for(const file of ['nav.js','study.js'])files.set(file,source(file));
for(const file of ['viewer.js','renderer.js','lamps.js','decode.js','chairs.js','props.js','enhanced.js','library.js','casino.js','surfaces.js','packed.js','remains.js','shapes.js',...['office','tables','seating','washroom','machines','plants','decor'].map(n=>`props/${n}.js`),...readdirSync(new URL('ground/props/enhanced/',import.meta.url),{recursive:true}).filter(n=>n.endsWith('.js')).map(n=>`props/enhanced/${n}`),'scenery.js','vehicles.js','arms.js','arsenal.js','battle.js','debris.js','pieces.js','looks.js','effects.js','units.js','style.css'])files.set('ground/'+file,source('ground/'+file));
const groundPage=source('ground/index.html')
 .replace(' data-only="battlescape"','');
if(groundPage.includes('data-only="'))throw Error('Ground page layout changed');
addPage('ground/',groundPage,'X-COM: Apocalypse | Explore the ground maps in 3D',
 'Step inside the police station, robot factory and X-COM base. Explore 48 ground tilesets floor by floor in your browser.',
 'A cutaway of the Mega-Primus police station with two patrol vehicles in the hangar.');
// Refuse to reuse a folder that could contain a previous or private build.
mkdirSync(output);
for(const [name,data] of files){
 mkdirSync(dirname(join(output,name)),{recursive:true});
 writeFileSync(join(output,name),data);
}
