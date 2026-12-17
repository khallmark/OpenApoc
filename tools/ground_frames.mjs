import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { gunzipSync } from 'node:zlib';

// Inject at module scope so the comparison exercises the published draw path.
function capture(){
 const gl=canvas.getContext('webgl2');
 const initial={...camera};
 window.groundFrame=([mode,time=-1,heading])=>{
  Object.assign(camera,initial,{rain:false,storm:false});
  const timedGlass=mode==='canopy'||mode==='courtyard'||mode==='domes';
  if(timedGlass){
   const [x,y,z,angle,tilt,zoom]=mode==='domes'?[12.5,21.5,1.34,heading,7,1.15]:
    mode==='canopy'?[17.6,21.35,1.43,151,17,.92]:[40.5,36.5,1.12,143,32,1.36];
   if(mode==='domes') camera.walls=false;
   const u=(x-map.size[0]/2)*24*Math.SQRT2,v=(y-map.size[1]/2)*24*Math.SQRT2;
   const yaw=angle*Math.PI/180,pitch=tilt*Math.PI/180;
   Object.assign(camera,{yaw,pitch,zoom,
    x:zoom*(v*Math.cos(yaw)-u*Math.sin(yaw)),
    y:zoom*((z-map.size[2]/2)*20*2.30940108*Math.cos(pitch)-(u*Math.cos(yaw)+v*Math.sin(yaw))*Math.sin(pitch))});
  }else if(mode==='cutaway'){
   camera.level=Math.min(...map.occupied);
   camera.solo=true; camera.walls=false; camera.yaw=2.76; camera.pitch=.81;
   camera.zoom*=2.13; camera.x=13; camera.y=-5;
  }else if(mode==='detail'){
   camera.zoom*=2;
  }else if(mode==='lift'||mode==='pad'){
   // Station 13: center the camera on the two-by-two landing at (17,7).
   const u=(18-map.size[0]/2)*24*Math.SQRT2,v=(8-map.size[1]/2)*24*Math.SQRT2;
   const z=(.5-map.size[2]/2)*20*2.30940108;
   const yaw=1.1,pitch=.49,zoom=3;
   Object.assign(camera,{yaw,pitch,zoom,walls:mode==='lift',
    x:zoom*(v*Math.cos(yaw)-u*Math.sin(yaw)),
    y:zoom*(z*Math.cos(pitch)-(u*Math.cos(yaw)+v*Math.sin(yaw))*Math.sin(pitch))});
  }else if(mode!=='model'){
   camera.mode=mode;camera.split=.413;camera.zoom*=2.8;
  }
  if(timedGlass) time=700;
  const animated=gpu.draw(camera,time<0?null:time);
  if(!timedGlass && time>=0 && !animated)throw Error('Lift not visible in timed Ground check');
  const pixels=new Uint8Array(canvas.width*canvas.height*4);
  gl.readPixels(0,0,canvas.width,canvas.height,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
  if(gl.getError()!==gl.NO_ERROR || gl.isContextLost() || !pixels.some(Boolean))throw Error('Ground readback failed');
  let data='';
  for(let i=0;i<pixels.length;i+=32768)data+=String.fromCharCode(...pixels.subarray(i,i+32768));
  const {yaw,pitch,zoom,x,y,level,solo,walls,split}=camera;
  const k=devicePixelRatio;
  return {width:canvas.width,height:canvas.height,layout:layout.selectedIndex,pixels:btoa(data),
   camera:[yaw,pitch,zoom*k,x*k,y*k,level,+solo,+walls,+(mode==='mesh'),mode==='classic'?1:mode==='compare'?split:0,time]};
 };
}

export async function groundFrames(root,route,launch){
 const [number,key,floor]=String(route).split('/');
 const file=name=>readFileSync(join(root,name));
 const {full,sets}=JSON.parse(file('catalog.json'));
 const set=sets.find(s=>+s.id.slice(0,2)===+number);
 if(!set)throw Error(`No ground tileset ${number}`);
 const scene=file(set.file);
 const model=gunzipSync(scene,{maxOutputLength:96*1024*1024});
 const name=`${full?'GND2':'GND1'}-${set.id}${key?'-'+key:''}`;
 if(model.toString('ascii',0,4)!==name.slice(0,4))throw Error('Ground catalog and data disagree');
 const cases=key ? [['model'],['detail']] : [['model'],['mesh'],['cutaway']];
 const desktop=route==='15/01/2'||route==='15/03/2';
 if(desktop)cases.push([key==='01'?'canopy':'courtyard']);
 if(route==='15/01/2')cases.push(...[175,355,130,175].map(yaw=>['domes',700,yaw]));
 if(route==='02/13/1' && file('renderer.js').includes('fluxVertex'))
  cases.push(['detail',250],['detail',1220],['lift',625],['lift',1850],['pad',625]);
 if(full && !key)cases.push(['classic'],['compare']);
 const frames=[],cameras=[];
 const browser=await launch();
 try{
  const page=await browser.newPage();
  const resources=new Map([['index.html','text/html'],['style.css','text/css'],['viewer.js','text/javascript'],
   ['renderer.js','text/javascript'],['decode.js','text/javascript'],['catalog.json','application/json'],[set.file,'application/octet-stream']]);
  for(const script of ['study.js','battle.js','effects.js','arms.js'])resources.set(script,'text/javascript');
  await page.setRequestInterception(true);
  page.on('request',request=>{
   const path=new URL(request.url()).pathname.slice(1);
   if(!resources.has(path))return request.abort();
   const body=path==='viewer.js'?`${file(path)}\nif(map)(${capture})();`:
    path==='study.js'?`${file('../study.js')}\nwindow.touchGPU=${!desktop};`:file(path);
   return request.respond({contentType:resources.get(path),body});
  });
  page.on('pageerror',error=>console.error(error));
  await page.emulateMediaFeatures([{name:'prefers-reduced-motion',value:'reduce'}]);
  await page.goto(`https://ground.test/index.html#${key?route:set.id.slice(0,2)}`);
  await page.waitForFunction(()=>typeof window.groundFrame==='function',{timeout:30000});
  let width,height,layout;
  for(const settings of cases){
   const frame=await page.evaluate(m=>window.groundFrame(m),settings);
   if(key && (await page.$eval('#layout',el=>el.value)!==key || frame.camera[5]!==+floor))throw Error(`Missing layout ${route}`);
   ({width,height,layout}=frame);
   frames.push(Buffer.from(frame.pixels,'base64'));
   cameras.push(...frame.camera);
  }
  return {name,cases,frames,cameras,width,height,desktop,header:[model.length,layout],model:[model]};
 }finally{await browser.close()}
}
