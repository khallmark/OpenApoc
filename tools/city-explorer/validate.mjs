import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {loadModel} from './model.mjs';

// Isolate flight rules from roof detours and random sidesteps.
const {encounter,flightSpace}=Function(readFileSync(new URL('physics.js',import.meta.url),'utf8')+'\nreturn {encounter,flightSpace};')();
const flat=new Uint8Array(3200*3200);
const patrol=()=>encounter(flat,[50,50],()=>.9,flightSpace([],null,[],[]));
for(const [model,speed] of [['bike',56],['valk',52]]){
 const sim=patrol(),v=sim[model],start=v.y;
 assert.equal(v.z,88);
 sim.advance(1,{v,angle:Math.PI/2,turn:0,forward:-1,up:0},true);
 assert(Math.abs(v.y-start-speed)<1e-7);
 assert.equal(sim.ticks,0);
 sim.advance(3,{v,angle:v.angle,turn:0,forward:0,up:1},true);
 assert(v.z>191&&v.z<192);
}
for(const [mode,limit] of [87.5,350/3,175,350/1.5].entries()){
 for(const offset of [-1,1]){
  const sim=patrol(),v=sim.bike;
  v.mode=mode;sim.scout.y=v.y-limit-offset;
  sim.advance(1/144);
  assert.equal(v.action,offset<0?'Sidestep':'Pursuit');
  assert.equal(sim.pulses.some(p=>p.source===v),mode!==3);
 }
}
const slow=patrol(),fast=patrol();
slow.bike.altitude=fast.bike.altitude=12;
for(let i=0;i<240;i++)slow.advance(1/20);
for(let i=0;i<720;i++)fast.advance(1/60);
assert.equal(slow.ticks,1728);
assert.equal(slow.bike.z,184);
assert.deepEqual(slow.actors,fast.actors);

// Start from occupied building cells, not the subset found inside parcel bounds.
function checkBuildings(number,{layout,isPart,footprints,modules,replaced,instances,rectangles,detailData,views,ids}){
 const models=new Set(instances),exposed=new Set(),beds=new Set(),checked=new Set();
 for(let i=0;i<rectangles.length;i+=8){
  const z=rectangles[i+2];
  if(z<16||z>=32)exposed.add(rectangles[i]+100*rectangles[i+1]+10000*(z%16));
 }
 let modeled=0,outside=0;
 const fins=new Set();
 for(let p=10000;p<layout.length;p++){
  if(!isPart(p))continue;
  const owner=modules.get(p),lot=footprints[p%10000],t=layout[p];
  const x=p%100*32+16,y=Math.floor(p/100)%100*32+16,z=Math.floor(p/10000)*16;
  assert(replaced.has(p)&&models.has(owner)&&owner.n&&!exposed.has(p),
   `map ${number}: missing or overlapping model for CITY ${t} at ${p}`);
  assert(Math.hypot(owner.x-x,owner.y-y)<=owner.radius,`map ${number}: misplaced building at ${p}`);
  if(!checked.has(owner.shape)){
   checked.add(owner.shape);
   const v=owner.shape.vertices;
   // Above the composite sheets, each padded 80x64 cell needs a paint source.
   for(let i=0;i<v.length;i+=8)if(v[i+5]<1920){
    const source=Math.floor(v[i+4]/80)+32*Math.floor(v[i+5]/64);
    assert(ids.has(source),`map ${number}: missing paint ${source} at ${p}`);
   }
  }
  modeled++;
  if(!lot)outside++;
  if(t===478){
   for(const offset of [100,10000,10100,20000])assert.equal(modules.get(p+offset),owner,'split spaceport fin');
   assert.equal(owner.high-z,61,'spaceport fin crest');
   fins.add(owner.shape);
  }
  if(t===195||t===196||t>=884&&t<=889){
   assert.deepEqual([owner.x,owner.y],[x,y],`map ${number}: tower axis shifted at ${p}`);
   assert(owner.low<=z&&owner.high>=z+(t===195?8:16),`map ${number}: tower gap at ${p}`);
  }
  if(t===393||t===397){
   assert.equal(owner,modules.get(p+300),`map ${number}: split garden at ${p}`);
   if(t===393)assert.equal(owner,modules.get(p+30200),`map ${number}: missing garden arch at ${p}`);
  }
  if(t===824){
   let top=p+10000;
   while(layout[top]===835)top+=10000;
   assert.equal(layout[top+30000],868);
   assert.equal(owner,modules.get(top+30000),`map ${number}: split dome at ${p}`);
   assert.deepEqual([owner.x,owner.y,owner.low],[x-16,y-48,z]);
   assert(owner.high>16*Math.floor((top+20000)/10000));
  }
  if(t===441){
   const base=modules.get(p-10000);
   assert(base&&base.low===owner.low-16,`map ${number}: disconnected spire at ${p}`);
   assert.deepEqual([base.x,base.y],[owner.x,owner.y]);
   assert(base.shape.vertices.some((x,i,v)=>i%8===0&&x===0&&v[i+1]===0&&v[i+2]===16));
  }
  if(t<240||t>252)continue;
  beds.add(owner);
  // A tube can pass over a bed. Inspect its own vertices, not the skyline.
  const vertex=(u,v,h)=>{
   for(let i=owner.first*8;i<(owner.first+owner.n)*8;i+=8){
    if(detailData[i]===u&&detailData[i+1]===v&&detailData[i+2]===h)return true;
   }
   return false;
  };
  if(t>=246&&t<=248)for(const dy of [-24,0]){
   assert(vertex(x,y+dy,z+15)&&vertex(x+9,y+dy,z+8),`map ${number}: missing copper cap at ${p}`);
  }
  if(t===243||t===240){
   const center=y-(modules.get(p-100)===owner?24:8);
   assert(vertex(x+(t===243?-6:6),center+2,z+12),`map ${number}: missing glazing at ${p}`);
  }
 }
 console.log({number,modeled,outside,beds:beds.size});
 assert.equal(fins.size,1,`map ${number}: expected one shared spaceport fin`);
 assert.equal(modeled,[4527,6075,5859,6496,9421][number-1],`map ${number}: building census changed`);
 assert.equal(beds.size,layout.filter(t=>t===246).length,'one assembly per copper bed');
 const [x,y,,width,depth]=views[50];
 assert([...beds].some(b=>Math.hypot(x-b.x,y-b.y)<Math.min(width,depth)/2),'Copper domes landmark misses the beds');
}

const load=loadModel(process.argv[2]??'build/city-explorer/index.html');
function checkBuildingPaint({patterns,stations,seen,modules,layout,atlasHeight,materials}){
 for(const [c,{image}] of materials)assert(!image.includes(0)&&image.some(p=>p!==image[0]),`empty or solid material ${c}`);
 const shapes=new Set([...patterns.values(),...stations.values()]);
 for(const [p,{shape}] of modules)if(seen.has(p)||layout[p]>=110&&layout[p]<=133)shapes.add(shape);
 for(const {vertices:v} of shapes)for(let i=0;i<v.length;i+=8){
  assert(!v[i+6]&&v[i+5]<atlasHeight-1,'building still uses palette paint');
 }
}
for(let number=2;number<=5;number++){
 const city=await load(number);
 checkBuildingPaint(city);
 checkBuildings(number,city);
 const {layout,lots,views,modules,detailData,detailHeight,paint,atlasWidth,atlasHeight}=city;
 const [n,x,y]=[[78,1040,1648],[84,176,1616],[96,2064,1232],[109,2224,1104]][number-2];
 if(lots.length!==n||views[1][0]!==x||views[1][1]!==y||!modules.has(layout.indexOf(781))||
    !detailHeight(x,y)||!views[44]||!views.transfer||!views.terminal||!views.tubes)throw Error('Wrong landmarks on map '+number);
 if(!detailData.every(Number.isFinite)||paint().length!==4*atlasWidth*atlasHeight)throw Error('Invalid surfaces on map '+number);
 console.log({number,lots:n,triangles:detailData.length/24});
}
const scene=await load(1);
checkBuildingPaint(scene);
checkBuildings(1,scene);
// Sample the Novice cross-tower reference at native sprite resolution.
// Check visible colors, not their positions in the remapped palette.
const picture=await scene.loadSprites();
assert.equal(picture.length,2048+6400*3360);
assert.equal(picture[2048],0);
for(const [x,y,index] of [[2737,1768,145],[2730,1641,27],[2647,1622,47],[2720,1849,16]]){
 const slot=picture[2048+6400*y+x];
 for(const [i,palette] of [scene.colors,scene.evening].entries()){
  const offset=i*1024+4*slot;
  assert.deepEqual([...picture.subarray(offset,offset+4)],[...palette.subarray(3*index,3*index+3),255]);
 }
}
const {lots,materials,paint,vents,vent,detailHeight,detailData,raised,modules,layout,sheets,turnXY,footprints,trim,
 patterns,partners,debris,replaced,architecture,vegetation,seen,sheetY,rowHeight,stations,transfer,
 tracks,junction,towers,tubes,posts,walks,ids,art,atlasWidth,colors,rectangles,roofs}=scene;
const texture=paint(),pix=new Uint32Array(texture.buffer);
const orientations=[0,0,0,0];
for(const {shape,x,y,z,k} of vents){
 orientations[k]++;
 if(shape!==vent||z!==32)throw Error('disconnected vent');
 const dx=[1,0,-1,0][k],dy=[0,1,0,-1][k];
 const hood=detailHeight(x+dx*6,y+dy*6),mouth=detailHeight(x-dx*12,y-dy*12);
 if(hood<77||mouth>49||mouth<45)throw Error('bad orientation '+[x,y,k,hood,mouth]);
}
console.log({orientations,homes:raised.length,triangles:detailData.length/24});
if(orientations.join()!=='12,15,13,18'||raised.length!==8||!detailData.every(Number.isFinite))throw Error('bad placements');
if(detailHeight(1456,1936)<155)throw Error('tower missing');
for(const {x,y} of raised)if(detailHeight(x,y)!==136)throw Error('cap missing');
// Sample between voxel centers and across both joins. The gallery corner
// must follow the same arc as the straight section beside it.
for(const f of [s=>detailHeight(1680+s,1872),s=>detailHeight(1584,1904+s)]){
 if(f(-16)!==34||f(0)!==26||f(16)!==18)throw Error('ramp endpoints');
 let prev=0;
 for(let i=-16;i<=16;i++){
  const grade=f(i)-f(i+1);
  if(grade<0||grade>.65||Math.abs(grade-prev)>.11||Math.abs(f(i)+f(-i)-52)>.001)throw Error('ramp kink '+[i,grade,prev]);
  prev=grade;
 }
}
for(const s of [-16,-12.5,-3.25,0,6.5,15.75,16]){
 if(detailHeight(1936,304+s)!==10+s/2)throw Error('uphill tunnel discontinuity');
 for(const [x,y] of [[1296,2544],[656,528]])for(const side of [-1,1]){
  const deck=detailHeight(x+s,y+10.9*side);
  if(Math.abs(deck-(26-s/2))>.001)throw Error('embanked ramp discontinuity');
  if(Math.abs(s)<16&&Math.abs(detailHeight(x+s,y+11.1*side)-(deck-2))>.001)throw Error('missing grass shoulder');
 }
}
// Cast oblique rays at two heights on each side. An upright wall intersects
// at the same lateral offset even where the road descends or turns.
for(const drop of [.25,1.75]){
 for(const sign of [-1,1]){
  const z=26-drop,slope=sign/2,offset=sign*11-slope*z;
  if(Math.abs(detailHeight(1680,1872+offset,0,slope)-z)>.001||
     Math.abs(detailHeight(1584+offset,1904,slope,0)-z)>.001)throw Error('tilted ramp side');
 }
 const z=34-drop,d=(27-z)/Math.SQRT2;
 if(Math.abs(detailHeight(1600-d,1888-d,-Math.SQRT1_2,-Math.SQRT1_2)-z)>.001)throw Error('tilted bend');
}
const types=[19,31,32,34,39,40,41,43,44,45,46,47,48,49,50,51,52,54,55];
let panels=0,roads=0;
for(const [p,instance] of modules){
 const t=layout[p];if(!types.includes(t))continue;
 const {first,n,z}=instance;
 const bend=t>=39&&t<=41,approach=t===19||t>=43&&t<=51;
 let count=0,repeat=0,max=-Infinity;
 for(let i=first*8;i<(first+n)*8;i+=48){
  const v=detailData.subarray(i,i+48);
  for(let j=0;j<48;j+=8)if(v[j+7]!==1||v[j+3]<=0)throw Error('missing road shadow or face light '+[t,p,i+j]);
  max=Math.max(max,v[2],v[10],v[18],v[42]);
  if(v[4]<trim(0,0)[0]||v[4]>=trim(11,0)[0]||v[5]!==trim(0,0)[1])continue;
  if(v[0]!==v[40]||v[1]!==v[41]||Math.abs(v[2]-v[42]-2)>.00002||v[8]!==v[16]||v[9]!==v[17]||Math.abs(v[10]-v[18]-2)>.00002)throw Error('bad girder '+p);
  count++;repeat+=(v[12]-v[4])/16;
 }
 if(count!==(bend?48:approach?4:t===54||t===55?64:8)||Math.abs(repeat-(bend?13:approach?32:16))>.001)throw Error('trim coverage '+[t,p,count,repeat]);
 if(t===19&&max!==z+16)throw Error('pier detached');
 panels+=count;roads++;
}
console.log({panels,roads});
// The lamp is an overlay, so casting down must still hit both it and the street.
for(const t of [14,15]){
 const {x,y,z}=modules.get(layout.indexOf(t));
 if(Math.abs(detailHeight(x+(t===14?11:-14),y+(t===14?-14:11))-z-15.6)>.01||
    detailHeight(x,y)!==z+2)throw Error('missing lamp or road '+t);
}
function surfaceColor(item,x,y){
 const v=detailData;
 for(let i=8*item.first;i<8*(item.first+item.n);i+=24){
  const bx=v[i+8]-v[i],by=v[i+9]-v[i+1],cx=v[i+16]-v[i],cy=v[i+17]-v[i+1];
  const det=bx*cy-by*cx;if(!det)continue;
  const dx=x+item.x-v[i],dy=y+item.y-v[i+1];
  const b=(dx*cy-dy*cx)/det,c=(dy*bx-dx*by)/det;
  if(b<-.00001||c<-.00001||b+c>1.00001)continue;
  const interp=k=>Math.floor(v[i+k]*(1-b-c)+b*v[i+8+k]+c*v[i+16+k]);
  const p=4*(interp(4)+atlasWidth*interp(5));
  return colors.findIndex((s,j)=>!(j%3)&&s===texture[p]&&colors[j+1]===texture[p+1]&&colors[j+2]===texture[p+2])/3;
 }
 throw Error('surface hole '+[x,y,item.x,item.y]);
}
// Expected exits in CITYMAP.DAT order, independent of the painted rotation.
const streetPorts=['EW','NS','EW','NS','EW','NS','EW','NS','NW','ES','NE','SW','NEW','NSW','ESW','NES','NESW'];
let streets=0,exits=0;
for(const [p,item] of modules){
 const t=layout[p];
 if(!(t>=14&&t<=30||t>=43&&t<=51||t>=178&&t<=193||t>=937&&t<=940))continue;
 const worn=t>=178&&t<=193,stripe=worn?73:139;
 const directions=t>=937?['EW','NS','NS','EW'][t-937]:worn?streetPorts[t-178]:
                  t>=43?['NEW','NSW','ESW','NES','NESW','EW','NS','EW','NS'][t-43]:streetPorts[t-14];
 for(let k=0;k<4;k++){
  const connected=directions.includes('NESW'[k]);
  const at=(w,s=14)=>surfaceColor(item,...turnXY(w,-s,k));
  for(const w of [-.5,.5])if((at(w)===stripe)!==connected)throw Error('stripe '+[t,k,w,connected,at(w)]);
  if(!connected)continue;
  for(const sign of [-1,1]){
   if(at(sign*1.5)===stripe)throw Error('wide dash '+[t,k]);
   if(at(sign*10.6,15.75)!==(worn?87:26))throw Error('missing curb '+[t,k,sign,at(sign*10.6,15.75)]);
   if(!worn&&at(sign*13,15)!==22)throw Error('sidewalk '+[t,k,sign,at(sign*13,15)]);
   if((t===14||t===15||t===178||t===179)&&at(sign*15.875,12)!==(worn?195:24))throw Error('open sidewalk slab '+[t,k,sign]);
  }
  exits++;
 }
 streets++;
}
console.log({streets,exits});
if(streets!==1138||exits!==2413)throw Error('missing street connections');
for(const r of [0,4,13.5,22,28,30]){
 const straight=detailHeight(1900,1984+r),corner=detailHeight(1920+r*.6,1984+r*.8);
 if(Math.abs(straight-corner)>.1||Math.abs(straight-(50+14*Math.sqrt(1-(r/32)**2)))>.1)throw Error('broken gallery arc');
}
for(const [x,y] of [[2161,1675],[1361,971]]){
 const top=detailHeight(x,y),side=detailHeight(x+26,y);
 if(top<90||top>105||side>=top||side<80||Math.abs(side-detailHeight(x,y-26))>.01)throw Error('broken dome');
}
const plant=modules.get(layout.indexOf(694));
if(!plant||[...modules.values()].filter(i=>i===plant).length!==60)throw Error('incomplete plant');
// Invert the classic projection for two exposed patches of CITY 672. A flat
// fill or shuffled palette keeps the silhouette but loses these exact pixels.
for(const [left,top,width] of [[20,22,8],[36,12,5]]){
 for(let v=top;v<top+4;v++)for(let u=left;u<left+width;u++){
  const dx=(u+64.5-160)/2,dy=v+96.5-116;
  assert.equal(surfaceColor(plant,dy+dx,dy-dx),art[672*3185+65*v+u],`roof at ${u},${v}`);
 }
}
for(const sign of [-1,1]){
 const y=458.1+sign*41;
 const picks=[[2610,y,63],[2620.5,y,86],[2599.5,y,86],[2608,456+sign*73,72],[2610,458.1,68]];
 for(const side of [-1,1])for(const i of [0,1,2]){
  const x=2610+side*(14+4*i),row=458.1+sign*(12+4*i);
  picks.push([x,458.1+sign*22.11,60],[x,458.1+sign*22.09,60],
             [2610+side*11.99,row,60],[2610+side*12.01,row,60],[x,row,60]);
  // The next step out must see the street below the plant's base at z=16.
  if(detailHeight(x,row-sign*4)>=16)throw Error('plant fin extends past step '+[x,row]);
 }
 for(const [px,py,expected] of picks)if(Math.abs(detailHeight(px,py)-expected)>.01)throw Error('plant pick '+[px,py,detailHeight(px,py),expected]);
}
for(const [i,a] of sheets.entries())for(const b of sheets.slice(i+1)){
 if(a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.image.length/b.w&&b.y<a.y+a.image.length/a.w)throw Error('overlapping atlas sheets');
}
for(let p=0;p<layout.length;p++){
 if(layout[p]>=94&&layout[p]<=109&&(!vegetation.has(p)||!modules.has(p)))throw Error('missing garden or grove '+p);
}
// Compare physical faces, ignoring baked lighting and the choice of quad diagonal.
function faces(shape,turn){
 const v=shape.vertices,keys=[];
 for(let i=0;i<v.length;i+=48){
  const corners=[0,8,16,40].map(offset=>{
   const j=i+offset;
   return [...turnXY(v[j],v[j+1],turn),v[j+2]].map(a=>Math.round(a*10000)).join(',');
  });
  keys.push(corners.sort().join('/'));
 }
 return keys.sort().join('|');
}
const parcels=ps=>new Set([...ps].map(p=>footprints[p%10000]).filter(Boolean));
const matched=new Set(),individual=new Set(),located=new Set();
const buildingShapes=new Set(patterns.values());
for(const [key,{q,turn}] of partners){
 const p=key>>1;
 if(footprints[q%10000]!==footprints[p%10000]||Math.floor(p/10000)!==Math.floor(q/10000)||debris(layout[q]))throw Error('wrong facade');
 if(replaced.has(p))continue;
 matched.add(p);if(p!==q)individual.add(p);
}
for(const p of architecture){
 const {shape}=modules.get(p);
 if(!replaced.has(p)||!buildingShapes.has(shape)||layout[p]<134)throw Error('unexpected replacement '+p);
 located.add(modules.get(p));
}
// Count building cells only, including the separately installed domes,
// raised homes and cross tower. A nearby road or tube cannot qualify a lot.
const lotsChecked=parcels(seen),modeled=[...seen].filter(p=>modules.has(p)),geometric=parcels(modeled);
console.log({checked:lotsChecked.size,matchedLots:parcels(matched).size,geometricLots:geometric.size,modeled:modeled.length,projected:seen.size-modeled.length,placements:located.size,tiles:architecture.size,differentTile:individual.size,patterns:patterns.size,atlas:sheetY+rowHeight});
if(geometric.size!==lots.length||modeled.length<4395)throw Error('missing Novice buildings');
const fallback=new Map();
for(const p of seen){
 const t=layout[p];
 if(!modules.has(p)){
  const lot=footprints[p%10000]-1;
  fallback.set(lot,(fallback.get(lot)??0)+1);
 }
 if((t>=134&&t<=140||t>=197&&t<=208||t>=896&&t<=908||t===161)&&!modules.has(p))throw Error('unmodeled storey '+p);
}
console.log('Projected cells by lot:',[...fallback].sort((a,b)=>b[1]-a[1]));
if(fallback.has(1)||fallback.has(44))throw Error('incomplete Senate or spaceport');
// Probe the copper cap and bed, bent pipe and roof, spaceport fins and
// wall join, terminal lettering, concourse and both wings of the Senate.
for(const [x,y,h] of [
 [1872,248,31],[1884,248,24],[2204,267,131],[2224,272,114],
 [1424,1654,92.5],
 // Upper plate, exposed lower step, then bare plinth on both sides.
 [1417,1654,68],[1431,1654,68],[1414,1654,66],[1434,1654,66],
 [1410,1654,64],[1438,1654,64],[1417,1658,66],[1431,1658,66],
 // Both tailplanes rise outwards.
 [1415.5,1637,81],[1432.5,1637,81],[1410,1637,81.85],[1438,1637,81.85],
 [1632,1637,64], // Adjacent tips must not form a bridge.
 [1412,1645,66],[1436,1645,66],
 [1424,1439.9,64],[1424,1440.1,64],
 [1632,1376,151],[1594,1376,151],[1670,1376,151],[1523,1360,158],
 [1840,1200,45.5],[464,528,142],[518,528,104],[566,436,53],[566,620,53]
]){
 if(Math.abs(detailHeight(x,y)-h)>.01)throw Error('bad building pick '+[x,y,detailHeight(x,y)]);
}
// Steel and limestone keep the order of the painted pixels, even across a repeat.
for(const [c,t,x,y,w,h] of [[23,398,20,30,16,8],[64,770,30,11,11,11]]){
 const {image}=materials.get(c),stride=Math.sqrt(image.length);
 for(let j=0;j<2*h;j++)for(let i=0;i<2*w;i++)
  assert.equal(image[j*stride+i],art[t*3185+(y+j%h)*65+x+i%w]);
}
const terminal=modules.get(layout.indexOf(504)).shape.vertices;
// A single source pixel must cover the entire 2x2 footprint sampled by the public bake.
function hasColumn(vertices,indices){
 const expected=indices.map(c=>colors[3*c]|colors[3*c+1]<<8|colors[3*c+2]<<16);
 for(let i=0;i<vertices.length;i+=48){
  const u=vertices[i+44],v=vertices[i+45];
  if(vertices[i+5]-v<2*indices.length)continue;
  for(let x=Math.ceil(u);x<vertices[i+20];x+=2){
   const start=x+atlasWidth*Math.round(v);
   if(expected.every((color,j)=>{
    const p=start+2*j*atlasWidth;
    return pix[p]===color&&pix[p+1]===color&&pix[p+atlasWidth]===color&&pix[p+atlasWidth+1]===color;
   }))return true;
  }
 }
 return false;
}
const windowColumn=Array.from({length:16},(_,y)=>art[780*3185+(10+y)*65+19]);
assert(hasColumn(modules.get(layout.indexOf(781)).shape.vertices,windowColumn),'Senate paired windows');
// The first letter has a continuous upright across the seam between two sprites.
assert(hasColumn(terminal,[73,...Array(11).fill(207),69,71]),'terminal plaque lettering');
// The terminal's solid rear wall should retain CITY 558's steel shades without
// stamping the same 18 by 9 patch across its whole width and height.
const steel=materials.get(27);
const shades=new Set([...steel.image].map(c=>colors[3*c]|colors[3*c+1]<<8|colors[3*c+2]<<16));
const rear=terminal.findIndex((x,i)=>i%48===0&&x===-94&&terminal[i+1]===-31&&terminal[i+8]===94);
assert(rear>=0);
const origin=Math.floor(terminal[rear+4])+atlasWidth*Math.floor(terminal[rear+21]);
for(const offset of [steel.w,steel.h*atlasWidth]){
 let changes=0;
 for(let y=0;y<40;y++)for(let x=0;x<40;x++){
  const p=origin+y*atlasWidth+x;
  assert(shades.has(pix[p]));
  if(pix[p]!==pix[p+offset])changes++;
 }
 assert(changes>160,'repeating terminal wall');
}
for(const [t,num,rotation] of [[889,10,1],[417,1,1],[900,22,1],[899,36,1],[206,83,0],[257,13,2],[234,7,0],[301,5,2],[782,2,2],[652,3,0],[268,2,2],[280,2,2]]){
 const pieces=[...architecture].filter(p=>layout[p]===t);
 if(pieces.length!==num)throw Error(t+' count '+pieces.length);
 for(const p of pieces){
  const item=modules.get(p);
  if(!detailHeight(item.x,item.y))throw Error('cannot pick '+p);
  if(rotation&&faces(item.shape,0)!==faces(item.shape,rotation))throw Error('asymmetric piece '+t);
 }
}
for(const family of [[911,909,925,913],[912,910,924,926],[916,914,928,918],[917,915,927,929]]){
 for(let k=0;k<4;k++)if(faces(patterns.get(String(family[0])),k)!==faces(patterns.get(String(family[k])),0))throw Error('gallery mismatch '+family[k]);
}
const nextMask=m=>(m&7)<<1|(m&8)>>3;
for(const [code,shape] of stations){
 const rotated=nextMask(code)|nextMask(code>>4)<<4|nextMask(code>>8)<<8;
 if(faces(shape,1)!==faces(stations.get(rotated)??transfer(rotated),0))throw Error('asymmetric tower '+code);
}
for(const [mask,shape] of tracks){
 const rotated=nextMask(mask)|(mask&48);
 if(faces(shape,1)!==faces(tracks.get(rotated)??junction(rotated,rotated&16),0))throw Error('asymmetric tube '+mask);
}
console.log('Quarter-turn geometry matches for',stations.size,'tower and',tracks.size,'tube configurations');
const ports=['NS','EW','','E','N','S','W','E','N','S','W','SW','NE','ES','NW','EW'];
function rim(p,k){
 const {first,n}=modules.get(p),points=new Set();
 const x=p%100*32+16,y=(Math.floor(p/100)%100)*32+16,z=Math.floor(p/10000)*16;
 for(let i=first*8;i<(first+n)*8;i+=8){
  const a=detailData[i]-x,b=detailData[i+1]-y,h=detailData[i+2]-z;
  if([-b,a,b,-a][k]===16&&h>=0&&h<16)points.add([k%2?b:a,h].join());
 }
 return [...points].sort().join('|');
}
let joins=0,docks=0,external=0;
const perDirection=[0,0,0,0],groups={};
for(let p=0;p<layout.length;p++){
 const t=layout[p];
 if(t>=72&&t<=93||t===209||t===210){if(!replaced.has(p)||!modules.has(p))throw Error('missing transit '+p)}
 if(t===90){
  const item=modules.get(p),{x,y,z,first,n}=item;
  // Some stations sit under a higher residential roof. Check their own mesh as well as the pick.
  let crest=0;for(let i=first*8+2;i<(first+n)*8;i+=8)crest=Math.max(crest,detailData[i]);
  if(crest!==z+48||detailHeight(x,y)<z+48)throw Error('missing roof '+p);
  let links=0;
  for(let dz=0;dz<3;dz++)for(let k=0;k<4;k++)if(rim(p+dz*10000,k))links++;
  groups[links]=(groups[links]||0)+1;
 }
 if(t<72||t>87)continue;
 for(const dir of ports[t-72]){
  const k='NESW'.indexOf(dir),next=p+[-100,1,100,-1][k],other=layout[next],a=rim(p,k);
  if(!a||a.split('|').length!==28)throw Error('incomplete arch '+p+' '+dir+' '+a);
  if(other===208){external++;continue}
  if(a!==rim(next,(k+2)%4))throw Error('mismatched join '+p+' '+dir);
  if(other>=88&&other<=90){docks++;perDirection[(k+2)%4]++}else joins++;
 }
}
console.log({towers:towers.length,tubes:tubes.length,posts:posts.length,walks:walks.length,variants:stations.size,joins,docks,external,perDirection,groups});
if(towers.length!==111||tubes.length!==424||posts.length!==138||walks.length!==35||docks!==168||external!==8||groups[3]!==10)throw Error('wrong transit counts');
let missing=0,covered=0,unchanged=0;
for(const id of ids)for(let i=0;i<3185;i++){
 const rgba=pix[atlasWidth*((id>>5)*64+8+Math.floor(i/65))+(id%32)*80+8+i%65];
 const source=art[id*3185+i];
 if(source){
  for(let k=0;k<3;k++)if((rgba>>8*k&255)!==colors[3*source+k])throw Error('modified source');
  unchanged++;
 }else{
  missing++;if(rgba!==0)covered++;
 }
}
let baseFaces=0;
for(let j=0;j<rectangles.length;j+=8){
 const z=rectangles[j+2],t=rectangles[j+6],rear=rectangles[j+7];
 if(z<32)baseFaces++;
 if(!ids.has(t)||!ids.has(rear%1024))throw Error('bad tile');
}
console.log({placements:layout.filter(Boolean).length,ids:ids.size,unchanged,missing,covered,roofCount:roofs.length,baseFaces});
if(baseFaces!==175016||roofs.length!==2||ids.size!==876||unchanged!==1124013||covered!==missing)throw Error('incomplete CITYMAP1 reconstruction');
