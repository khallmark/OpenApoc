gl.frontFace(gl.CW);
const ctx=map.getContext('2d'), mini=ctx.createImageData(400,400);
for(let y=0;y<400;y++)for(let x=0;x<400;x++){
 const z=height[(y*8+4)*3200+x*8+4],idx=(y*400+x)*4;
 const c=z>30?[74+z,102+z,116+z]:z>16?[126,165,177]:outside[(y>>2)*100+(x>>2)]?[30,49,61]:[47,91,96];
 const p=3*((y>>1)*200+(x>>1));
 mini.data.set(overhead?[...overhead.slice(p,p+3)].map(d=>17*parseInt(d,16)).concat(255):[...c,255],idx);
}
let X,Y,Z,angle,tilt,s,style=0,turn=false,queued=false,settle,fit=false;
const rad=Math.PI/180;
const downtown=sites?[50,42]:[[60,57],[28,34],[34,23],[60,57],[65,37]][number-1];
let flying=false;
// At 45° yaw and 30° pitch a 32-unit step projects to (32,16), while
// a 16-slice floor must rise by 16 pixels, not 16 * sqrt(3/2).
const vertical=pitch=>Math.sqrt(2/3)*Math.cos(pitch);
function fitScale(yaw=angle,pitch=tilt){
 const side=3200*(Math.abs(Math.sin(yaw))+Math.abs(Math.cos(yaw)));
 return Math.min((innerWidth-32)/side,Math.max(1,innerHeight-100)/(side*Math.sin(pitch)+160*vertical(pitch)));
}
function plane(u,v,z=Z){
 const a=Math.cos(angle),b=Math.sin(angle),d=(v/s+(z-Z)*vertical(tilt))/Math.sin(tilt);
 return [X+b*u/s+a*d,Y-a*u/s+b*d];
}
let sunHour=21,lightingPass=0,raining=true,flightZoom,inMotion=false,sceneLight;
// The public maps have no saved campaign. Stage three tile centers in clear
// air around each skyline, where a Scout comes out and a
// Valkyrie goes in every fourteen seconds.
const gates=sites?[[2320,816,136],[2384,752,136],[2416,832,136]]:
 [[2,0],[-7,5],[5,-8]].map(([dx,dy])=>{
 const x=(downtown[0]+dx)*32+16;
 for(const step of [0,1,-1,2,-2,3,-3,4,-4]){
  const y=(downtown[1]+dy+step)*32+16;
  if(roof(x,y,22)<=64)return [x,y,88];
 }
 return [x,(downtown[1]+dy)*32+16,120];
});
let gateDemo=false,gatePaused=matchMedia('(prefers-reduced-motion: reduce)').matches;
const gateExit=4,gateEntry=11.2;
let gateTime=0,gateLast,gateLoop,gateFile,drawGates;
// The gate is a library model, so nothing shows until its file has arrived.
async function loadGate(){
 const {load}=await import('./models/stage.js'),{root}=await load('dimension-gate','models/glb/');
 // The copies only show the sparks at rest; portals.js moves its own.
 for(const node of [...root.children])if(/_\d+$/.test(node.name))node.removeFromParent();
 drawGates=portalRenderer(gl,link,remastered.upload(root));
 gl.useProgram(program);update();
}
const gatePlay=$('gatePlay');
function tickGate(now){
 gateLoop=0;
 if(gatePaused||!gateDemo||gl.isContextLost())return;
 if(!gateLast||now-gateLast>=33){
  if(gateLast)gateTime=(gateTime+Math.min(100,now-gateLast)/1000)%portalLoop;
  gateLast=now;
  if(!queued)draw(true,cameraScale);
 }else gateLoop=requestAnimationFrame(tickGate);
}
gatePlay.onclick=()=>{gatePaused=!gatePaused;update()};
function stageGates(){
 if(!gateDemo&&gatePlay.hidden)return [];
 if(gateDemo&&remastered)gateFile??=loadGate().catch(e=>console.warn('The dimension gate could not be loaded.',e));
 const active=drawGates&&gateDemo&&!flying&&!battleOn&&!document.body.classList.contains('touring')&&
  picture.hidden&&!style&&!lightingPass&&sunHour!==null&&!tracing()&&$('mesh')?.getAttribute('aria-pressed')!=='true';
 gatePlay.hidden=!active;
 const label=gatePaused?'Play gate':'Pause gate';
 if(gatePlay.textContent!==label)gatePlay.textContent=label;
 if(!active||gatePaused){cancelAnimationFrame(gateLoop);gateLoop=gateLast=0}
 if(!active)return [];
 const transits=[[gateExit,1],[gateEntry,-1]].map(([at,direction])=>({gate:gates[0],direction,age:gateTime-at,radius:18}));
 const frame=portalFrame(gateTime,gates,transits);
 const basis=[Math.cos(angle),Math.sin(angle),Math.sin(tilt),vertical(tilt)];
 const visible=projectPortals(frame,[X,Y,Z],basis,[2*s/innerWidth,2*s/innerHeight]);
 if(visible.length&&!gatePaused&&!gateLoop)gateLoop=requestAnimationFrame(tickGate);
 return visible;
}
function draw(moving=false,scale=1){
 inMotion=moving;
 queued=false;
 if(fit)s=fitScale();
 range?.refresh();
 const portals=stageGates();
 // Each local light costs a loop on every city fragment. The gate lights itself
 // at any distance, so its spill only fades in from 40 to 80 pixels per tile.
 const spill=clamp((32*s-40)/40,0,1);
 if(!battleOn)stageGuns();
 const lights=battleOn?stageCity():spill?portals.map(({light})=>({...light,intensity:light.intensity*spill})):[];
 sceneLight=cityLight(sunHour,raining,range?.active?[...range.lights,...lights.filter(l=>l.aura)]:lights);
 bakeSun(sceneLight,lastBake);
 const animated=moving&&(flying||playing||portals.length&&!gatePaused);
 const budget=tracing()?1100000:window.touchGPU?(animated?360000:1600000):(animated?720000:3600000);
 const w=innerWidth,h=innerHeight,k=Math.min(animated?1:devicePixelRatio,Math.sqrt(budget/(w*h)));
 const density=k*(flying&&moving?quality:scale);
 const width=Math.round(w*density),height=Math.round(h*density);
 if(!picture.hidden)drawSprites(width,height);
 if(picture.hidden||!divider.hidden)drawCity(w,h,width,height,animated||scale<1,portals);
 // Lights drift and noise settles, so keep drawing. A replay has its own loop.
 if(tracing()&&!playing&&!queued){queued=true;requestAnimationFrame(cameraFrame)}
 if(!moving)driftMurk();
 if(flying)return;
 if(scenery?.damage.advance()&&!playing)update();
 ctx.putImageData(mini,0,0);markSites(ctx);ctx.beginPath();
 for(const [i,j] of [[-1,-1],[1,-1],[1,1],[-1,1]]){
  const [x,y]=plane(w*i/2,h*j/2,16);ctx.lineTo(x/8,y/8);
 }
 ctx.closePath();ctx.fillStyle='#84d9ff30';ctx.fill();ctx.lineWidth=5;ctx.strokeStyle='#ffda8d';ctx.stroke();
 ctx.beginPath();ctx.arc(X/8,Y/8,6,0,Math.PI*2);ctx.fillStyle='#ffda8d';ctx.fill();
 $('xy').textContent=[X,Y].map(v=>String(Math.min(99,v>>5)).padStart(2,'0')).join(', ');
 $('scale').textContent=(s/fitScale(30*rad,27*rad)).toFixed(1)+'×';
 $('reset').firstElementChild.style.transform=`rotate(${45-angle/rad}deg)`;
}
// The Lighting button opens these. See lab.js.
let lab,trial,art,measured=0,cityPath;
async function openLab(){
 const next=await import('./lab.js'),paint=next.artSwitch(gl);
 // The last row holds loose palette entries, not a picture.
 paint.adopt(atlas,reliefMap,atlasWidth,atlasHeight,{keep:1,solid:true});
 lab=next;art=paint;
 trial=lab.panel(['undither','mask','path'],()=>update(),()=>{
  const start=performance.now();
  angle+=4e-4*(measured++%2?-1:1);draw(true);
  gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array(4));
  return performance.now()-start;
 },sites?{...lab.cityShows,city:{name:'Lava glow'}}:lab.cityShows);
 window.lab=Object.defineProperty({...lab,...trial,view(v){[X,Y,Z,angle,tilt,s]=v;fit=false}},"frames",{get:()=>cityPath?.frames??0});
 update();
 return trial;
}
const still=matchMedia('(prefers-reduced-motion: reduce)');
// The guide lights of the landing pads are lit for one second and dark for the
// next, with a short fade between. Draw often during the fade, then rest.
const fade=500;
let blink;
function padLight(){
 if(still.matches)return 1;
 const now=performance.now(),t=Math.min(1,now%1000/fade),on=t*t*(3-2*t);
 return Math.floor(now/1000)%2?1-on:on;
}
function blinkSoon(){
 const past=performance.now()%1000;
 blink=setTimeout(()=>{if(queued||inMotion||document.hidden)blinkSoon();else draw()},past<fade?33:1001-past);
}
still.addEventListener('change',()=>update());
const tracing=()=>trial?.state.path&&!flying&&!style&&sunHour!==null&&!lightingPass&&$('mesh')?.getAttribute('aria-pressed')!=='true';
function drawCity(w,h,pixelWidth,pixelHeight,moving,portals){
 const fast=flying && moving;
 if(fleet)fleet.placed.length=0;
 art?.bind(trial.state);
 if(city.width!==pixelWidth||city.height!==pixelHeight){city.width=pixelWidth;city.height=pixelHeight}
 const reflective=sunHour!==null && (!lightingPass || lightingPass===8),traced=tracing();
 if(reflective)beginReflections(pixelWidth,pixelHeight);
 gl.viewport(0,0,pixelWidth,pixelHeight); gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
 const a=Math.cos(angle),b=Math.sin(angle),t=Math.sin(tilt),c=flying?Math.cos(tilt):vertical(tilt);
 const focal=Math.min(.82*w,Math.max(Math.min(.58*w,1.04*h),.86*h));
 // With land behind it, the city must reach into the haze. Alone it can end before that.
 const visibility=scenery&&!window.touchGPU?1700*(fast?quality:1):fast?Math.max(650*quality,Math.min(440,2*Z)):880;
 if(moving && !battleOn && !lightingPass && sunHour!==null && !style && picture.hidden && $('mesh')?.getAttribute('aria-pressed')!=='true'){
  activeProgram=travelProgram;gl.useProgram(activeProgram);
 }
 if(surfaceLook?.numbers){
  // The craft borrow this unit.
  gl.activeTexture(gl.TEXTURE15);gl.bindTexture(gl.TEXTURE_2D,surfaceLook.numbers);gl.activeTexture(gl.TEXTURE0);
  gl.uniform1f(uniform('lampOn'),padLight());
 }
 const lavaTime=trial?.state.clock??(still.matches?0:performance.now()/1000);
 if(sites)gl.uniform1f(uniform('lavaTime'),lavaTime);
 gl.uniform1f(uniform('wet'),raining?1:0);
 gl.uniform1f(uniform('night'),sceneLight.night);
 gl.uniform3fv(uniform('sceneSun'),sceneLight.sun);
 gl.uniform3fv(uniform('sceneSky'),sceneLight.sky);
 gl.uniform3fv(uniform('sceneKey'),sceneLight.sunColor);
 bindNearby(gl,activeProgram,sceneLight);
 if(fast && sunHour===null){
  activeProgram=movingProgram;gl.useProgram(activeProgram);
  gl.uniform3f(uniform('toSun'),-1,.5,1);gl.uniform1f(uniform('evening'),-1);
  gl.uniform1f(uniform('visibility'),visibility);
  gl.uniform1i(uniform('lighting'),quality>.6&&lighting.getAttribute('aria-pressed')==='true');
  gl.uniform1i(uniform('dusk'),!sites&&$('dusk').getAttribute('aria-pressed')==='true');
 }
 gl.uniform1i(uniform('flight'),flying);
 gl.uniform3f(uniform('center'),X,Y,Z);gl.uniform4f(uniform('angle'),a,b,t,c);
 const zoom=flying?focal:s;
 gl.uniform2f(uniform('scale'),zoom*2/w,zoom*2/h);gl.uniform1i(uniform('style'),style);
 function visible(dx,dy,r,low=0,high=160,reach=visibility){
  const side=Math.abs(dx*b-dy*a),depth=dx*a+dy*b;
  if(!flying)return side<=w/(2*s)+r && depth*t-(high-Z)*c<=h/(2*s)+r*t &&
                    (low-Z)*c-depth*t<=h/(2*s)+r*t;
  // Bound the whole vertical column, including bridges and rooftop details.
  if(dx*dx+dy*dy>(reach+r)**2)return false;
  const mid=((low+high)*.5-Z)*Math.sqrt(2/3),half=(high-low)*.5*Math.sqrt(2/3);
  const far=(r-depth)*c-mid*t+half*Math.abs(t);
  return far>0&&side<=r+far*w/(2*focal)&&Math.abs(mid*c-depth*t)<=r*Math.abs(t)+half*c+far*h/(2*focal);
 }
 // Nothing but the pads' lights needs these pictures.
 clearTimeout(blink);
 if(!still.matches&&!flying&&!traced&&sceneLight.night>=.5&&surfaceLook?.lamps?.some(([x,y])=>visible(x-X,y-Y,23)))blinkSoon();
 if(style)comparisonShade??=uploadShadow(3,referenceShadows());
 else if(sunHour===null && lighting.getAttribute('aria-pressed')!=='true')cityShade??=uploadShadow(1,shade??skyline(height));
 gl.uniform1i(uniform('shadows'),style?3:cityShade?1:0);
 // Neighbors share a draw, so collect the visible runs of each buffer first.
 function runs(items,shown){
  const list=[];
  let open=false;
  for(const item of items){
   const [first,n]=item.first===undefined?[item.start,item.n]:[item.first,item.n],was=open;
   open=shown(item);
   if(!open)continue;
   if(was)list[list.length-1]=first+n;else list.push(first,first+n);
  }
  return list;
 }
 const quads=runs(chunks,({x,y})=>visible(x-X,y-Y,114));
 const inView=({x,y,radius,low,high})=>visible(x-X,y-Y,radius,low,high),details=style?[]:runs(instances,inView);
 function drawRuns(details,ground=true){
  if(ground)for(let i=0;i<quads.length;i+=2)gl.drawElements(gl.TRIANGLES,(quads[i+1]-quads[i])*6,gl.UNSIGNED_INT,quads[i]*24);
  if(style)return;
  gl.bindVertexArray(detailVAO);gl.disable(gl.CULL_FACE);gl.uniform1i(uniform('detail'),1);
  for(let i=0;i<details.length;i+=2)gl.drawArrays(gl.TRIANGLES,details[i],details[i+1]-details[i]);
 }
 // Lay down depth first, so walls behind other walls skip the lighting. The
 // offset leaves each visible surface in front of its own depth, and the color
 // pass picks the same winner as it would alone, even where surfaces coincide.
 if(!style){
  const lit=activeProgram;
  function use(next){
   activeProgram=next;gl.useProgram(next);
   gl.uniform1i(uniform('casting'),0);gl.uniform1i(uniform('style'),0);gl.uniform1i(uniform('flight'),flying);
   gl.uniform3f(uniform('center'),X,Y,Z);gl.uniform4f(uniform('angle'),a,b,t,c);
   gl.uniform2f(uniform('scale'),zoom*2/w,zoom*2/h);
  }
  use(depthProgram);
  gl.enable(gl.POLYGON_OFFSET_FILL);gl.polygonOffset(1,4);gl.colorMask(false,false,false,false);
  // Walls near a blast need a shader that cuts its hole. The others go faster without.
  const cut=battleOn&&holes.length?new Set(instances.filter(item=>inView(item)&&pierced(item))):null;
  drawRuns(cut?.size?runs(instances,item=>inView(item)&&!cut.has(item)):details);
  gl.uniform1i(uniform('detail'),0);gl.uniform1i(uniform('casting'),1);
  if(cut?.size){
   use(holedDepth());gl.uniform4fv(uniform('blasts'),holeData);
   drawRuns(runs(instances,item=>cut.has(item)),false);
   gl.uniform1i(uniform('detail'),0);
  }
  gl.bindVertexArray(null);gl.enable(gl.CULL_FACE);
  gl.disable(gl.POLYGON_OFFSET_FILL);gl.colorMask(true,true,true,true);
  activeProgram=lit;gl.useProgram(activeProgram);
 }
 drawRuns(details);
 // The passes and the plain mesh show the city's own surfaces.
 const land=scenery&&!style&&!lightingPass&&!traced&&$('mesh')?.getAttribute('aria-pressed')!=='true';
 if(land){
  scenery.draw({basis:[a,b,t,c],scale:[zoom*2/w,zoom*2/h],visible,inView,runs,dusk:$('dusk').getAttribute('aria-pressed')==='true'});
 }
 if(!style){
  if(flying)drawPatrol(focal);
  gl.bindVertexArray(null);gl.enable(gl.CULL_FACE);gl.uniform1i(uniform('detail'),0);
  // The Scout leaves along a clear line, and the Valkyrie later arrives on it.
  const out=gateTime>=gateExit&&gateTime<9,into=gateTime>=9&&gateTime<gateEntry;
  if(portals.length&&(out||into)){
   const [x,y,z]=gates[0],{size,flown}=portalShip(out?gateTime-gateExit:gateEntry-gateTime),distance=flown*44,craft=out?fleet.scout:fleet.valk;
   gl.disable(gl.CULL_FACE);
   gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
   fleet.view({sceneLight,flight:false,dusk:false,studio:false,moonlight:sceneLight.night,time:gateTime,center:[X,Y,Z],angle:[a,b,t,c],scale:[s*2/w,s*2/h]});
   remastered?.effects(craft)?.pose(gateTime,{active:false});
   fleet.place(craft,[x-distance,y-distance*1.28,z+distance*.17,out?2.48:2.48+Math.PI],0,out?.12:-.12,size);
   gl.bindVertexArray(null);gl.enable(gl.CULL_FACE);
   activeProgram=program;gl.useProgram(program);
  }
  if(battleOn&&!traced){
   // Fleet and particle shaders only write color, not the reflection material.
   if(reflective)gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
   drawBattle(a,b,t,c,w,h,pixelWidth,pixelHeight);
  }
  if(!battleOn&&!traced&&alphaCount+addCount){
   if(reflective)gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
   gl.disable(gl.CULL_FACE);drawParticles(a,b,t,c,w,h,pixelWidth,pixelHeight,zoom);
   gl.bindVertexArray(null);gl.enable(gl.CULL_FACE);activeProgram=program;gl.useProgram(program);
  }
  if(!traced)sealWall();
  if(land)scenery.drawFaint(reflective?sceneFrame:null,pixelWidth,pixelHeight);
 }
 function sealWall(){
  if(!drawCurtain||lightingPass)return;
  if(reflective&&!traced)gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
  const ships=fleet?.placed??[];
  if(flying)ships.push(rider); // The pilot's own hull is outside the view.
  drawCurtain([a,b,t,c],[zoom*2/w,zoom*2/h],ships);
 }
 if(activeProgram!==program){activeProgram=program;gl.useProgram(program)}
 if(traced){
  gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
  cityPath??=lab.cityLab(gl,trial.state,{instances,tube:tubeMaterial,alien:!!sites,fragment:fs(false),lampSlots});
  const drawn=cityPath.draw({camera:[X,Y,Z,angle,tilt,s],size:[w,h],viewport:[pixelWidth,pixelHeight],light:sceneLight,targets,surfaceNumbers:surfaceLook?.numbers,lampOn:padLight(),lavaTime,fields:battleOn?battleShells():[]});
  remastered?.trace(drawn?cityPath.mirror:null);
  gl.useProgram(program);
  // Without the tracer, show the picture the viewer already has.
  if(!drawn){flightZoom=focal;reflectScene(moving)}
  if(battleOn)drawBattle(a,b,t,c,w,h,pixelWidth,pixelHeight);
  if(drawn)sealWall();
  remastered?.trace(null);
  if(drawn)drawMurk(moving);
  if(drawn&&sceneLight.night)bloom(.6*sceneLight.night);
  repaintWeather();
 }else if(reflective){
  flightZoom=focal;reflectScene(moving);
  if(portals.length){
   drawGates(portals,[a,b,t,c],[2*s/w,2*s/h]);gl.useProgram(program);
  }
  repaintWeather();
 }
}
let cameraScale=1,nextDraw=0,samples=0,sampleTime=0,fastWindows=0;
function cameraFrame(now){
 if(!queued)return;
 if(!inMotion){cameraScale=1;nextDraw=now;samples=sampleTime=fastWindows=0}
 const interval=1000/60;
 if(now<nextDraw-1){requestAnimationFrame(cameraFrame);return}
 nextDraw=(now-nextDraw>=interval?now:nextDraw)+interval;
 const scale=tracing()?1:cameraScale;
 draw(true,scale);
 // Measure the next display frame, not the time between pointer events.
 requestAnimationFrame(end=>{
  if(!inMotion||flying||playing)return;
  // Start the idle timer after rendering so a slow frame can't reset its own sample.
  if(!queued)settle=setTimeout(()=>{if(scale<1)draw();else{inMotion=false;driftMurk()}},150);
  if(document.hidden)return;
  sampleTime+=Math.min(100,end-now);
  if(++samples<6)return;
  // Six frames at 30 Hz take 200 ms. Allow for timestamp rounding and
  // require headroom before increasing the size of the reflection buffers.
  if(sampleTime>201)cameraScale=Math.max(.5,cameraScale-.25);
  fastWindows=sampleTime<125&&cameraScale<1?fastWindows+1:0;
  if(fastWindows===3){cameraScale+=.25;fastWindows=0}
  samples=sampleTime=0;
 });
}
function update(){
 if(flying)return;
 // Weapons can be aimed at the ruins, so there the camera follows them past the walls.
 const [low,high]=range?.active&&scenery?[-6592,9792]:[0,3200];
 X=clamp(X,low,high);Y=clamp(Y,low,high);tilt=clamp(tilt,9*rad,Math.PI/2);
 // A late motion frame must not replace a full-resolution comparison or settled view.
 clearTimeout(settle);
 if(!queued){queued=true;requestAnimationFrame(cameraFrame)}
}
function jump(place){
 gateDemo=place==='portal';
 fit=place==='all';angle=30*rad;tilt=31*rad;
 if(fit){X=Y=1600;Z=26;tilt=27*rad;s=fitScale()}
 else if(gateDemo){
  gateTime=0;openFleet();
  [X,Y,Z]=gates[0];Z+=6;angle=206*rad;tilt=26*rad;
  s=Math.min(innerWidth/84,innerHeight/84);
 }else if(place==='center'&&!sites){
  // The Novice skyline falls on open ground on Easy and Medium.
  const [x,y]=downtown;
  X=x*32;Y=y*32;Z=54;s=Math.min(Math.max(innerWidth/1050,innerHeight/1080),innerHeight/620);angle=33*rad;
 }else{
  const [x,y,z,w,h,yaw,pitch]=views[place];
  X=x;Y=y;Z=z;s=Math.min(innerWidth/w,innerHeight/h);angle=yaw*rad;tilt=pitch*rad;
 }
 if(!picture.hidden){freeAngle=[angle,tilt];angle=45*rad;tilt=30*rad}
 $('go').value='';select(sites?.find(site=>'s'+site.id===place)??null);update();
}
// Intersect one screen ray with the same occupied cells that generate the mesh. A shot can also be
// aimed at the ruins and the land around them, where the camera does not go.
function pick(u,v,far=false){
 const [px,py]=plane(u,v,160),[bx,by]=plane(u,v,0);
 const dx=(px-bx)/160,dy=(py-by)/160,hit=style?0:detailHeight(bx,by,dx,dy);
 const z=pickSurface(bx,by,dx,dy,hit);
 const end=z&&[bx+dx*z,by+dy*z,z];
 if(far&&scenery)return scenery.damage.trace([...plane(u,v,700),700],end||[...plane(u,v,0),0])?.at??(end||[...plane(u,v,16),16]);
 return end||[...plane(u,v),Z];
}
function zoom(mult,u=0,v=0){
 const [x,y,z]=pick(u,v);
 s=clamp(s*mult,fitScale()*.8,18);fit=false;
 Z=z;[X,Y]=[x,y];const [tx,ty]=plane(u,v);X+=x-tx;Y+=y-ty;update();
}
function pan(dx,dy){fit=false;[X,Y]=plane(-dx,-dy);update()}
function orbit(dx,dy){if(picture.hidden){angle+=dx*rad;tilt+=dy*rad;update()}}
const pointers=new Map();let rotate=false,lastTap;
city.oncontextmenu=e=>e.preventDefault();
city.onpointerdown=e=>{
 city.setPointerCapture(e.pointerId);pointers.set(e.pointerId,[e.clientX,e.clientY]);
 rotate=turn!==Boolean(e.shiftKey||e.button!==0);
 if(e.pointerType==='touch'){
  if(pointers.size>1)lastTap=null;
  else if(lastTap&&e.timeStamp-lastTap[2]<330&&Math.hypot(e.clientX-lastTap[0],e.clientY-lastTap[1])<20){focusPoint(e);lastTap=null}
  else lastTap=[e.clientX,e.clientY,e.timeStamp];
 }
};
city.onpointermove=e=>{
 if(!pointers.has(e.pointerId))return;
 const [x,y]=pointers.get(e.pointerId),dx=e.clientX-x,dy=e.clientY-y;
 pointers.set(e.pointerId,[e.clientX,e.clientY]);
 if(pointers.size===2){
  const [a,b]=[...pointers].find(([i])=>i!==e.pointerId)[1];
  const ratio=Math.hypot(e.clientX-a,e.clientY-b)/Math.max(1,Math.hypot(x-a,y-b));
  zoom(ratio,(x+a-innerWidth)/2,(y+b-innerHeight)/2);pan(dx/2,dy/2);
 }else if(rotate&&picture.hidden)orbit(dx*.36,dy*.27);else pan(dx,dy);
};
city.onlostpointercapture=e=>pointers.delete(e.pointerId);
city.addEventListener('wheel',e=>{
 e.preventDefault();const delta=e.deltaY*(e.deltaMode===1?18:e.deltaMode===2?innerHeight:1);
 zoom(Math.exp(-clamp(delta*(e.ctrlKey?.012:.002),-.65,.65)),e.clientX-innerWidth/2,e.clientY-innerHeight/2);
},{passive:false});
function focusPoint(e){[X,Y,Z]=pick(e.clientX-innerWidth/2,e.clientY-innerHeight/2);fit=false;s=Math.min(18,s*2.5);update()}
city.ondblclick=e=>{if(e.pointerType!=='touch'&&!e.sourceCapabilities?.firesTouchEvents)focusPoint(e)};
function navigate(e){
 const r=map.getBoundingClientRect();X=(e.clientX-r.left)/r.width*3200;Y=(e.clientY-r.top)/r.height*3200;
 Z=45;if(fit)s=Math.min(innerWidth/780,innerHeight/480);fit=false;update();
}
map.onpointerdown=e=>{map.setPointerCapture(e.pointerId);navigate(e)};
map.onpointermove=e=>{if(map.hasPointerCapture(e.pointerId))navigate(e)};
$('go').onchange=e=>{jump(e.target.value);e.target.blur()};$('all').onclick=()=>jump('all');
const lighting=$('lighting');
gl.uniform1i(uniform('lighting'),1);
lighting.onclick=()=>{
 const on=lighting.getAttribute('aria-pressed')!=='true';
 lighting.setAttribute('aria-pressed',on);gl.uniform1i(uniform('lighting'),on);update();
};
$('dusk').onclick=()=>{
 const dusk=$('dusk').getAttribute('aria-pressed')!=='true';
 $('dusk').setAttribute('aria-pressed',dusk);
 gl.uniform1i(uniform('dusk'),dusk&&!sites);
 repaint(dusk?evening:colors);
 art?.adopt(atlas,reliefMap,atlasWidth,atlasHeight,{keep:1,solid:true});update();
};
// Vanilla lights the original paint by its color. Enhanced knows what each
// surface is made of. The private page has no material files.
$('looks').parentElement.hidden=!sharedShapes;
let nextLook,changingLook=false;
async function chooseLook(name){
 const buttons=[...$('looks').children];
 nextLook=name;
 // Enhanced takes a while to load. Another choice may come before it is ready.
 for(const button of buttons)button.disabled=button.dataset.look===name;
 if(changingLook)return;
 changingLook=true;
 try{
  do await useSurfaces((name=nextLook)==='enhanced');while(name!==nextLook);
  for(const button of buttons)button.setAttribute('aria-pressed',button.dataset.look===name);
  repaint($('dusk').getAttribute('aria-pressed')==='true'?evening:colors);
  art?.adopt(atlas,reliefMap,atlasWidth,atlasHeight,{keep:1,solid:true});
  gl.uniform1i(uniform('passView'),lightingPass);
  update();
 }catch(e){console.warn('Enhanced surfaces are unavailable.',e);$('looks').title='Enhanced is unavailable. Reload to try again.'}
 changingLook=false;
 for(const button of buttons)button.disabled=false;
}
for(const button of $('looks').children)button.onclick=()=>chooseLook(button.dataset.look);
for(const id of ['pan','orbit'])$(id).onclick=()=>{
 turn=id==='orbit';city.classList.toggle('turn',turn);
 const labels=$('hint').querySelectorAll('b');labels[0].textContent=turn?'Right-drag':'Drag';labels[1].textContent=turn?'Drag':'Right-drag';
 $('pan').setAttribute('aria-pressed',!turn);$('orbit').setAttribute('aria-pressed',turn);
};
const modes=[...$('styles').children];
function setMode(i){
 requestedMode=null;spriteStatus.hidden=true;
 const mode=modes[i],mesh=mode.id==='mesh',compare=mode.id==='compare';
 const locked=compare||mode.id==='sprites',upscale=i===0||compare;
 // The sprite views have no battle layer; choosing one ends the replay.
 if(locked&&battleOn)closeBattle();
 if(locked){
  freeAngle??=[angle,tilt];angle=45*rad;tilt=30*rad;
  if(turn)$('pan').click();
 }else if(freeAngle&&!flying){[angle,tilt]=freeAngle;freeAngle=null}
 document.body.classList.toggle('locked',locked);
 document.body.classList.toggle('comparing',compare);
 for(const id of ['orbit','reset','left','right'])$(id).disabled=locked;
 picture.hidden=!locked;divider.hidden=!compare;
 if(compare)slide(split);else picture.style.clipPath='';
 style=mode.classList.contains('source')?i-1:0;
 lighting.disabled=i>1&&!compare;
 gl.uniform1i(uniform('unpainted'),mesh);
 gl.uniform1i(uniform('upscale'),upscale);
 gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,atlas);
 art?.bind({});
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,upscale?gl.LINEAR:gl.NEAREST);
 modes.forEach((el,j)=>el.setAttribute('aria-pressed',i===j));
 $('display').querySelector('summary b').textContent=mode.textContent.trim();
}
setMode(0);
modes.forEach((b,i)=>b.onclick=()=>requestMode(i));
$('reset').onclick=()=>{angle=45*rad;tilt=30*rad;update()};
$('left').onclick=()=>orbit(-30,0);$('right').onclick=()=>orbit(30,0);
$('plus').onclick=()=>zoom(1.45);$('minus').onclick=()=>zoom(1/1.45);
window.onkeydown=e=>{
 if(flying)return flightKey(e);
 if(e.altKey||e.ctrlKey||e.metaKey||e.target.tagName==='SELECT'||e.target.tagName==='INPUT')return;
 if(battleOn&&!range?.active&&battleKey(e))return;
 if(!gatePlay.hidden&&e.key.toLowerCase()==='p'&&!e.repeat)gatePlay.click();
 if(e.key.toLowerCase()==='f'&&!e.repeat)modes[modes[0].getAttribute('aria-pressed')==='true'?1:0].click();
 const act={arrowup:()=>pan(0,45),arrowdown:()=>pan(0,-45),arrowleft:()=>pan(45,0),arrowright:()=>pan(-45,0),
  w:()=>orbit(0,4),s:()=>orbit(0,-4),q:()=>orbit(-6,0),e:()=>orbit(6,0),r:$('reset').onclick,home:$('all').onclick,
  '+':$('plus').onclick,'=':$('plus').onclick,'-':$('minus').onclick}[e.key.toLowerCase()];
 if(act){e.preventDefault();act()}
};
window.onresize=()=>{if(!divider.hidden)slide(split);update()};
document.addEventListener('visibilitychange',()=>{
 if(document.hidden)driftMurk();
 else if($('loading').hidden&&!gl.isContextLost())flying?refreshFlight():update();
});
for(const option of [...$('go').options])if(option.value&&option.value!=='center'&&!views[option.value])option.remove();
// The private page is one offline file without the model library.
if(location.protocol!=='file:')$('go').add(new Option('Dimension gate (demo)','portal'),1);
function isLandmark(key){return key&&[...$('go').options].some(o=>o.value===key)}
window.addEventListener('hashchange',()=>{
 const key=location.hash.slice(1);
 if(!flying && !battleOn && isLandmark(key))jump(key);
});
const initial=location.hash.slice(1);
// The hangar that #vehicles used to open is now a page of its own.
if(initial==='vehicles'&&destinations.models)location.replace('models/?show=vehicles');
jump(isLandmark(initial)?initial:'center');$('loading').hidden=true;

// The city reload and the return link from Ground use the same camera. Save
// the unlocked angle too: Compare will lock it again until the user leaves it.
function saveView(target){
 const params=target.searchParams;
 params.set('map',number);
 params.set('view',[X,Y,Z,...(freeAngle??[angle,tilt]),s].join(','));
 if(fit)params.set('fit','1');else params.delete('fit');
 saveSettings(params);
}
function saveSettings(params){
 const mode=modes[requestedMode]??modes.find(b=>b.getAttribute('aria-pressed')==='true');
 remember(params,'mode',mode.id,'upscale');
 remember(params,'split',String(split),'50');
 remember(params,'lighting',lighting.getAttribute('aria-pressed')==='true'?'1':'0','1');
 remember(params,'dusk',$('dusk').getAttribute('aria-pressed')==='true'?'1':'0','0');
 remember(params,'look',$('looks').querySelector('[aria-pressed=true]').dataset.look,'vanilla');
 saveStudy(params);
}
carry=saveSettings;
let released=false;
city.addEventListener('webglcontextlost',()=>{
 if(!released&&(flying||battleOn||chosen()!==String(number)))return;
 keepView();
});
// Browsers keep the pages behind the Back button, each with a whole map on the
// graphics card. Save the camera and hand that memory back. Chromium then drops
// the hidden page, because the handler above edits its address; any other
// browser loads the map again on return. A flight or battle has no address to
// come back to, and a tour would forget where it began, so those pages stay whole.
addEventListener('pagehide',e=>{
 if(!e.persisted||flying||battleOn||document.body.classList.contains('touring'))return;
 released=true;keepView();gl.getExtension('WEBGL_lose_context')?.loseContext();
});
addEventListener('pageshow',e=>{if(e.persisted&&released)location.reload()});
// Replace only this history entry. A new city or landmark must take precedence.
function keepView(){
 const target=new URL(location.href);
 target.hash='';
 for(const key of ['battle','t','cam'])target.searchParams.delete(key);
 saveView(target);
 history.replaceState(null,'',target);
}
const params=url.searchParams,saved=params.get('view')?.split(',').map(Number);
const resume=!initial && saved?.length===6 && saved.every(Number.isFinite) && saved[5]>0 && saved[5]<=18;
if(resume){
 [X,Y,Z,angle,tilt,s]=saved;fit=params.get('fit')==='1';
 update();
}
// Settings also reach a city with no saved camera, such as the next difficulty.
if(params.has('split')&&Number.isFinite(+params.get('split')))split=clamp(+params.get('split'),8,92);
if(params.get('lighting')==='0')lighting.click();
if(params.get('dusk')==='1')$('dusk').click();
{
 // The link back and the Back button both return to this camera.
 const {city,alien,battlescape,models}=destinations;
 // Landmark keys follow the Novice cameras, not lot indices on other maps.
 // Match the building function at each camera. Transit and park closeups
 // use their own terrain even where they run through another building.
 const terrain={1:1,2:number===4?6:7,3:28,4:28,9:2,18:14,20:3,25:15,30:12,35:11,
  37:10,38:6,44:8,50:number===1?19:4,52:33,53:number===4?19:27,57:32,
  62:[25,22,25,25,26][number-1],park:11,terminal:8,tubes:35,transfer:35,lift:35};
 for(const link of [city,alien,battlescape,models])link?.addEventListener('click',()=>{
  if(link.hasAttribute('aria-current'))return;
  // The address also holds the other viewers' settings. Hand those on.
  const target=new URL(link.href);
  target.search=location.search;
  for(const key of ['battle','t','cam','tour'])target.searchParams.delete(key);
  saveView(target);
  if(link===city || link===alien)toMap(target,link===alien);
  if(link===battlescape && sites)target.hash=nearestSite().ground;
  else if(link===battlescape){
   let set=2,best=96;
   for(const [key,[x,y]] of Object.entries(views)){
    const distance=Math.hypot(x-X,y-Y);
    if(!fit && terrain[key] && distance<best){best=distance;set=terrain[key]}
   }
   target.hash=String(set).padStart(2,'0');
  }
  link.href=target;
  keepView();
 });
}
const repaintWeather=window.study(sites?'alien':true,(hour,pass,rain)=>{
 if(targetW && raining===rain && lightingPass===pass && sunHour===hour)return;
 const scrubbing=hour!==null && sunHour!==null && hour!==sunHour;
 raining=rain;
 lightingPass=pass;
 gl.uniform1i(uniform('passView'),pass);
 sunHour=hour;
 if(scrubbing && !flying){update();return}
 if(!queued){queued=true;requestAnimationFrame(()=>{if(queued)draw()})}
},stormFrame,params,openLab);
if(params.get('look')==='enhanced'&&sharedShapes)chooseLook('enhanced');
if(url.searchParams.has('bench'))window.renderStudy=h=>{if(h!==undefined)sunHour=h;draw()};
const requested=url.searchParams.get('mode');
// ?battle=seed&t=seconds&cam=wide|close|crash|free opens a reproducible frame.
const fight=url.searchParams.get('battle');
if(initial==='battle'||fight!==null){
 const at=url.searchParams.get('t');
 openBattle(Math.max(1,parseInt(fight)||1),+at||0,url.searchParams.get('cam')||'wide',at===null);
}else if(initial==='fly')$('fly').click();
else if(requested)modes.find(b=>b.id===requested)?.click();
