// Fit the Park's paired sun loungers.
import {sprites,target,iou,descend} from './fitlib.mjs';
const [dir,...tags]=process.argv.slice(2);
function box(out,F,x,y,z,X,Y,Z){const p=[];for(const h of [z,Z])for(const j of [y,Y])for(const i of [x,X])p.push(F([i,j,h]));
  for(const f of [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]]){const q=f.map(i=>p[i]);for(const i of [0,1,2,0,2,3])out.push(...q[i]);}}
export function lounge(out,n,P){
  const o=([x,y,z])=>{const q=n===34?[x,y,z]:n===46?[x,24-y,z]:n===36?[y,x,z]:[24-y,x,z];return [q[0]+P.ox,q[1]+P.oy,z];};
  const b=(F,...a)=>box(out,F,...a);
  const xs=[P.a,P.a+P.w+P.g,P.a+2*P.w+2*P.g];
  for (const x of xs) {                         // frame rails between and beside the chairs
    b(o,x-P.g,P.y0,0,x,P.y0+1.5,P.bz);
    b(o,x-P.g,P.y1-1.5,0,x,P.y1,P.sz);
    b(o,x-P.g,P.y0,P.sz-1,x,P.y1,P.sz+.4);
  }
  for (const x of xs.slice(0,2)) {
    b(o,x,P.y0+P.d,P.sz-1,x+P.w,P.y1,P.sz);     // seat
    const r=([u,y,z])=>o([u,y+P.rec*(P.bz-z),z]);
    b(r,x,P.y0,P.sz,x+P.w,P.y0+1.3,P.bz);       // reclined back
  }
}
const imgs=sprites(dir,tags); const res={};
for (const tag of tags) {
  const n=+tag.slice(3), T=target(imgs.get(tag));
  const P={ox:0,oy:0,a:1,w:9.8,g:1.4,y0:3,y1:20,sz:4.3,bz:10.4,rec:.8,d:5};
  const bounds={a:[0,6],w:[6,11],g:[.6,3],y0:[0,8],y1:[14,24],sz:[2,8],bz:[7,16],rec:[0,1.5],d:[0,8],ox:[-6,6],oy:[-6,6]};
  const sc=q=>{for(const k in bounds) if(q[k]<bounds[k][0]||q[k]>bounds[k][1]) return -1; const o=[];lounge(o,n,q);
    for(let i=0;i<o.length;i+=3) if(o[i]<0||o[i]>24||o[i+1]<0||o[i+1]>24) return -1; return iou(o,T,3);};
  const v0=sc(P);
  const v=descend(P,sc,{ox:1,oy:1,a:.5,w:.5,g:.3,y0:.5,y1:.5,sz:.5,bz:.5,rec:.1,d:.5});
  res[tag]={v,P}; console.error(tag,v0.toFixed(3),'->',v.toFixed(3),JSON.stringify(P));
}
console.log(JSON.stringify(res));
