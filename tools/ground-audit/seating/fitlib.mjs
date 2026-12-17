// Shared silhouette scoring and sprite lookup for fitting.
import {readFileSync} from 'node:fs';
import {gunzipSync} from 'node:zlib';
export function sprites(dir,tags){
  const {sets}=JSON.parse(readFileSync(dir+'/catalog.json')); const m=new Map();
  for (const {id} of sets) { if (tags.every(t=>m.has(t))) break; const pack=JSON.parse(gunzipSync(readFileSync(`${dir}/${id}.gz`))); const art=Buffer.from(pack.art,'base64');
    for (const [s,,,t] of Object.values(pack.parts)) if (tags.includes(t)&&!m.has(t)) m.set(t,art.subarray(s*3185,(s+1)*3185)); }
  return m;
}
export function target(img,S=2){
  const at=(u,v)=>u>=0&&u<49&&v>=0&&v<65?img[v*49+u]:0;
  const W=49*S,H=65*S,t=new Uint8Array(W*H);
  for(let y=0;y<H;y++)for(let x=0;x<W;x++){const u=Math.floor(x/S),v=Math.floor(y/S),i=at(u,v);
    t[y*W+x]=i&&!(i===112&&!at(u-1,v)&&!at(u+1,v)&&!at(u,v-1)&&!at(u,v+1))?1:0;}
  return {t,W,H,S};
}
export function iou(out,{t,W,H,S},stride=8){
  const cov=new Uint8Array(W*H);
  for(let i=0;i<out.length;i+=3*stride){const P=[0,1,2].map(k=>{const j=i+stride*k;const x=out[j],y=out[j+1],z=out[j+2];return [(24+x-y)*S,(40+(x+y)/2-2*z)*S];});
    const [a,b,c]=P,e=(p,q,x,y)=>(q[0]-p[0])*(y-p[1])-(q[1]-p[1])*(x-p[0]);const ar=e(a,b,c[0],c[1]);if(Math.abs(ar)<1e-9)continue;
    const y0=Math.max(0,Math.floor(Math.min(a[1],b[1],c[1]))),y1=Math.min(H-1,Math.ceil(Math.max(a[1],b[1],c[1])));
    const x0=Math.max(0,Math.floor(Math.min(a[0],b[0],c[0]))),x1=Math.min(W-1,Math.ceil(Math.max(a[0],b[0],c[0])));
    for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){const px=x+.5,py=y+.5;if(e(b,c,px,py)/ar>=-1e-6&&e(c,a,px,py)/ar>=-1e-6&&e(a,b,px,py)/ar>=-1e-6)cov[y*W+x]=1;}}
  let tp=0,fp=0,fn=0;for(let i=0;i<W*H;i++){if(cov[i]&&t[i])tp++;else if(cov[i])fp++;else if(t[i])fn++;}
  return tp/(tp+fp+fn||1);
}
// Coordinate descent over named numeric parameters.
export function descend(p,score,steps,keys=Object.keys(steps)){
  let best=score(p);
  for (const scale of [1,.5,.25]) { let better=true; while(better){better=false;
    for (const k of keys) for (const s of [-steps[k]*scale,steps[k]*scale]) { const old=p[k]; p[k]=old+s; const v=score(p); if(v>best+1e-5){best=v;better=true;} else p[k]=old; } } }
  return best;
}
