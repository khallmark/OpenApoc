// Fit a cantilever chair to each chair sprite.
import {sprites,target,iou,descend} from './fitlib.mjs';
const [dir,...tags]=process.argv.slice(2);
// Minimal geometry: corners only (no paint) for silhouette scoring.
function box(out,T,x,y,z,X,Y,Z){const p=[];for(const h of [z,Z])for(const j of [y,Y])for(const i of [x,X])p.push(T([i,j,h]));
  for(const f of [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]]){const q=f.map(i=>p[i]);for(const i of [0,1,2,0,2,3])out.push(...q[i]);}}
export function cantilever(out,p){
  const a=p.a*Math.PI/180,c=Math.cos(a),s=Math.sin(a);
  const R=([x,y,z])=>[p.x+c*x-s*y,p.y+s*x+c*y,z];
  const bar=(...b)=>box(out,R,...b);
  const w=p.w,d=p.d,t=.9;
  bar(-w,-d,p.z-1.3,w,d,p.z);                       // seat
  const lean=([x,y,z])=>R([x,y+(z-p.z)*p.lean,z]);
  box(out,lean,-w,d-1.4,p.z+1,w,d,p.z+p.h);          // backrest
  // The base is a closed ring of tube: crossbars join the runners.
  if (p.ring) for (const y of [-d-p.f,d+p.r-t]) bar(-w-t,y,0,w+t,y+t,t);
  for (const x of [-w-t,w]) {
    bar(x,-d-p.f,0,x+t,d+p.r,t);                     // sled runner
    bar(x,-d-p.f,0,x+t,-d-p.f+t,p.z-1);              // front upright
    bar(x,-d-p.f,p.z-1.3-t,x+t,-d+1,p.z-1.3);        // under-seat rail
    if (p.arm>0) { bar(x,-d+1,p.z+p.arm-t,x+t,d,p.z+p.arm); bar(x,-d+1,p.z,x+t,-d+1+t,p.z+p.arm); }
  }
}
const imgs=sprites(dir,tags);
const init={'01F170':0,'01F171':30,'01F172':-150,'01F173':135,'01F174':30,'01F175':-150,'01F176':135,'01F177':0,'02F47':180,'02F48':135,'02F49':90,'02F54':30,'02F55':-150,'02F66':135,'02F67':0};
const res={};
for (const tag of tags) {
  const T=target(imgs.get(tag));
  let best=null;
  for (const da of [0,-30,30,-60,60,90,-90,180]) for (const arm of [0,3]) for (const ring of [0,1]) {
    const p={x:12,y:12,a:init[tag]+da,w:6,d:6,z:7.5,h:7,lean:.15,f:1,r:1,arm,ring};
    const bounds={x:[5,19],y:[5,19],w:[4,8.5],d:[4,8],z:[5,9.5],h:[4,12],lean:[-.05,.45],f:[-.5,3],r:[-1,3],arm:[2,5.5]};
    const sc=q=>{for(const k in bounds) if(k in q && (k!=='arm'||arm) && (q[k]<bounds[k][0]||q[k]>bounds[k][1])) return -1;
      const o=[];cantilever(o,q); for(let i=0;i<o.length;i+=3) if(o[i]<0||o[i]>24||o[i+1]<0||o[i+1]>24) return -1; return iou(o,T,3);};
    const keys=['x','y','a','w','d','z','h','lean','f','r'].concat(arm?['arm']:[]);
    const v=descend(p,sc,{x:1,y:1,a:10,w:.5,d:.5,z:.5,h:1,lean:.1,f:.5,r:.5,arm:.5},keys);
    if (!best||v>best.v) best={v,p:{...p}};
  }
  res[tag]=best;
  console.error(tag,best.v.toFixed(3),JSON.stringify(Object.fromEntries(Object.entries(best.p).map(([k,v])=>[k,+v.toFixed(2)]))));
}
console.log(JSON.stringify(res));
