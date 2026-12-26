// The tour on the city page. Another city is another page.
import {mountTour} from './tour.js';
import {TURN} from './plan.js';

const rad=Math.PI/180;

/** `host` is what the page lends: its number, landmarks, camera and settings. */
export function mountCityTour(host){
 const {url}=host,seconds=(shot,tick)=>(shot.stage.fromTick+tick)/144,still=matchMedia('(prefers-reduced-motion: reduce)');
 // The camera depends on the shot, the tick and the window size alone.
 /** A key as [x, y, z, yaw, pitch, width, height]. The whole city has no width. */
 function look({whole,landmark,zoom=1}){
  if(whole)return [1600,1600,26,30,27];
  const [x,y,z,w,h,yaw,pitch]=host.views[landmark];
  return [x,y,z,yaw,pitch,w/zoom,h/zoom];
 }
 const frame=([x,y,z,yaw,pitch,w,h])=>[x,y,z,yaw*rad,pitch*rad,w?Math.min(innerWidth/w,innerHeight/h):host.fitScale(yaw*rad,pitch*rad)];
 const paths=new Map();
 /** One smooth line through the keys, measured so that the speed stays even. */
 function path(scene){
  if(paths.has(scene))return paths.get(scene);
  const keys=scene.camera.keys.map(look),place=[],angle=[],size=[],steps=64;
  for(let i=1;i<keys.length;i++)for(const k of [3,4])keys[i][k]=keys[i-1][k]+((keys[i][k]-keys[i-1][k]+540)%360+360)%360-180;
  for(let i=0;i<keys.length-1;i++)for(let j=i?1:0;j<=steps;j++){
   const u=j/steps,[a,b,c,d]=[-1,0,1,2].map(n=>keys[Math.max(0,Math.min(keys.length-1,i+n))]);
   const at=(k,f=v=>v)=>{
    const [p,q,r,t]=[a,b,c,d].map(key=>f(key[k]));
    return .5*(2*q+(r-p)*u+(2*p-5*q+4*r-t)*u*u+(3*q-p-3*r+t)*u*u*u);
   };
   place.push(at(0),at(1),at(2));angle.push(at(3),at(4),0);
   size.push(Math.exp(at(5,Math.log)),Math.exp(at(6,Math.log)),0);
  }
  const {d,length}=host.trace(place);
  const line=u=>[...host.along({points:place,d},u*length),...host.along({points:angle,d},u*length).slice(0,2),...host.along({points:size,d},u*length).slice(0,2)];
  paths.set(scene,line);
  return line;
 }
 const framed=new Map();
 /** One of the battle's own views, worked out once for each window size. */
 function battleView(name){
  const key=`${name} ${innerWidth} ${innerHeight}`;
  if(!framed.has(key))framed.set(key,host.battleView(name));
  return framed.get(key);
 }
 // The craft and item on show: where they are, and the playground's own shot.
 let act=null;
 const middle=(a,b)=>a.map((v,i)=>(v+b[i])/2);
 /** Seen from the side, with the craft and its target in the picture. */
 function duelView(u){
  const [at,aim]=act.places,[x,y,z]=middle(at,aim),far=Math.hypot(at[0]-aim[0],at[1]-aim[1],at[2]-aim[2]);
  const yaw=Math.atan2(aim[1]-at[1],aim[0]-at[0])+(60+(still.matches?0:24*(u-.5)))*rad,tilt=26*rad;
  // Between the bars at the top and the playback strip.
  const top=document.getElementById('topbar').getBoundingClientRect().bottom,bottom=document.getElementById('tour').getBoundingClientRect().top||innerHeight;
  const scale=Math.min(7,innerWidth/(1.7*far+60),(bottom-top)/(1.1*far+50));
  return [x,y,z+(top+bottom-innerHeight)/2/(scale*Math.cos(tilt)*Math.sqrt(2/3)),yaw,tilt,scale];
 }
 function camera(scene,tick){
  const share=Math.min(1,tick/scene.ticks);
  if(scene.craft)return duelView(share);
  if(scene.gate){const [x,y,z]=host.gates[0];return [x,y,z+6,(206+(still.matches?0:30*(share-.5)))*rad,26*rad,Math.min(innerWidth/84,innerHeight/84)]}
  if(scene.stage)return battleView(scene.camera.keys.findLast(key=>key.tick<=tick).battle);
  const {move,keys,turn=0}=scene.camera,u=Math.min(1,tick/scene.ticks);
  // Cuts replace movement for a viewer who asked for less of it.
  if(still.matches)return frame(look(keys[Math.min(keys.length-1,Math.floor(u*keys.length))]));
  if(move==='even')return frame(path(scene)(u));
  const key=look(keys[0]);
  key[3]+=turn*(u-.5);
  return frame(key);
 }
 /** Fit the craft with an item, once that has loaded, and set up its use. */
 async function fit({model,item}){
  const range=host.range();
  if(!range)return 'the weapons could not be loaded';
  // The playground looks for a tower near the view, so always start from the same place.
  host.place(frame(look({landmark:'1'})));
  act={places:range.initial(),shot:null};
  for(let n=0;n<3600;n++){
   try{act.shot=range.prepare(model,item,...act.places);break}
   catch(e){if(!e.waiting)return e.message.replace(/\.$/,'').toLowerCase()}
   await new Promise(requestAnimationFrame);
  }
  if(!act.shot)return 'it took too long to load';
  // Join a long flight on its way, so that every hit is seen.
  act.from=Math.max(0,Math.min(act.shot.fire-.2,act.shot.impact-1.5));
  if(act.shot.impact-act.from>1.8)act.from=act.shot.impact-1.5;
  return 'ready';
 }
 const moment=tick=>Math.min(act.shot.duration,act.from+tick/144);
 return mountTour({
  view:'city',root:'./',params:url.searchParams,button:host.button,takeover:'#district',
  carry:host.carry,camera,place:host.place,pose:host.pose,busy:host.busy,clear:host.clear,
  write(){url.hash='';history.replaceState(null,'',url)},
  caption:shot=>`${host.name(shot.map)} · ${shot.title}`,
  here:shot=>shot.view==='city'&&shot.map===host.number,
  async open(shot){
   const missing=shot.camera.keys?.find(key=>key.landmark&&!host.views[key.landmark]);
   if(missing)return `there is no landmark ${missing.landmark} on this map`;
   // Sprites arrive after the page when the viewer has chosen them.
   while(!host.ready())await new Promise(requestAnimationFrame);
   await host.loaded();
   framed.clear();
   host.gate(null);
   if(!shot.stage)host.stage(null);
   if((shot.stage||shot.craft||shot.gate)&&host.locked())return 'Sprites and Compare cannot show it';
   if(shot.gate)return await host.gateReady()?'ready':'the gate could not be loaded';
   if(shot.craft)return fit(shot.craft);
   if(!shot.stage)return 'ready';
   return await host.stage(shot.stage.seed)?'ready':'the craft could not be loaded';
  },
  show(shot,tick){
   if(shot.stage)host.seek(seconds(shot,tick));
   if(shot.craft)act.shot.render(moment(tick));
   if(shot.gate)host.gate(tick/144);
  },
  settle(){host.gate(null)},
  state:(shot,tick)=>shot.stage?host.battleState(seconds(shot,tick)):shot.craft?{time:+moment(tick).toFixed(6),to:act.shot.to,result:act.shot.result}:{},
  home:()=>({view:'city',map:host.number,pose:host.pose(),fit:host.fit()}),
  back:home=>host.place(home.pose,home.fit)
 });
}
