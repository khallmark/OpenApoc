// Recover a continuous view before projecting it. A single CITY sprite can contain
// both a finished facade and debris that is covered by the next sprite upstairs.
const modules=new Map(), sheets=[], instances=[];
let sheetX=8,sheetY=2180,rowHeight=0;
function composite(rows,size=1){
 const w=size*64+1,h=16*rows.length+32*size+1,image=new Uint8Array(w*h);
 rows.forEach((row,k)=>row.forEach((t,i)=>{
  if(!t)return;
  const x=i%size,y=Math.floor(i/size),l=32*(size-1+x-y),v=16*(rows.length-1-k+x+y);
  for(let b=0;b<49;b++)for(let a=0;a<65;a++){
   const color=art[t*3185+b*65+a];if(color)image[(v+b)*w+l+a]=color;
  }
 }));
 // Extend the outline for filtering at grazing angles.
 for(let i=0;i<w;i++){
  let last=0;
  for(let j=0;j<h;j++)if(image[j*w+i])last=image[j*w+i];else image[j*w+i]=last;
  for(let j=h-1;j>=0;j--)if(image[j*w+i])last=image[j*w+i];else image[j*w+i]=last;
 }
 const sample=sheet(image,w,h);
 sheets.at(-1).picture=rows.flat().find(Boolean);
 return sample;
}
// Enhanced asks each sheet for its picture or its plain ink, see citysurfaces.mjs.
function sheet(image,w,h,gap=15){
 if(sheetX+w+gap>atlasWidth){sheetX=8;sheetY+=rowHeight+12;rowHeight=0}
 const ox=sheetX,oy=sheetY;sheetX+=w+gap;rowHeight=Math.max(rowHeight,h);
 if(sheetX>atlasWidth||oy+h>=atlasHeight-1)throw Error('Composite atlas overflow');
 sheets.push({x:ox,y:oy,w,image});
 return (u,v)=>[ox+clamp(u,1,w-2),oy+clamp(v,1,h-2)];
}
const stack=(...tiles)=>composite(tiles.map(t=>[t]));
const turnXY=(x,y,k)=>[[x,y],[-y,x],[-x,-y],[y,-x]][k];
// Clean rectangles from CITY, clear of rubble, lettering and neighbouring floors.
// Each palette ramp uses the relief of one material. Shift its midtone for trim
// and shaded faces without crossing into a different material at dusk.
// The first matching ramp wins. Overlap lets darker shades borrow a highlight.
// low, high, sprite, left, top, width, height, source midtone
const finishes=[
 [6,11,490,19,8,14,10,7], [16,19,229,45,18,11,10,17],
 [20,25,398,20,30,16,8,23], [25,27,558,7,24,18,9,27],
 [28,39,317,34,16,14,10,36], [52,63,384,24,27,6,8,106],
 [64,65,770,30,11,11,11,64], [66,75,248,23,21,9,8,72],
 [76,85,766,16,16,32,9,84], [85,87,206,13,27,12,8,87],
 [88,99,907,40,8,7,4,93], [100,111,384,24,27,6,8,106],
 [112,123,900,18,9,29,13,122], [124,135,638,27,15,22,12,129],
 [136,142,247,11,30,8,4,140], [143,147,476,10,10,10,10,21],
 [148,159,370,32,5,7,7,149], [172,183,672,22,20,13,8,178],
 [184,195,523,29,21,20,12,22], [196,207,229,45,18,11,10,17],
 [208,215,770,30,11,11,11,64], [224,229,909,26,23,10,8,225],
 [230,244,476,10,10,10,10,21]
];
const materials=new Map();
const panelSize=80;
function material(c){
 if(!materials.has(c)){
  const finish=finishes.find(([a,b])=>c>=a&&c<=b);
  if(!finish)return;
  const [lo,hi,t,u,v,w,h,mid]=finish;
  const contrast=lo===6||lo===66?1:2;
  const image=new Uint8Array(panelSize*panelSize);
  for(let y=0;y<panelSize;y++)for(let x=0;x<panelSize;x++){
   let source=art[t*3185+(v+y%h)*65+u+x%w];
   // The Senate's stone mixes warm and cool flecks from two other ramps.
   if(t===766)source=source===144?85:source===194?83:source;
   const relief=source?clamp(source-mid,-contrast,contrast):0;
   image[y*panelSize+x]=clamp(c+relief,lo,hi);
  }
  // Each panel already has six texels of internal padding on both sides.
  materials.set(c,{sample:sheet(image,panelSize,panelSize,8),image,w,h,plain:c});
  sheets.at(-1).plain=c;
 }
 return materials.get(c);
}
// Stagger small intact patches from the indexed sprite. The offset depends on
// the patch alone, so it stays fixed across camera moves and palette changes.
function wallPanel({image,w,h,plain}){
 const wall=new Uint8Array(image.length);
 for(let y=0;y<panelSize;y++)for(let x=0;x<panelSize;x++){
  const row=y>>1,col=(x+(row&1))>>1;
  const id=Math.imul(row*panelSize+col,0x9e3779b1);
  const seed=Math.imul(id^(id>>>16),0x85ebca6b);
  const u=(x+(seed>>>16))%w,v=(y+(seed&65535))%h;
  wall[y*panelSize+x]=image[v*panelSize+u];
 }
 const sample=sheet(wall,panelSize,panelSize,8);
 sheets.at(-1).plain=plain;
 return sample;
}
// Finish each unique model before instancing. Project along the dominant normal
// (including triangle fans), keeping adjacent panels in the same local phase.
function clad(shape,finishFor=material){
 const v=shape.vertices;
 for(let i=0;i<v.length;i+=48){
  if(!v[i+6])continue;
  const c=Math.floor(v[i+4]),finish=finishFor(c);
  if(!finish)continue;
  const {w,h}=finish;
  const a=[0,1,2].map(j=>v[i+16+j]-v[i+j]),b=[0,1,2].map(j=>v[i+40+j]-v[i+8+j]);
  const n=[0,1,2].map(j=>Math.abs(a[(j+1)%3]*b[(j+2)%3]-a[(j+2)%3]*b[(j+1)%3]));
  const axis=n.findIndex(x=>x>=Math.max(...n)-1e-7);
  // The diagonal cross product gives twice the projected area. Leave cyan glass,
  // roofs and details smaller than one 32 by 16 tile face alone.
  const wall=axis!==2&&n[axis]>=2*32*16&&!(c>=224&&c<=229);
  const sample=wall?(finish.wall??=wallPanel(finish)):finish.sample;
  function coordinate(j,period,sign){
   const values=[0,8,16,40].map(k=>sign*v[i+j+k]),low=Math.min(...values),span=Math.max(...values)-low;
   const start=wall?clamp(panelSize/2+low,6,Math.max(6,panelSize-6-span))
                   :6+low-period*Math.floor((low+1e-7)/period);
   const scale=Math.min(1,(panelSize-6-start)/Math.max(1,span));
   return k=>start+(sign*v[k+j]-low)*scale;
  }
  const u=coordinate(axis===0?1:0,w,1),t=coordinate(axis===2?1:2,h,axis===2?1:-1);
  for(let k=i;k<i+48;k+=8){
   [v[k+4],v[k+5]]=sample(u(k),t(k));v[k+6]=0;
  }
 }
 return shape;
}
function model({shadows=false}={}){
 const vertices=[];
 function quad(a,b,c,d,paint,light=1,receiver=+shadows){
  const flat=typeof paint==='number',corners=[a,b,c,d];
  for(const i of [0,1,2,0,2,3]){
   const p=corners[i];
   const [u,v]=flat?[paint+.5,atlasHeight-.5]:Array.isArray(paint)?paint[i]:paint(...p);
   vertices.push(...p,light,u,v,+flat,receiver);
  }
 }
 function frustum(x,y,w,z,X,Y,W,Z,sides,cap){
  const corners=(a,b,r,h)=>[[-r,-r],[r,-r],[r,r],[-r,r]].map(([i,j])=>[a+i,b+j,h]);
  const l=corners(x,y,w,z),u=corners(X,Y,W,Z);
  for(let i=0;i<4;i++){
   const j=(i+1)%4;
   quad(l[i],l[j],u[j],u[i],Array.isArray(sides)?sides[i]:sides,[.86,.83,1,.97][i]);
  }
  if(cap)quad(...u,cap);
 }
 return {vertices,quad,frustum};
}
// A shape from the City's GLB models, by its name there. A material other than an
// ink names one of the pictures, a function from texels to the atlas.
const parts=cityParts(CITY_MODELS.map(data=>Uint8Array.from(atob(data),c=>c.charCodeAt(0))));
function authored(name,pictures={},options){
 if(!parts.has(name))throw Error(`The City's GLB models have no ${name}`);
 const part=model(options);
 for(const {corners,ink,picture,uv,light} of parts.get(name)){
  if(picture&&!pictures[picture])throw Error(`${name} needs the picture ${picture}`);
  part.quad(...corners,picture?uv.map(at=>pictures[picture](...at)):ink,light);
 }
 return part;
}
function place(shape,p,k=0,levels=1,radius=24){
 const x=(p%100)*32+16,y=(Math.floor(p/100)%100)*32+16,z=Math.floor(p/10000)*16;
 const instance={shape,x,y,z,k,radius};instances.push(instance);
 for(let i=0;i<levels;i++){const pos=p+i*10000;replaced.add(pos);modules.set(pos,instance)}
 return instance;
}

// The rounded side faces +X. Each sheet has its own lighting. Use both rear
// views for the shell and the two forward views for the blades and arch.
function makeVent(){
 const shape=authored('wall-straight-outer-top'),{quad}=shape;
 const views=[stack(132,126,122),stack(133,127,123),stack(131,128,124),stack(130,129,125)];
 const sample=(k,u,v)=>{
  const [x,y]=views[k](u,v),s=sheets[k];return s.image[(Math.floor(y)-s.y)*s.w+Math.floor(x)-s.x];
 };
 // Trace the three overlapping metal courses. Keep their seams horizontal
 // rather than projecting the curved seam from one side onto the other.
 const levels=[[10,16],[21,15.7],[21.6,15],[22,15.8],[27,15.2],[33.5,14],[34,13.3],[34.5,14],[38,12.9],[42,11],[45,8],[47,5],[48,0]];
 for(let j=1;j<levels.length;j++){
  const [z,r]=levels[j-1],[Z,R]=levels[j];
  const shell=(a,r,z)=>[r*Math.cos(a),r*Math.sin(a),z];
  for(let i=-12;i<12;i++){
   const a=i*Math.PI/24,b=(i+1)*Math.PI/24,k=i>=0?0:1;
   const skin=(x,y,h)=>{
    const v=j<3?55:j<7?43:clamp(69-h,21,31);
    const u=(j<7?32:35)-y*(j<7?.73:.54);
    return views[k](k?Math.min(u-1,j<3?34:37):Math.max(u,j<7?21:24),v);
   };
   quad(shell(a,r,z),shell(b,r,z),shell(b,R,Z),shell(a,R,Z),j===2||j===6?147:skin);
  }
  for(const sign of [-1,1]){
   const band=(x,w,h)=>[x,sign*w,h];
   const red=sign>0?sample(0,15,42):j<9?sample(1,47,42):[39,38,36,34][j-9];
   quad(band(-8,r,z),band(0,r,z),band(0,R,Z),band(-8,R,Z),red,.87+.16*j/levels.length);
   quad(band(-8,r,z),band(-8,r*.86,z),band(-8,R*.86,Z),band(-8,R,Z),39);
   quad(band(-8,r*.86,z),band(-5,r*.86,z),band(-5,R*.86,Z),band(-8,R*.86,Z),182);
  }
  quad([-5,-r,z],[-5,r,z],[-5,R,Z],[-5,-R,Z],87);
 }
 // Sample one slat in each lit orientation, rectifying the diagonal first.
 // Repeat along the height with a real recess behind every blade.
 const blade=(k,phase)=>{
  const u=k===3?25:39;
  return sample(k,u,35+phase);
 };
 for(let i=0;i<5;i++){
  const z=16+5.9*i,w=[13.6,13.3,12.8,11.7,10][i],W=[13.3,12.8,11.7,10,6.4][i];
  quad([-8,-w,z+1],[-8,w,z+1],[-5,W,z+4.4],[-5,-W,z+4.4],blade(3,-1));
  quad([-8,-w,z],[-8,w,z],[-8,w,z+1],[-8,-w,z+1],blade(2,1));
  quad([-8,-w,z+1],[-8,w,z+1],[-7.5,w,z+2],[-7.5,-w,z+2],blade(3,2));
 }
 quad([-16,-15,13],[-16,15,13],[-8,15,16],[-8,-15,16],23);
 return shape;
}
const vent=clad(makeVent()),vents=[],walls=new Map();
vent.wall='vent';
for(let p=10000;p<layout.length;p++){
 const t=layout[p];
 if(t>=122&&t<=125){
  const k=t-122;
  if(layout[p-10000]===126+k&&layout[p-20000]===[132,133,131,130][k]){
   vents.push(place(vent,p-20000,k,3));
  }
 }
 if(t<110||t>121)continue;
 const bend=t<118,inside=t<114,top=!(layout[p+10000]>=110&&layout[p+10000]<=133);
 const k=bend?[2,3,1,0][(t-110)%4]:[2,3,1,0][t-118];
 const key=4*Number(bend)+2*Number(inside)+Number(top);
 if(!walls.has(key))walls.set(key,clad(authored(`wall-${bend?'bent':'straight'}-${inside?'inner':'outer'}-${top?'top':'lower'}`)));
 if(top)walls.get(key).wall=bend?'bent':'straight';
 place(walls.get(key),p,k);
}

function makeTower(rows){
 const shape=model(),{quad,frustum}=shape,view=composite(rows,3);
 // Both facades in the composite are unobstructed between the corner shafts.
 // Unskew those panels separately; do not carry the shaft across a side wall.
 const front=(x,y,z)=>view(58+x*.92,210+.46*x-z);
 const right=(x,y,z)=>view(134-y*.92,210+.46*y-z);
 const panels=[(x,y,z)=>front(-x,-y,z),right,front,(x,y,z)=>right(-x,-y,z)];
 for(let k=0;k<4;k++){
  const edge=(u,v,z)=>[...turnXY(u,-v,k),z];
  const profile=[[16,37],[43,37],[46,38],[58,38],[61,36],[87,36],[89,38],[94,38],[96,36],[125,36],[127,38],[128,38]];
  for(let j=1;j<profile.length;j++){
   const [z,w]=profile[j-1],[Z,W]=profile[j];
   quad(edge(-23,w,z),edge(23,w,z),edge(23,W,Z),edge(-23,W,Z),panels[k]);
  }
  // Tapered red ribs meet the four white diagonal roof beams.
  quad(edge(-3,0,140),edge(3,0,140),edge(3,38,128.2),edge(-3,38,128.2),33);
  for(const s of [-3,3])quad(edge(s,0,128),edge(s,0,140),edge(s,38,128.2),edge(s,38,128),39);
  const beam=(u,v,z)=>edge((v+u)*Math.SQRT1_2,(v-u)*Math.SQRT1_2,z);
  quad(beam(-3,0,140.3),beam(3,0,140.3),beam(3,44,140.3),beam(-3,44,140.3),16);
  for(const s of [-3,3])quad(beam(s,0,128),beam(s,0,140.3),beam(s,44,140.3),beam(s,44,128),s>0?85:26);
 }
 frustum(0,0,34,16,0,0,34,127,110,16);
 quad([-38,-38,128],[38,-38,128],[38,38,128],[-38,38,128],17);
 const outline=[[21,21],[39,21],[41,24],[41,34],[34,41],[24,41],[21,39]];
 for(let k=0;k<4;k++){
  for(let i=0;i<outline.length;i++){
   const point=(j,z)=>[...turnXY(...outline[j%outline.length],k),z];
   const shaft=(x,y,z)=>{
    const [a,b]=turnXY(x,y,(4-k)%4);
    return view(96+(a-b)*.94,226-z-.22*Math.abs(a-b));
   };
   const end=i===0||i===6;
   quad(point(i,0),point(i+1,0),point(i+1,126),point(i,126),end?110:shaft);
   quad(point(i,126),point(i+1,126),point(i+1,138),point(i,138),i<3?85:26);
  }
  const [x,y]=turnXY(32,32,k);
  frustum(x,y,8,128,x,y,9,142,[26,85,24,146],17);
  frustum(x,y,9,142,x,y,10,144,19,(u,v)=>view(96+.82*((u-x)-(v-y)),16+.41*((u-x)+(v-y))));
 }
 return shape;
}
for(let p=0;p<layout.length;p++)if(layout[p]===573){
 const base=p-80000,rows=[];
 for(let z=0;z<9;z++)rows.push([-101,-100,-99,-1,0,1,99,100,101].map(d=>layout[base+z*10000+d]));
 if(rows[8].some(t=>t<565||t>573))continue;
 // Only the corner shafts reach the pavement. Keep the grove under the centre.
 const tower=place(clad(makeTower(rows)),base,0,0,62);
 for(let z=0;z<9;z++)for(let j=-1;j<=1;j++)for(let i=-1;i<=1;i++){
  const pos=base+z*10000+100*j+i;
  if(z||layout[pos]>=359){replaced.add(pos);modules.set(pos,tower)}
 }
}

// The support sprites 904–906 have solid collision cubes, even between the
// struts. Match their open silhouettes without altering the raw voxel mode.
function house(tall){
 const shape=model(),{frustum}=shape,lower=stack(908,907),cap=stack(896);
 function floor(z){
  const side=(x,y,h)=>lower(32+x-y,48+(x+y)*.5-(h-z));
  const rear=(x,y,h)=>side(-x,-y,h);
  frustum(0,0,16,z,0,0,16,z+32,[rear,side,side,rear],side);
 }
 floor(0);
 for(const i of [-1,1])for(const j of [-1,1]){
  const x=9*i,y=9*j;
  if(tall){
   const metal=[84,85,79,80];
   frustum(i*12,j*12,2.7,32,x,y,1.9,47,metal);
   frustum(x,y,1.9,47,x,y,1.9,82,metal);
   frustum(x,y,1.9,82,x,y,6,94,metal);
  }else{
   for(const dir of [-1,1]){
    const foot=[159,123,93,94];
    frustum(x+dir*4,y,2.8,32,x+dir,y,2,47,foot);
    frustum(x,y+dir*4,2.8,32,x,y+dir,2,47,foot);
   }
   frustum(x,y,4,46,x,y,5,64,[123,123,176,119],119);
  }
 }
 if(tall)frustum(0,0,15,93,0,0,16,96,80,77);else floor(64);
 const roof=(x,y,h)=>cap(32+x-y,128-h+(x+y)*.5);
 frustum(0,0,15,96,0,0,16,104,159,roof);
 return shape;
}
const homes=[clad(house(false)),clad(house(true))],raised=[];
for(let p=0;p<layout.length;p++)if(layout[p]===908){
 const tall=layout[p+20000]===948;
 const recipe=tall?[908,907,948,951,951,950,896]:[908,907,906,904,908,907,896];
 if(recipe.every((t,i)=>layout[p+i*10000]===t))raised.push(place(homes[+tall],p,0,7));
}

// Reuse the padded sprite cells rather than allocating new composite sheets.
function tilePaint(t){
 // A shared material can come from a variant absent from this city's layout.
 ids.add(t);
 return (x,y,z)=>[80*(t%32)+40+x-y,64*(t>>5)+40+(x+y)/2-z];
}
// Unskew the four-pixel rib in sprite 52. Pad vertically against grass bleed
// and repeat horizontally through the longest edge (11 ribs on an outer turn).
function girderPaint(){
 const w=11*16+16,h=32,trim=new Uint8Array(w*h);
 for(let j=0;j<h;j++)for(let i=0;i<w;i++){
  const u=4+(((i-8)>>2)&3),v=u+7+clamp((j-8)>>2,0,3);
  trim[j*w+i]=art[52*3185+65*v+u];
 }
 const sample=sheet(trim,w,h);
 return (rib,v)=>sample(8+16*rib,8+16*v);
}
// Re-ink the markings in road coordinates, with padding for mip filtering.
// Sample the repeating, unmarked part of sprite 14 for the asphalt grain.
function pavement(length,width,mark){
 const scale=4,pad=8,w=length*scale+2*pad,h=width*scale+2*pad;
 const image=new Uint8Array(w*h);
 for(let j=0;j<h;j++)for(let i=0;i<w;i++){
  const x=(i+.5-pad)/scale,y=(j+.5-h/2)/scale;
  const s=(x*2+8)%8-4,r=(y*2+40)%4-7;
  const u=Math.floor(32+s-r),v=Math.floor(30+(s+r)/2);
  image[j*w+i]=mark(x,y)||art[14*3185+65*v+u];
 }
 const sample=sheet(image,w,h);
 sheets.at(-1).picture='street';
 return (x,y)=>sample(pad+x*scale,h/2+y*scale);
}
const dash=s=>Math.abs((s+8)%8-4)<3;
const road=pavement(8,22,(s,w)=>{
 if(Math.abs(w)>=10.25)return 26;
 if(Math.abs(w)<1&&dash(s))return 139;
});
// One road-space texture per junction, rotated to match the open streets.
// The older district uses the weathered asphalt and ochre paint of sprite 178.
function streetPaint(kind,worn=false){
 const stripe=worn?73:139;
 function sidewalk(s,d){
  if(d<11)return worn?87:26;
  const joint=Math.min(16-d,Math.abs(s-8*Math.round(s/8)));
  if(joint<.375)return worn?195:24;
  if(d<11.5||joint<.75)return worn?85:21;
  if(!worn)return 22;
  const x=Math.floor(s+2)%24,y=24+Math.floor(d-11)%5;
  return art[178*3185+65*(16+Math.floor((x+y)/2))+32+x-y];
 }
 function lane(s,w){
  if(Math.abs(w)>=10.25)return sidewalk(s,Math.abs(w));
  if(Math.abs(w)<1&&dash(s))return stripe;
 }
 function entry(x,y){
  if(x<1&&y>12&&y<15)return stripe;
  if(Math.abs(y-10)<.75&&x<10&&Math.abs(x-4*Math.round(x/4))<1)return stripe;
 }
 return pavement(32,32,(s,w)=>{
  const x=Math.abs(s-16),y=Math.abs(w);
  let color;
  if(kind==='straight'||kind==='tee'&&w>=0){
   color=lane(s,w);
  }else{
   // Round the curb where two sidewalks meet, without narrowing the exits.
   const d=13-Math.hypot(Math.max(0,13-x),Math.max(0,13-y));
   if(d>=10.25)color=sidewalk(Math.max(x,y),d);
   else if(kind==='cross')color=entry(x,y)||entry(y,x);
   else color=entry(x,y)||(y<1&&dash(s)?stripe:0);
  }
  if(color||!worn)return color;
  const u=Math.floor(s+8)%24,v=6+Math.floor(y)%4;
  return art[178*3185+65*(16+Math.floor((u+v)/2))+32+u-v];
 });
}
const straight=streetPaint('straight'),oldStraight=streetPaint('straight',true);
const tee=streetPaint('tee'),crossing=streetPaint('cross');
const oldTee=streetPaint('tee',true);
const trim=girderPaint();
// The streets, bridges, ramps and hills. Each has a node named after its number, with
// its own turn. The pictures of a road are drawn in road coordinates, those of a hill
// are the original sprites of the grass on both of its axes and of the soil below.
function texels(t){
 // A shared material can come from a variant absent from this city's layout.
 ids.add(t);
 return (u,v)=>[8+80*(t%32)+u,8+64*(t>>5)+v];
}
const paving={straight,tee,crossing,road,girder:trim,oldstraight:oldStraight,oldtee:oldTee,
 grass:texels(60),grassalong:texels(61),soil:texels(2)};
const narrowDecks=new Set([31,32,33,34,35,36,37,38,39,40,41,42,54,55,58,59]);
const isRoad=t=>(t>=14&&t<=59||t>=178&&t<=194||t>=937&&t<=940||t>=947&&t<=951||t>=953&&t<=956)&&parts.has(`scenery-${t}`);
const terrain=new Map();
for(let p=0;p<layout.length;p++){
 const t=layout[p],hill=t>=60&&t<=71;
 if(!hill&&!isRoad(t))continue;
 if(!terrain.has(t))terrain.set(t,authored(`scenery-${t}`,{...paving,tile:texels(t)},{shadows:!hill}));
 place(terrain.get(t),p);
}

/*buildings*/
/*districts*/
/*vegetation*/
/*transit*/
/*cityscenery*/
