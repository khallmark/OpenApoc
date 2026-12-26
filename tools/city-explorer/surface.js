// Alpha keeps the unmodified projection available for comparison.
// The 32-column sprite grid shares the private atlas with wider facade sheets.
const atlasWidth=4096, atlasHeight=4096;
function paint(swatches=colors){
 const pixels=new Uint32Array(atlasWidth*atlasHeight), palette=new Uint32Array(256);
 for(let i=1;i<256;i++)palette[i]=swatches[3*i]|swatches[3*i+1]<<8|swatches[3*i+2]<<16;
 const n=65*49, near=new Int16Array(n), queue=new Int16Array(n);
 // Multi-tile roofs often split a continuous painted edge across two floors. Only borrow
 // a layer if every instance of the module has the same neighbor there.
 const layers=[new Int16Array(count).fill(-1),new Int16Array(count).fill(-1)];
 for(let p=10000;p<layout.length;p++){
  const t=layout[p];if(!t||props[3*t]||!props[3*t+2])continue;
  for(let j=0;j<2;j++){
   const other=layout[p+(j?10000:-10000)]||0;
   const donor=props[3*other]||!props[3*other+2]?0:other;
   if(layers[j][t]===-1)layers[j][t]=donor;
   else if(layers[j][t]!==donor)layers[j][t]=0;
  }
 }
 for(const id of ids){
  const tile=art.subarray(id*n,(id+1)*n), base=(id%32)*80+Math.floor(id/32)*64*atlasWidth;
  let end=0;near.fill(-1);
  for(let i=0;i<n;i++)if(tile[i]){near[i]=i;queue[end++]=i}
  if(!end)throw Error(`Tile ${id} has no paint`);
  function spread(from,to){if(near[to]===-1){near[to]=near[from];queue[end++]=to}}
  for(let i=0;i<end;i++){
   const p=queue[i];if(p%65)spread(p,p-1);if(p%65<64)spread(p,p+1);spread(p,p-65);spread(p,p+65);
  }
  for(let row=0;row<64;row++)for(let col=0;col<80;col++){
   const u=clamp(col-8,0,64),v=clamp(row-8,0,48),p=v*65+u;
   let index=tile[p];
   if(!index&&v<=32&&layers[1][id]>0)index=art[layers[1][id]*n+p+16*65];
   if(!index&&v>=16&&layers[0][id]>0)index=art[layers[0][id]*n+p-16*65];
   if(!index){
    // Extend patterned regions by folding back into the sprite, not stretching a single edge pixel.
    const j=near[p], x=j%65, y=(j/65)|0;
    for(let k=1;k>=.25;k*=.5){
     const a=Math.round(x+(x-u)*k),b=Math.round(y+(y-v)*k);
     if(a>=0&&a<=64&&b>=0&&b<=48&&tile[b*65+a]){index=tile[b*65+a];break}
    }
    if(!index)index=tile[j];
   }
   pixels[base+row*atlasWidth+col]=palette[index]|(tile[p]?0xff000000:0);
  }
 }
 for(const {image,slot} of roofs){
  for(let x=0;x<256;x++){
   let last=0;
   for(let y=0;y<256&&!last;y++)last=image[x+y*256];
   for(let y=0;y<256;y++){
    last=image[x+y*256]||last;
    pixels[(1920+y)*atlasWidth+slot*256+x]=palette[last];
   }
  }
 }
 for(const {image,x,y,w} of sheets)for(let i=0;i<image.length;i++)pixels[(y+Math.floor(i/w))*atlasWidth+x+i%w]=palette[image[i]];
 pixels.set(palette,(atlasHeight-1)*atlasWidth);
 return new Uint8Array(pixels.buffer);
}

const occupied=(id,p)=>bits[id*2048+(p>>3)]&(1<<(p&7));
const dim=[32,32,16], stride=[1,32,1024], offset=[1,100,10000];
// One rectangle per contiguous exposed patch. Reuse interior slices across all placements,
// but compute a boundary against its actual neighbor so roads and ledges remain open.
const cache=new Map();
function patches(id,dir,neighbor){
 const key=(id*5+dir)*1024+neighbor+1;
 if(cache.has(key))return cache.get(key);
 const out=[], axis=dir>>1,positive=dir%2===0, step=positive?1:-1;
 const s=stride[axis], end=positive?dim[axis]-1:0;
 const du=axis===0?32:1, dv=axis===2?32:1024, h=axis===2?32:16;
 const cells=new Uint8Array(h*32);
 for(let plane=0;plane<dim[axis];plane++){
  if((plane===end)!==(neighbor>=0))continue;
  const next=neighbor>=0?neighbor:id;
  const jump=s*step*(neighbor>=0?1-dim[axis]:1);
  for(let v=0,p=0;v<h;v++)for(let u=0;u<32;u++,p++){
   const at=s*plane+u*du+v*dv;
   cells[p]=occupied(id,at)&&!occupied(next,at+jump)?1:0;
  }
  for(let i=0;i<cells.length;i++)if(cells[i]){
   let x=i%32,y=i>>5,w=1,l=1;
   while(x+w<32&&cells[i+w])w++;
   loop:while(y+l<h){for(let j=0;j<w;j++)if(!cells[i+l*32+j])break loop;l++}
   for(let j=0;j<l;j++)cells.fill(0,i+j*32,i+j*32+w);
   out.push([plane+Number(positive),x,y,w,l]);
  }
 }
 cache.set(key,out);return out;
}
const footprints=new Uint8Array(10000);
lots.forEach(([x,X,y,Y],i)=>{for(let j=y;j<=Y;j++)footprints.fill(i+1,j*100+x,j*100+X+1)});
// Work one connected storey at a time. A courtyard can have four separate
// towers, and the centre of a roof need not coincide with the lot centre.
const partners=new Map(),seen=new Set(),scores=new Map();
const isPart=p=>layout[p]>133&&!props[3*layout[p]]&&props[3*layout[p]+2];
const debris=t=>t>=356&&t<=369;
function similarity(a,b,flip){
 const key=(a*1024+b)*4+flip;
 if(scores.has(key))return scores.get(key);
 let both=0,either=0;
 for(let z=2;z<16;z+=4)for(let y=2;y<32;y+=4)for(let x=2;x<32;x+=4){
  const l=occupied(a,x+32*y+1024*z),r=occupied(b,(flip&1?31-x:x)+32*(flip&2?31-y:y)+1024*z);
  if(l||r)either++;if(l&&r)both++;
 }
 const value=both/Math.max(1,either);scores.set(key,value);return value;
}
for(let seed=10000;seed<layout.length;seed++){
 const lot=footprints[seed%10000];if(!lot||seen.has(seed)||!isPart(seed))continue;
 const floor=[seed];seen.add(seed);
 let l=99,r=0,b=9900,f=0;
 for(const p of floor){
  const x=p%100,y=p%10000-x;l=Math.min(x,l);r=Math.max(x,r);b=Math.min(y,b);f=Math.max(y,f);
  for(const q of [p-1,p+1,p-100,p+100])if(!seen.has(q)&&footprints[q%10000]===lot&&isPart(q)){
   floor.push(q);seen.add(q);
  }
 }
 const group=new Set(floor);
 function reflect(p,flip){
  const x=p%100;return p+(flip&1?l+r-2*x:0)+(flip&2?b+f-2*(p%10000-x):0);
 }
 for(const flip of [3,1,2]){
  const fit=floor.map(p=>{const q=reflect(p,flip);return group.has(q)?similarity(layout[p],layout[q],flip):0});
  if(fit.reduce((a,v)=>a+v,0)<floor.length*.82)continue;
  floor.forEach((p,i)=>{
   const q=reflect(p,flip);if(fit[i]<.8||debris(layout[q]))return;
   for(let axis=0;axis<2;axis++){
    const key=p*2+axis,step=offset[axis];
    if(!(flip&(1<<axis))||partners.has(key)||group.has(p-step)||group.has(q+step))continue;
    partners.set(key,{q,turn:flip===3});
   }
  });
 }
}
function opposite(index,axis,d,u,v,w,h){
 const id=layout[index],step=offset[axis];
 const along=u+(w>>1),level=v+(h>>1);
 function find(t,j){
  const row=level*1024+j*stride[1-axis];
  for(let x=31;x>=0;x--)if(occupied(t,row+x*stride[axis]))return x+1;
  return 0;
 }
 const pair=partners.get(index*2+axis);
 if(pair){
  const t=layout[pair.q],plane=find(t,pair.turn?31-along:along);
  if(plane)return t+1024*(plane-1)+(pair.turn?32768:0);
 }
 let end=index;
 if(seen.has(index))while(seen.has(end+step)&&footprints[(end+step)%10000]===footprints[index%10000])end+=step;
 for(let i=end;i>=index;i-=step){
  if(i!==index&&debris(layout[i]))continue;
  const t=layout[i],plane=find(t,along);
  if(plane)return t+1024*(plane-1);
 }
 return id+1024*(31-d);
}
const chunks=[], height=new Uint8Array(3200*3200);
const roofs=[], replaced=new Set();
// Compose the dome in its own 4x4 frame. Nearby tube stops and the number
// of courses below the rim must not move the axis or contribute any paint.
function domePaint(rows){
 const image=new Uint8Array(256*256),slot=roofs.length;
 rows.slice(-4).forEach((row,z)=>row.forEach((t,i)=>{
  if(!t)return;
  const x=i%4,y=i>>2,left=96+32*(x-y),start=16*(5-z+x+y)-32;
  for(let v=0;v<49;v++)for(let u=0;u<65;u++){
   const index=art[t*3185+v*65+u];
   if(index&&left+u>=0&&left+u<256&&start+v>=0&&start+v<256)image[(start+v)*256+left+u]=index;
  }
 }));
 roofs.push({image,slot});
 return (u,v)=>[slot*256+u,1920+v];
}
/*cityparts*/
/*modules*/
function mesh(){
 const data=[];
 for(let y0=0;y0<100;y0+=5)for(let x0=0;x0<100;x0+=5){
  const start=data.length/8;
  for(let z=0;z<10;z++)for(let y=y0;y<y0+5;y++)for(let x=x0;x<x0+5;x++){
   const pos=z*10000+y*100+x,t=layout[pos];if(!t)continue;
   const neighbors=[x<99?layout[pos+1]:0,x?layout[pos-1]:0,y<99?layout[pos+100]:0,y?layout[pos-100]:0,layout[pos+10000]||0];
   for(let dir=0;dir<5;dir++){
    // Rebuilt outlines can expose ground or walls behind a solid collision box.
    const neighborPos=pos+[1,-1,100,-100,10000][dir];
    const near=neighbors[dir];
    // At a map edge the linear offset can wrap to another row or floor.
    const reveal=near&&!replaced.has(pos)&&((near>=72&&near<=93)||narrowDecks.has(near)||architecture.has(neighborPos)||lone.has(neighborPos)||vegetation.has(neighborPos));
    for(const other of reveal?[-1,neighbors[dir],0]:[-1,neighbors[dir]])for(const [d,u,v,w,h] of patches(t,dir,other)){
     const rear=(dir&1)?opposite(pos,dir>>1,d,u,v,w,h):t;
     const layer=reveal&&other===0?32:replaced.has(pos)||reveal&&other!==-1?16:0;
     data.push(x,y,z+layer,dir+8*d,u+32*v,w+64*h,t,rear);
     if(dir===4&&!modules.has(pos))for(let j=0;j<h;j++){
      const k=(32*y+v+j)*3200+32*x+u;height.fill(z*16+d,k,k+w);
     }
    }
   }
  }
  chunks.push({x:x0*32+80,y:y0*32+80,start,n:data.length/8-start});
 }
 return new Uint16Array(data);
}
const rectangles=mesh();
// Build the comparison shadow map only if the user asks for a reference mode.
// No rebuilt roof should cast its silhouette on the original hit boxes.
function referenceShadows(){
 const raw=new Uint8Array(height.length);
 for(let i=0;i<rectangles.length;i+=8){
  const x=rectangles[i],y=rectangles[i+1],z=rectangles[i+2],dir=rectangles[i+3];
  if(z>=32||(dir&7)!==4)continue;
  const uv=rectangles[i+4],wh=rectangles[i+5];
  for(let j=0;j<(wh>>6);j++){
   const k=(32*y+(uv>>5)+j)*3200+32*x+uv%32;raw.fill((z%16)*16+(dir>>3),k,k+wh%64);
  }
 }
 return skyline(raw);
}
