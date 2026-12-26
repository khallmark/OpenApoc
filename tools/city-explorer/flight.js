// Moving vehicles share the city depth buffer, not the static shadow pass.
const cockpit=$('cockpit'),keys=new Set();
let previousView,following,carrier=false,paused,clock,lastFrame,animation,drag;
let battle,rider;
let fleet,quality=1,frameTime=0,frames=0;
const patrolVAO=gl.createVertexArray(),patrolBuffer=gl.createBuffer();
gl.bindVertexArray(patrolVAO);gl.bindBuffer(gl.ARRAY_BUFFER,patrolBuffer);
for(let i=0;i<2;i++){
 gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,32,i*16);
}
gl.bindVertexArray(null);

// The pilot's own guns. They harm only the ruins of Toronto, so they work once these have loaded.
const guns={rounds:[],bursts:[],ready:new Map(),time:0};
let meetCity,cityGuns;
function shoot({weapon:w,muzzles}){
 const {damage}=scenery,eye=[X,Y,Z],down=Math.cos(tilt);
 const way=[-Math.cos(angle)*down,-Math.sin(angle)*down,-Math.sin(tilt)*Math.sqrt(1.5)],length=Math.hypot(...way);
 way.forEach((v,i)=>{way[i]=v/length});
 const barrel=guns.ready.get(w).shots;
 // What is in the middle of the view, city or ruin. A shot flies until its time runs out.
 function meet(){
  const end=eye.map((v,i)=>v+way[i]*w.ttl),wall=meetCity(instances,worldVertices,eye,end);
  return damage.trace(eye,wall.point)??{at:wall.point,city:wall.id>=0};
 }
 const from=mount({x:X,y:Y,z:Z,angle,bank:0,pitch:0},remastered?.models.get(fleet[rider.model])?.muzzle(w.id,barrel)??muzzles[barrel%muzzles.length]);
 const round={w,t0:guns.time,muzzle:from,quiet:true,way,meet};
 function aim(hit){
  round.hit=hit;round.path=trace([...from,...hit.at]);round.end=round.path.length;round.t1=round.t0+round.end/w.speed;
 }
 round.aim=aim;aim(meet());guns.rounds.push(round);
}
// Fire, and let what is in the air arrive. Returns whether there is something to see.
function runGuns(dt){
 cockpit.classList.toggle('armed',!!scenery&&!!meetCity);
 if(!scenery||!meetCity)return false;
 guns.time+=dt;
 const {time}=guns;
 if(keys.has(' '))for(const slot of fittings(rider.model)){
  const gun=guns.ready.get(slot.weapon)??{next:0,shots:0};
  if(time<gun.next)continue;
  readyParticles();
  guns.ready.set(slot.weapon,gun);shoot(slot);gun.shots++;gun.next=time+cityGuns[slot.weapon.row][0]/18;
 }
 guns.rounds=guns.rounds.filter(round=>{
  const {w,t1,hit,way,end}=round;
  if(time>=t1&&!round.landed){
   // An earlier shot may have opened the way meanwhile.
   const now=round.hit.solid?round.meet():hit;
   if(now!==hit&&trace([...round.muzzle,...now.at]).length>end+12){round.aim(now);return true}
   round.landed=true;
   // Rubble stops a shot and stays as it is, as in the game.
   if(hit.solid&&hit.solid.part!=='rubble')scenery.damage.hit(hit.at,hit.solid.part==='ruin'?way:null,w.damage);
   if(hit.solid!==undefined||hit.city)guns.bursts.push({t:time,pos:hit.at,blast:BLASTS[w.explosion],seed:rnd(guns.bursts.length,time*1000)*1e9|0,scale:1});
  }
  return time<t1+1.6;
 });
 guns.bursts=guns.bursts.filter(({t,blast})=>time-t<blast.life*3+3);
 return guns.rounds.length+guns.bursts.length>0;
}
// Shots and dust while no battle is on, for drawParticles().
function stageGuns(){
 alphaCount=addCount=0;
 if(!scenery||!guns.rounds.length&&!guns.bursts.length&&!scenery.damage.advance())return;
 readyParticles();
 const unused=[];
 if(flying){
  for(const e of guns.bursts)burst(e,guns.time-e.t,unused);
  shotTrails(guns.rounds,guns.time,unused);
 }
 scenery.dust();
}

function ride(){
 X=rider.x;Y=rider.y;Z=rider.z;
 if(!following)return;
 // Track the contact with the camera, independently of the hull's turn.
 const target=rider.target;
 angle=target?battle.heading(rider,target):rider.angle;
 tilt=.105+(target?Math.atan2((Z-target.z)*Math.sqrt(2/3),Math.hypot(X-target.x,Y-target.y)):0);
 tilt=clamp(tilt,-1.2,1.4);
}
function flightFrame(now){
 if(!hangar.hidden){drawHangar();return}
 const elapsed=now-lastFrame,dt=clamp(elapsed/1000,0,.5);lastFrame=now;
 // Let fast GPUs keep the skyline. Only adjust after several consecutive
 // frames, with headroom before increasing resolution again.
 if(!paused&&elapsed>0&&elapsed<1000){
  frameTime+=elapsed;
  if(++frames===8||frames>=3&&frameTime>350){
   const ms=frameTime/frames;
   if(ms>38)quality=Math.max(.5,quality*(ms>120?.5:ms>70?.7:.88));
   else if(ms<24)quality=Math.min(1,quality+.08);
   frames=frameTime=0;
  }
 }
 const axis=(a,b)=>Number(keys.has(a))-Number(keys.has(b));
 const controls=following?null:{v:rider,angle,forward:axis('w','s'),turn:axis('d','a'),up:axis('e','q')};
 battle.advance(dt,controls,paused);
 if(controls)angle=controls.angle;
 clock=battle.ticks/144;
 ride();
 const shooting=runGuns(dt),falling=scenery?.damage.advance();
 draw(!paused||keys.size>0||!!drag||shooting||!!falling);
 if(!paused||keys.size||shooting||falling)animation=requestAnimationFrame(flightFrame);
}
function refreshFlight(){
 if(!flying)return;
 cancelAnimationFrame(animation);lastFrame=performance.now();
 animation=requestAnimationFrame(flightFrame);
}
function follow(on){
 following=on;$('follow').setAttribute('aria-pressed',on);
 if(on)keys.clear();
 refreshFlight();
}
function pause(on){
 paused=on;$('hold').textContent=paused?'Resume':'Pause';refreshFlight();
}
function openFleet(){
 if(fleet)return;
 fleet=makeFleet();
 arriving=true;
 remaster(fleet).catch(e=>console.warn('The craft models could not be loaded.',e)).then(()=>{
  arriving=false;
  if(!hangar.hidden)nameEquipment();
  if(remastered){
   $('others').hidden=$('deviceLabel').hidden=false;
   $('others').append(...remastered.others.map(name=>new Option(name)));
   $('device').append(...remastered.devices.map(name=>new Option(name)));
  }
  range?.retry();
  if(flying)refreshFlight();else draw();
 });
}
function enterFlight(){
 if(battleOn)closeBattle();
 if(lightingPass){$('passes').selectedIndex=0;$('passes').onchange()}
 openFleet();frames=frameTime=0;
 previousView=[X,Y,Z,angle,tilt,s,fit,modes.findIndex(b=>b.getAttribute('aria-pressed')==='true')];
 clearTimeout(settle);queued=fit=false;flying=true;pointers.clear();lastTap=null;
 setMode(previousView[7]===0?0:1);
 document.body.classList.add('airborne');clock=0;
 cockpit.hidden=false;
 battle=encounter(height,downtown);
 $(carrier?'valk':'bike').click();pause(matchMedia('(prefers-reduced-motion: reduce)').matches);
 // Not a button, or Space would press it instead of the trigger.
 cockpit.focus({preventScroll:true});
 if(scenery){
  readyParticles();
  // About 100 MB of cells. A phone waits for the first shot.
  if(!window.touchGPU)scenery.damage.wake();
 }
}
$('fly').onclick=enterFlight;
$('land').onclick=()=>{
 cancelAnimationFrame(animation);keys.clear();drag=null;flying=false;
 guns.rounds=[];guns.bursts=[];
 document.body.classList.remove('airborne');cockpit.hidden=hangar.hidden=true;city.style.background='';
 [X,Y,Z,angle,tilt,s,fit]=previousView;setMode(previousView[7]);draw();
 $('fly').focus({preventScroll:true});
 if(location.hash==='#fly')history.replaceState(null,'',location.href.split('#')[0]);
};
for(const id of ['bike','valk'])$(id).onclick=()=>{
 carrier=id==='valk';cockpit.classList.toggle('carrier',carrier);
 $('bike').setAttribute('aria-pressed',!carrier);$('valk').setAttribute('aria-pressed',carrier);
 rider=battle[id];$('altitude').value=rider.altitude;$('stance').selectedIndex=rider.mode;
 follow(true);ride();
};
$('altitude').onchange=()=>{rider.altitude=+$('altitude').value;follow(true)};
$('stance').onchange=()=>{rider.mode=$('stance').selectedIndex;follow(true)};
$('device').onchange=()=>remastered.outfit($('device').value).then(refreshFlight,e=>console.warn('The device could not be loaded.',e));
$('follow').onclick=()=>follow(!following);
$('hold').onclick=()=>pause(!paused);
function flightKey(e){
 if(e.altKey||e.metaKey||e.ctrlKey||e.target.tagName==='SELECT')return;
 const key=e.key.toLowerCase();
 if(!hangar.hidden){
  if(key==='escape')$('backFlight').click();
  else if(key==='+'||key==='=')$('larger').click();
  else if(key==='-')$('smaller').click();
  else if(key.startsWith('arrow')){
   e.preventDefault();
   rotateModel(yaw+(key==='arrowleft'?-10:key==='arrowright'?10:0),pitch+(key==='arrowup'?10:key==='arrowdown'?-10:0));
  }
  return;
 }
 if(key==='escape')$('land').click();
 else if(key==='f'&&!e.repeat)$('follow').click();
 else if(key==='p'&&!e.repeat)$('hold').click();
 else if(key===' '&&cockpit.classList.contains('armed')&&!e.target.matches?.('button:focus-visible')){
  e.preventDefault();
  if(!keys.has(' ')){keys.add(' ');refreshFlight()}
 }
 else if(/^[wasdqe]$/.test(key)&&!e.repeat){keys.add(key);follow(false)}
}
window.addEventListener('keyup',e=>{
 // The key would also press the button that was clicked last.
 if(keys.delete(e.key.toLowerCase())&&e.key===' ')e.preventDefault();
});
window.addEventListener('blur',()=>{keys.clear();drag=null});
window.addEventListener('resize',()=>{if(flying)refreshFlight()});
for(const button of $('stick').querySelectorAll('button')){
 button.onpointerdown=e=>{button.setPointerCapture(e.pointerId);keys.add(button.dataset.key);if(button.dataset.key===' ')refreshFlight();else follow(false)};
 button.onlostpointercapture=()=>keys.delete(button.dataset.key);
}
// After a press with a pointer, Space is the trigger again and not that button.
cockpit.addEventListener('click',e=>{if(e.detail&&e.target.closest('button')===document.activeElement)cockpit.focus({preventScroll:true})});
cockpit.onpointerdown=e=>{
 if(e.target!==cockpit)return;
 cockpit.setPointerCapture(e.pointerId);drag=[e.pointerId,e.clientX,e.clientY,angle,tilt];
};
cockpit.onpointermove=e=>{
 if(drag?.[0]!==e.pointerId)return;
 angle=drag[3]+(e.clientX-drag[1])*.005;tilt=clamp(drag[4]+(e.clientY-drag[2])*.004,-1.2,1.45);
 if(following)follow(false);else if(paused&&!keys.size)refreshFlight();
};
cockpit.onlostpointercapture=e=>{
 if(e.pointerId!==drag?.[0])return;
 drag=null;
 if(paused && hangar.hidden)refreshFlight();
};

// Inspect the same buffers in isolation. No city pass or ticking clock while
// the hangar is open, and no change to the pilot's view or pause state.
const hangar=$('hangar'),models=$('fleet').children;
const portraits={
 bike:[152,27,11,'40mm Auto Cannon · SD Standard'],
 valk:[157,12,35,'Lancer 7000 Laser Gun · Janitor Missile Array · SD Turbo'],
 hawk:[36,30,34,'Rendor Plasma Gun · Prophet Missile Array · Janitor Missile Array · SD Elite'],
 scout:[-60,24,43,'Light Disruptor Beam · Small Disruption Shield']
};
let selectedCraft,yaw,pitch,magnification;
function rotateModel(a,t){yaw=a;pitch=clamp(t,-90,90);refreshFlight()}
function modelView(a,t){magnification=1;rotateModel(a,t)}
function magnify(k){magnification=clamp(k*magnification,.5,3);refreshFlight()}
for(const button of models)button.onclick=()=>{
 selectedCraft=button.dataset.model;$('others').selectedIndex=0;
 for(const other of models)other.setAttribute('aria-pressed',button===other);
 nameEquipment();$('portrait').click();
};
function nameEquipment(){
 $('equipment').textContent=arriving?'Loading…':remastered?.models.has(fleet[selectedCraft])?portraits[selectedCraft][3]:'This craft could not be loaded.';
}
// The library also has craft that never flew in this viewer.
$('others').onchange=async()=>{
 const name=$('others').value;
 for(const other of models)other.setAttribute('aria-pressed',false);
 $('equipment').textContent=`Loading ${name}…`;
 try{
  const model=await remastered.fitted(name);
  if($('others').value!==name)return remastered.release(model);
  portraits.other=[150,24,model.radius,name];
  fleet.other??={};
  const old=remastered.models.get(fleet.other);
  remastered.models.set(fleet.other,model);
  if(old)remastered.release(old);
  selectedCraft='other';$('equipment').textContent=portraits.other[3];$('portrait').click();
 }catch(e){console.error(e);$('equipment').textContent=`${name} could not be loaded.`}
};
$('portrait').onclick=()=>modelView(portraits[selectedCraft][0],portraits[selectedCraft][1]);
$('plan').onclick=()=>modelView(-90,90);
$('belly').onclick=()=>modelView(90,-90);
$('smaller').onclick=()=>magnify(.8);$('larger').onclick=()=>magnify(1.25);
function openHangar(){
 keys.clear();drag=null;cockpit.hidden=true;hangar.hidden=false;
 city.style.background='linear-gradient(#8fd8ff0c 1px,transparent 1px) center/32px 32px,linear-gradient(90deg,#8fd8ff0c 1px,transparent 1px) center/32px 32px,radial-gradient(ellipse,#21516d,#0c2035 75%)';
 const selected=models[carrier?1:0];selected.click();selected.focus();
}
$('inspect').onclick=openHangar;
$('backFlight').onclick=()=>{
 drag=null;hangar.hidden=true;cockpit.hidden=false;$('inspect').focus();refreshFlight();
};
hangar.onwheel=e=>{e.preventDefault();magnify(Math.exp(-clamp(e.deltaY*.002,-.4,.4)))};
hangar.onpointerdown=e=>{
 if(e.target!==hangar)return;
 hangar.setPointerCapture(e.pointerId);drag=[e.pointerId,e.clientX,e.clientY,yaw,pitch];
};
hangar.onpointermove=e=>{
 if(e.pointerId===drag?.[0])rotateModel(drag[3]+(e.clientX-drag[1])*.6,drag[4]+(e.clientY-drag[2])*.5);
};
hangar.onlostpointercapture=cockpit.onlostpointercapture;
function drawHangar(){
 const w=innerWidth,h=innerHeight,k=Math.min(devicePixelRatio,Math.sqrt(3600000/(w*h)));
 const width=Math.round(w*k),height=Math.round(h*k);
 if(city.width!==width||city.height!==height){city.width=width;city.height=height}
 const top=$('fleet').getBoundingClientRect().bottom,bottom=$('fittings').getBoundingClientRect().top;
 const lift=Math.round((h-top-bottom)*k/2);
 gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
 gl.disable(gl.CULL_FACE);
 const a=yaw*rad,t=pitch*rad,r=portraits[selectedCraft][2],d=3*r;
 const extent=Math.min(w*.92,(bottom-top)*(selectedCraft==='scout'?.96:.91+.34*Math.cos(t)**2));
 useFleet(d*Math.cos(a)*Math.cos(t),d*Math.sin(a)*Math.cos(t),d*Math.sin(t)*Math.sqrt(1.5),a,t,d*extent*magnification/r,false);
 gl.viewport(0,lift,width,height);
 remastered?.effects(fleet[selectedCraft])?.pose(.46,{throttle:.7});fleet.place(fleet[selectedCraft],[0,0,0,0],0,0);
 activeProgram=program;gl.useProgram(program);gl.bindVertexArray(null);gl.enable(gl.CULL_FACE);
}
function useFleet(x,y,z,a,t,focal,dusk){
 fleet.view({sceneLight:hangar.hidden?sceneLight:null,flight:true,dusk,studio:!hangar.hidden,moonlight:hangar.hidden?sceneLight.night:0,time:clock,
  center:[x,y,z],angle:[Math.cos(a),Math.sin(a),Math.sin(t),Math.cos(t)],scale:[2*focal/innerWidth,2*focal/innerHeight]});
}
// What the equipment of a craft in the simulated battle is doing. Pursuit and
// dodging use the afterburner; the engine takes a moment to answer. A pulse
// lives for 72 ticks and then hits.
function working(v){
 const fired=battle.pulses.findLast(p=>p.source===v),fast=v.action==='Pursuit'||v.action==='Dodging';
 const k=1-Math.exp((v.eased??-Infinity)/36-battle.ticks/36),ease=(now,goal)=>(now??goal)+(goal-(now??goal))*k;
 v.throttle=ease(v.throttle,v.goal?.7:.25);v.burner=ease(v.burner,v.goal&&fast?1:0);v.eased=battle.ticks;
 // Kept after the pulse is gone, because a cloak returns 1.5 s after the shot.
 if(fired)v.fired=fired.end-72;
 // A shield flares as a pulse arrives, on the side it comes from.
 const strikes=battle.pulses.filter(p=>p.target===v&&p.end-battle.ticks<14).map(p=>({way:bearing(v,[p.from.x,p.from.y,p.from.z]),age:0,power:1-(p.end-battle.ticks)/14}));
 return {throttle:v.throttle,burner:v.burner,shot:(battle.ticks-(v.fired??-Infinity))/144,strikes};
}
function drawPatrol(focal){
 const horizon=Math.round(innerHeight/2-focal*Math.tan(tilt)),dusk=$('dusk').getAttribute('aria-pressed')==='true';
 // The fog of the Alien Dimension ends in the same violet as its horizon.
 city.style.background=sites?`linear-gradient(${sunHour>=18?'#0b0716,#1a142b':'#2b2440,#736b85'} ${horizon}px)`:sunHour>=18?`linear-gradient(#050c20,#1b2b4a ${horizon}px)`:`linear-gradient(${dusk?'#342957':'#2876b2'} ${horizon-focal*.65}px,${dusk?'#fca87d':'#c4e3f5'} ${horizon}px)`;
 const label=following?(rider.action==='Manual'?'Resuming':rider.action):'Manual';
 if($('phase').textContent!==label)$('phase').textContent=label;
 const bearing=Math.round((angle/rad-90)%360+360)%360;
 const readout=`${following?'AUTO':'FREE'}  ${String(bearing).padStart(3,'0')}°  LVL ${1+Math.floor(Z/16)}`;
 if($('gauges').textContent!==readout)$('gauges').textContent=readout;

 // World-space triangles share the city's projection and depth buffer, so
 // the formation disappears behind buildings when the pilot dives.
 const vertices=[];
 function tri(a,b,c,rgb){
  for(const v of [a,b,c])vertices.push(v[0],v[1],v[2],...rgb,0,0);
 }
 const scene=activeProgram;
 useFleet(X,Y,Z,angle,tilt,focal,dusk);
 // Far to near: flames, shields and cloaked hulls show what is already behind them.
 const away=v=>Math.hypot(v.x-X,v.y-Y,v.z-Z);
 for(const v of battle.actors.filter(v=>v!==rider).sort((m,n)=>away(n)-away(m))){
  remastered?.effects(fleet[v.model])?.pose(clock,working(v));
  fleet.place(fleet[v.model],[v.x,v.y,v.z,v.angle+Math.PI/2],v.bank,v.pitch,1,v);
 }
 activeProgram=scene;gl.useProgram(scene);
 for(const {from,to,source,end} of battle.pulses){
  const t=1-(end-battle.ticks)/72;
  const at=(u,z)=>[from.x+(to.x-from.x)*u,from.y+(to.y-from.y)*u,from.z+(to.z-from.z)*u+z];
  if(source===rider&&t<.2)continue;
  tri(at(t,-.45),at(t,.45),at(Math.max(.1,t-.1),0),source===battle.scout?[1,.22,.54]:[.32,1,1]);
 }
 if(!vertices.length)return;
 gl.bindVertexArray(patrolVAO);gl.bindBuffer(gl.ARRAY_BUFFER,patrolBuffer);
 gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(vertices),gl.STREAM_DRAW);
 gl.uniform1i(uniform('traffic'),1);gl.drawArrays(gl.TRIANGLES,0,vertices.length/8);gl.uniform1i(uniform('traffic'),0);
}
