import {existsSync,readFileSync,mkdtempSync,rmSync,symlinkSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {dirname,resolve,join} from 'node:path';
import {createRequire} from 'node:module';

const puppeteer=createRequire(import.meta.url)('puppeteer-core');

export async function rosterPage(browser,site,inject,key){
 const page=await browser.newPage();
 page.on('pageerror',console.error);
 await page.setRequestInterception(true);
 page.on('request',req=>{
  const name=new URL(req.url()).pathname.slice(1)||'index.html';
  if(!/^[\w.-]+$/.test(name)||!existsSync(join(site,name)))return req.abort();
  const contentType={js:'text/javascript',html:'text/html',css:'text/css',png:'image/png',webp:'image/webp'}[name.split('.').pop()]||'application/octet-stream';
  const file=readFileSync(join(site,name));
  return req.respond({contentType,body:name==='viewer.js'?`${file}\n(${inject})();`:file});
 });
 await page.goto('https://roster.test/#'+key);
 await page.waitForFunction(()=>document.querySelector('article canvas').dataset.model,{timeout:90000});
 return page;
}

// Resolve versioned Linux library names to the browser's ANGLE build for
// this child only. ANGLE looks for its companion libraries beside libEGL.
export function nativeFrames(chrome,executable,args,input,length){
 const libs=dirname(resolve(chrome));
 const aliases=mkdtempSync(resolve(dirname(executable),'city-angle-'));
 try {
  for(const [lib,version] of [['libEGL.so',1],['libGLESv2.so',2]])
   symlinkSync(resolve(libs,lib),resolve(aliases,`${lib}.${version}`));
  for(const lib of ['libGLESv2.so','libvk_swiftshader.so','libvulkan.so.1','vk_swiftshader_icd.json'])
   symlinkSync(resolve(libs,lib),resolve(aliases,lib));
  const result=spawnSync(executable,args,{input,maxBuffer:length,
   stdio:['pipe','pipe','inherit'],env:{...process.env,ANGLE_DEFAULT_PLATFORM:'swiftshader',
    LD_LIBRARY_PATH:[aliases,libs,process.env.LD_LIBRARY_PATH].filter(Boolean).join(':')}});
  if(result.error)throw result.error;
  if(result.status!==0 || result.stdout.length!==length)throw Error('Native readback failed');
  return result.stdout;
 } finally {rmSync(aliases,{recursive:true,force:true})}
}

export function launchBrowser(chrome,deviceScaleFactor){
 if(!chrome)throw Error('Set CITY_CHROME_HEADLESS_SHELL to the Chrome Headless Shell executable');
 return puppeteer.launch({executablePath:resolve(chrome),headless:'shell',pipe:true,
  defaultViewport:{width:640,height:360,deviceScaleFactor},
  args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
}
