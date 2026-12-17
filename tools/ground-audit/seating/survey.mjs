// Offline seating audit: rasterize each detail() model in the original
// isometric projection with a z-buffer, compare with the tile's sprite.
// Usage: node survey.mjs <scenery.js> <build dir> [tag ...] [--png outdir]
import {readFileSync, writeFileSync, mkdirSync} from 'node:fs';
import {gunzipSync} from 'node:zlib';
const args=process.argv.slice(2);
const png=args.indexOf('--png')>=0 ? args.splice(args.indexOf('--png'),2)[1] : null;
const [scen, dir, ...only]=args;
const {detail}=await import(scen+'?'+Date.now());
const {sets,palette}=JSON.parse(readFileSync(dir+'/catalog.json'));
const families={
 'Tiered seating':['10F',212,231],'Loungers':['11F',[32,34,36,46]],
 'Chairs':['01F',170,177],'Chairs2':['02F',[47,48,49,54,55,66,67]],
 'Platform chairs':['02F',[102,103]],'Police benches':['02F',13,16],
 'Tube benches':['35F',142,145],'Office benches':['06F',11,16],
};
const want=new Set();
for (const [p,a,b] of Object.values(families)) for (const n of Array.isArray(a)?a:Array.from({length:b-a+1},(_,i)=>a+i)) want.add(p+n);
const S=4, W=49*S, H=65*S;
const found=new Map(); // tag -> {img, pal, sets}
for (const {id} of sets) {
  const pack=JSON.parse(gunzipSync(readFileSync(`${dir}/${id}.gz`)));
  const art=Buffer.from(pack.art,'base64'), pal=pack.palette??palette;
  for (const [, [sprite,,,tag]] of Object.entries(pack.parts)) {
    if (!want.has(tag) || (only.length && !only.includes(tag))) continue;
    if (!found.has(tag)) found.set(tag,{img:art.subarray(sprite*3185,(sprite+1)*3185),pal,sets:[]});
    if (!found.get(tag).sets.includes(id)) found.get(tag).sets.push(id);
  }
}
const rows=[];
for (const [tag,{img,pal,sets:used}] of [...found].sort()) {
  const at=(u,v)=>u>=0&&u<49&&v>=0&&v<65?img[v*49+u]:0;
  const shadow=(u,v)=>at(u,v)===112&&!at(u-1,v)&&!at(u+1,v)&&!at(u,v-1)&&!at(u,v+1);
  const out=[]; detail(out,tag);
  const depth=new Float32Array(W*H).fill(-1e9), col=new Int32Array(W*H).fill(-1);
  for (let i=0;i<out.length;i+=24) {
    const V=[0,1,2].map(k=>out.slice(i+8*k,i+8*k+8));
    const P=V.map(([x,y,z])=>[(24+x-y)*S,(40+(x+y)/2-2*z)*S,x+y+.5*z]);
    const [a,b,c]=P, e=(p,q,x,y)=>(q[0]-p[0])*(y-p[1])-(q[1]-p[1])*(x-p[0]);
    const area=e(a,b,c[0],c[1]); if (Math.abs(area)<1e-9) continue;
    const x0=Math.max(0,Math.floor(Math.min(a[0],b[0],c[0]))), x1=Math.min(W-1,Math.ceil(Math.max(a[0],b[0],c[0])));
    const y0=Math.max(0,Math.floor(Math.min(a[1],b[1],c[1]))), y1=Math.min(H-1,Math.ceil(Math.max(a[1],b[1],c[1])));
    for (let y=y0;y<=y1;y++) for (let x=x0;x<=x1;x++) {
      const px=x+.5, py=y+.5, w0=e(b,c,px,py)/area, w1=e(c,a,px,py)/area, w2=e(a,b,px,py)/area;
      if (w0<-1e-6||w1<-1e-6||w2<-1e-6) continue;
      const d=w0*a[2]+w1*b[2]+w2*c[2]; if (d<=depth[y*W+x]) continue;
      depth[y*W+x]=d;
      const U=w0*V[0][6]+w1*V[1][6]+w2*V[2][6], Vv=w0*V[0][7]+w1*V[1][7]+w2*V[2][7];
      col[y*W+x]=V[0][6]<0 ? 1000+(-V[0][6]) : at(Math.floor(U),Math.floor(Vv));
    }
  }
  let tp=0,fp=0,fn=0,cerr=0,bad=0;
  const rgb=Buffer.alloc(W*H*3*2);
  const C=i=>i>=1000?palette.slice(3*(i-1000),3*(i-1000)+3):i>0?pal.slice(3*i,3*i+3):null;
  for (let y=0;y<H;y++) for (let x=0;x<W;x++) {
    const u=Math.floor(x/S), v=Math.floor(y/S), s=at(u,v), solid=s&&!shadow(u,v), c=col[y*W+x];
    const ref=solid?pal.slice(3*s,3*s+3):[40,40,60];
    if (c!==-1 && solid) { tp++; const m=C(c)??[0,0,0];
      const d=Math.hypot(m[0]-ref[0],m[1]-ref[1],m[2]-ref[2]); cerr+=d; if (d>60) bad++; }
    else if (c!==-1) fp++; else if (solid) fn++;
    rgb.set(ref,(y*2*W+x)*3);
    const m=c===-1?[40,40,60]:(C(c)??[255,0,255]);
    rgb.set(c!==-1&&!solid?[230,40,200]:c===-1&&solid?[230,230,40]:m,(y*2*W+W+x)*3);
  }
  const r={tag,sets:used.join(' '),iou:+(tp/(tp+fp+fn||1)).toFixed(3),extra:+(fp/S/S).toFixed(0),missing:+(fn/S/S).toFixed(0),
    colour:+(cerr/(tp||1)).toFixed(1),wrongColour:+(bad/(tp||1)).toFixed(3),verts:out.length/8};
  r.score=+((1-r.iou)+r.wrongColour).toFixed(3);
  rows.push(r);
  if (png) { mkdirSync(png,{recursive:true}); writeFileSync(`${png}/${tag}.ppm`,Buffer.concat([Buffer.from(`P6 ${2*W} ${H} 255\n`),rgb])); }
}
rows.sort((a,b)=>b.score-a.score);
console.log(JSON.stringify(rows));
