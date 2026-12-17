// Fit the Police electric chair: base, pipe frame, seat, arms, back and lamp.
import {sprites,target,iou,descend} from './fitlib.mjs';
const [dir,...tags]=process.argv.slice(2);
function box(out,F,x,y,z,X,Y,Z){const p=[];for(const h of [z,Z])for(const j of [y,Y])for(const i of [x,X])p.push(F([i,j,h]));
  for(const f of [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]]){const q=f.map(i=>p[i]);for(const i of [0,1,2,0,2,3])out.push(...q[i]);}}
// Local: back of the chair at low x. mirrored swaps x and y.
export function eChair(out,P,mirrored){
  const F=([x,y,z])=>mirrored?[y,x,z]:[x,y,z]; const b=(...a)=>box(out,F,...a); const t=P.t;
  b(P.x0-1,P.y0-1,0,P.x1+1,P.y1+1,P.bh);                         // base
  for (const x of [P.x0,P.x1-t]) for (const y of [P.y0,P.y1-t]) b(x,y,P.bh,x+t,y+t,P.sz);  // legs
  b(P.x0,P.y0,P.sz-1.2,P.x1,P.y1,P.sz);                           // seat
  for (const y of [P.y0,P.y1-t]) { b(P.x0,y,P.sz,P.x0+t,y+t,P.top); b(P.x0,y,P.az-t,P.x1,y+t,P.az); b(P.x1-t,y,P.sz,P.x1,y+t,P.az); } // back posts and arms
  b(P.x0,P.y0,P.top-t,P.x0+t,P.y1,P.top);                         // back crossbar
  b(P.x0,P.ly-t/2,P.top,P.x0+t,P.ly+t/2,P.lz);                   // lamp post
  b(P.x0,P.ly-t/2,P.lz-t,P.lx,P.ly+t/2,P.lz);                     // lamp arm
  b(P.lx-P.lr,P.ly-P.lr,P.lz-2.5,P.lx+P.lr,P.ly+P.lr,P.lz-.5);    // lamp shade
}
const imgs=sprites(dir,tags);
for (const tag of tags) {
  const T=target(imgs.get(tag)), mirrored=tag==='02F103';
  const P={x0:5,x1:19,y0:5,y1:19,t:1.3,bh:2,sz:8.5,az:11,top:15,ly:12,lz:19.5,lx:9,lr:2.5};
  const sc=q=>{if(q.x1-q.x0<6||q.y1-q.y0<6||q.az<q.sz+1||q.top<q.az||q.lz>20||q.lz<q.top+1||q.t<.6||q.lr<1)return -1;
    const o=[];eChair(o,q,mirrored);for(let i=0;i<o.length;i+=3)if(o[i]<0||o[i]>24||o[i+1]<0||o[i+1]>24||o[i+2]<0||o[i+2]>20)return -1;return iou(o,T,3);};
  const v0=sc(P), v=descend(P,sc,{x0:1,x1:1,y0:1,y1:1,t:.3,bh:.5,sz:.5,az:.5,top:1,ly:1,lz:.5,lx:1,lr:.5});
  console.log(tag,v0.toFixed(3),'->',v.toFixed(3),JSON.stringify(Object.fromEntries(Object.entries(P).map(([k,x])=>[k,+x.toFixed(2)]))));
}
