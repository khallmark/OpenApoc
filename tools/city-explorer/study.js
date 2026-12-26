// What moves by itself reads the time and its luck here. The Demo tour sets both,
// so that rain, water and lightning are the same in every run.
window.sceneTime=(now=performance.now())=>window.sceneClock??now;
window.chance=Math.random;
window.touchGPU=matchMedia('(any-pointer: coarse)').matches || navigator.maxTouchPoints>1;
// After GPU eviction, only the foreground viewer should rebuild its scene.
window.recoverViewer=(canvas,message,reload=()=>location.reload())=>{
 canvas.addEventListener('webglcontextlost',event=>{
  event.preventDefault();message.textContent='Restoring the 3D view…';message.hidden=false;
 });
 canvas.addEventListener('webglcontextrestored',()=>{
  if(document.hidden)document.addEventListener('visibilitychange',reload,{once:true});
  else reload();
 });
};
// Keep individual transfers small, including when a new ground atlas replaces the old one.
window.uploadRows=(gl,width,height,format,type,data)=>{
 const stride=width*(format===gl.RED || format===gl.RED_INTEGER || type===gl.UNSIGNED_SHORT_4_4_4_4?1:4);
 const rows=Math.max(1,Math.floor(1048576/(stride*data.BYTES_PER_ELEMENT)));
 for(let y=0;y<height;y+=rows){
  const strip=data.subarray(y*stride,(y+rows)*stride);
  gl.texSubImage2D(gl.TEXTURE_2D,0,0,y,width,Math.min(rows,height-y),format,type,strip);
 }
};
// RG: signed relief slopes. B: inverse broad illumination. A: dusk emission.
// Ground has no dusk paint. There A can hold a material number from surfaces.js.
window.materialMap=(gl,width,height,pixels,palette,texture=gl.createTexture(),surfaces=null)=>{
 gl.activeTexture(gl.TEXTURE5);
 gl.bindTexture(gl.TEXTURE_2D,texture);
 gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,width,height,0,gl.RGBA,gl.UNSIGNED_BYTE,null);
 const rows=Math.max(1,Math.floor(262144/width));
 const luma=new Uint8Array(width*height),data=new Uint8ClampedArray(rows*width*4);
 const bytes=new Uint8Array(data.buffer);
 for(let i=0;i<luma.length;i++){
  const p=4*i;
  const c=palette?palette[i]>>12:0;
  luma[i]=palette?((c>>8)*3+((c>>4)&15)*6+(c&15))*1.7:(pixels[p]*3+pixels[p+1]*6+pixels[p+2])/10;
 }
 for(let i=0;i<luma.length;i++){
  const p=i*4%data.length,v=luma[i],x=i%width;
  const sample=j=>palette?(luma[j]??v):pixels[4*j+3]?luma[j]:v;
  const left=x?sample(i-1):v,right=x+1<width?sample(i+1):v;
  const up=sample(i-width),down=sample(i+width);
  const c=palette?palette[i]>>12:0;
  const r=palette?(c>>8)*17:pixels[4*i],g=palette?((c>>4)&15)*17:pixels[4*i+1],b=palette?(c&15)*17:pixels[4*i+2];
  const glass=b-r>48 && b>88,leaf=g>r+14 && g>b+8,metal=!glass && (r>b+42 || v>175);
  const relief=glass?.14:leaf?.8:metal?.38:.55;
  data[p]=128+relief*(left-right);data[p+1]=128+relief*(up-down);
  const mean=(v*4+left+right+up+down+(x>=4?sample(i-4):v)+(x+4<width?sample(i+4):v)+sample(i-4*width)+sample(i+4*width))/12;
  const target=leaf?90:metal?176:glass?134:141;
  data[p+2]=128*Math.min(1.65,Math.max(.72,Math.pow(target/(mean+15),glass?.22:leaf?.32:metal?.4:.54)));
  if(palette){
   const dusk=palette[i]&4095;
   data[p+3]=(dusk>>8)>=14 && ((dusk>>4)&15)>=13 && (dusk&15)<=10 && r<222?255:0;
  }
  if(surfaces)data[p+3]=surfaces[i];
  if(p+4===data.length || i+1===luma.length){
   const count=(p+4)/(width*4);
   gl.texSubImage2D(gl.TEXTURE_2D,0,0,(i+1)/width-count,width,count,gl.RGBA,gl.UNSIGNED_BYTE,bytes);
  }
 }
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAX_LEVEL,3);
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);
 gl.generateMipmap(gl.TEXTURE_2D);
 gl.activeTexture(gl.TEXTURE0);
};
window.relief=`
uniform sampler2D materials;
vec3 mappedNormal(vec3 n,vec3 pos,vec2 uv,vec2 slope){
 vec3 x=dFdx(pos),y=dFdy(pos);
 vec3 u=cross(y,n),v=cross(n,x);
 vec2 dx=dFdx(uv),dy=dFdy(uv);
 vec3 t=u*dx.x+v*dy.x,b=u*dx.y+v*dy.y;
 float norm=inversesqrt(max(1e-9,max(dot(t,t),dot(b,b))));
 return normalize(n+(t*slope.x+b*slope.y)*norm*sign(dot(x,u)));
}`;
// A single forked channel per strike. Keep its shape fixed throughout the fade.
function lightning(x,y){
 const path=new Path2D();
 function branch(x,y,dx,dy,depth){
  path.moveTo(x,y);
  for(let i=0;i<16;i++){
   x+=dx/16+dy*(window.chance()-.5)*.095;y+=dy/16;
   path.lineTo(x,y);
   if(depth && (i===4 || i===10)){
    branch(x,y,dy*(i===4?.28:-.24),dy*.32,depth-1);
    path.moveTo(x,y);
   }
  }
 }
 branch(x,y,(window.chance()-.5)*y,-y,2);
 return path;
}
function thunder(audio,delay,deep){
 const sound=audio.createBufferSource(),filter=audio.createBiquadFilter(),gain=audio.createGain();
 const buffer=audio.createBuffer(1,audio.sampleRate*4,audio.sampleRate),samples=buffer.getChannelData(0);
 for(let i=0;i<samples.length;i++)samples[i]=Math.random()*2-1;
 sound.buffer=buffer;
 const start=audio.currentTime+(delay??.65+Math.random()*.85);
 filter.frequency.setValueAtTime(deep?380:640,start);filter.frequency.exponentialRampToValueAtTime(85,start+.55);
 gain.gain.setValueAtTime(0,start);
 for(const [t,v] of [[.03,.55],[.19,.26],[.51,.72],[1.3,.24],[1.7,.44],[4,0]])gain.gain.linearRampToValueAtTime(v,start+t);
 sound.connect(filter).connect(gain).connect(audio.destination);sound.start(start);
 return sound;
}
// Settings travel from map to map in the address. The usual value stays out of it.
window.remember=(params,key,value,usual)=>value===usual?params.delete(key):params.set(key,value);
window.study=(city,refresh,stormFrame,saved,openLab)=>{
 const panel=document.createElement('div');
 panel.id='study';
 panel.className='bar';
 panel.innerHTML=`<style>
 #topbar #study{gap:3px}
 #study label{margin-left:8px;color:#b4cbdb} #study output{width:46px;color:#ffd188;font-variant-numeric:tabular-nums} #study input{width:120px;min-width:60px;margin:0 4px;accent-color:#ffbf6c}
 #hint{display:none!important}
 body:has(#dynamic[aria-pressed=true]) #study :is(#lighting,#dusk),body:has(#fixed[aria-pressed=true]) #study :is(label,input,output,#weather,#storm,#day){display:none}
 #rain{position:fixed;inset:0;pointer-events:none;width:100%;height:100%}
 @media(max-width:760px){#study{justify-content:center}#topbar #study button{padding:0 9px}#study label{display:none}#study input{flex:1}}
 @media(max-width:680px){
  body:has(#weapons[data-open]) :is(footer,#battle,#info,#camera,aside.tool,#topbar .row>:not(#study)){display:none}
  body:has(#weapons[data-open]) #topbar #study{display:flex;position:static}
 }
 </style><button id="fixed">Current</button><button id="dynamic">Dynamic</button><label for="amount">${city?'Time':'Glow'}</label><input aria-label="${city?'Time of day':'Lift spill and lamp glow'}" id="amount" type="range" min="${city?6:0}" max="${city?22:150}" step="${city?.25:5}" value="${city==='alien'?12:city?21:100}"><output></output>`;
 document.querySelector('#topbar .row:last-child').append(panel);
 const [fixed,dynamic,slider,out]=panel.querySelectorAll('button,input,output');
 const passes=document.createElement('select');
 const day=document.createElement('button');
 let beforeCompare;
 const weather=document.createElement('button'),rain=document.createElement('canvas');
 const storm=document.createElement('button');
 let animation,audio,sound,started,paintStrike,next=0,last=0;
 const still=matchMedia('(prefers-reduced-motion: reduce)');
 function stopStorm(){
  if(next)stormFrame(null,0,-1,0);
  sound?.stop();sound=null;next=0;paintStrike=null;
 }
 if(city)window.calm=stopStorm;
 function drops(time){
  if(!still.matches)animation=requestAnimationFrame(drops);
  time=window.sceneTime(time);
  if(time-last<(window.touchGPU?32:16) && time>last)return;
  last=time;
  const ctx=paintRain(time);
  if(storm.getAttribute('aria-pressed')!=='true' || document.hidden)return;
  const newStrike=time>=next;
  if(newStrike){
   started=time;next=time+7000+window.chance()*8000;
   if(audio)sound=thunder(audio);
  }
  const age=still.matches?0:Math.max(0,time-started),power=still.matches?.6:age<90?1:age<1050?Math.exp(-(age-90)/285):0;
  paintStrike=stormFrame(ctx,time,age,power,newStrike);
 }
 function paintRain(time){
  const w=innerWidth,h=innerHeight;
  if(rain.width!==w || rain.height!==h){rain.width=w;rain.height=h}
  const ctx=rain.getContext('2d');
  ctx.clearRect(0,0,w,h);
  for(let layer=1;layer<=3;layer++){
   ctx.beginPath();ctx.strokeStyle=`rgba(186,218,255,${.052*layer})`;
   for(let i=1;i<w*h/(1200*layer);i++){
    const y=(i*139.71+layer*87+time*(.33+.115*layer))%(h+30)-15;
    const x=(i*i*7.153+layer*131+w+h-y*.235)%(w+30)-15;
    ctx.moveTo(x,y);ctx.lineTo(x-layer*1.38,y+layer*5.9);
   }
   ctx.stroke();
  }
  return ctx;
 }
 weather.id='weather';weather.textContent='Rain';weather.setAttribute('aria-pressed','true');
 storm.id='storm';storm.textContent='ϟ Storm';storm.setAttribute('aria-pressed',city?'false':'true');
 passes.id='passes';
 const views=document.createElement('label');
 views.append('Lighting pass',passes);
 document.querySelector('#display>div').append(views);
 if(!city){
  // Ground maps draw their own rain and lightning in 3D. Each setting
  // decides which weather it can have.
  day.id='day';day.textContent='Day';day.title='Daylight on outdoor surfaces';
  day.setAttribute('aria-pressed','false');
  day.onclick=()=>{day.setAttribute('aria-pressed',day.getAttribute('aria-pressed')!=='true');change(true)};
  panel.append(day);
  for(const name of ['Lit','Base color','Normals','Sky exposure','Wet surfaces','Materials'])passes.add(new Option(name));
  storm.title='Localized lightning, arcs and thunder';
  storm.onclick=()=>{
   const on=storm.getAttribute('aria-pressed')!=='true';
   storm.setAttribute('aria-pressed',on);
   if(on && window.AudioContext){audio??=new AudioContext();audio.resume()}
   change(true);
  };
  weather.onclick=()=>{weather.setAttribute('aria-pressed',weather.getAttribute('aria-pressed')!=='true');change(true)};
  passes.onchange=()=>change(true);
  panel.append(weather,storm);
  window.rumble=(delay,deep)=>{
   if(audio && storm.getAttribute('aria-pressed')==='true' && !document.hidden && !still.matches)sound=thunder(audio,delay,deep);
  };
 }
 if(city){
  rain.id='rain';document.getElementById('city').after(rain);
  storm.title='Lightning and thunder · reduced motion holds one still strike';
  storm.onclick=()=>{
   const on=storm.getAttribute('aria-pressed')!=='true';
   storm.setAttribute('aria-pressed',on);weather.setAttribute('aria-pressed','true');
   if(on && window.AudioContext){audio??=new AudioContext();audio.resume()}
   passes.selectedIndex=0;change(true);
  };
  weather.onclick=()=>{
   storm.setAttribute('aria-pressed','false');
   weather.setAttribute('aria-pressed',weather.getAttribute('aria-pressed')!=='true');change(true);
  };
  panel.append(weather,storm,document.getElementById('lighting'),document.getElementById('dusk'));
  still.onchange=()=>{stopStorm();change(dynamic.getAttribute('aria-pressed')==='true')};
  document.addEventListener('visibilitychange',()=>{
   if(document.hidden){cancelAnimationFrame(animation);stopStorm()}
   else if(!rain.hidden)drops(performance.now());
  });
  for(const name of [city==='alien'?'Lit map':'Lit city','Base color','Normals','Voxel shade','Emission','Painted','Indirect light','Materials','Reflections'])passes.add(new Option(name));
  passes.onchange=()=>change(true);
  // The Alien Dimension has no rain, storm or evening palette. The buttons keep
  // the city's choices for the way back.
  if(city==='alien')for(const button of [weather,storm,document.getElementById('dusk')])button.hidden=true;
 }
 // City and Ground share the rain and Current. A city storm and the arcs in an
 // alien building start differently, as do time and glow, so each has a key.
 const keys=city?{amount:'hour',pass:'pass',storm:'storm'}:{amount:'glow',pass:'groundPass',storm:'arcs'};
 const usual={amount:slider.value,storm:storm.getAttribute('aria-pressed')},pressed=b=>b.getAttribute('aria-pressed');
 if(saved.has(keys.amount))slider.value=saved.get(keys.amount);
 const pass=+saved.get(keys.pass);
 if(Number.isInteger(pass)&&pass>=0&&pass<passes.length)passes.selectedIndex=pass;
 weather.setAttribute('aria-pressed',saved.get('weather')!=='0');
 if(saved.has(keys.storm))storm.setAttribute('aria-pressed',saved.get(keys.storm)==='1');
 day.setAttribute('aria-pressed',saved.get('day')==='1');
 /** Write this panel's choices for the next map. */
 window.saveStudy=params=>{
  // Compare shows its own weather; keep what it will put back.
  const [daylight,wet,arcs]=beforeCompare ?? [day,weather,storm].map(pressed),flag=on=>on==='true'?'1':'0';
  remember(params,'fixed',flag(pressed(fixed)),'0');
  // The Alien Dimension opens at noon and the city at night. Once an hour is
  // chosen, noon must stay in the address or the city would drop it.
  remember(params,keys.amount,slider.value,city==='alien'&&params.has('hour')?null:usual.amount);
  remember(params,keys.pass,String(passes.selectedIndex),'0');
  remember(params,'weather',flag(wet),'1');
  remember(params,keys.storm,flag(arcs),flag(usual.storm));
  if(!city)remember(params,'day',flag(daylight),'0');
  if(!lab)return;
  const on=Object.keys(lab.state).filter(key=>lab.state[key]===true);
  if(on.length && pressed(lights)==='false')on.push('hidden');
  remember(params,'lab',on.join(),'');
 };
 function change(on){
  fixed.setAttribute('aria-pressed',!on);dynamic.setAttribute('aria-pressed',on);
  const n=+slider.value;
  out.textContent=city?`${Math.floor(n)}:${String(n*60%60).padStart(2,'0')}`:n+'%';
  if(city)passes.style.opacity=on?1:.6;
  const wet=city!=='alien' && weather.getAttribute('aria-pressed')==='true';
  if(!city){
   const ok=b=>!b.disabled && b.getAttribute('aria-pressed')==='true';
   refresh(on?n:null,passes.selectedIndex,ok(weather),ok(storm),ok(day));
   return;
  }
  cancelAnimationFrame(animation);rain.hidden=!wet || !on || passes.selectedIndex!==0;
  refresh(on?n:null,passes.selectedIndex,wet);
  if(rain.hidden || storm.getAttribute('aria-pressed')!=='true')stopStorm();
  last=0;
  if(!rain.hidden)drops(performance.now());
 }
 fixed.onclick=()=>change(false);dynamic.onclick=slider.oninput=()=>change(true);
 // The lab's code loads on the first press. After that, the button shows and
 // hides its panel, and the chosen effects stay on.
 const lights=document.createElement('button');
 let lab;
 lights.id='lights';lights.textContent='Lighting';lights.title='Ray tracing and anti-dither';lights.setAttribute('aria-pressed','false');
 lights.onclick=async()=>{
  lights.disabled=true;
  try{
   const shown=lab?lab.toggle():!!(lab=await openLab());
   lights.setAttribute('aria-pressed',shown);
  }catch(e){console.warn('The lighting effects are unavailable.',e);lights.title='Unavailable on this device';return}
  lights.disabled=false;
 };
 panel.append(lights);
 if(saved.has('lab'))lights.onclick().then(()=>{if(lab && saved.get('lab').split(',').includes('hidden'))lights.click()});
 change(saved.get('fixed')!=='1');
 // City: repaint the still frame. Ground: enable only the weather a setting can have.
 if(city)return ()=>{
  if(still.matches && !rain.hidden){
   const ctx=paintRain(last);
   paintStrike?.(ctx,0);
  }
 };
 return (rig,compare)=>{
  // Compare starts dry and bright beside the untinted sprite reference.
  // Leave the controls live, and restore the previous scene on exit.
  if(compare && !beforeCompare){
   beforeCompare=[day,weather,storm].map(b=>b.getAttribute('aria-pressed'));
   day.setAttribute('aria-pressed','true');
   for(const b of [weather,storm])b.setAttribute('aria-pressed','false');
  }else if(!compare && beforeCompare){
   [day,weather,storm].forEach((b,i)=>b.setAttribute('aria-pressed',beforeCompare[i]));
   beforeCompare=null;
  }
  day.hidden=day.disabled=!rig.rain;
  weather.disabled=!rig.rain;storm.disabled=!rig.storm;
  weather.title=rig.rain?'Rain with puddles, ripples and runoff':rig.indoor?'Sheltered indoors':'No rain here';
  storm.textContent=rig.psi?'ϟ Psi storm':'ϟ Storm';
  change(dynamic.getAttribute('aria-pressed')==='true');
 };
};
