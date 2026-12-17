// Compare the actual WebGL drawing buffer with native frames, before either UI
// composites its controls or background. Only use a trusted local viewer build.
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { gunzipSync } from 'node:zlib';
import { groundFrames } from './ground_frames.mjs';
import { launchBrowser, nativeFrames } from './pixel_driver.mjs';

const [, , htmlPath, executable, chrome, ...maps] = process.argv;
if (!chrome) throw Error('usage: node tools/check_city_pixels.mjs index.html test_city_explorer chrome-headless-shell [map ...]');
const html = readFileSync(htmlPath, 'utf8');
const ready = "$('loading').hidden=true;";
const published = html.includes('function decodeScene(');
const ground = html.includes('src="viewer.js');
if (!ground && (!html.includes(ready) || (!published && !html.includes('const [packed,lots]=')))) throw Error('Expected a city or ground viewer');
if (!ground) console.log(published ? 'Published MPD3 scenes' : 'Private sprite and voxel reconstruction');

// Run inside start() so that draw() and the WebGL state are the real viewer's.
function capture() {
 const encode = bytes => {
  let data = '';
  for (let i=0; i<bytes.length; i+=32768) data+=String.fromCharCode(...bytes.subarray(i,i+32768));
  return btoa(data);
 };
 window.fixture = () => typeof decodeScene==='function' ? {number} :
  {number,count,lots,layout:encode(new Uint8Array(layout.buffer)),catalog:encode(new Uint8Array(buf))};
 window.frame = async ([place,mode,dusk,lit]) => {
  let flight;
  if (mode<0) {
   queued=fit=false; flying=true; paused=mode!==-2; following=true;
   clearTimeout(settle);
   setMode(0);
   if (($('dusk').getAttribute('aria-pressed')==='true')!==dusk) $('dusk').click();
   fleet??=makeFleet();
   hangar.hidden=mode>=-2;
   clock=0;
   if (hangar.hidden) {
    let seed=1234;
    battle=encounter(height,downtown,()=>((seed=(1664525*seed+1013904223)>>>0)/2**32));
    rider=battle[place]; battle.advance(lit/144,null); clock=battle.ticks/144; ride();
    draw(!paused);
    flight=[+(place==='valk'),lit,0,0,0,0,mode,+dusk,1];
   } else {
    selectedCraft=place;
    [yaw,pitch]=portraits[place]; magnification=1;
    drawHangar();
    flight=[$('fleet').getBoundingClientRect().bottom,$('fittings').getBoundingClientRect().top,devicePixelRatio,yaw,pitch,portraits[place][2],mode,0,1];
   }
  } else {
  if (place==='reverse') {
   fit=false; X=2630; Y=478; Z=60; angle=226.8*rad; tilt=28.98*rad; s=innerHeight/226*1.45**2;
  } else jump(place);
  clearTimeout(settle);
  if(mode===5) spriteImage??=await loadSprites();
  setMode(mode===4 ? modes.findIndex(b=>b.id==='mesh') : mode===5 ? modes.findIndex(b=>b.id==='sprites') : mode);
  for (const [id,on] of [['dusk',dusk],['lighting',lit]])
   if (($(id).getAttribute('aria-pressed')==='true')!==on) $(id).click();
  clearTimeout(settle);
  draw();
  if(mode===5){
   const {width,height}=picture;
   const data=picture.getContext('2d').getImageData(0,0,width,height).data;
   const flipped=new Uint8Array(data.length);
   for(let y=0;y<height;y++)flipped.set(data.subarray(4*y*width,4*(y+1)*width),4*(height-y-1)*width);
   return {camera:[X,Y,Z,angle/rad,tilt/rad,s*devicePixelRatio,mode,+dusk,+lit],pixels:encode(flipped)};
  }
  }
  const pixels=new Uint8Array(city.width*city.height*4);
  gl.readPixels(0,0,city.width,city.height,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
  if(gl.getError()!==gl.NO_ERROR || gl.isContextLost()) throw Error('WebGL readback failed');
  return {camera:flight??[X,Y,Z,angle/rad,tilt/rad,s*devicePixelRatio,mode,+dusk,+lit],pixels:encode(pixels)};
 };
}

const launch=()=>launchBrowser(chrome,2);

async function cityFrames(number) {
 const flight=number===0;
 if(flight) number=1;
 const width=flight?640:1280, height=flight?360:720, bytes=width*height*4;
 if(!Number.isInteger(number)||number<1||number>5)throw Error('Expected CITYMAP number 1 through 5');
 const cases=[['center',0,false,true],['terminal',0,true,true]];
 if(number===1) cases.push(...(published?[1,4]:[1,2,3,4]).map(i=>['center',i,false,true]),
  ['57',0,false,true],['reverse',0,false,true],['reverse',0,true,true],
  ['ramp',0,false,true],['ramp',0,false,false],['ramp',1,true,false],['all',0,false,true]);
 if(published) cases.push(['1',0,false,true],['transfer',0,false,true]);
 if(published && number===1) cases.push(...['44','30','52','53','9','lift'].map(place=>[place,0,false,true]),
  ['9',0,true,true],['lift',0,true,true]);
 if(number===1) {
  for(const place of ['37','35','50','52','transfer'])
   if(!cases.some(([key])=>key===place)) cases.push([place,0,false,true]);
 }
 if(flight)cases.splice(0,cases.length,['bike',-1,false,0],['bike',-1,false,40],['valk',-2,true,172],['bike',-2,false,440],
  ...['bike','valk','hawk','scout'].map((name,i)=>[name,-3-i,false,0]));
 const scene=published && readFileSync(resolve(dirname(htmlPath),`city-${number}.bin`));
 const picture=published && !flight && html.includes('id="sprites"') && readFileSync(resolve(dirname(htmlPath),`sprites-${number}.bin`));
 if(picture) cases.push([number===1?'57':'center',5,false,true],['all',5,true,true]);
 const browser=await launch();
 const frames=[], cameras=[];
 let fixture;
 try {
  const page=await browser.newPage();
  if(flight)await page.setViewport({width,height,deviceScaleFactor:1});
  page.on('pageerror',error=>console.error(error));
  const source=html.replace(ready,()=>`${ready} (${capture})();`);
  if(published){
   // Serve the unchanged gzip to WebGL. C++ decodes the same MPD3 bytes
   // independently, including placement order and the two swatch palettes.
   await page.setRequestInterception(true);
   page.on('request',request=>{
    const path=new URL(request.url()).pathname;
    if(path==='/')return request.respond({contentType:'text/html',body:source});
    if(path===`/city-${number}.bin`)return request.respond({contentType:'application/octet-stream',body:scene});
    if(picture && path===`/sprites-${number}.bin`)return request.respond({contentType:'application/octet-stream',body:picture});
    return request.abort();
   });
   await page.goto(`https://city.test/?map=${number}`);
  } else await page.setContent(source.replace('start(+district.value)',`start(${number})`));
  await page.waitForFunction('window.frame!==undefined',{timeout:90000});
  fixture=await page.evaluate(()=>window.fixture());
  if(fixture.number!==number)throw Error('Map selection changed');
  for(const settings of cases){
   const {camera,pixels}=await page.evaluate(settings=>window.frame(settings),settings);
   const data=Buffer.from(pixels,'base64');
   if(data.length!==bytes || !data.some(Boolean)) throw Error('Invalid browser frame');
   cameras.push(...camera);
   frames.push(data);
  }
 } finally {await browser.close()}
 const {count=0,lots=[],layout,catalog}=fixture;
 const model=published ? [gunzipSync(scene,{maxOutputLength:96*1024*1024})] :
  [new Uint16Array(lots.flat()),Buffer.from(layout,'base64'),Buffer.from(catalog,'base64')];
 if(picture)model.push(gunzipSync(picture,{maxOutputLength:2048+6400*3360}));
 return {name:flight?'Flight':`CITYMAP${number}`,cases,frames,cameras,width,height,header:[count,published?+!!picture:lots.length],model};
}

const selection=maps.length ? ground ? maps : maps.map(Number) : ground ? [1,2,8,32,35,'02/13/1','06/01/3','06/03/2','06/11/2','15/01/2','15/03/2','36/02/3'] : published && html.includes('function makeFleet(') ? [0,1,2,3,4,5] : [1,2,3,4,5];
for(const number of selection) {
 const {name,cases,frames,cameras,width,height,header,model,desktop}=ground ?
  await groundFrames(dirname(htmlPath),number,launch) : await cityFrames(number);
 const bytes=width*height*4;
 const input=Buffer.concat([new Uint32Array([...header,cases.length,width,height]),...model,
  new Float64Array(cameras)].map(a=>Buffer.from(a.buffer,a.byteOffset,a.byteLength)));
 const output=nativeFrames(chrome,executable,[desktop?'--render-ground-desktop':ground?'--render-ground':'--render-js'],input,bytes*cases.length);
 for(const [i,reference] of frames.entries()){
  const actual=output.subarray(i*bytes,(i+1)*bytes);
  let wrong=0,total=0,peak=0;
  for(let y=0;y<height;y++)for(let x=0;x<width;x++){
   const a=4*(y*width+x), b=4*((height-1-y)*width+x);
   let delta=0;
   for(let c=0;c<4;c++){
    const d=Math.abs(actual[a+c]-reference[b+c]);
    total+=d;delta=Math.max(delta,d);
   }
   if(delta){
    if(!wrong)console.error(`First difference at (${x},${y}): JS ${[...reference.subarray(b,b+4)]}, C++ ${[...actual.subarray(a,a+4)]}`);
    wrong++;
   }
   peak=Math.max(peak,delta);
  }
  console.log(`${name} ${cases[i].join('/')} ${wrong}/${width*height} different, max ${peak}, total ${total}`);
  if(process.env.CITY_CAPTURE_DIR){
   const base=resolve(process.env.CITY_CAPTURE_DIR,`${name}-${i}-${width}x${height}`);
   writeFileSync(`${base}-native.rgba`,actual);
   const topDown=Buffer.alloc(bytes);
   for(let y=0;y<height;y++)reference.copy(topDown,4*width*y,4*width*(height-y-1),4*width*(height-y));
   writeFileSync(`${base}-js.rgba`,topDown);
  }
  if(wrong)process.exitCode=1;
 }
}
