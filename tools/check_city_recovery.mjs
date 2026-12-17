// Run against a local, full Pages build with the same Chrome as check_city_pixels.
import assert from 'node:assert/strict';
import { launchBrowser } from './pixel_driver.mjs';

const [, , site, chrome] = process.argv;
if (!chrome) throw Error('usage: node tools/check_city_recovery.mjs http://localhost:8000/ chrome-headless-shell');
const browser = await launchBrowser(chrome, 2);
try {
 const page = await browser.newPage();
 page.setDefaultTimeout(90000);
 const navigate = action => Promise.all([page.waitForNavigation(), action()]);
 async function view() {
  await page.waitForSelector('#compare[aria-pressed=true]');
  return page.evaluate(() => {
   const el = id => document.getElementById(id);
   return [el('district').value, el('xy').textContent, el('scale').textContent,
    el('divider').querySelector('button').ariaValueNow, el('weather').ariaPressed];
  });
 }
 await page.setViewport({width:874, height:292, isMobile:true, hasTouch:true, deviceScaleFactor:2});
 await page.goto(new URL('?map=5&mode=compare#44', site).href);
 await view();
 await page.evaluate(() => { location.hash = 'transfer'; });
 await page.waitForFunction(() => document.getElementById('xy').textContent === '16, 03');
 await page.tap('#plus');
 await page.tap('#weather');
 const handle = await page.$('#divider button');
 await handle.focus();
 for (const key of ['Home', 'End', ...Array(11).fill('ArrowLeft')]) {
  await page.keyboard.press(key);
  assert(await handle.evaluate(button => {
   const rect = button.getBoundingClientRect();
   return document.elementFromPoint(rect.x+rect.width/2, rect.y+rect.height/2) === button;
  }), 'Comparison handle covered');
 }
 const chosen = await view();
 assert.equal(chosen[3], '70');
 assert.equal(chosen[4], 'false');
 // Wait for loss before watching for the reload: writing the recovery URL
 // can itself fire a same-document navigation in Chrome.
 await page.evaluate(() => new Promise(resolve => {
  const city = document.getElementById('city');
  const loss = city.getContext('webgl2').getExtension('WEBGL_lose_context');
  city.addEventListener('webglcontextlost', () => resolve(), {once:true});
  window.restore = () => loss.restoreContext();
  loss.loseContext();
 }));
 await navigate(() => page.evaluate(() => { setTimeout(window.restore, 0); }));
 assert.deepEqual(await view(), chosen);
 await navigate(() => page.tap('#ground'));
 await page.waitForSelector('#message[hidden]');
 assert.equal(await page.$eval('#amount', el => el.value), '100');
 await navigate(() => page.keyboard.press('Escape'));
 assert.deepEqual(await view(), chosen);
 await navigate(() => page.select('#district', '2'));
 assert.deepEqual((await view()).slice(0,2), ['2', '28, 34']);
} finally {
 await browser.close();
}
