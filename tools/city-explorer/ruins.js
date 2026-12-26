// What a shot does to the ruins of Toronto: the rules of game/ui/tileview/live3d/toronto.cpp, on the
// same cells. Keep the two in step. ruins.test.mjs holds results of the game's own code.
// toronto.js runs this file as a worker, so that a collapse never holds up a frame.
const CITY=100,TILE=32,MIDDLE=1600,GROUND=16;
// Cells are 5 units wide near the city and 10 further out. A block is 4 by 4 chunks of 32 cells.
const CHUNK=32,GROUP=4,SIDE=CHUNK*GROUP,WIDE=SIDE+3,LAYER=CHUNK*CHUNK;
const WALL=0,TORN=1,BROKEN=2,ROOF=3,RUBBLE=4;
const f32=Math.fround,clamp=(v,a,b)=>Math.min(b,Math.max(a,v));
const columnAt=(x,y)=>(y&31)*CHUNK+(x&31);

// The same number for the same place as in the game.
function chance(a,b,c=0){
 let n=Math.imul(a,1597334673)^Math.imul(b,3812015801)^Math.imul(c,2798796415);
 n=Math.imul(n^n>>>15,2246822519);n=Math.imul(n^n>>>13,3266489917);
 return f32(((n^n>>>16)&0xffffff)/0xffffff);
}
function drift(px,py){
 const x=Math.floor(px),y=Math.floor(py);
 let u=px-x,v=py-y;
 u*=u*(3-2*u);v*=v*(3-2*v);
 return (chance(x,y)*(1-u)+chance(x+1,y)*u)*(1-v)+(chance(x,y+1)*(1-u)+chance(x+1,y+1)*u)*v;
}
// Rounds halves away from zero, as lround() does.
const quarter=v=>{const q=clamp(f32(f32(v)*4),-32767,32767);return q<0?-Math.floor(.5-q):Math.floor(q+.5)};

/** Unpacks scenes/toronto.bin. Leaves out the picture of the ground, which the page has already. */
export async function readCells(stream){
 // Untouched memory costs nothing, so start with more than the file has.
 let data=new Uint8Array(1<<27),size=0;
 for(const reader=stream.pipeThrough(new DecompressionStream('deflate')).getReader();;){
  const {done,value}=await reader.read();
  if(done)break;
  if(size+value.length>data.length){const more=new Uint8Array(2*data.length);more.set(data);data=more}
  data.set(value,size);size+=value.length;
 }
 return data.subarray(0,size);
}

export class Ruins{
 /** `open` has 1 for each of the city's 100x100 tiles that lies bare. Ruins stand only there. */
 constructor(data,open){
  const view=new DataView(data.buffer,data.byteOffset,data.byteLength);
  let at=12;
  if(String.fromCharCode(...data.subarray(0,4))!=='TOR2')throw Error('Not a Toronto scene');
  const side=view.getInt32(4,true),half=view.getInt32(8,true),order=[];
  this.levels=[0,1].map(()=>{
   const cell=view.getInt32(at,true),count=view.getInt32(at+4,true);at+=8;
   const group=v=>Math.floor(Math.floor(v/(cell*CHUNK))/GROUP);
   const first=group(MIDDLE-half)*GROUP,wide=(group(MIDDLE+half)+1)*GROUP-first;
   const level={cell,first,count:wide,chunks:Array(wide*wide)};
   for(let i=0;i<count;i++,at+=6){
    const x=view.getInt16(at,true),y=view.getInt16(at+2,true),chunk={x,y,height:view.getUint16(at+4,true)};
    level.chunks[(y-first)*wide+x-first]=chunk;order.push(chunk);
   }
   return level;
  });
  at+=3*side*side;
  for(const [name,more] of [['state',0],['corners',1],['rubble',-1]])for(const chunk of order){
   const n=more<0?LAYER:LAYER*(chunk.height+more);
   chunk[name]=data.subarray(at,at+n);at+=n;
  }
  if(at>data.length)throw Error('Incomplete Toronto scene');
  this.changed=new Set();this.dirty=new Map();this.loose=[];
  this.cut(open);
 }
 chunk(l,x,y){
  const {first,count,chunks}=this.levels[l];x-=first;y-=first;
  return x<0||y<0||x>=count||y>=count?undefined:chunks[y*count+x];
 }
 // Leave out what Mega-Primus was built over, and keep low what stands next to it.
 cut(open){
  const REACH=12,reach=REACH*TILE;
  function room(x,y){
   const tx=Math.floor(x/TILE),ty=Math.floor(y/TILE);
   let best=reach;
   // Ring by ring, until the next one is further than what was found.
   for(let k=0;k<=REACH&&(k-1)*TILE<best;k++)for(let j=ty-k;j<=ty+k;j++){
    if(j<0||j>=CITY)continue;
    for(let i=tx-k;i<=tx+k;i+=k&&j!==ty-k&&j!==ty+k?2*k:1)if(i>=0&&i<CITY&&!open[j*CITY+i])
     best=Math.min(best,Math.hypot(Math.max(i*TILE-x,x-(i+1)*TILE,0),Math.max(j*TILE-y,y-(j+1)*TILE,0)));
   }
   return best;
  }
  for(const {cell,chunks} of this.levels)for(const chunk of chunks){
   if(!chunk)continue;
   const left=chunk.x*CHUNK*cell,top=chunk.y*CHUNK*cell,size=CHUNK*cell;
   if(left>CITY*TILE+reach||left+size< -reach||top>CITY*TILE+reach||top+size< -reach)continue;
   for(let y=0;y<CHUNK;y++)for(let x=0;x<CHUNK;x++){
    const px=left+(x+.5)*cell,py=top+(y+.5)*cell,far=room(px,py);
    if(far>=reach)continue;
    const column=y*CHUNK+x,most=far<10?0:5+(far-10)/1.45*(.55+.45*drift(px/34,py/34));
    for(let z=Math.max(0,Math.ceil(f32(f32(most)/cell)));z<chunk.height;z++){
     const i=z*LAYER+column;if(chunk.state[i]>1)chunk.state[i]=1;
    }
    chunk.rubble[column]=Math.min(chunk.rubble[column],far<10?0:Math.min(255,Math.floor(far)));
   }
  }
 }
 // 0 for air, 1 for what fell and 2 for what stands.
 state(l,x,y,z){
  const chunk=this.chunk(l,x>>5,y>>5);
  return chunk&&z>=0&&z<chunk.height?chunk.state[z*LAYER+columnAt(x,y)]:0;
 }
 // Keeps what was there for reset().
 change(chunk){
  if(!this.changed.has(chunk)){
   this.changed.add(chunk);chunk.first={state:chunk.state,rubble:chunk.rubble};
   chunk.state=chunk.state.slice();chunk.rubble=chunk.rubble.slice();
  }
  return chunk;
 }
 fell(l,x,y,z){this.change(this.chunk(l,x>>5,y>>5)).state[z*LAYER+columnAt(x,y)]=1}
 reset(){
  for(const chunk of this.changed){Object.assign(chunk,chunk.first);delete chunk.first}
  this.changed.clear();this.dirty.clear();this.loose=[];
 }
 // The blocks that show a cell also show how it meets its neighbors.
 touch(l,x,y){
  for(let j=Math.floor((y-2)/SIDE);j<=Math.floor((y+1)/SIDE);j++)for(let i=Math.floor((x-2)/SIDE);i<=Math.floor((x+1)/SIDE);i++){
   const {first,count}=this.levels[l],left=i*GROUP,top=j*GROUP;
   if(left>=first&&top>=first&&left<first+count&&top<first+count)this.dirty.set(`${l},${left},${top}`,[l,left,top]);
  }
 }
 /** Where a line first meets a ruin or its rubble, or null. */
 trace(from,to){
  const way=to.map((v,i)=>v-from[i]),steps=Math.max(1,Math.ceil(Math.hypot(...way)/1.5));
  for(let i=0;i<=steps;i++){
   const at=from.map((v,k)=>v+way[k]*i/steps),high=at[2]-GROUND;
   if(high<0)continue;
   for(let l=0;l<2;l++){
    const {cell}=this.levels[l],x=Math.floor(at[0]/cell),y=Math.floor(at[1]/cell),z=Math.floor(high/cell);
    if(this.state(l,x,y,z)===2)return at;
   }
  }
  return null;
 }
 // What comes down once these cells are broken. A cell stands on the one below or leans on one
 // beside it, but only so far from what stands. And a building does not balance on a remnant or a
 // needle.
 collapse(l,broken){
  const LEAN=3,FAR=40,NONE=255,SLENDER=6,down=[];
  if(!broken.length)return down;
  const stands=(x,y,z)=>this.state(l,x,y,z)===2;
  const low=[...broken[0]],high=[...broken[0]];
  for(const cell of broken)for(let k=0;k<3;k++){low[k]=Math.min(low[k],cell[k]);high[k]=Math.max(high[k],cell[k])}
  const middle=[Math.trunc((low[0]+high[0])/2),Math.trunc((low[1]+high[1])/2)];

  // The floor right above, as far as it goes on, and the least that is left below it.
  const floor=[],known=new Set();
  const visit=(x,y)=>{
   const key=x*65536+y;
   if(!known.has(key)&&stands(x,y,high[2]+1)){known.add(key);floor.push([x,y])}
  };
  for(const [x,y] of broken)visit(x,y);
  let whole=true;
  for(let i=0;i<floor.length;i++){
   const [x,y]=floor[i];
   if(Math.max(Math.abs(x-middle[0]),Math.abs(y-middle[1]))>FAR){whole=false;break}
   visit(x-1,y);visit(x+1,y);visit(x,y-1);visit(x,y+1);
  }
  if(whole&&floor.length>=9){
   let least;
   for(let z=low[2];z<=high[2];z++){
    const left=floor.filter(([x,y])=>stands(x,y,z)).map(([x,y])=>[x,y,z]);
    if(!least||left.length<least.length)least=left;
   }
   if(least.length*20<floor.length*9){
    for(const cell of least){this.fell(l,...cell);down.push(cell)}
    for(const cell of floor)for(let k=0;k<2;k++){low[k]=Math.min(low[k],cell[k]);high[k]=Math.max(high[k],cell[k])}
   }
  }

  // How far each cell leans, layer by layer, before and after. Past the box all stands.
  const x0=low[0]-LEAN-2,y0=low[1]-LEAN-2,w=high[0]-x0+LEAN+3,d=high[1]-y0+LEAN+3,area=w*d;
  let top=0;
  for(let y=y0>>5;y<=(y0+d)>>5;y++)for(let x=x0>>5;x<=(x0+w)>>5;x++)top=Math.max(top,this.chunk(l,x,y)?.height??0);
  const standing=(i,z)=>stands(x0+i%w,y0+(i/w|0),z);
  let below=[0,1].map(()=>new Uint8Array(area).fill(NONE)),lean=[0,1].map(()=>new Uint8Array(area));
  for(let i=0;i<area;i++)if(low[2]===0||standing(i,low[2]-1))below[0][i]=below[1][i]=0;
  // The columns that something is missing from, and the cells.
  const lost=new Uint8Array(area),missing=new Uint8Array(area*(high[2]-low[2]+1));
  for(const [x,y,z] of [...broken,...down]){
   const i=(y-y0)*w+x-x0;missing[(z-low[2])*area+i]=1;lost[i]=1;
  }
  const full=new Uint8Array(area);
  for(let z=low[2];z<top;z++){
   let any=false;
   for(let k=0;k<2;k++){
    const now=lean[k].fill(NONE),order=Array.from({length:FAR+1},()=>[]);
    for(let i=0;i<area;i++){
     full[i]=+(standing(i,z)||!k&&z<=high[2]&&missing[(z-low[2])*area+i]);
     if(!full[i])continue;
     any=true;
     const x=i%w,y=i/w|0;
     now[i]=!x||!y||x===w-1||y===d-1?0:below[k][i];
     if(now[i]<=FAR)order[now[i]].push(i);
    }
    for(let far=0;far<FAR;far++)for(const i of order[far]){
     if(now[i]!==far)continue;
     const x=i%w,y=i/w|0;
     for(const [to,inside] of [[i-1,x>0],[i+1,x<w-1],[i-w,y>0],[i+w,y<d-1]])
      if(inside&&full[to]&&now[to]>far+1){now[to]=far+1;order[far+1].push(to)}
    }
   }
   if(!any&&z>high[2])break;
   for(let i=0;i<area;i++){
    if(!standing(i,z))continue;
    // Some of what the years have left hangs in the air as it is.
    const before=lean[0][i],after=lean[1][i];
    if(after>Math.max(LEAN,before)||after===NONE&&lost[i]){
     const cell=[x0+i%w,y0+(i/w|0),z];
     this.fell(l,...cell);down.push(cell);lost[i]=1;lean[1][i]=NONE;
    }
   }
   [below,lean]=[lean,below];
  }

  // What a hit leaves too slender for its height breaks there. The lowest place goes first, and
  // that takes everything on it down.
  for(let z=low[2];z<top;z++){
   const seen=new Uint8Array(area);
   for(let first=0;first<area;first++){
    if(seen[first]||!standing(first,z))continue;
    const part=[first];seen[first]=1;
    let all=true,struck=false;
    for(const i of part){
     const x=i%w,y=i/w|0;
     if(!x||!y||x===w-1||y===d-1){all=false;continue}
     for(const to of [i-1,i+1,i-w,i+w]){
      if(lost[to])struck=true;
      if(!seen[to]&&standing(to,z)){seen[to]=1;part.push(to)}
     }
    }
    if(!all||!struck)continue;
    let up=z;
    for(const i of part)while(up+1<top&&standing(i,up+1))up++;
    if(up-z<=SLENDER*Math.sqrt(part.length))continue;
    const cut=part.map(i=>[x0+i%w,y0+(i/w|0),z]);
    for(const cell of cut)this.fell(l,...cell);
    const more=this.collapse(l,cut);
    for(const list of [cut,more])for(const cell of list)down.push(cell);
    return down;
   }
  }
  return down;
 }
 /** Break what is around a hit at [x, y, z]. What then has too little left to stand on comes down.
  *  Returns how many cells did. take() has the blocks that changed. */
 strike(at,power){
  const reach=f32(5+f32(f32(.22)*power));
  let fallen=0;
  for(let l=0;l<2;l++){
   const size=this.levels[l].cell,broken=[];
   const from=at.map((v,i)=>f32((v-(i===2?GROUND:0)-reach*1.2)/size)),to=at.map((v,i)=>f32((v-(i===2?GROUND:0)+reach*1.2)/size));
   for(let z=Math.max(0,Math.trunc(from[2]));z<=Math.floor(to[2]);z++)
    for(let y=Math.floor(from[1]);y<=Math.floor(to[1]);y++)
     for(let x=Math.floor(from[0]);x<=Math.floor(to[0]);x++){
      if(this.state(l,x,y,z)!==2)continue;
      const far=f32(Math.hypot((x+.5)*size-at[0],(y+.5)*size-at[1],(z+.5)*size+GROUND-at[2]));
      if(far>f32(size*.9)&&far>f32(reach*f32(.75+.45*chance(x,y,z+77))))continue;
      this.fell(l,x,y,z);broken.push([x,y,z]);
     }
   const down=this.collapse(l,broken);
   fallen+=down.length;
   for(const list of [broken,down])for(const [cx,cy,cz] of list){
    this.touch(l,cx,cy);
    // Three tenths of it end up as a heap, some of that a little to the side.
    const x=cx+Math.trunc(f32(chance(cx,cz,cy)*f32(2.99)))-1,y=cy+Math.trunc(f32(chance(cy,cx,cz)*f32(2.99)))-1;
    const chunk=this.chunk(l,x>>5,y>>5),column=columnAt(x,y);
    if(!chunk)continue;
    const heap=chunk.rubble[column];
    // None on the city's own ground, where there was none before.
    if(heap||chunk.height)this.change(chunk).rubble[column]=Math.max(heap,Math.min(200,heap+(size*8*3/10|0)));
    this.touch(l,x,y);
   }
   for(const cell of down)this.loose.push([l,...cell]);
  }
  return fallen;
 }
 // Where a piece broke off: the middle of its lowest layers, and how far these reach.
 footOf(cells){
  const [l]=cells[0],{cell}=this.levels[l],low=cells.reduce((z,c)=>Math.min(z,c[3]),1e9),from=[1e9,1e9],to=[-1e9,-1e9];
  for(const c of cells)if(c[0]===l&&c[3]<low+4)for(let k=0;k<2;k++){from[k]=Math.min(from[k],c[k+1]);to[k]=Math.max(to[k],c[k+1]+1)}
  const [x,y]=from.map((v,k)=>(v+to[k])/2*cell);
  return {at:[x,y,GROUND+low*cell],radius:Math.hypot(to[0]-from[0],to[1]-from[1])*cell/2};
 }
 /** The surfaces of the blocks that changed since the last call, and of what fell from them. */
 take(){
  const blocks=[],falls=[],loose=new Map();
  for(const [l,x,y,z] of this.loose){
   const key=`${l},${Math.floor(x/SIDE)*GROUP},${Math.floor(y/SIDE)*GROUP}`;
   (loose.get(key)??loose.set(key,[]).get(key)).push([x,y,z]);
  }
  for(const [key,at] of this.dirty){
   const piece=this.gather(...at);
   if(loose.has(key)){
    // The same cells again for what falls: that stands, and the rest is what it broke from.
    const cells=piece.cells.map(state=>Math.min(state,1));
    for(const [x,y,z] of loose.get(key))cells[((z+1)*WIDE+y-at[2]*CHUNK+1)*WIDE+x-at[1]*CHUNK+1]=2;
    falls.push({key,...this.build({...piece,cells,heaps:null})});
   }
   blocks.push({key,...this.build(piece)});
  }
  this.dirty.clear();this.loose=[];
  return {blocks,falls};
 }
 // A copy of the cells and the rubble of a block, and of what touches it.
 gather(l,left,top){
  let height=0;
  for(let j=-1;j<=GROUP;j++)for(let i=-1;i<=GROUP;i++)height=Math.max(height,this.chunk(l,left+i,top+j)?.height??0);
  // One layer of air below and above.
  const cells=new Uint8Array(WIDE*WIDE*(height+2)),heaps=new Float32Array((SIDE+1)**2);
  for(let y=-1;y<SIDE+2;y++)for(let x=-1;x<SIDE+2;){
   const end=Math.min(SIDE+2,((x>>5)+1)*CHUNK),chunk=this.chunk(l,left+(x>>5),top+(y>>5));
   if(chunk)for(let z=0,i=columnAt(x,y);z<chunk.height;z++,i+=LAYER)cells.set(chunk.state.subarray(i,i+end-x),((z+1)*WIDE+y+1)*WIDE+x+1);
   x=end;
  }
  for(let y=0;y<=SIDE;y++)for(let x=0;x<=SIDE;x++){
   const chunk=this.chunk(l,left+(x>>5),top+(y>>5));
   if(chunk)heaps[y*(SIDE+1)+x]=chunk.rubble[columnAt(x,y)]/8*f32(f32(.62)+f32(f32(.76)*chance(x+left*CHUNK,y+top*CHUNK,3)));
  }
  return {l,left,top,height,cells,heaps};
 }
 /** Quads of four corners, each eight bytes as in models/toronto: x, y and z in quarter units, the
  *  light and the kind. `chunks` has where the ruins and the rubble of each chunk start. */
 build({l,left,top,height,cells,heaps}){
  const size=this.levels[l].cell,x0=left*CHUNK,y0=top*CHUNK,p=[0,0,0],parts=Array.from({length:32},()=>[]);
  const cell=(x,y,z)=>cells[((z+1)*WIDE+y+1)*WIDE+x+1];
  function corner(own,x,y,z){
   p[0]=x;p[1]=y;p[2]=z;
   let full=0,stands=0;
   for(let i=0;i<8;i++){
    const state=cell(x-(i&1),y-(i>>1&1),z-(i>>2));
    if(state){full++;if(state===2)stands++}
   }
   const chunk=own.chunk(l,left+(x>>5),top+(y>>5));
   let code=chunk&&z<=chunk.height?chunk.corners[z*LAYER+columnAt(x,y)]:0;
   if(code){
    code--;
    for(let k=0;k<3;k++){p[k]=f32(p[k]+f32((code%6-2.5)*f32(.3)));code=code/6|0}
   }
   // What broke has no straight edges.
   if(stands<full){
    const rough=f32(full<8?.24:.84);
    p[0]=f32(p[0]+f32(f32(chance(x+x0,y+y0,z)-.5)*rough));
    p[1]=f32(p[1]+f32(f32(chance(y+y0,z,x+x0+7)-.5)*rough));
    p[2]=f32(p[2]+f32(f32(chance(z,x+x0,y+y0+13)-.5)*f32(1.1)));
   }
   p[0]=quarter(f32(f32(f32(p[0]+x0)*size)-MIDDLE));p[1]=quarter(f32(f32(f32(p[1]+y0)*size)-MIDDLE));p[2]=quarter(f32(Math.max(0,p[2])*size));
  }
  const ways=[[1,0,0],[-1,0,0],[0,1,0],[0,-1,0],[0,0,1]],ends=[[0,0],[1,0],[1,1],[0,1]];
  const c=[0,0,0],e=[0,0,0],f=[0,0,0];
  for(let z=0;z<height;z++)for(let y=0;y<SIDE;y++)for(let x=0,at=((z+1)*WIDE+y+1)*WIDE+1;x<SIDE;x++,at++){
   if(cells[at]!==2)continue;
   const out=parts[(y>>5)*GROUP+(x>>5)];
   for(let side=0;side<5;side++){
    const way=ways[side],X=x+way[0],Y=y+way[1],Z=z+way[2],beyond=cell(X,Y,Z);
    if(beyond===2)continue;
    const up=side===4,axis=up?2:side<2?0:1,u=(axis+1)%3,v=(axis+2)%3;
    for(const end of ends){
     c[0]=x;c[1]=y;c[2]=z;e[0]=e[1]=e[2]=f[0]=f[1]=f[2]=0;
     if(way[axis]>0)c[axis]++;
     c[u]+=end[0];c[v]+=end[1];e[u]=end[0]*2-1;f[v]=end[1]*2-1;
     const a=+(cell(X+e[0],Y+e[1],Z+e[2])===2),b=+(cell(X+f[0],Y+f[1],Z+f[2])===2);
     const d=+(cell(X+e[0]+f[0],Y+e[1]+f[1],Z+e[2]+f[2])===2);
     corner(this,c[0],c[1],c[2]);
     out.push(p[0],p[1],p[2],(a&&b?0:255-(a+b+d)*85)|(beyond?up?BROKEN:TORN:up?ROOF:WALL)<<8);
    }
   }
  }
  if(heaps)for(let y=0;y<SIDE;y++)for(let x=0;x<SIDE;x++){
   const at=y*(SIDE+1)+x,h=[heaps[at],heaps[at+1],heaps[at+SIDE+2],heaps[at+SIDE+1]];
   if(Math.max(...h)<=f32(size*f32(.06)))continue;
   const out=parts[16+(y>>5)*GROUP+(x>>5)];
   for(let i=0;i<4;i++){
    const X=x+ends[i][0]+x0,Y=y+ends[i][1]+y0,loose=h[i]>f32(.3)?f32(f32(.6)*size):0;
    out.push(quarter(f32(X*size+f32(loose*f32(chance(X,Y,5)-.5)))-MIDDLE),quarter(f32(Y*size+f32(loose*f32(chance(X,Y,6)-.5)))-MIDDLE),quarter(h[i]),255|RUBBLE<<8);
   }
  }
  const corners=new Int16Array(parts.reduce((n,part)=>n+part.length,0)),chunks=[];
  let first=0;
  for(const part of parts){corners.set(part,first);chunks.push(first/16);first+=part.length}
  chunks.push(first/16);
  return {corners,chunks};
 }
}

/** Where things are, as models/toronto writes it: the middle, the radius and the top. */
export function areaOf(corners){
 const low=[1e9,1e9],high=[-1e9,-1e9,0];
 for(let i=0;i<corners.length;i+=4){
  for(let k=0;k<2;k++){low[k]=Math.min(low[k],corners[i+k]);high[k]=Math.max(high[k],corners[i+k])}
  high[2]=Math.max(high[2],corners[i+2]);
 }
 return {x:MIDDLE+(low[0]+high[0])/8,y:MIDDLE+(low[1]+high[1])/8,radius:Math.hypot(high[0]-low[0],high[1]-low[1])/8,high:GROUND+high[2]/4};
}
/** What stops a craft, a mesh for each chunk, as torontoSolids() in toronto.js makes them. */
export function solidsOf({corners,chunks}){
 const solids=[];
 for(let k=0;k<32;k++){
  const n=chunks[k+1]-chunks[k];
  if(!n)continue;
  const positions=new Int16Array(12*n),indices=new Uint32Array(6*n),low=[1e9,1e9,1e9],high=[-1e9,-1e9,-1e9];
  for(let i=0;i<4*n;i++)for(let j=0;j<3;j++){
   const v=positions[3*i+j]=corners[16*chunks[k]+4*i+j],at=(j<2?MIDDLE:GROUND)+v*.25;
   low[j]=Math.min(low[j],at);high[j]=Math.max(high[j],at);
  }
  for(let i=0;i<n;i++)indices.set([4*i,4*i+1,4*i+2,4*i,4*i+2,4*i+3],6*i);
  solids.push({part:k<16?'ruin':'rubble',low,high,positions,indices,origin:[MIDDLE,MIDDLE,GROUND],scale:.25});
 }
 return solids;
}

// The worker. The page sends {cells, open} once and then {round, hits}. A higher round starts from
// the ruins as they were. Hits that arrive together are built together.
if(typeof WorkerGlobalScope!=='undefined'&&globalThis instanceof WorkerGlobalScope){
 let ruins,round=0,waiting=[],busy=false;
 async function work(){
  if(busy||!ruins||!waiting.length)return;
  busy=true;
  try{strikeAll()}catch(e){postMessage({failed:e.message});return}
  // Let what has arrived meanwhile join the next build.
  await new Promise(resolve=>setTimeout(resolve,0));
  busy=false;work();
 }
 function strikeAll(){
  // An older round is of no use to the page any more.
  const hits=waiting.filter(hit=>hit.round===waiting.at(-1).round);waiting=[];
  let fallen=0;
  for(const hit of hits){
   if(hit.round!==round){round=hit.round;ruins.reset()}
   let {at}=hit;
   if(hit.way){
    // The page aims at simplified surfaces, which can lie a little before or behind the cells.
    const step=(k)=>at.map((v,i)=>v+hit.way[i]*k);
    at=ruins.trace(step(-10),step(20))??at;
   }
   const before=ruins.loose.length,n=ruins.strike(at,hit.power);
   if(hit.past)ruins.loose.length=before;
   else if(n>40)postMessage({round,smoke:ruins.footOf(ruins.loose.slice(before))});
   fallen+=n;
  }
  const {blocks,falls}=ruins.take(),move=[];
  for(const block of [...blocks,...falls]){
   if(blocks.includes(block))block.solids=solidsOf(block);
   block.area=areaOf(block.corners);delete block.chunks;
   move.push(block.corners.buffer,...(block.solids??[]).flatMap(({positions,indices})=>[positions.buffer,indices.buffer]));
  }
  postMessage({round,blocks,falls,fallen,hits:hits.length},move);
 }
 onmessage=async({data})=>{
  if(!data.cells){waiting.push(...data.hits.map(hit=>({round:data.round,...hit})));work();return}
  try{
   const response=await fetch(data.cells);
   if(!response.ok)throw Error(`${data.cells}: ${response.status}`);
   ruins=new Ruins(await readCells(response.body),data.open);
   postMessage({ready:true});work();
  }catch(e){postMessage({failed:e.message})}
 };
}
