// The tour on the battle map page. Every map loads into this one page.
import {mountTour} from './tour.js';
import {duel} from './duel.js';
import {along,arena,walk} from './walk.js';

const rad=Math.PI/180,TILE=24,FLOOR=20;
// 'battle' is the game's own camera: a tile 48 pixels wide, from 30 degrees up.
// 'eye' stands on the floor. 'arena' holds two rows of people who fight.
const FRAMES={wide:{pitch:30},close:{zoom:2.4,pitch:28},battle:{zoom:1,pitch:30},arena:{pitch:30}};
// Eye height above the floor, as battle.js has it for a soldier.
const EYE=10;

/** `host` is what the viewer lends: its map, camera, loader and settings. */
export function mountGroundTour(host){
 const {canvas,view}=host,still=matchMedia('(prefers-reduced-motion: reduce)');
 const seconds=(shot,tick)=>(shot.stage.fromTick+tick)/144;
 let entry=0,fight=null;
 /** The floor a shot names, or the one with the best walk on it. */
 const home=shot=>shot.floor??(shot.arsenal?arena(host.map())?.level:walk(host.map())?.level)??Math.max(...host.map().occupied);
 const keyAt=(shot,tick)=>{
  const {keys}=shot.camera,k=Math.max(0,keys.findLastIndex(key=>(key.tick??0)<=tick)),from=keys[k].tick??0;
  return {key:keys[k],u:Math.min(1,(tick-from)/((keys[k+1]?.tick??shot.ticks)-from))};
 };
 /** The floor to draw at a tick. A wide shot can build the map up floor by floor. */
 function floorAt(shot,tick){
  const {key,u}=keyAt(shot,tick),level=home(shot);
  if(key.climb&&!still.matches){const floors=[...host.map().occupied].sort((a,b)=>a-b);return floors[Math.min(floors.length-1,Math.floor(u*(floors.length+1)))]}
  // From inside, the next floor is the ceiling. With Solo on there is none.
  return key.frame==='eye'&&eyeLine(shot)&&!view.solo?Math.min(level+1,host.map().size[2]):level;
 }
 /** Where the eye goes, and what it looks at. Nothing if this floor has no room to walk. */
 function eyeLine(shot){
  if(!shot.arsenal)return walk(host.map(),shot.floor)?.line;
  // From the tile behind, between whoever stands in the first two posts.
  const {rows}=arena(host.map()),[[own,foe]]=rows,way=[0,1].map(i=>Math.sign(foe[i]-own[i]));
  const side=rows[1]?[0,1].map(i=>(rows[1][0][i]-own[i])/2):[-way[1]*8,way[0]*8];
  return [30,20].map(back=>[0,1].map(i=>own[i]+side[i]-way[i]*back));
 }
 /** A camera that stands at a point: its place on the axis is where the lens begins. */
 function stand([x,y,z],heading,pitch){
  const [w,h,d]=host.map().size,{height}=clear(),yaw=heading+Math.PI,focal=Math.min(.9*height,.9*canvas.clientWidth);
  const depth=Math.SQRT2*((x-w*TILE/2)*Math.cos(yaw)+(y-h*TILE/2)*Math.sin(yaw));
  return {...host.aim([x,y,z],focal,yaw,pitch),eye:depth*Math.cos(pitch)+(z-d*FLOOR/2)*2.30940108*Math.sin(pitch)};
 }

 /** The part of the canvas above the playback strip: its height and centre. */
 function clear(){
  const area=canvas.getBoundingClientRect(),strip=document.getElementById('tour').getBoundingClientRect();
  const height=Math.max(80,(strip.height?strip.top-10:area.bottom)-area.top);
  return {height,shift:(height-area.height)/2};
 }
 /** The map's middle on this floor, a tile, a soldier or a blast, in the map's own units. */
 function point({at},level){
  const battle=host.timeline();
  if(at?.actor!==undefined)return battle.units[at.actor].at;
  if(at?.blast!==undefined)return battle.blasts[at.blast].at;
  if(at==='walk'){const line=walk(host.map(),level)?.line;return point({at:line&&along(line,.5).map(v=>v/TILE)},level)}
  const [w,h]=host.map().size,[x,y]=at??[w/2,h/2];
  return [x*TILE,y*TILE,(level-(at?1:.5))*FLOOR+(at?9:0)];
 }
 // The camera depends on the shot, the tick, the map and the window size alone.
 function camera(shot,tick){
  const {turn=0}=shot.camera,{key,u}=keyAt(shot,tick),level=home(shot),line=key.frame==='eye'&&eyeLine(shot);
  const list=({yaw,pitch,x,y,zoom,eye=0})=>[yaw,pitch,x,y,zoom,eye];
  if(line){
   const go=still.matches?.5:u,at=along(line,go),to=shot.arsenal?line.at(-1).map((v,i)=>v+(v-line[0][i])*20):along(line,go+.18),level0=(level-1)*FLOOR+2;
   return list(stand([...at,level0+EYE],Math.atan2(to[1]-at[1],to[0]-at[0]),4*rad));
  }
  const {zoom,pitch}=FRAMES[key.frame==='eye'?'close':key.frame],[w,h]=host.map().size,{height,shift}=clear();
  const top=key.climb?Math.max(...host.map().occupied):level;
  const wide=()=>Math.min((canvas.clientWidth-(canvas.clientWidth>770?180:24))/((w+h)*TILE),(height-40)/((w+h)*TILE/2+top*40));
  let spot,scale=key.zoom??zoom;
  if(key.frame==='arena'){
   const {rows}=arena(host.map()),all=rows.flat(),mid=[0,1,2].map(i=>(Math.min(...all.map(p=>p[i]))+Math.max(...all.map(p=>p[i])))/2);
   spot=[mid[0],mid[1],mid[2]+8];
   scale=Math.min(4,Math.min(canvas.clientWidth,height*1.5)*.62/Math.hypot(rows[0][0][0]-rows[0][1][0],rows[0][0][1]-rows[0][1][1]));
  }else spot=key.climb?[w*TILE/2,h*TILE/2,top*FLOOR/2]:point(key.frame==='eye'?{at:'walk'}:key,level);
  const pose=host.aim(spot,scale??wide(),(45+(still.matches?0:turn*(u-.5)))*rad,pitch*rad);
  pose.y+=shift;
  return list(pose);
 }
 return mountTour({
  view:'battle',root:'../',params:host.params,button:host.button,takeover:'#tileset,#layout,#prev,#next',
  carry:host.carry,write:host.write,camera,busy:()=>false,clear:host.clear,
  place([yaw,pitch,x,y,zoom,eye]){host.look({yaw,pitch,x,y,zoom,eye})},
  // The viewer rescales pan and zoom together when the window changes size.
  pose:()=>[view.yaw,view.pitch,view.x/view.zoom,view.y/view.zoom,view.level,view.eye??0],
  caption:shot=>`${host.set(shot.map)?.title ?? shot.map}${shot.title ? ` · ${shot.title}` : ''}`,
  note:()=>fight?fight.names[fight.current(fight.at)]:host.params.get('mode')==='filled'?'Battle maps have no Filled style, so this is 3D.':'',
  here:shot=>shot.view==='battle',
  async open(shot){
   const mine=++entry,set=host.set(shot.map);
   if(!set)return 'this site does not have the map';
   fight=null;
   const other=()=>host.set().id!==set.id||host.layout()!==(shot.layout??host.first());
   if(other()){
    // Loading ends the same way whether the map arrived, failed or was cancelled.
    await host.load(set,shot.layout,shot.floor);
    if(mine!==entry)return 'another shot came first';
    if(other())return 'the map did not load';
   }
   const map=host.map();
   if(shot.expect&&String(map.size)!==String(shot.expect.size))return `the map is ${map.size.join(' × ')} tiles, not ${shot.expect.size.join(' × ')}`;
   const level=home(shot);
   if(!map.occupied.has(level))return `floor ${level} is empty`;
   if(view.level!==level)host.floor(level);
   if(!shot.stage)host.stage(null);
   if(!shot.stage&&!shot.arsenal)return 'ready';
   if(['classic','compare'].includes(view.mode))return 'Sprites and Compare cannot show a battle';
   // The models arrive after the map, and shots leave from their weapons.
   // Without them the page shows only the intact map.
   const models=await host.figures();
   if(mine!==entry)return 'another shot came first';
   if(!models)return 'the soldiers could not be loaded';
   if(shot.arsenal){
    const place=arena(map);
    if(!place)return 'this map has no room for a battle';
    // Items load one by one. A missing one would leave a hand empty.
    const equip=(id,alien)=>models.equip(id,host.arsenal[id],alien),late=performance.now()+60000;
    const items=[...shot.arsenal,{id:'m4000',alien:false},{id:'disruptor',alien:true}];
    while(!items.every(({id,alien})=>equip(id,alien))){
     if(performance.now()>late)return 'the weapons could not be loaded';
     await new Promise(requestAnimationFrame);
     if(mine!==entry)return 'another shot came first';
    }
    fight=duel(map,host.vertices(),place,shot.arsenal,equip);
    fight.at=0;
    return 'ready';
   }
   if(!host.stage(shot.stage.seed))return 'this floor has no room for a battle';
   const last=Math.max(...shot.camera.keys.map(({at})=>at?.blast??-1));
   return last<host.timeline().blasts.length?'ready':`the battle has no blast ${last}`;
  },
  show(shot,tick){
   const level=floorAt(shot,tick);
   if(view.level!==level)host.showLevel(level);
   if(shot.stage)host.seek(seconds(shot,tick));
   if(fight)host.moment(fight.sample(fight.at=tick/144,[view.solo?(level-1)*FLOOR:-Infinity,level*FLOOR]));
  },
  settle(){fight=null;host.moment(null);if(view.eye)host.fit();host.floor(view.level)},
  state(shot,tick){
   const place={map:host.set().id,floor:floorAt(shot,tick)};
   if(fight){
    const now=fight.sample(tick/144);
    return {...place,item:fight.names[fight.current(tick/144)],removed:[...now.removed].sort((a,b)=>a-b),actors:now.units.map(({at,aim,weapon,recoil,swing})=>({at,aim,weapon,recoil,swing})),effects:['sprites','beams','boxes','items','lights','fields','scorch'].map(kind=>now[kind].length)};
   }
   if(!shot.stage)return place;
   const t=seconds(shot,tick),battle=host.timeline(),now=host.sample(t);
   return {...place,events:battle.shots.filter(s=>s.fire<=t).map(s=>`${s.weapon} by ${s.unit} at ${s.fire.toFixed(3)}`),blasts:battle.blasts.filter(b=>b.t<=t).length,
    removed:[...now.removed],actors:now.units.map(({at,aim,weapon,recoil,swing})=>({at,aim,weapon,recoil,swing})),
    effects:['sprites','beams','boxes','items','lights','scorch'].map(kind=>now[kind].length)};
  },
  prefetch(shot){const set=host.set(shot.map);if(set&&set.id!==host.set().id)fetch(host.file(set)).then(r=>r.arrayBuffer()).catch(()=>{})},
  home:()=>({view:'battle',map:host.set().id,layout:host.layout(),floor:view.level,pose:{yaw:view.yaw,pitch:view.pitch,...host.framing()}}),
  async back({map,layout,floor,pose}){
   const mine=++entry,set=host.set(map);
   if(host.set().id!==set.id||host.layout()!==layout)await host.load(set,layout,floor);
   if(mine!==entry)return;
   if(view.level!==floor)host.floor(floor);
   host.reframe(pose);
  }
 });
}
