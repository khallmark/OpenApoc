// Fit one shared chair design to all 20 Astrodome tier tiles at once.
import {sprites,target,iou,descend} from './fitlib.mjs';
const dir=process.argv[2];
const tags=Array.from({length:20},(_,i)=>'10F'+(212+i));
const imgs=sprites(dir,tags), T=tags.map(t=>target(imgs.get(t)));
function box(out,F,x,y,z,X,Y,Z){const p=[];for(const h of [z,Z])for(const j of [y,Y])for(const i of [x,X])p.push(F([i,j,h]));
  for(const f of [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]]){const q=f.map(i=>p[i]);for(const i of [0,1,2,0,2,3])out.push(...q[i]);}}
export function tier(out,n,P){
  const dir=n<217?0:n<223 && n!==219?1:n<227?2:3;
  const step=[0,5,10,15,-5, 0,5,15,10,15,-5, 0,5,10,-5, 0,5,10,15,-5][n-212];
  const o=[[0,0],[P.ox1,P.oy1],[P.ox2,P.oy2],[P.ox3,P.oy3]][dir];
  const orient=([x,y,z])=>{const q=[[y,x,z],[x,24-y,z],[24-y,x,z],[x,y,z]][dir];return [q[0]+o[0],q[1]+o[1],q[2]];};
  const keep=([x,y,z])=>{const p=orient([x,y,z]);return [p[0],p[1],Math.max(0,Math.min(20,p[2]))];};
  const bar=(...a)=>{if(a[5]<=0||a[2]>=20)return; box(out,keep,...a);};
  if (step>0) bar(0,0,0,24,24,step);
  for (const x of [P.c,24-P.c]) {
    if (step>=0) {
      for (const dx of [-P.lx,P.lx]) for (const dy of [P.y0+1,P.y1-1]) bar(x+dx-.48,dy,step,x+dx+.48,dy+1,step+P.sz);
      bar(x-P.w,P.y0,step+P.sz-.7,x+P.w,P.y1,step+P.sz);
    }
    const lean=([u,v,z])=>keep([u,v-(z-step-P.sz)*P.lean,z]);
    const b0=step+P.sz+P.gap, b1=step+P.sz+P.h;
    if (b1>0 && b0<20) box(out,lean,x-P.w,P.by,Math.max(0,b0),x+P.w,P.by+P.bt,Math.min(20,b1));
  }
}
const P={ox1:0,oy1:0,ox2:0,oy2:0,ox3:0,oy3:0,c:6,lx:4.5,y0:5,y1:16,sz:4.7,w:5,by:4,bt:1.3,lean:.23,gap:.3,h:10};
const score=q=>tags.reduce((s,t,i)=>{const o=[];tier(o,212+i,q);return s+iou(o,T[i],3);},0)/tags.length;
console.error('start',score(P).toFixed(3));
const v=descend(P,score,{ox1:1,oy1:1,ox2:1,oy2:1,ox3:1,oy3:1,c:.5,lx:.5,y0:.5,y1:.5,sz:.5,w:.5,by:.5,bt:.3,lean:.05,gap:.3,h:1});
console.error('fit',v.toFixed(3),JSON.stringify(Object.fromEntries(Object.entries(P).map(([k,x])=>[k,+x.toFixed(2)]))));
for (const [i,t] of tags.entries()){const o=[];tier(o,212+i,P);console.error(t,iou(o,T[i],3).toFixed(3));}
console.log(JSON.stringify(P));
