import {existsSync, readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {launchBrowser, nativeFrames, rosterPage} from './pixel_driver.mjs';

const [site, executable]=process.argv.slice(2);
const chrome=process.env.CITY_CHROME_HEADLESS_SHELL;
const read=name=>readFileSync(join(site,name));
const width=384,height=416,bytes=width*height*4;

// Drive the actual module, including its Three.js normal generation, textures,
// animation interpolation and camera. Do not transfer geometry or uniforms.
function capture(){
 window.characterFrame=async ([key,stance,surface,azimuth,elevation,factor,phase,mode])=>{
  pause();
  unit=catalog.find(item=>item.key===key);
  pose.replaceChildren(new Option(stance,stance));
  articulated=!['Scale2x','Neural'].includes(surface);
  paint=+(surface==='Scale2x');
  await load();
  pause();
  if(stage.dataset.model!==(stance==='Cycle'?key+'-cycle':unit.poses[stance].path))throw Error(`Failed to load ${key}/${stance}`);
  showArt=surface==='Sculpt'||(surface==='Articulated'&&!clip);
  yaw=azimuth;pitch=elevation;zoom=factor;clock=phase;
  u.mode.value=mode;material.wireframe=mode===2;
  updateMode();draw();
  const gl=renderer.getContext(), pixels=new Uint8Array(stage.width*stage.height*4);
  gl.readPixels(0,0,stage.width,stage.height,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
  if(gl.getError()||!pixels.some(Boolean))throw Error('Empty character render');
  let data='';
  for(let y=stage.height-1;y>=0;y--)data+=String.fromCharCode(...pixels.subarray(y*stage.width*4,(y+1)*stage.width*4));
  return btoa(data);
 };
}

const cases=[['mega','Idle','Sculpt',184,23,1,0,0],
 ['xcom2','Idle','Neural',45,30,1,0,0],['xcom3','Kneeling','Scale2x',339,21,1.3,0,0],
 ['xcom4','Prone','Neural',87,19,1,0,1],['skel','Cycle','Neural',230,-12,1,.315,0],
 ['xcom1','Idle','Painted',45,30,1,0,0],['nm1','Cycle','Painted',175,34,1,.478,0],
 ['psi','Cycle','Neural',15,29,1,.55,0],
 ['micro','Stride','Scale2x',335,27,1,0,0],['antrp','Stride','Neural',90,10,1,0,2]];
if(!existsSync(join(site,'antrp-fit.bin')))cases.push(['antrp','Idle','Sculpt',0,0,1,0,0]);
if(!existsSync(join(site,'bsk-fit.bin')))cases.push(['bsk','Cycle','Painted',65,45,1,.992,0]);
for(const {key} of JSON.parse(read('catalog.json'))){
 if(!existsSync(join(site,`${key}-fit.bin`)))continue;
 const {yaw}=JSON.parse(read(`rigs/${key}.json`));
 cases.push([key,'Idle','Articulated',yaw,6,1,0,0],[key,'Idle','Standing',225,30,1,0,0],
  [key,'Cycle','Articulated',320,25,1,.37,0],[key,'Cycle','Articulated',65,45,1,.992,0]);
}
cases.push(['skel','Idle','Articulated',-24,6,1,0,1],['skel','Cycle','Articulated',7,18,1,.8,2]);
if(process.env.CHARACTER_ALL){
 for(const {key,poses,clip} of JSON.parse(read('catalog.json'))){
  for(const name of Object.keys(poses))cases.push([key,name,'Neural',45,30,1,0,0]);
  if(existsSync(join(site,`${key}-fit.bin`)))continue;
  const painted=existsSync(join(site,`${key}-painted.bin`));
  if(painted)cases.push([key,'Idle','Painted',222,18,1,0,0]);
  if(existsSync(join(site,key.replace(/[12]$/,'')+'-plate.bin')))
   cases.push([key,'Idle','Sculpt',0,0,1,0,0],[key,'Idle','Sculpt',161,13,1,0,0]);
  if(clip)cases.push([key,'Cycle',painted?'Painted':'Neural',320,25,1,.37,0]);
 }
}
const browser=await launchBrowser(chrome,1);
try{
 const page=await rosterPage(browser,site,capture,'nm1');
 await page.addStyleTag({content:`article canvas{position:fixed!important;width:${width}px!important;height:${height}px!important}`});
 for(let i=0;i<cases.length;i+=16){
  const group=cases.slice(i,i+16);
  const input=group.map(row=>[...row,width,height].join(' ')).join('\n');
  const result=nativeFrames(chrome,executable,['--character-frames',site],input,bytes*group.length);
  for(const [j,settings] of group.entries()){
   const reference=Buffer.from(await page.evaluate(row=>window.characterFrame(row),settings),'base64');
   const actual=result.subarray(j*bytes,(j+1)*bytes);
   if(reference.length!==bytes)throw Error(`Wrong canvas size: ${reference.length}`);
   let wrong=0,peak=0;
   for(let k=0;k<bytes;k+=4){
    let delta=0;
    for(let c=k;c<k+4;c++)delta=Math.max(delta,Math.abs(reference[c]-actual[c]));
    if(delta)wrong++;
    peak=Math.max(delta,peak);
   }
   console.log(settings.join('/'),`${wrong}/${width*height} different, max ${peak}`);
   if(wrong)process.exitCode=1;
   if(process.env.CITY_CAPTURE_DIR){
    const base=join(process.env.CITY_CAPTURE_DIR,`roster-${i+j}-${width}x${height}`);
    writeFileSync(base+'-native.rgba',actual);writeFileSync(base+'-js.rgba',reference);
   }
  }
 }
}finally{await browser.close()}
