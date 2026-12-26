// City battle. One seed fixes every flight path, shot, hit, collapse and
// particle, and the scene is a pure function of time: seeking or replaying
// never accumulates state, so any frame can be rendered again exactly.
const BATTLE_LENGTH=34;
// ISO non-4 UFO2P.EXE equipment rows (1617224) and weapon rows (1618400):
// row, speed, guided, turn rate, explosion doodad, damage, range, ttl, and the
// trail one step per tick from the bullet (0x18B660) and projectile (0x18B7A4)
// sprite tables, condensed to RRGGBB plus lit pixels. '-' leaves a gap.
const WEAPONS={
 VEQUIPMENTTYPE_BOLTER_4000_LASER_GUN:[0,38,0,0,8,12,400,1600,'6c74741 fcfcfc1*10 fcfcd81*3 fcfcbc1*3 f8fc981*3 f4d8741*2'],
 VEQUIPMENTTYPE_LANCER_7000_LASER_GUN:[1,38,0,0,8,16,600,2200,'7838705 fcfcfc1*15 fcfcd81*5 fcfcbc1*4'],
 VEQUIPMENTTYPE_RENDOR_PLASMA_GUN:[2,38,0,0,9,20,500,2000,'6c74741 fcfcfc1*20 fcfcbc1'],
 VEQUIPMENTTYPE_LINEAGE_PLASMA_CANNON:[3,38,0,0,9,25,800,2400,'7838705 fcfcfc9*10 fcfcbc5 - fcfcbc5 - fcfcbc5 - fcfcbc5 - fcfcbc5 - f8fc985 - f8fc985 - f8fc985 - f8fc985 fcfcbc1*7'],
 'VEQUIPMENTTYPE_PLASMA_MULTI-SYSTEM':[4,38,0,0,9,14,350,1200,'6c74741 fcfcfc1*20 fcfcbc1'],
 VEQUIPMENTTYPE_LIGHT_DISRUPTOR_BEAM:[5,28,0,0,10,20,300,1000,'ee8e415 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 -'],
 VEQUIPMENTTYPE_MEDIUM_DISRUPTOR_BEAM:[6,30,0,0,10,40,600,2200,'4040441 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 -'],
 VEQUIPMENTTYPE_HEAVY_DISRUPTOR_BEAM:[7,32,0,0,10,80,1200,3000,'7838705 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 - 9b628d9 -'],
 VEQUIPMENTTYPE_40MM_AUTO_CANNON:[8,20,0,0,1,10,350,1100,'e84c181 e13e209 fcfcbc1 f8fc981 f4d8741 f0a8541 -'],
 VEQUIPMENTTYPE_JANITOR_MISSILE_ARRAY:[9,16,1,24,7,22,500,1600,'b743435 a0ecfc1*3 4dbcfc9 3cc4fc1*2 32a4fc5 fcfcfc1 f9ebb15 ee8e415 ea5e245 d9190a5 c832285 - b743435 - a666665 -'],
 VEQUIPMENTTYPE_JUSTICE_MISSILE_LAUNCHER:[10,10,1,12,0,50,2000,4800,'7838705 a0ecfc1*3 4dbcfc9*6 32a4fc5 fcfcfc1 f9ebb15 ee8e415 ea5e245 d9190a5 c832285 - b743435 - a666665 - 7a6e6e5 - 6c74741 - 6c74741 - 5c60641 -*2 4c50541 -*3'],
 VEQUIPMENTTYPE_PROPHET_MISSILE_ARRAY:[11,18,1,32,7,26,700,2000,'b743435 a0ecfc1*3 4dbcfc9 3cc4fc1*2 32a4fc5 fcfcfc1 f9ebb15 ee8e415 ea5e245 d9190a5 c832285 - b743435 - a666665 -'],
 VEQUIPMENTTYPE_RETRIBUTION_MISSILE_LAUNCHER:[12,10,1,10,0,68,2300,5200,'7838705 a0ecfc1*3 4dbcfc9*6 32a4fc5 fcfcfc1 f9ebb15 ee8e415 ea5e245 d9190a5 c832285 - b743435 - a666665 - 7a6e6e5 - 6c74741 - 6c74741 - 5c60641 -*2 4c50541 -*3'],
 VEQUIPMENTTYPE_DISRUPTOR_BOMB_LAUNCHER:[13,16,1,34,0,94,900,2400,'a666665 a85f969*3 9844945 - 9844945 - 7838705 - 7838705 9844941*3 - 9844941 - 9844941 -*2'],
 VEQUIPMENTTYPE_STASIS_BOMB_LAUNCHER:[14,24,1,34,7,0,500,1600,'4c50541 a85f969*6 9844945 - 9844945 - 9844945 - 7838705 - 7838705 - 9844941 - 9844941 - 9844941 -*2'],
 'VEQUIPMENTTYPE_DISRUPTOR_MULTI-BOMB_LAUNCHER':[15,12,1,24,0,98,500,1600,'7838705 a85f969*10 9844945 - 9844945 - 9844945 - 9844945 - 7838705 - 7838705 - 7838705 - 9844941 - 9844941 - 9844941 -*2 9844941 -*2'],
 VEQUIPMENTTYPE_LASER_DEFENSE_ARRAY:[16,38,0,0,8,8,128,280,'a0ecfc1 fcfcfc1*2 fcfcd81*2 fcfcbc1*2 f8fc981*2 f4d8741'],
 VEQUIPMENTTYPE_PLASMA_DEFENSE_ARRAY:[17,38,0,0,9,12,168,360,'3cc4fc1 fcfcfc1*4 fcfcbc1 fcfcfc1 fcfcbc1 fcfcfc1 fcfcbc1*3'],
 // Turrets of ground vehicles. They share the trails above.
 VEQUIPMENTTYPE_40MM_AUTO_CANNON_TURRET:[18,20,0,0,1,14,300,800,'e84c181 e13e209 fcfcbc1 f8fc981 f4d8741 f0a8541 -'],
 'VEQUIPMENTTYPE_AIRGUARD_ANTI-AIR_CANNON':[19,15,0,0,2,16,360,1000,'e84c181 e13e209 fcfcbc1 f8fc981 f4d8741 f0a8541 -'],
 VEQUIPMENTTYPE_GLM_ARRAY:[20,17,1,12,7,26,450,1100,'b743435 a0ecfc1*3 4dbcfc9 3cc4fc1*2 32a4fc5 fcfcfc1 f9ebb15 ee8e415 ea5e245 d9190a5 c832285 - b743435 - a666665 -'],
 VEQUIPMENTTYPE_PLASMA_TURRET_CANNON:[21,38,0,0,9,30,800,2000,'7838705 fcfcfc9*10 fcfcbc5 - fcfcbc5 - fcfcbc5 - fcfcbc5 - fcfcbc5 - f8fc985 - f8fc985 - f8fc985 - f8fc985 fcfcbc1*7'],
 VEQUIPMENTTYPE_GLM_AIR_DEFENSE:[22,18,1,14,7,28,650,2000,'7838705 a0ecfc1*3 4dbcfc9*6 32a4fc5 fcfcfc1 f9ebb15 ee8e415 ea5e245 d9190a5 c832285 - b743435 - a666665 - 7a6e6e5 - 6c74741 - 6c74741 - 5c60641 -*2 4c50541 -*3'],
 VEQUIPMENTTYPE_RUMBLE_CANNON:[23,20,0,0,2,34,500,1300,'e84c181 e13e209 fcfcbc1 f8fc981 f4d8741 f0a8541 -'],
 // What a multi-bomb splits into (its split column names row 24).
 'VEQUIPMENTTYPE_DISRUPTOR_MULTI-BOMB_FRAGMENT':[24,22,1,28,7,65,400,2400,'a666665 a85f969*3 9844945 - 9844945 - 7838705 - 7838705 9844941*3 - 9844941 - 9844941 -*2']
};
// OpenApoc moves speed * 4 voxels per quarter second, 144 ticks per second.
const armory={};
function weapon(id){
 if(armory[id])return armory[id];
 const [row,speed,guided,turn,explosion,damage,range,ttl,trail]=WEAPONS[id],steps=[];
 for(const token of trail.split(' ')){
  const [value,count=1]=token.split('*');
  for(let i=0;i<count;i++)steps.push(value==='-'?null:{rgb:[0,2,4].map(k=>parseInt(value.slice(k,k+2),16)/255),px:+value.slice(6),key:value});
 }
 const runs=[];
 for(let i=0;i<steps.length;i++){
  if(!steps[i])continue;
  let j=i;while(steps[j+1]?.key===steps[i].key)j++;
  runs.push({from:i,to:j+1,...steps[i]});i=j;
 }
 return armory[id]={id,row,speed:speed*16,step:speed/9,guided:!!guided,turn,explosion,damage,range:range/2,ttl,steps,runs};
}
// Default fittings and muzzles in craft.js axes (+X starboard, +Y nose, +Z
// up, voxels), measured on the model library's craft. A launcher fires one
// missile from each of its points. The vehicles branch can replace them with
// fleet.loadouts and fleet.hardpoints, one VEQUIPMENTTYPE_* ID and muzzle list per slot.
const FITTINGS={
 bike:[['40MM_AUTO_CANNON',[[1.62,3.21,-2.41]]]],
 valk:[['LANCER_7000_LASER_GUN',[[-5.1,-.68,-2.61]]],
  ['JANITOR_MISSILE_ARRAY',[[4.32,-1.41,-2.68],[5.1,-1.41,-2.68],[5.88,-1.41,-2.68]]]],
 hawk:[['RENDOR_PLASMA_GUN',[[0,12.76,-2.81]]],
  ['PROPHET_MISSILE_ARRAY',[[-6.08,4.69,-1.76],[-4.32,4.69,-1.76],[-6.08,4.69,-2.44],[-4.32,4.69,-2.44]]],
  ['JANITOR_MISSILE_ARRAY',[[4.42,4.69,-2.1],[5.2,4.69,-2.1],[5.98,4.69,-2.1]]]],
 scout:[['LIGHT_DISRUPTOR_BEAM',[[1.46,10.1,-13],[-1.46,10.1,-13]]]]
};
function fittings(model){
 const ids=fleet.loadouts?.[model],points=fleet.hardpoints?.[model];
 if(!ids||!points)return FITTINGS[model].map(([id,muzzles])=>({weapon:weapon('VEQUIPMENTTYPE_'+id),muzzles}));
 return ids.map((id,i)=>id&&WEAPONS[id]&&points[i]?.length?{weapon:weapon(id),muzzles:points[i]}:null).filter(Boolean);
}
// Impact looks follow the PTANG doodads each weapon names: a small orange pop
// for cannons, laser sparks, a blue plasma burst, the disruptor ring and the
// large fireball for missiles. Radii are in voxels.
const BLASTS={
 0:{r:15,life:1.9,scar:15,flash:[1,.86,.6],fire:20,smoke:10,debris:14,ring:1,light:[1,.55,.2]},
 1:{r:4,life:.45,scar:4,flash:[1,.6,.25],fire:4,smoke:2,debris:3,spark:6,light:[1,.5,.2]},
 2:{r:7,life:.6,scar:6,flash:[1,.65,.3],fire:7,smoke:3,debris:5,spark:10,light:[1,.5,.2]},
 7:{r:11,life:1.3,scar:12,flash:[1,.9,.65],fire:15,smoke:7,debris:9,ring:1,light:[1,.6,.25]},
 8:{r:5,life:.55,scar:5,flash:[1,.72,.38],fire:3,spark:12,light:[1,.55,.25]},
 9:{r:7,life:.7,scar:7,flash:[.55,.8,1],plasma:10,spark:8,light:[.3,.55,1]},
 10:{r:9,life:.85,scar:8,flash:[.62,.55,1],plasma:5,ring:2,ringColor:[.35,.45,1],light:[.45,.35,1]},
 // Alien bombs share the missiles' doodads in the game. Their light follows
 // their own purple trails here, so a bomb never reads as a missile.
 rift:{r:17,life:1.5,scar:17,flash:[.9,.55,1],plasma:26,smoke:5,debris:12,ring:1,ringColor:[.75,.35,1],spark:14,tint:[.8,.35,.85],light:[.8,.35,1]},
 shard:{r:8,life:.9,scar:8,flash:[.8,.42,.95],plasma:8,spark:8,tint:[.8,.35,.85],light:[.8,.35,1]},
 stasis:{r:16,life:4,scar:0,flash:[.8,.75,1],field:1,ringColor:[.62,.5,1],light:[.5,.4,1]},
 crash:{r:42,life:4,scar:44,flash:[1,.86,.62],fire:46,smoke:28,debris:56,ring:2,light:[1,.5,.18]}
};
BLASTS[3]=BLASTS[0];
// The original trails all burn white at the core. A sheath of light tells the
// kinds apart: cannon, laser, plasma, disruptor. Missiles have their exhaust.
const SHEATHS={1:[1,.5,.06],2:[1,.5,.06],8:[1,.17,.04],9:[.08,.4,1],10:[.62,.14,.95]};
const BOMBS={13:'rift',14:'stasis',15:'rift',24:'shard'};
const rnd=(s,k,j=0)=>{
 let h=Math.imul(s^Math.imul(k+1,0x9e3779b1)^Math.imul(j+7,0x85ebca77),0xc2b2ae3d);
 h^=h>>>15;h=Math.imul(h,0x27d4eb2f);h^=h>>>13;return (h>>>0)/4294967296;
};
const smooth=x=>{x=clamp(x,0,1);return x*x*(3-2*x)};
const span=it=>it.high-it.low;
let cells;
// Placements that stand up from the ground, indexed by city tile.
function buildCells(){
 cells=Array.from({length:10000},()=>[]);
 instances.forEach((it,id)=>{
  if(span(it)<6)return;
  const r=it.radius*.8;
  for(let j=Math.max(0,(it.y-r)>>5);j<=Math.min(99,(it.y+r)>>5);j++)
   for(let i=Math.max(0,(it.x-r)>>5);i<=Math.min(99,(it.x+r)>>5);i++)cells[j*100+i].push(id);
 });
 return cells;
}
function roof(x,y,r){
 let top=0;
 for(let j=Math.max(0,y-r|0);j<=Math.min(3199,y+r);j+=4)for(let i=Math.max(0,x-r|0);i<=Math.min(3199,x+r);i+=4)top=Math.max(top,height[(j|0)*3200+(i|0)]);
 return top;
}
function spline(keys){
 return t=>{
  let i=0;while(i<keys.length-2&&t>keys[i+1][0])i++;
  const a=keys[Math.max(0,i-1)],b=keys[i],c=keys[i+1],d=keys[Math.min(keys.length-1,i+2)];
  const u=clamp((t-b[0])/(c[0]-b[0]),0,1),u2=u*u,u3=u2*u;
  return [1,2,3].map(j=>.5*(2*b[j]+(c[j]-a[j])*u+(2*a[j]-5*b[j]+4*c[j]-d[j])*u2+(3*b[j]-a[j]-3*c[j]+d[j])*u3));
 };
}
// Sample a flight at 20 Hz. Lift it over the skyline, then smooth the climb.
function fly(route,radius,until){
 const n=BATTLE_LENGTH*20+1,track=new Float32Array(n*3),floor=new Float32Array(n);
 for(let k=0;k<n;k++){
  const p=route(k/20);track.set(p,k*3);
  floor[k]=k/20<until?roof(p[0],p[1],radius+6)+radius*.6+8:-Infinity;
 }
 const lifted=floor.map((f,k)=>Math.max(track[k*3+2],f));
 for(let k=0;k<n;k++){
  if(k/20>=until)continue;
  let top=-Infinity,sum=0,count=0;
  for(let j=Math.max(0,k-10);j<=Math.min(n-1,k+10);j++)top=Math.max(top,lifted[j]);
  for(let j=Math.max(0,k-8);j<=Math.min(n-1,k+8);j++){
   let m=-Infinity;for(let i=Math.max(0,j-10);i<=Math.min(n-1,j+10);i++)m=Math.max(m,lifted[i]);
   sum+=m;count++;
  }
  track[k*3+2]=Math.max(lifted[k],sum/count);
 }
 return track;
}
function heading(T,k){
 const n=T.length/3,a=Math.max(0,k-2)*3,b=Math.min(n-1,k+2)*3;
 const dx=T[b]-T[a],dy=T[b+1]-T[a+1];
 return Math.hypot(dx,dy)<.05?null:Math.atan2(-dy,-dx);
}
function pose(craft,t){
 const T=craft.track,n=T.length/3,f=clamp(t*20,0,n-1.001),k=Math.floor(f),u=f-k;
 const at=j=>T[k*3+j]+(T[k*3+3+j]-T[k*3+j])*u;
 const turn=(a,b)=>Math.atan2(Math.sin(b-a),Math.cos(b-a));
 const h0=heading(T,k)??craft.facing,h1=heading(T,k+1)??h0,angle=h0+turn(h0,h1)*u;
 const ahead=heading(T,Math.min(n-1,k+6))??angle,behind=heading(T,Math.max(0,k-6))??angle;
 const b=Math.max(0,k-2)*3,c=Math.min(n-1,k+2)*3;
 const run=Math.hypot(T[c]-T[b],T[c+1]-T[b+1]);
 let bank=clamp(-1.4*turn(behind,ahead),-.7,.7),pitch=clamp(Math.atan2(T[c+2]-T[b+2],run+1)*.8,-.45,.45);
 if(craft.doom!==undefined&&t>craft.doom){const d=t-craft.doom;bank+=d*d*.9;pitch-=d*.12}
 return {x:at(0),y:at(1),z:at(2),angle,bank,pitch};
}
// Same pose matrix as fleet.place. craft.js mirrors X when it builds a mesh.
function mount(q,[x,y,z]){
 const a=q.angle+Math.PI/2,u=Math.cos(a),v=Math.sin(a),c=Math.cos(q.bank),s=Math.sin(q.bank),b=Math.cos(q.pitch),t=Math.sin(q.pitch);
 // The renderer stretches world height, not the model's local up axis.
 const X=-x;
 return [q.x+(u*c-v*s*t)*X-v*b*y+(u*s+v*c*t)*z,q.y+(v*c+u*s*t)*X+u*b*y+(v*s-u*c*t)*z,q.z+(-s*b*X+t*y+c*b*z)*Math.sqrt(1.5)];
}
// The way from a craft to a point, in the axes of its model: port, up and nose.
function bearing(q,[x,y,z]){
 const metric=([a,b,c])=>[a-q.x,b-q.y,(c-q.z)*Math.sqrt(2/3)],way=metric([x,y,z]);
 return [[-1,0,0],[0,0,1],[0,1,0]].map(axis=>metric(mount(q,axis)).reduce((sum,v,i)=>sum+v*way[i],0));
}
function trace(points){
 const d=[0];
 for(let i=3;i<points.length;i+=3)d.push(d.at(-1)+Math.hypot(points[i]-points[i-3],points[i+1]-points[i-2],points[i+2]-points[i-1]));
 return {points,d,length:d.at(-1)};
}
function along({points:P,d},s){
 let lo=0,hi=d.length-1;
 if(!hi)return [P[0],P[1],P[2]];
 s=clamp(s,0,d[hi]);
 while(hi-lo>1){const m=(lo+hi)>>1;if(d[m]<=s)lo=m;else hi=m}
 const f=(s-d[lo])/((d[hi]-d[lo])||1),i=lo*3,j=hi*3;
 return [P[i]+(P[j]-P[i])*f,P[i+1]+(P[j+1]-P[i+1])*f,P[i+2]+(P[j+2]-P[i+2])*f];
}
const distance=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);

// How far a building has sunk: 0 standing, 1 down.
const progress=(b,t)=>t<b.fall?0:Math.min(1,(t-b.fall)/b.span)**2;
function damageScene(rng,aId=-1,bId=-1,crash=0,scout=null){
 cells??=buildCells();
 const shots=[],effects=[],scars=[],fires=[],falls=[],ruin=new Map();
 function wreck(id){
  let b=ruin.get(id);
  if(!b){const it=instances[id];b={id,it,hp:(id===aId?1.6:1)*(6+span(it)*it.radius/60),hits:[],total:0,fall:Infinity,span:1,seed:rng(),burning:false};ruin.set(id,b)}
  return b;
 }
 function solid(x,y,z,t){
  if(z<=.5||x<0||y<0||x>=3200||y>=3200)return {id:-1};
  if(z>=height[(y|0)*3200+(x|0)])return null;
  let best=-1,open=false;
  for(const id of cells[(y>>5)*100+(x>>5)]){
   const it=instances[id],r=it.radius*.8;
   if(Math.abs(x-it.x)>r||Math.abs(y-it.y)>r||z<it.low-1)continue;
   const b=ruin.get(id),c=b?progress(b,t):0;
   if(z>it.low+span(it)*(1-c)+(c>0?6:0)){open=true;continue}
   if(best<0||it.radius<instances[best].radius)best=id;
  }
  return best>=0?{id:best}:open?null:{id:-1};
 }
 function topple(b,t){
  b.fall=t;b.span=2.4+span(b.it)/70;falls.push(b);
  const {it}=b;
  for(const f of fires)if(f.building===b.id)f.t1=Math.min(f.t1,t+.6);
  for(let i=0;i<3;i++)fires.push({t0:t+.6+i*.4,t1:Infinity,pos:[it.x+(rng()-.5)*it.radius*.7,it.y+(rng()-.5)*it.radius*.7,it.low+4],size:4+it.radius/9,seed:rng()*1e9|0});
  scars.push({t:t+b.span*.7,pos:[it.x,it.y,it.low+4],r:it.radius*1.25});
  // Rooftop parts and attachments come down with the structure.
  const seen=new Set();
  for(let j=Math.max(0,(it.y-it.radius)>>5);j<=Math.min(99,(it.y+it.radius)>>5);j++)
   for(let i=Math.max(0,(it.x-it.radius)>>5);i<=Math.min(99,(it.x+it.radius)>>5);i++)
    for(const id of cells[j*100+i]){
     const o=instances[id];
     if(seen.has(id)||id===b.id||o.high<=it.low+4||Math.hypot(o.x-it.x,o.y-it.y)>it.radius*.85)continue;
     seen.add(id);
     const w=wreck(id);
     if(w.fall<Infinity)continue;
     w.fall=t+rng()*.35;w.span=b.span;w.total=Math.max(w.total,w.hp);w.hits.push([w.fall,w.total]);
    }
 }
 function damage(id,t,amount,pos){
  const b=wreck(id);
  if(id===bId&&t<crash)amount=Math.min(amount,Math.max(0,b.hp*.85-b.total));
  b.total+=amount;b.hits.push([t,b.total]);
  if(!b.burning&&b.total>=b.hp*.45&&b.fall===Infinity){
   b.burning=true;
   fires.push({t0:t+.3,t1:Infinity,pos,size:2.5+Math.min(4,b.it.radius/10),seed:rng()*1e9|0,building:id});
  }
  if(b.total>=b.hp&&b.fall===Infinity)topple(b,t+.25);
 }
 function impact(t,pos,w,hit,preset){
  const blast=preset??BLASTS[BOMBS[w.row]??w.explosion];
  effects.push({t,pos,blast,seed:rng()*1e9|0,scale:hit.craft?.8:1,shield:hit.craft===scout||hit.shield,from:hit.from});
  if(hit.craft)return;
  if(blast.scar)scars.push({t,pos,r:blast.scar});
  if(hit.id>=0)damage(hit.id,t,w.damage,pos);
 }
 return {shots,effects,scars,fires,falls,ruin,impact,damage,wreck,topple,solid};
}
// The middle of the wall that looks at another building.
function facing(it,to){
 const d=Math.hypot(to.x-it.x,to.y-it.y)||1,k=Math.min(1,it.radius*.7/d);
 return [it.x+(to.x-it.x)*k,it.y+(to.y-it.y)*k,it.low+span(it)*.5];
}
// Script the engagement: a Scout bombards the tallest downtown tower until
// it falls, interceptors arrive, stray fire chews the skyline, and the downed
// Scout ploughs into a second tower.
function stage(seed){
 let state=seed>>>0||1;
 const rng=()=>(state=Math.imul(state^state>>>15,0x2c1b3c6d)+0x6d2b79f5>>>0,rnd(state,0));
 const [dx,dy]=downtown,cx=32*dx+16,cy=32*dy+16;
 const near=(id,r)=>Math.hypot(instances[id].x-cx,instances[id].y-cy)<r;
 let tall=instances.map((_,id)=>id).filter(id=>span(instances[id])>=40&&near(id,560));
 if(tall.length<3)tall=instances.map((_,id)=>id).filter(id=>span(instances[id])>=16&&near(id,700));
 tall.sort((a,b)=>instances[b].high-instances[a].high);
 const aId=tall[0],A=instances[aId];
 const bId=tall.find(id=>{const d=Math.hypot(instances[id].x-A.x,instances[id].y-A.y);return d>180&&d<480})??tall[1],B=instances[bId];
 const gap=Math.hypot(B.x-A.x,B.y-A.y),ux=(B.x-A.x)/gap,uy=(B.y-A.y)/gap;
 const P=(a,b,z)=>[A.x+ux*a-uy*b,A.y+uy*a+ux*b,z];
 const doom=21,crash=25,wreckage=[B.x,B.y,B.low+span(B)*.6];
 const route=spline([[0,...P(-650,260,150)],[2.5,...P(-260,120,125)],[5,...P(-40,150,115)],[7.5,...P(130,60,115)],
  [10,...P(60,-140,120)],[12.5,...P(-120,-90,125)],[15,...P(-80,130,120)],[17.5,...P(gap*.45,190,120)],
  [20,...P(gap*.75,-60,115)],[22.5,...P(gap+130,40,130)],[23.8,...P(gap+60,-60,B.high+25)],[crash,...wreckage]]);
 const crafts=[];
 function craft(model,path,from,to,radius,until=Infinity){
  const c={model,from,to,radius,facing:Math.atan2(-uy,-ux),track:fly(path,radius,until),
   slots:fittings(model).map((s,i)=>({...s,next:0,shot:0,index:i}))};
  crafts.push(c);return c;
 }
 const scout=craft('scout',route,0,crash,21,23.8);scout.doom=doom;
 function escort(lag,o,enter,orbit){
  const far=P(-900,o[1]*6,170);
  const follow=t=>{const s=route(Math.min(t,crash)-lag);return [s[0]+ux*o[0]-uy*o[1],s[1]+uy*o[0]+ux*o[1],s[2]+o[2]]};
  const start=follow(crash),phase=Math.atan2(start[1]-B.y,start[0]-B.x);
  return t=>{
   let p=follow(t);
   if(t<enter){const k=smooth((t-enter+4)/4);p=p.map((v,i)=>far[i]+(v-far[i])*k)}
   if(t>crash){
    const a=phase+(t-crash)*.35,target=[B.x+Math.cos(a)*orbit,B.y+Math.sin(a)*orbit,150],k=smooth((t-crash)/3);
    p=p.map((v,i)=>v+(target[i]-v)*k);
   }
   return p;
  };
 }
 const valk=craft('valk',escort(1.1,[-30,-50,18],10,170),6,Infinity,17);
 const hawk=craft('hawk',escort(1.5,[-40,60,30],10.6,210),6.6,Infinity,17);
 const bike=craft('bike',escort(.8,[-10,10,6],11.2,140),7.2,Infinity,5);
 const xcom=[valk,hawk,bike];

 const {shots,effects,scars,fires,falls,ruin,impact,damage,wreck,topple,solid}=damageScene(rng,aId,bId,crash,scout);
 function launch(c,slot,t0,target,forced=false){
  const w=slot.weapon,q=pose(c,t0),barrel=slot.shot++,socket=slot.muzzles[barrel%slot.muzzles.length],m=mount(q,socket);
  let aim,hits=false;
  if(target.craft){
   let tt=t0;
   for(let k=0;k<3;k++){const o=pose(target.craft,tt);aim=[o.x,o.y,o.z];tt=t0+distance(m,aim)/w.speed*(w.guided?1.2:1)}
   hits=forced||rng()<(w.guided?.75:target.chance);
   if(!hits){const a=rng()*6.2832,r=18+rng()*34;aim=[aim[0]+Math.cos(a)*r,aim[1]+Math.sin(a)*r,aim[2]-6-rng()*26]}
  }else aim=target.point;
  const points=[...m];
  if(w.guided){
   const L=distance(m,aim),nose=[-Math.cos(q.angle),-Math.sin(q.angle)];
   const side=[m[0]-q.x,m[1]-q.y],sl=Math.hypot(...side)||1;
   const ctrl=[m[0]+(nose[0]*.55+side[0]/sl*.5)*L*.45,m[1]+(nose[1]*.55+side[1]/sl*.5)*L*.45,m[2]+L*.12];
   for(let k=1;k<=20;k++){
    const u=k/20,a=(1-u)*(1-u),b=2*u*(1-u),d=u*u;
    points.push(a*m[0]+b*ctrl[0]+d*aim[0],a*m[1]+b*ctrl[1]+d*aim[1],a*m[2]+b*ctrl[2]+d*aim[2]);
   }
  }else points.push(...aim);
  if(!hits){
   const n=points.length,dir=[points[n-3]-points[n-6],points[n-2]-points[n-5],points[n-1]-points[n-4]];
   const l=Math.hypot(...dir)||1,rest=Math.max(0,w.ttl-trace(points).length);
   points.push(...points.slice(-3).map((v,i)=>v+dir[i]/l*rest));
  }
  const path=trace(points);
  let end=path.length,hit=hits?{craft:target.craft}:null;
  for(let s=6;s<path.length;s+=3){
   const [x,y,z]=along(path,s),h=solid(x,y,z,t0+s/w.speed);
   if(h){end=s;hit=h;break}
  }
  const shot={w,t0,path,end,t1:t0+end/w.speed,muzzle:m,source:c,barrel,socket};
  shots.push(shot);
  if(hit)impact(shot.t1,along(path,end),w,{...hit,from:along(path,end-60)});
  return shot;
 }
 const facade=it=>({point:[it.x+(rng()-.5)*it.radius*.9,it.y+(rng()-.5)*it.radius*.9,it.low+span(it)*(.25+.65*rng())]});
 const fallen=(id,t)=>(ruin.get(id)?.fall??Infinity)<=t;
 let forced=false;
 for(const c of crafts)for(const slot of c.slots){
  const enter=c===scout?2.5:c.from+4;
  slot.next=enter+(slot.weapon.guided?2.5+slot.index*1.7:.3*slot.index);
 }
 for(let k=0;k<=BATTLE_LENGTH*20;k++){
  const t=k/20;
  for(const c of crafts){
   if(t>=doom||t<c.from)continue;
   for(const slot of c.slots){
    const w=slot.weapon,volley=c===hawk&&w.guided&&!forced&&t>=20.4;
    if(t<slot.next&&!volley)continue;
    let target;
    if(c===scout){
     if(!fallen(aId,t))target=facade(A);
     else if(t<10.5){
      const q=pose(c,t),others=tall.filter(id=>id!==aId&&id!==bId&&!fallen(id,t));
      others.sort((a,b)=>Math.hypot(instances[a].x-q.x,instances[a].y-q.y)-Math.hypot(instances[b].x-q.x,instances[b].y-q.y));
      if(others.length)target=facade(instances[others[0]]);
     }else{
      const ready=xcom.filter(x=>t>=x.from+4);
      if(ready.length)target={craft:ready[Math.floor(rng()*ready.length)],chance:.35};
     }
    }else target={craft:scout,chance:w.explosion<=2?.25:.3};
    if(!target){slot.next=t+.25;continue}
    const q=pose(c,t),o=target.craft?pose(target.craft,t):null;
    const reach=o?Math.hypot(o.x-q.x,o.y-q.y,o.z-q.z):distance([q.x,q.y,q.z],target.point);
    if(!volley&&reach>Math.max(w.range*1.3,260)){slot.next=t+.2;continue}
    if(w.guided){
     for(let i=0;i<slot.muzzles.length;i++)launch(c,slot,t+i*.15,target,volley);
     if(volley)forced=true;
     slot.next=t+4.6;
    }else if(w.explosion<=2){
     for(let i=0;i<3;i++)launch(c,slot,t+i*.12,target);
     slot.next=t+1;
    }else{
     // The Scout alternates its twin pods; the interceptors fire single guns.
     const n=c===scout?slot.muzzles.length:1;
     for(let i=0;i<n;i++)launch(c,slot,t+i*.12,target);
     slot.next=t+(w.explosion===9?1.1:w.explosion===10?.7:.9);
    }
   }
  }
 }
 // The burning Scout drops onto the second tower.
 const bomb=weapon('VEQUIPMENTTYPE_JUSTICE_MISSILE_LAUNCHER');
 effects.push({t:crash,pos:wreckage,blast:BLASTS.crash,seed:rng()*1e9|0,scale:1});
 scars.push({t:crash,pos:wreckage,r:BLASTS.crash.scar});
 const target=wreck(bId);
 target.total=Math.max(target.total,target.hp);target.hits.push([crash,target.total]);
 if(target.fall===Infinity)topple(target,crash+.35);
 // The Scout tears the tower open before it falls.
 target.open=crash;
 for(const [id,b] of [...ruin])if(b.fall===Infinity&&Math.hypot(b.it.x-B.x,b.it.y-B.y)<90)damage(id,crash+.2,b.hp*.5,facing(b.it,B));
 fires.push({t0:crash+.2,t1:Infinity,pos:[...wreckage],size:9,seed:rng()*1e9|0,rides:target});
 for(const b of ruin.values())b.hits.sort((a,b)=>a[0]-b[0]);
 effects.sort((a,b)=>a.t-b.t);
 return {seed,A,B,aId,bId,crafts,scout,xcom,doom,crash,shots,effects,scars,fires,falls,ruin,bomb};
}

// Battle phases for the panel.
function phase(s,t){
 return t<2.5?'Scout inbound':t<10?'Attack run':t<s.doom?'Interceptors engage':t<s.crash?'Scout hit':t<s.crash+5?'Crash':'Aftermath';
}

// Particles: one instance per sprite or streak. Alpha-blended smoke, dust and
// debris draw first, glowing fire, flashes and trails add on top.
const particleVS=`#version 300 es
${sunlight}
${projection}
layout(location=0) in vec4 head;
layout(location=1) in vec4 tail;
layout(location=2) in vec4 tint;
layout(location=3) in vec4 info;
uniform vec2 viewport;
uniform vec3 toward;
out vec2 q;
flat out vec4 col,meta;
void main(){
 int v=gl_VertexID;
 vec2 c=vec2(v==1||v==4||v==5?1.:0.,v==2||v==3||v==5?1.:0.);
 int kind=int(info.x+.5);
 bool streak=kind==3;
 vec3 a=head.xyz,b=streak?tail.xyz:head.xyz;
 // Pull round sprites toward the camera so walls do not slice them in half.
 if(!streak&&kind!=5){a+=toward*head.w*.8;b=a;}
 vec4 pa=project(a),pb=project(b);
 vec2 dir=(pb.xy/pb.w-pa.xy/pa.w)*viewport;
 float len=length(dir);
 dir=streak&&len>.01?dir/len:vec2(1.,0.);
 float ppu=scale.x*viewport.x/pa.w;
 float w=max(head.w,tail.w/ppu);
 q=c*2.-1.;
 vec4 p=mix(pa,pb,c.x);
 p.xy+=(dir*q.x+vec2(-dir.y,dir.x)*q.y)*w*scale;
 col=tint;meta=info;
 // Beside the pilot's eye a spark or a puff would fill the view.
 if(flight)col.a*=smoothstep(head.w*.5+2.,head.w*2.+14.,min(pa.w,pb.w));
 gl_Position=p;
}`;
// Smoke and fire read three octaves of noise, twelve hashes for every pixel of
// every sprite. A sprite's whole seed picks its patch of that noise, so the
// hashes of the first 128 patches are drawn once, one texel per noise cell.
const patchGLSL=`precision highp float;
const ivec2 PATCH=ivec2(48,26);
// The first cell of each octave in the patch of a seed, and its first column.
ivec2 corner(int seed,int octave){return ivec2(octave==0?17*seed-3:octave==1?357*seed/10-3:731*seed/10-5);}
int column(int octave){return octave==0?0:octave==1?8:22;}
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
vec4 corners(vec2 i){return vec4(hash(i),hash(i+vec2(1,0)),hash(i+vec2(0,1)),hash(i+1.));}`;
const patchFS=`#version 300 es
${patchGLSL}
out vec4 color;
void main(){
 ivec2 at=ivec2(gl_FragCoord.xy),tile=at/PATCH,cell=at%PATCH;
 int octave=cell.x<8?0:cell.x<22?1:2;
 cell.x-=column(octave);
 color=corners(vec2(corner(tile.y*8+tile.x,octave)+cell));
}`;
const particleFS=`#version 300 es
${patchGLSL}
${flameGLSL}
uniform highp sampler2D patches;
uniform bool patched;
in vec2 q;
flat in vec4 col,meta;
out vec4 color;
float noise(vec2 p,int octave){
 vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 int seed=int(meta.z);
 vec4 h;
 if(patched&&seed>=0&&seed<128&&float(seed)==meta.z)
  h=texelFetch(patches,ivec2(seed%8,seed/8)*PATCH+ivec2(column(octave),0)+ivec2(i)-corner(seed,octave),0);
 else h=corners(i);
 return mix(mix(h.x,h.y,f.x),mix(h.z,h.w,f.x),f.y);
}
float fbm(vec2 p){return .55*noise(p,0)+.3*noise(p*2.1+3.,1)+.15*noise(p*4.3+7.,2);}
void main(){
 int kind=int(meta.x+.5);
 float r=length(q);
 if(kind==0){float a=exp(-r*r*3.5)*col.a;color=vec4(col.rgb*a,0.);return;}
 if(kind==3){float a=exp(-q.y*q.y*4.)*col.a;color=vec4(col.rgb*a*(1.+1.5*exp(-q.y*q.y*25.)*(1.-meta.y)),min(1.,a)*meta.y);return;}
 if(kind==4){float a=exp(-pow((r-.78)*9.,2.))*col.a;color=vec4(col.rgb*a,0.);return;}
 if(kind==7){
  vec4 gas=burningGas(q,meta.z,meta.y);
  float a=gas.a*col.a;
  color=vec4(gas.rgb*a,.94*a);return;
 }
 vec2 p=mat2(cos(meta.w),sin(meta.w),-sin(meta.w),cos(meta.w))*q;
 if(kind==5){
  vec2 s=abs(p)*vec2(1.,1.7);
  if(s.x+s.y>1.)discard;
  float ember=smoothstep(.7,.95,s.x+s.y)*(1.-meta.y);
  color=vec4(col.rgb*(.55+.45*p.y)+vec3(1.,.42,.1)*ember*1.5,1.);return;
 }
 float n=fbm(p*1.7+meta.z*17.);
 float d=r+(n-.5)*.8;
 if(kind==1){
  float a=smoothstep(1.,.25,d)*smoothstep(1.,.65,meta.y)*col.a;
  float heat=clamp(1.-meta.y*1.1+(n-.5)*.5-r*.35,0.,1.);
  vec3 fire=mix(vec3(.5,.11,.02),mix(vec3(1.,.45,.07),vec3(1.,.9,.55),smoothstep(.5,.95,heat)),smoothstep(.05,.45,heat));
  float soot=smoothstep(.55,1.,meta.y)*.5;
  // Fire hides most of what is behind it, or a cluster adds up to flat white.
  color=vec4(fire*col.rgb*a*(1.-soot)*1.25,a*.85);return;
 }
 float a=smoothstep(1.,.15,d)*col.a;
 color=vec4(col.rgb*(.7+.6*n)*a,a);
}`;
let scene,battleOn=false,battleT=0,playing=false,battleLoop,lastBattle,intact=false,cameraName='wide';
let particles,lastBake=-1;
const harmCache=new Map();
let scarTexture,scarKey=-1;
const scarCells=new Uint8Array(200*100*4);
const alphaBuffer=new Float32Array(16*8192),glowBuffer=new Float32Array(16*8192);
let alphaCount=0,addCount=0;
function put(add,ax,ay,az,w,bx,by,bz,px,r,g,b,a,kind,age,seed,rot){
 const buffer=add?glowBuffer:alphaBuffer,i=add?addCount:alphaCount;
 if(i>=8192)return;
 buffer.set([ax,ay,az,w,bx,by,bz,px,r,g,b,a,kind,age,seed,rot],i*16);
 if(add)addCount++;else alphaCount++;
}
const sprite=(add,p,w,px,rgb,a,kind,age=0,seed=0,rot=0)=>put(add,p[0],p[1],p[2],w,p[0],p[1],p[2],px,rgb[0],rgb[1],rgb[2],a,kind,age,seed,rot);
// `cover` hides some of what is behind, so a colour survives on a bright road.
const streak=(p,o,w,px,rgb,a,cover=0)=>put(true,p[0],p[1],p[2],w,o[0],o[1],o[2],px,rgb[0],rgb[1],rgb[2],a,3,cover,0,0);
function sphere(s,i){const z=rnd(s,i,1)*1.5-.5,a=rnd(s,i,2)*6.2832,r=Math.sqrt(1-z*z);return [r*Math.cos(a),r*Math.sin(a),z]}
// A shot is aimed at the middle of the Scout, but its shield stops it outside.
function struck(e){
 const effects=e.shield&&e.from&&remastered?.effects(fleet[scene.scout.model]);
 if(!effects)return e.pos;
 const q=pose(scene.scout,e.t),k=Math.min(1,effects.reach(bearing(q,e.from)));
 return [q.x,q.y,q.z].map((v,i)=>v+(e.from[i]-v)*k);
}
function burst(e,age,lights){
 const B=e.blast,r=B.r*e.scale,L=B.life,p=struck(e),s=e.seed;
 // The light peaks with the flash, then follows the fire down.
 if(age<L*1.3)lights.push([...p,r*6,B.light.map(c=>c*2.2*(1-age/(L*1.3))**2)]);
 if(age<.14)sprite(true,p,r*(1.3+4*age),18,B.flash,.9*(1-age/.14),0);
 // Only for the old hulls: a model's shield shows its own blows, see fields.js.
 if(e.shield&&!remastered&&age<.5)sprite(true,p,e.shield===true?24:e.shield,10,[.24,.61,1],.8*(1-age/.5),4);
 for(let i=0;i<(B.fire||0);i++){
  const d=sphere(s,i),life=L*(.55+.5*rnd(s,i,3)),a=age/life;if(a>=1)continue;
  const reach=r*(.25+.85*rnd(s,i,4))*(1-Math.exp(-age*6));
  sprite(true,[p[0]+d[0]*reach,p[1]+d[1]*reach,p[2]+d[2]*reach+age*r*.4],r*(.35+.45*rnd(s,i,5))*(.75+.6*a),4,[1,1,1],1,1,a,i,rnd(s,i,6)*6);
 }
 for(let i=0;i<(B.plasma||0);i++){
  const d=sphere(s,i),a=age/L;if(a>=1)continue;
  const reach=r*(.2+.9*rnd(s,i,4))*Math.sqrt(a);
  sprite(true,[p[0]+d[0]*reach,p[1]+d[1]*reach,p[2]+d[2]*reach],r*(.3+.3*rnd(s,i,5)),3,B.tint??B.flash,(B.tint?.55:1.2)*(1-a),0);
 }
 if(B.field){
  // Stasis breaks nothing. It holds what it catches in a slow shell of light.
  const a=age/L,open=smooth(age/.35),left=open*smooth((1-a)*4);
  if(a<1){
   sprite(true,p,r*(1.1-.1*open),8,B.ringColor,.9*left,4);
   sprite(true,p,r*1.1,8,B.ringColor,.16*left,0);
   for(let i=0;i<3;i++){const k=(age*.7+i/3)%1;sprite(true,p,r*(1-k),4,B.flash,.7*left*k,4)}
   for(let i=0;i<34;i++){
    const d=sphere(s,i),turn=age*(.5+rnd(s,i,3))*(i%2?1:-1),c=Math.cos(turn),n=Math.sin(turn);
    sprite(true,[p[0]+(d[0]*c-d[1]*n)*r,p[1]+(d[0]*n+d[1]*c)*r,p[2]+d[2]*r],.9,2.5,i%3?B.ringColor:[1,1,1],left*(.5+.5*Math.sin(age*6+i)),0);
   }
  }
 }
 for(let i=0;i<(B.smoke||0);i++){
  const life=L*2.5+2,a=age-L*(.25+.3*rnd(s,i,7));if(a<0||a>life)continue;
  const d=sphere(s,i+50),reach=r*.6*(1-Math.exp(-a));
  sprite(false,[p[0]+d[0]*reach+a*5,p[1]+d[1]*reach-a*3,p[2]+d[2]*reach+a*r*.3],r*(.5+a/life*1.5),3,[.2,.19,.19],.6*(1-a/life)*Math.min(1,a*3),2,0,i,rnd(s,i,8)*6);
 }
 for(let i=0;i<(B.debris||0);i++){
  const life=L*1.7;if(age>life)continue;
  const d=sphere(s,i+90),v=r*(2+3*rnd(s,i,9));
  const z=Math.max(1,p[2]+d[2]*v*age+v*.4*age-60*age*age);
  sprite(false,[p[0]+d[0]*v*age,p[1]+d[1]*v*age,z],(.6+rnd(s,i,10)*1.4)*Math.max(1,r/14),1.5,[.24,.22,.21],1,5,age/life,i,age*(4+8*rnd(s,i,11)));
 }
 for(let i=0;i<(B.spark||0);i++){
  const a=age/.45;if(a>=1)continue;
  const d=sphere(s,i+130),len=r*(1.2+rnd(s,i,12)*1.8),head=Math.sqrt(a)*len,tail=Math.max(0,head-len*.4);
  streak(p.map((v,j)=>v+d[j]*head),p.map((v,j)=>v+d[j]*tail),.35,1.5,B.flash,1.4*(1-a));
 }
 for(let i=0;i<(B.ring||0);i++){
  const a=age/(L*.6);if(a>=1)continue;
  sprite(true,p,r*(1+(i+1)*3*Math.sqrt(a)),12,B.ringColor||[1,.65,.3],.6*(1-a),4);
 }
}
// How high a fire burns: it catches, stands, then sinks to embers. Larger
// fires last longer. `heat` outlives the flames and goes cold with the embers.
const burning=f=>6+f.size;
const flame=(f,age)=>smooth(age/.6)*(1-smooth((age/burning(f)-.55)/.45));
const heat=(f,age)=>smooth(age/.6)*(1-smooth((age/burning(f)-1)/.8));
function burn(f,t,lights){
 const s=f.seed,size=f.size,total=t-f.t0,out=t<f.t1?1:Math.max(0,1-(t-f.t1));
 if(total<0||total>burning(f)*1.8+6)return;
 // A fire on a falling building comes down with it.
 const at=t=>{const [x,y,z]=f.pos,foot=f.rides?.it.low+4;return [x,y,f.rides?foot+(z-foot)*(1-progress(f.rides,t)):z]};
 const p=at(t),high=flame(f,total),warm=heat(f,total),stop=Math.min(t,f.t1);
 const surge=draft(total,rnd(s,0,12)),glow=(.16*warm+.84*high*surge)*out;
 if(glow>.01)lights.push([p[0],p[1],p[2]+size*glow,size*11,[1,.42,.1].map(c=>c*glow),null,(.16*warm+.84*high)*out]);
 // Root each tongue separately in the debris. The outer ones cool first.
 if(high*out>.002)for(let i=0;i<7;i++){
  const seed=rnd(s,i,13),clock=total*(.72+seed*.65),angle=i*2.4+s%31,d=Math.sqrt(i/6)*size;
  const x=p[0]+Math.cos(angle)*d,y=p[1]+Math.sin(angle)*d;
  const h=high*(1.7-i*.13)*(.52*surge+.48*draft(clock,seed)),w=size*h;
  sprite(true,[x,y,p[2]+w*.82],w,1,[1,1,1],out*smooth(high*3-i*.17),7,clock*3.9,Math.floor(seed*96));
  const k=(clock*.69+seed*17)%1;
  sprite(true,[x+k*size*.7,y-k*size*.35,p[2]+size*(.6+2.8*k)],size*.085,1.2,[1,.46,.09],high*out*4*k*(1-k),0);
 }
 const embers=(1-high)*warm*out*smooth(total/burning(f)*3-1);
 if(embers>.02)for(let i=0;i<14;i++){
  const beat=.55+.45*Math.sin(t*(1.5+2*rnd(s,i,6))+i*2.4);
  sprite(true,[p[0]+(rnd(s,i,7)-.5)*size*1.8,p[1]+(rnd(s,i,8)-.5)*size*1.8,p[2]+rnd(s,i,9)*size*.5],size*(.12+.14*rnd(s,i,10)),1.6,[1,.3,.06],embers*beat,0);
 }
 for(let k=Math.max(0,Math.ceil((t-6-f.t0)*5));k<=Math.floor((stop-f.t0)*5);k++){
  const age=t-f.t0-k/5,life=6,grey=.14+.18*age/life,h=heat(f,k/5),p=at(f.t0+k/5);
  // Thickest while the flames die, then it thins out with the embers.
  if(rnd(s,k,11)>h*1.5)continue;
  const lift=age*(8+4*rnd(s,k,6));
  sprite(false,[p[0]+age*6+(rnd(s,k,3)-.5)*size,p[1]-age*3,p[2]+size+lift],size*(1.1+age*.75),3,[grey,grey,grey*1.05],(.24+.25*h*(1-flame(f,k/5)))*(1-age/life)*Math.min(1,age*2),2,0,Math.floor(rnd(s,k,8)*128),rnd(s,k,4)*6+age*.18);
 }
}
function topple(b,t,lights){
 const age=t-b.fall,it=b.it,s=Math.floor(b.seed*1e9),r=it.radius;
 if(age<0||age>12)return;
 if(age<.8)lights.push([it.x,it.y,it.low+span(it)*.4,r*5,[1,.6,.3].map(c=>c*2*(1-age/.8)**2)]);
 for(let i=0;i<40;i++){
  const a=age-rnd(s,i)*1.2,life=7;if(a<0||a>life)continue;
  const angle=i/40*6.2832+rnd(s,i,1),reach=r*(.5+.7*rnd(s,i,2))+a*14*(1-a/14);
  sprite(false,[it.x+Math.cos(angle)*reach,it.y+Math.sin(angle)*reach,it.low+3+a*2.5],(7+a*5)*Math.max(.7,r/30),4,[.55,.5,.44],.6*(1-a/life)*Math.min(1,a*2),6,0,i,rnd(s,i,3)*6);
 }
 for(let i=0;i<36;i++){
  const life=4;if(age>life)continue;
  const sx=it.x+(rnd(s,i,4)-.5)*r,sy=it.y+(rnd(s,i,5)-.5)*r,sz=it.low+span(it)*(.4+.6*rnd(s,i,6));
  const out=8+rnd(s,i,7)*20,dx=sx-it.x,dy=sy-it.y,l=Math.hypot(dx,dy)||1;
  const z=Math.max(it.low+1,sz+5*age-40*age*age);
  sprite(false,[sx+dx/l*out*age,sy+dy/l*out*age,z],1.4+rnd(s,i,8)*2.6,2,[.3,.28,.27],1,5,age/life,i,age*(3+5*rnd(s,i,9)));
 }
}
function particleProgram(){
 const shader=link(particleVS,particleFS),vao=gl.createVertexArray(),buffer=gl.createBuffer();
 gl.bindVertexArray(vao);gl.bindBuffer(gl.ARRAY_BUFFER,buffer);
 for(let i=0;i<4;i++){gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,64,i*16);gl.vertexAttribDivisor(i,1)}
 gl.bindVertexArray(null);
 return {shader,vao,buffer,patches:noisePatches(),data:new Float32Array(16*16384)};
}
// Null where the device cannot draw floats. The sprites then work out the noise themselves.
function noisePatches(){
 if(!gl.getExtension('EXT_color_buffer_float'))return null;
 const shader=link(`#version 300 es
void main(){gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0.,1.);}`,patchFS);
 const result=gl.createTexture(),frame=gl.createFramebuffer(),before=gl.getParameter(gl.FRAMEBUFFER_BINDING),view=gl.getParameter(gl.VIEWPORT);
 gl.activeTexture(gl.TEXTURE15);gl.bindTexture(gl.TEXTURE_2D,result);
 gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA32F,8*48,16*26);
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
 gl.activeTexture(gl.TEXTURE0);
 gl.bindFramebuffer(gl.FRAMEBUFFER,frame);
 gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,result,0);
 const ready=gl.checkFramebufferStatus(gl.FRAMEBUFFER)===gl.FRAMEBUFFER_COMPLETE;
 if(ready){
  gl.viewport(0,0,8*48,16*26);gl.useProgram(shader);gl.disable(gl.DEPTH_TEST);gl.disable(gl.CULL_FACE);
  gl.drawArrays(gl.TRIANGLES,0,3);
  gl.enable(gl.DEPTH_TEST);gl.enable(gl.CULL_FACE);gl.useProgram(activeProgram);
 }
 gl.bindFramebuffer(gl.FRAMEBUFFER,before);gl.viewport(...view);
 gl.deleteFramebuffer(frame);gl.deleteProgram(shader);
 return ready?result:null;
}
// Scars that open walls: the shader cuts to .3 of the radius, give or take its
// noise of .225. A building leans by up to a third of its height as it falls.
let holes=[],holeData;
const pierced=({x,y,radius,low,high})=>holes.some(({pos,r})=>
 Math.hypot(x-pos[0],y-pos[1])<radius+.53*r+.35*(high-low));
// Depth for pierced walls. It leaves out all that a hole might open, a little
// more than the color pass cuts, so it needs neither the noise nor the normal.
let holedProgram;
const holedDepth=()=>holedProgram??=(()=>{
 const shader=link(vs,`#version 300 es
precision highp float;
in vec3 world;
uniform vec4 blasts[64];
uniform sampler2D scarCells;
void main(){
 ivec2 cell=clamp(ivec2(world.xy/32.),ivec2(0),ivec2(99));
 for(int k=0;k<2;k++){
  ivec4 near=ivec4(texelFetch(scarCells,ivec2(cell.x*2+k,cell.y),0)*255.+.5)-1;
  for(int i=0;i<4;i++){
   if(near[i]<0)return;
   vec4 b=blasts[near[i]];
   if(b.w>=7.&&length(world-b.xyz)<.53*b.w)discard;
  }
 }
}`);
 gl.useProgram(shader);
 for(const [name,unit] of [['models',4],['scarCells',14],['sharedShapes',modelTexture?1:0]])gl.uniform1i(gl.getUniformLocation(shader,name),unit);
 return shader;
})();
// Battle, Weapons, the tour and the guns of a flight need these before their first frame.
function readyParticles(){
 if(!particles){particles=particleProgram();holedDepth();gl.useProgram(activeProgram)}
}
// Called before the city draws: damage, shadows and scars for this moment.
function stageCity(){
 readyParticles();
 const t=intact?0:battleT,scars=[],lights=[];
 let signature=0;
 const texel=new Float32Array(4);
 for(const [id,b] of scene.ruin){
  const it=b.it,c=progress(b,t);
  let total=0;for(const [when,sum] of b.hits)if(when<=t)total=sum;
  const harm=t>=b.fall?1:Math.min(1,total/b.hp);
  signature+=Math.round(c*6);
  const key=harm*1000+c,old=harmCache.get(id);
  if(old===key||it.offset===undefined)continue;
  harmCache.set(id,key);
  texel.set([it.offset,harm,c,b.seed]);
  const index=id*2+1;
  gl.activeTexture(gl.TEXTURE4);gl.bindTexture(gl.TEXTURE_2D,modelTexture);
  gl.texSubImage2D(gl.TEXTURE_2D,0,index%2048,index>>11,1,1,gl.RGBA,gl.FLOAT,texel);
 }
 lastBake=signature;
 if(!intact)for(const s of scene.scars)if(s.t<=t)scars.push(s);
 // Later impacts can displace a smaller scar even after the uniform array fills.
 const visibleCount=scars.length;
 scars.sort((a,b)=>b.r-a.r);scars.length=Math.min(scars.length,64);
 holes=scars.filter(({r})=>r>=7);
 const data=new Float32Array(256),box=[1e9,1e9,-1e9,-1e9];
 scars.forEach(({pos,r},i)=>{
  data.set([...pos,r],i*4);
  box[0]=Math.min(box[0],pos[0]-r);box[1]=Math.min(box[1],pos[1]-r);box[2]=Math.max(box[2],pos[0]+r);box[3]=Math.max(box[3],pos[1]+r);
 });
 // Bin scars by city cell, largest first, so a fragment tests at most eight.
 if(visibleCount!==scarKey){
  scarKey=visibleCount;scarCells.fill(0);
  scars.forEach(({pos,r},i)=>{
   const reach=r*1.23;
   for(let y=Math.max(0,(pos[1]-reach)>>5);y<=Math.min(99,(pos[1]+reach)>>5);y++)
    for(let x=Math.max(0,(pos[0]-reach)>>5);x<=Math.min(99,(pos[0]+reach)>>5);x++){
     const k=(y*200+x*2)*4;let j=0;while(j<8&&scarCells[k+j])j++;
     if(j<8)scarCells[k+j]=i+1;
    }
  });
  gl.activeTexture(gl.TEXTURE14);
  if(!scarTexture){
   scarTexture=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,scarTexture);
   gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,200,100);
   gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
   gl.uniform1i(uniform('scarCells'),14);
  }else gl.bindTexture(gl.TEXTURE_2D,scarTexture);
  gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,200,100,gl.RGBA,gl.UNSIGNED_BYTE,scarCells);
  gl.activeTexture(gl.TEXTURE0);
 }
 holeData=data;
 gl.uniform4fv(uniform('blasts'),data);gl.uniform1i(uniform('blastCount'),scars.length);
 gl.uniform4f(uniform('blastBox'),...box);
 const opened=intact?[]:scene.falls.filter(b=>t>=(b.open??b.fall)).sort((a,b)=>span(b.it)*b.it.radius-span(a.it)*a.it.radius).slice(0,8);
 gl.uniform1i(uniform('openedCount'),opened.length);
 if(opened.length)gl.uniform4fv(uniform('opened'),opened.flatMap(({it})=>[it.x,it.y,it.radius+4,it.low]));
 gl.uniform1f(uniform('battleTime'),t);
 // Particles and lights come from the same moment. Gather them once per frame.
 alphaCount=addCount=0;
 if(!intact){
  for(const e of scene.effects){if(e.t>t)break;burst(e,t-e.t,lights)}
  for(const f of scene.fires)burn(f,t,lights);
  for(const b of scene.falls)topple(b,t,lights);
  shotParticles(t,lights);
  // Shields and closing cloaks light the streets under them.
  for(const craft of scene.crafts)if(t>=craft.from&&t<craft.to){
   const auras=remastered?.effects(fleet[craft.model])?.auras(equipmentAt(craft,t))??[],q=pose(craft,t);
   for(const {at:[x,y,z],color,power,radius} of auras)lights.push([...mount(q,[-x,z,y]),radius,color.map(c=>c*power),power]);
  }
  scene.draw?.(t,sprite,streak,lights);
  scenery?.dust();
 }
 // Rank by steady heat so neighbouring fires don't swap the last light every flicker.
 const rank=([,,,radius,color,,steady])=>radius*(steady??Math.max(...color));
 lights.sort((a,b)=>rank(b)-rank(a));
 // The ray tracer squares a colour, but not an intensity.
 return lights.slice(0,8).map(([x,y,z,radius,color,aura])=>({position:[x,y,z],radius,color:color.map(c=>c/(aura??1)),intensity:aura??1,aura:!!aura}));
}
// The shells in the air, for the ray tracer: it mirrors them in wet streets.
function battleShells(){
 if(intact)return [];
 return scene.crafts.filter(craft=>battleT>=craft.from&&battleT<craft.to).flatMap(craft=>{
  const effects=remastered?.effects(fleet[craft.model]),q=pose(craft,battleT);
  effects?.pose(battleT,equipmentAt(craft,battleT));
  return (effects?.shells()??[]).map(({at,size,...field})=>{
   const spot=([x,y,z])=>mount(q,[-x,z,y]),middle=spot(at);
   const axes=size.flatMap((r,i)=>[...spot(at.map((v,k)=>v+(k===i?r:0))).map((v,k)=>v-middle[k]),0]);
   return {...field,place:[...axes,...middle,1]};
  });
 });
}
function shotTrails(shots,t,lights){
 for(const shot of shots){
  const {w,t0,path,end,source,barrel=0}=shot;
  // Compress the cannon's hot nose and cooling colours into one short round.
  const ballistic=w.explosion===1||w.explosion===2,step=ballistic ? .7 : w.step,tail=w.steps.length*step;
  if(t<t0||t>Math.max(t0+.08,shot.t1+tail/w.speed))continue;
  const s=(t-t0)*w.speed;
  // Replays can be baked before the GLBs arrive. Correct the origin in the
  // firing pose without changing a seeded impact, then let the craft fly on.
  const model=source&&!shot.quiet ? remastered?.models.get(fleet[source.model]) : null;
  const tip=shot.socket&&model?.muzzle(w.id,barrel);
  const start=tip&&mount(pose(source,t0),tip);
  const point=d=>{
   const p=along(path,d);
   return start&&end?p.map((v,i)=>v+(start[i]-shot.muzzle[i])*(1-d/end)):p;
  };
  if(t<t0+.08&&!shot.quiet){
   const local=model?.muzzle(w.id,barrel,t-t0)??shot.socket;
   const at=local?mount(pose(source,t),local):shot.muzzle;
   sprite(true,at,3,8,w.runs[0]?.rgb.map(c=>Math.min(1,c+.3))??[1,1,1],1-(t-t0)/.08,0);
  }
  const sheath=BOMBS[w.row]?SHEATHS[10]:SHEATHS[w.explosion],back=Math.max(0,s-tail);
  if(!ballistic&&sheath&&Math.min(end,s)>back){
   const heavy=w.runs.some(run=>run.px>=9);
   streak(point(Math.min(end,s)),point(back),heavy?3.4:2.3,heavy?7:5,sheath,.9,.8);
  }
  for(const run of w.runs){
   const a=Math.min(end,s-run.from*step),b=Math.max(0,s-run.to*step);
   if(a<=b)continue;
   const width=run.px>=9?1.7:run.px>=5?1.15:.6,px=run.px>=9?3.6:run.px>=5?2.6:1.8;
   streak(point(a),point(b),width,px,run.rgb,1.3);
  }
  if(s<end){
   const head=point(s),color=w.guided?[1,.6,.25]:w.runs[0]?.rgb??[1,1,1];
   const alien=BOMBS[w.row],size=shot.w.explosion===0?1.5:1;
   if(!alien)sprite(true,head,(w.guided?2.5:1.8)*size,(w.guided?7:5)*size,color,1,0);
   if(w.explosion===9)sprite(true,head,2.6,8,[.55,.8,1],.9,0);
   if(w.explosion===10||alien){
    // Alien fire carries a violet core with sparks winding round it.
    const reach=alien?3.2:2,tint=alien==='stasis'?[.55,.5,1]:[.85,.4,1];
    sprite(true,head,reach*1.5,alien?13:9,tint,1,0);sprite(true,head,reach*.5,4,[1,.92,1],1,0);
    for(let j=0;j<8;j++){
     const p=point(Math.max(0,s-j*2.2)),turn=t*30-j*.9,q=reach*(1-j*.08);
     sprite(true,[p[0]+Math.cos(turn)*q,p[1]+Math.sin(turn)*q,p[2]+Math.cos(turn*1.3)*q],.7,3,tint,1-j*.11,0);
    }
   }
   if(w.explosion>=8||BOMBS[w.row])lights.push([...head,28,(BOMBS[w.row]?[.8,.4,1]:color).map(c=>c*.5)]);
  }
  if(w.guided){
   const life=1.6,first=Math.max(0,Math.ceil((s-life*w.speed)/5));
   for(let k=first;k<=Math.floor(Math.min(s,end)/5);k++){
    const age=t-t0-k*5/w.speed;if(age<0||age>life)continue;
    const p=point(k*5);
    // Bombs have no motor, so they leave cooling light and no smoke.
    if(BOMBS[w.row]){if(age<.7)sprite(true,p,1.2+age*2,2,[.6,.27,.62],.5*(1-age/.7),0);continue}
    sprite(false,[p[0]+age*3,p[1]-age*2,p[2]+age*5],1.1+age*3.4,2,[.78,.77,.75],.45*(1-age/life),2,0,k%61,k);
   }
  }
 }
}
function shotParticles(t,lights){
 shotTrails(scene.shots,t,lights);
 // A trail of fire and smoke behind the falling Scout.
 const {scout,doom,crash}=scene;
 for(let k=0;k<=Math.floor((Math.min(t,crash)-doom)*25);k++){
  const born=doom+k/25,age=t-born;if(age>3)continue;
  const q=pose(scout,born),fire=age<.35;
  if(fire)sprite(true,[q.x,q.y,q.z],5*(1-age/.35)+2,5,[1,1,1],1,1,age/.35,k%53,k);
  else sprite(false,[q.x+age*4,q.y-age*2,q.z+age*5],3+age*4,3,[.15,.14,.14],.6*(1-age/3),2,0,k%71,k);
 }
}
// The state of a craft's equipment, worked out from the moment alone, because
// the battle can be scrubbed and two craft can share one model.
function equipmentAt(craft,t){
 const latest=id=>scene.shots.reduce((a,s)=>s.source===craft&&s.w.id===id&&s.t0<=t&&(!a||a.t0<s.t0)?s:a,null);
 const last=id=>t-(latest(id)?.t0??-Infinity),barrel=id=>latest(id)?.barrel??0;
 // The weapons playground runs one item: an engine through its throttle, or a
 // device from the moment it is switched on.
 const shielded=craft===(scene.scout??scene.crafts[0]);
 const strikes=shielded?scene.effects.filter(e=>e.shield&&e.t<=t&&t-e.t<2).map(e=>({way:bearing(pose(craft,e.t),struck(e)),age:t-e.t})):[];
 if(scene.trial&&craft===scene.crafts[0])return {...scene.trial(t,last),strikes};
 // The weapons playground has one hovering craft, no Scout and no pursuit.
 const chase=scene.scout&&t<scene.doom;
 return {throttle:scene.scout?.7:.25,burner:chase&&craft!==scene.scout?1:0,shot:last,barrel,strikes,active:!(t>=scene.doom)};
}
// Called after the city draws, with the same camera.
function drawBattle(a,b,tilt,c,w,h,width,height){
 const t=intact?0:battleT,dusk=$('dusk').getAttribute('aria-pressed')==='true';
 gl.disable(gl.CULL_FACE);
 if(!intact){
  fleet.view({sceneLight,flight:false,dusk,studio:false,moonlight:sceneLight.night,time:t,center:[X,Y,Z],angle:[a,b,tilt,c],scale:[s*2/w,s*2/h]});
  // Far to near: flames, shields and cloaked hulls show what is already behind them.
  const near=({q})=>q.x*a*c+q.y*b*c+q.z*tilt;
  const flying=scene.crafts.filter(craft=>t>=craft.from&&t<craft.to).map(craft=>({craft,q:pose(craft,t)}));
  for(const {craft,q} of flying.sort((m,n)=>near(m)-near(n))){
   remastered?.effects(fleet[craft.model])?.pose(t,equipmentAt(craft,t));
   fleet.place(fleet[craft.model],[q.x,q.y,q.z,q.angle+Math.PI/2],q.bank,q.pitch,1,craft);
  }
 }
 drawParticles(a,b,tilt,c,w,h,width,height,s);
 gl.bindVertexArray(null);gl.enable(gl.CULL_FACE);
 activeProgram=program;gl.useProgram(program);
}
// What put() has gathered for this frame, over the finished scene.
function drawParticles(a,b,tilt,c,w,h,width,height,zoom){
 const count=alphaCount+addCount;
 if(count){
  activeProgram=particles.shader;gl.useProgram(activeProgram);gl.bindVertexArray(particles.vao);
  gl.activeTexture(gl.TEXTURE15);gl.bindTexture(gl.TEXTURE_2D,particles.patches);gl.activeTexture(gl.TEXTURE0);
  gl.uniform1i(uniform('patches'),15);gl.uniform1i(uniform('patched'),particles.patches?1:0);
  gl.uniform1i(uniform('flight'),flying);gl.uniform3f(uniform('center'),X,Y,Z);
  gl.uniform4f(uniform('angle'),a,b,tilt,c);gl.uniform2f(uniform('scale'),zoom*2/w,zoom*2/h);
  gl.uniform2f(uniform('viewport'),width/2,height/2);
  const l=Math.hypot(a*c,b*c,tilt);gl.uniform3f(uniform('toward'),a*c/l,b*c/l,tilt/l);
  particles.data.set(alphaBuffer.subarray(0,alphaCount*16));
  particles.data.set(glowBuffer.subarray(0,addCount*16),alphaCount*16);
  gl.bindBuffer(gl.ARRAY_BUFFER,particles.buffer);
  gl.bufferData(gl.ARRAY_BUFFER,particles.data.subarray(0,count*16),gl.STREAM_DRAW);
  gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);gl.depthMask(false);
  gl.drawArraysInstanced(gl.TRIANGLES,0,6,count);
  gl.depthMask(true);gl.disable(gl.BLEND);
 }
}

const battlePanel=$('battlePanel'),scrub=$('scrub');
function syncPanel(){
 if(!scene)return;
 scrub.value=battleT;
 $('battleTime').textContent=`${battleT.toFixed(1).padStart(4,'0')} s · ${phase(scene,battleT)}`;
 $('battlePlay').textContent=playing?'Pause':'Play';
 $('battlePlay').setAttribute('aria-pressed',playing);
}
function battleFrame(now){
 battleT=Math.min(BATTLE_LENGTH,battleT+Math.min(.1,(now-lastBattle)/1000));lastBattle=now;
 if(battleT>=BATTLE_LENGTH)playing=false;
 syncPanel();
 if(playing){draw(true);battleLoop=requestAnimationFrame(battleFrame)}else draw();
}
function play(on){
 playing=on;cancelAnimationFrame(battleLoop);syncPanel();
 if(on){if(battleT>=BATTLE_LENGTH)battleT=0;lastBattle=performance.now();battleLoop=requestAnimationFrame(battleFrame)}
 else update();
}
function seek(t){battleT=clamp(+t,0,BATTLE_LENGTH);syncPanel();update()}
// Fixed framings for comparisons and reference frames. Free keeps the user's camera.
function battleCamera(name){
 cameraName=name;$('battleCam').value=name;
 if(name==='free'||!scene)return;
 const {A,B}=scene;
 fit=false;angle=33*rad;
 if(name==='wide')frameWide();
 else if(name==='close'){X=A.x;Y=A.y;Z=A.low+span(A)*.45;tilt=22*rad;s=Math.min(innerWidth/320,innerHeight/230)}
 else{X=B.x;Y=B.y;Z=B.low+span(B)*.4;tilt=24*rad;angle=213*rad;s=Math.min(innerWidth/340,innerHeight/240)}
 update();
 // update() clamps the pose; remember what it kept.
 framed=[X,Y,Z,angle,tilt,s];
}
// Fit both towers, top to base, with room for collapse dust at their bases, and the crash point into the screen area
// left between the replay panel and the bottom controls. Try yaws in 15°
// steps; prefer views across the A-B line, so neither tower hides the other,
// and the yaw nearest the classic 33°.
function frameWide(){
 const {A,B,effects}=scene,crash=effects.find(e=>e.blast===BLASTS.crash).pos,points=[crash];
 for(const it of [A,B])for(const z of [it.low,it.high])for(const [i,j] of [[-1,-1],[1,-1],[1,1],[-1,1]])
  points.push([it.x+i*it.radius*(z===it.low?1.6:.7),it.y+j*it.radius*(z===it.low?1.6:.7),z]);
 // Reserve the dense crash core too: fireball and collapse dust reach about
 // 95 voxels out and 90 up or down. Rising smoke, debris and the fading ring may leave.
 for(const z of [Math.max(0,crash[2]-90),crash[2]+90])for(const [i,j] of [[-1,-1],[1,-1],[1,1],[-1,1]])
  points.push([crash[0]+i*95,crash[1]+j*95,z]);
 const top=Math.max(header.getBoundingClientRect().bottom,battlePanel.getBoundingClientRect().bottom)+10;
 // On narrow screens the map controls reach the middle of the view too.
 let bottom=innerHeight-70;
 for(const el of [$('nav'),document.querySelector('footer aside'),$('tour')]){
  const r=el?.getBoundingClientRect();
  if(r?.height&&r.top>innerHeight/2&&r.right>innerWidth*.25&&r.left<innerWidth*.75)bottom=Math.min(bottom,r.top);
 }
 bottom-=10;
 const side=Math.max(16,innerWidth*.04);
 const across=Math.atan2(B.y-A.y,B.x-A.x);
 tilt=34*rad;
 let best;
 for(let k=0;k<24;k++){
  const yaw=k*15*rad,a=Math.cos(yaw),b=Math.sin(yaw),t=Math.sin(tilt),c=vertical(tilt);
  const us=points.map(p=>p[0]*b-p[1]*a),vs=points.map(p=>p[2]*c-(p[0]*a+p[1]*b)*t);
  const width=Math.max(...us)-Math.min(...us),height=Math.max(...vs)-Math.min(...vs);
  const zoom=Math.min((innerWidth-2*side)/width,Math.max(40,bottom-top)/height);
  const turn=Math.abs(Math.atan2(Math.sin(yaw-33*rad),Math.cos(yaw-33*rad)));
  const score=zoom*(.75+.25*Math.abs(Math.sin(yaw-across)))*(1-.02*turn);
  if(!best||score>best.score)best={score,yaw,zoom,u:(Math.max(...us)+Math.min(...us))/2,v:(Math.max(...vs)+Math.min(...vs))/2};
 }
 angle=best.yaw;s=clamp(best.zoom,.05,18);
 const a=Math.cos(angle),b=Math.sin(angle);
 // Put the middle of the fitted box at the middle of the free area.
 const v=best.v+((top+bottom)/2-innerHeight/2)/s;
 Z=points.reduce((sum,p)=>sum+p[2],0)/points.length;
 const depth=(Z*vertical(tilt)-v)/Math.sin(tilt);
 X=b*best.u+a*depth;Y=-a*best.u+b*depth;
}
// Camera pose for reference-frame checks: X, Y, Z, yaw, tilt, scale.
window.battlePose=()=>[X,Y,Z,angle,tilt,s];
// Reframe on resize only while the camera still shows the preset framing.
let framed;
const untouched=()=>framed&&[X,Y,Z,angle,tilt,s].every((v,i)=>Math.abs(v-framed[i])<1e-6);
// Switching between fixed and dynamic lighting can wrap the header without resizing the window.
const header=document.querySelector('header');
new ResizeObserver(()=>{
 battlePanel.style.top=`${header.getBoundingClientRect().bottom+8}px`;
 if(battleOn&&cameraName!=='free'&&untouched())battleCamera(cameraName);
}).observe(header);
function openBattle(seed=1,t=0,camera='wide',autoplay=true){
 if(flying)$('land').click();
 // Also drop a Sprites or Compare request still waiting for its image.
 requestedMode=null;clearTimeout(statusTimer);spriteStatus.hidden=true;
 if(!picture.hidden)modes[0].click();
 openFleet();
 if(!scene||scene.seed!==seed){closeBattle(true);scene=stage(seed)}
 battleOn=true;battlePanel.hidden=false;document.body.classList.add('fighting');
 $('battle').setAttribute('aria-pressed',true);$('battleSeed').textContent=`Seed ${seed}`;
 battleCamera(camera);battleT=clamp(t,0,BATTLE_LENGTH);play(autoplay);
}
function closeBattle(keepPanel=false){
 play(false);battleOn=false;
 if(!keepPanel){
  battlePanel.hidden=true;document.body.classList.remove('fighting');$('battle').setAttribute('aria-pressed',false);
  // A district change reloads this URL. Do not reopen the replay there.
  for(const key of ['battle','t','cam'])url.searchParams.delete(key);
  if(url.hash==='#battle')url.hash='';
  history.replaceState(null,'',url);
 }
 if(!scene)return;
 const texel=new Float32Array(4);
 gl.activeTexture(gl.TEXTURE4);gl.bindTexture(gl.TEXTURE_2D,modelTexture);
 for(const [id,b] of scene.ruin){
  if(b.it.offset===undefined)continue;
  texel[0]=b.it.offset;const index=id*2+1;
  gl.texSubImage2D(gl.TEXTURE_2D,0,index%2048,index>>11,1,1,gl.RGBA,gl.FLOAT,texel);
 }
 harmCache.clear();lastBake=-1;scarKey=-1;
 gl.uniform1i(uniform('blastCount'),0);gl.uniform1i(uniform('openedCount'),0);
 alphaCount=addCount=0;update();
}
function battleKey(e){
 const key=e.key.toLowerCase();
 if(key===' '&&!e.repeat){e.preventDefault();play(!playing);return true}
 if(key==='b'&&!e.repeat){$('before').click();return true}
 if(key==='escape'){closeBattle();return true}
 return false;
}
$('battle').onclick=()=>battleOn?closeBattle():openBattle(scene?.seed??1);
$('battlePlay').onclick=()=>play(!playing);
$('replay').onclick=()=>{battleT=0;play(true)};
$('battleReset').onclick=()=>{play(false);seek(0)};
$('battleExit').onclick=()=>closeBattle();
scrub.max=BATTLE_LENGTH;scrub.oninput=()=>{if(playing)play(false);seek(scrub.value)};
$('battleCam').onchange=e=>battleCamera(e.target.value);
$('before').onclick=()=>{intact=!intact;$('before').setAttribute('aria-pressed',intact);update()};
window.addEventListener('resize',()=>{if(battleOn && cameraName!=='free' && untouched())battleCamera(cameraName)});
// Automation hook for reference frames: seek, framing and the scripted timeline.
window.cityBattle={open:openBattle,seek,camera:battleCamera,play,
 // Draw this moment now and wait for the GPU; returns milliseconds.
 render(){clearTimeout(settle);queued=false;const t0=performance.now();draw();gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array(4));return performance.now()-t0},
get time(){return battleT},get scene(){return scene},
 // How many sprites of each layer the last frame drew.
 get layers(){
  const names=['glow','fire','smoke','streak','ring','debris','dust'],count=Object.fromEntries(names.map(n=>[n,0]));
  for(const [buffer,n] of [[alphaBuffer,alphaCount],[glowBuffer,addCount]])for(let i=0;i<n;i++){
   const kind=buffer[i*16+12];count[kind===7?'fire':names[kind]]++;
  }
  return {...count,light:sceneLight.lights.length};
 }};
