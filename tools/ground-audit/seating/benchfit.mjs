// Fit a one-cell pew (solid end panels, seat, backrest) to each bench sprite.
import {sprites,target,iou,descend} from './fitlib.mjs';
const [dir,...tags]=process.argv.slice(2);
function box(out,F,x,y,z,X,Y,Z){const p=[];for(const h of [z,Z])for(const j of [y,Y])for(const i of [x,X])p.push(F([i,j,h]));
  for(const f of [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]]){const q=f.map(i=>p[i]);for(const i of [0,1,2,0,2,3])out.push(...q[i]);}}
// Local frame: length along x, front of the seat at low y, backrest at high y.
export function pew(out,P){
  const F=([x,y,z])=>{let u=x,v=y; if(P.flip) v=24-v; return P.swap?[v,u,z]:[u,v,z];};
  const b=(...a)=>box(out,F,...a);
  b(P.x0+P.t,P.f,P.sz-1.2,P.x1-P.t,P.k,P.sz);                       // seat
  b(P.x0+P.t,P.k-P.bt,P.sz,P.x1-P.t,P.k,P.top);                      // backrest
  for (const x of [P.x0,P.x1-P.t]) {
    b(x,P.f-.5,0,x+P.t,P.k,P.arm);                                   // end panel
    b(x,P.k-P.bt-.5,P.arm,x+P.t,P.k,P.top+.5);                       // end post
  }
}
const imgs=sprites(dir,tags); const res={};
for (const tag of tags) {
  const T=target(imgs.get(tag)); let best=null;
  for (const swap of [0,1]) for (const flip of [0,1]) {
    const P={swap,flip,x0:2,x1:22,t:2,f:4,k:20,sz:5,bt:2,top:13,arm:8};
    const bounds={x0:[0,8],x1:[16,24],t:[.8,4],f:[0,12],k:[12,24],sz:[3,8],bt:[.8,4],top:[9,18],arm:[4,12]};
    const sc=q=>{for(const k in bounds) if(q[k]<bounds[k][0]||q[k]>bounds[k][1]) return -1; if(q.k-q.f<6||q.arm>q.top) return -1; const o=[];pew(o,q);return iou(o,T,3);};
    const v=descend(P,sc,{x0:1,x1:1,t:.5,f:1,k:1,sz:.5,bt:.5,top:1,arm:1});
    if (!best||v>best.v) best={v,P:{...P}};
  }
  res[tag]=best; console.error(tag,best.v.toFixed(3),JSON.stringify(best.P));
}
console.log(JSON.stringify(res));
