// A battle that uses a list of items from the arsenal, one after another and
// overlapping. The weapons playground stages each use; this puts them together.
import {arsenal} from '../ground/arsenal.js';
import {groundShot} from '../playground/ground.js';
import {BEAT} from './plan.js';

/** `equip` gives the muzzle of an item in someone's hands, once its model has loaded. */
export function duel(map,vertices,{rows},list,equip){
 const uses=list.map(({id,alien},i)=>{
  const row=rows[i%rows.length],own=alien?row[1]:row[0],foe=alien?row[0]:row[1];
  const aim=arsenal[id].work==='teleport'?[...foe]:[foe[0],foe[1],foe[2]+8];
  // A teleporter needs a free tile, so it stops short of whoever stands there.
  if(arsenal[id].work==='teleport')for(const k of [0,1])aim[k]+=Math.sign(own[k]-foe[k])*24;
  return {start:i*BEAT/144,post:`${own}`,own,foe,alien,...groundShot(map,vertices,!!alien,id,own,aim,equip(id,!!alien))};
 });
 // Whoever has no item of their own still stands there, with the first one.
 const posts=new Map();
 for(const use of uses)(posts.get(use.post)??posts.set(use.post,[]).get(use.post)).push(use);
 const foes=rows.flatMap(row=>[[row[1],row[0],true],[row[0],row[1],false]]).filter(([at])=>!posts.has(`${at}`))
  .map(([at,to,alien])=>groundShot(map,vertices,alien,alien?'disruptor':'m4000',at,[to[0],to[1],to[2]+8],equip(alien?'disruptor':'m4000',alien)));
 const removals=uses.flatMap(use=>use.frame(1e6).removals.map(gone=>({...gone,t:gone.t+use.start})))
  .sort((a,b)=>a.t-b.t).filter(function({part}){return !this.has(part)&&this.add(part)},new Set());
 return {
  names:list.map(({id})=>arsenal[id].name),
  current:t=>Math.min(uses.length-1,Math.floor(t*144/BEAT)),
  sample(t,cut){
   const out={t,removals,removed:new Set(),shake:0,units:[]},lists=['sprites','beams','boxes','items','lights','fields','scorch'];
   for(const name of lists)out[name]=[];
   for(const use of uses){
    const last=posts.get(use.post).findLast(other=>other.start<=t)??posts.get(use.post)[0];
    if(t<use.start&&use!==last)continue;
    const now=use.frame(Math.max(0,t-use.start),cut);
    for(const part of now.removed)out.removed.add(part);
    for(const name of lists)out[name].push(...now[name]);
    out.shake=Math.max(out.shake,now.shake);
    if(use===last)out.units.push(...now.units);
   }
   for(const foe of foes)out.units.push(...foe.frame(0,cut).units);
   out.lights.sort((a,b)=>b.power-a.power).splice(8);
   return out;
  }
 };
}
