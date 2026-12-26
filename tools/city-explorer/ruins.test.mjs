// The ruins of Toronto break as in the game, and the viewer shows it, collides with it and mends it.
import test from 'node:test';
import assert from 'node:assert/strict';
import {createReadStream, readFileSync} from 'node:fs';
import {Readable} from 'node:stream';
import {gunzipSync} from 'node:zlib';
import {launch} from './audit/browser.mjs';
import {city, serve, until} from './audit/perf.mjs';
import {Ruins, readCells, solidsOf} from './ruins.js';

const file = name => new URL(name, import.meta.url), source = name => readFileSync(file(name), 'utf8');
const point = (x, y, z) => ({x, y, z});
async function novice() {
    const packed = gunzipSync(readFileSync(file('scenes/city-1.bin')));
    const {outside} = Function(source('decode.js')+'\nreturn decodeScene')()(packed.buffer.slice(packed.byteOffset, packed.byteOffset+packed.byteLength));
    return new Ruins(await readCells(Readable.toWeb(createReadStream(file('scenes/toronto.bin')))), outside);
}

test('hits break and fell the same cells as in the game', async () => {
    const ruins = await novice();
    // What Toronto::strike() and build() in game/ui/tileview/live3d/toronto.cpp give for these hits:
    // a tower that falls, a hole in a wall and one far out, where cells are twice as large.
    const hits = [[[654, 3504, 67], 22, 7919], [[1883, 3806, 58], 16, 0], [[-1919, 2703, 40], 94, 0]];
    for (const [at, power, fallen] of hits) assert.equal(ruins.strike(at, power), fallen);
    // The number of quads of each block that changed, and a sum of all their bytes in any order.
    const sum = ({corners}) => {
        const bytes = new Uint8Array(corners.buffer);
        let all = 0;
        for (let i = 0; i < bytes.length; i += 32) {
            let quad = 0;
            for (let k = 0; k < 32; k++) quad = Math.imul(quad, 31)+bytes[i+k]|0;
            all = all+quad|0;
        }
        return [corners.length/16, all];
    };
    const {blocks, falls} = ruins.take();
    assert.deepEqual(Object.fromEntries(blocks.map(block => [block.key, sum(block)])), {
        '0,4,20': [31525, 17448359], '0,0,20': [43942, -1440364981], '0,8,20': [43874, -474322778], '1,-8,8': [15074, 578553559]});
    assert(falls.some(({key}) => key === '0,4,20'), 'the tower comes down in view');
    ruins.reset();
    assert(ruins.trace([902, 3504, 250], [400, 3504, 250]), 'the tower stands again');
});

test('a craft fits through a hole that was shot, and only there', async () => {
    const ruins = await novice(), {flightSpace} = Function(source('physics.js')+'\nreturn {flightSpace}')();
    const free = y => flightSpace([], null, [], solidsOf(ruins.build(ruins.gather(0, -4, 8))))(point(-450.2, y, 60.4), point(-330, y, 60.4), 5);
    assert(!free(1791.2));
    ruins.strike(ruins.trace([-450.2, 1791.2, 60.4], [-330, 1791.2, 60.4]), 16);
    assert(free(1791.2));
    assert(!free(1760));
});

// Runs in the page's own scope, where the camera, the craft and the ruins live.
const open = (path, text) => path === '/index.html' ? text.replace('window.perf={', () => 'window.look=code=>eval(code);window.perf={') : text;
const TOWER = '[902,3504,250],[400,3504,250]';

test('shots from the cockpit fell a ruin on every map, and Restore puts it back', {timeout: 1500000}, async t => {
    const server = await serve(new URL('_site', import.meta.url).pathname, open), page = await launch({width: 480, height: 300, ratio: 1});
    const look = code => page.run(`look(${JSON.stringify(code)})`);
    const settled = (code, what) => until(page, `look(${JSON.stringify(code)})`, what, 240000);
    const picture = (hour = 9) => look(`fit=false;sunHour=${hour};[X,Y,Z,angle,tilt,s]=[700,3150,30,1.2,.5,.8];clearTimeout(settle);draw();city.toDataURL()`);
    // How many pixels differ. A few on the edges of the city flicker by themselves.
    const apart = (a, b) => page.run(`(async()=>{
        const [p,q]=await Promise.all(${JSON.stringify([a, b])}.map(async url=>{
            const image=new Image();image.src=url;await image.decode();
            const g=new OffscreenCanvas(image.width,image.height).getContext('2d');g.drawImage(image,0,0);
            return new Uint32Array(g.getImageData(0,0,image.width,image.height).data.buffer)}));
        return p.reduce((n,v,i)=>n+(v!==q[i]),0)})()`);
    const same = async (a, b, what) => {
        const n = await apart(a, b);
        assert(n < 20, `${what}: ${n} pixels differ`);
    };
    const triangles = () => look('scenery.solids.reduce((n,{indices})=>n+indices.length/3,0)');
    const key = (type, key, code, number) => page.send('Input.dispatchKeyEvent', {type, key, code, windowsVirtualKeyCode: number});
    const press = async (name, code, number, ready, what) => {
        await key('keyDown', name, code, number);
        await settled(ready, what);
        await key('keyUp', name, code, number);
    };
    const place = (craft, x, y, z) => look(`$('${craft}').click();follow(false);X=rider.x=${x};Y=rider.y=${y};Z=rider.z=${z};angle=rider.angle=0;tilt=0;refreshFlight()`);
    const armed = () => until(page, "document.querySelector('#cockpit.armed')", 'The guns');
    const down = () => settled('scenery.damage.own.size>0&&!scenery.damage.advance()', 'The collapse');
    try {
        for (const map of [1, 2, 3, 4, 5]) await t.test(`map ${map}`, async () => {
            // The second map is on a phone.
            const phone = map === 2;
            await page.send('Emulation.setDeviceMetricsOverride', {width: phone ? 390 : 480, height: phone ? 700 : 300, deviceScaleFactor: 1, mobile: phone});
            await page.send('Emulation.setTouchEmulationEnabled', {enabled: phone, maxTouchPoints: 5});
            await city(page, server.url, map, '&weather=0');
            // Some of the city can still be on its way.
            let intact = await picture();
            for (let last; !last || await apart(last, intact) >= 20;) {
                last = intact;
                await new Promise(done => setTimeout(done, 4000));
                intact = await picture();
            }
            const solid = await triangles();
            assert(await page.run("document.querySelector('#mend').hidden"));
            await page.run("document.querySelector('#fly').click()");
            await armed();
            if (map === 1) {
                // The tower stops a craft.
                const near = await look('scenery.damage.trace([902,3504,170],[400,3504,170]).at[0]');
                await place('bike', near+22, 3504, 170);
                const from = await look('guns.time');
                await press('w', 'KeyW', 87, `guns.time>${from}+1`, 'A second of flight');
                const x = await look('X');
                assert(x > near && x < near+15, `the tower is solid: ${x-near}`);
            }
            if (!phone) {
                // A button that was pressed with the mouse must not take the trigger's key.
                const [x, y] = await page.run("(({x,y,width,height})=>[x+width/2,y+height/2])(document.querySelector('#valk').getBoundingClientRect())");
                for (const type of ['mousePressed', 'mouseReleased']) await page.send('Input.dispatchMouseEvent', {type, x, y, button: 'left', clickCount: 1});
            }
            await place('valk', 902, 3504, 67);
            if (phone) {
                const [x, y] = await page.run("(({x,y,width,height})=>[x+width/2,y+height/2])(document.querySelector('#trigger button').getBoundingClientRect())");
                await page.send('Input.dispatchTouchEvent', {type: 'touchStart', touchPoints: [{x, y}]});
                await settled('scenery.damage.falls.length>0', 'The fall');
                await page.send('Input.dispatchTouchEvent', {type: 'touchEnd', touchPoints: []});
            } else await press(' ', 'Space', 32, 'scenery.damage.falls.length>0', 'The fall');
            assert.equal(await look(`scenery.damage.trace(${TOWER})`), null, 'what falls stops nothing');
            await down();
            assert(await look(`scenery.damage.trace([902,3504,45],[400,3504,45])`), 'the foot still stands');
            if (map === 1) {
                await place('bike', 700, 3504, 170);
                await press('w', 'KeyW', 87, 'X<610', 'The way through');
            }
            await page.run("document.querySelector('#land').click()");
            await look('guns.rounds.length=guns.bursts.length=0');

            const broken = await picture();
            assert(await apart(broken, intact) > 1000, 'the damage shows');
            if (map === 1) {
                assert(await look('[...scenery.damage.own].some(group=>scenery.faint?.(group))'), 'a broken ruin before the city still fades');
                // Another hour draws every shadow again.
                await picture(10);
                await same(await picture(), broken, 'the shadows around a hit');
                await look('perf.replay(1)');
                await until(page, 'perf.flying()', 'Craft');
                await look('perf.replayAt(12);perf.frame(false);closeBattle()');
                await same(await picture(), broken, 'after a battle');
            }
            await page.run("document.querySelector('#mend').click()");
            await same(await picture(), intact, 'restored');
            assert.equal(await triangles(), solid);
            assert(await page.run("document.querySelector('#mend').hidden"));
            assert.deepEqual(page.errors, []);
        });

        await t.test('the Weapons panel', async () => {
            await page.run("document.querySelector('#weapons').shadowRoot.querySelector('#open').click()");
            const panel = "document.querySelector('#weapons').shadowRoot";
            await until(page, 'perf.flying()', 'Craft');
            await page.run(`{const r=${panel},fields=[...r.querySelectorAll('[type=number]')];[760,3504,160,600,3504,90].forEach((v,i)=>{fields[i].value=v});fields[5].dispatchEvent(new Event('change'))}`);
            await until(page, `/Ruin/.test(${panel}.querySelector('output').textContent)`, 'The shot');
            const seek = end => page.run(`{const clock=${panel}.querySelector('[type=range]');clock.value=${end ? 'clock.max' : 0};clock.dispatchEvent(new Event('input'))}`);
            await seek(true);
            await settled('scenery.damage.own.size>0', 'A hit');
            // The clock of a shot runs both ways.
            await seek(false);
            assert.equal(await look('scenery.damage.own.size'), 0);
            await seek(true);
            await settled('scenery.damage.own.size>0', 'The hit again');
            // Both buttons take the shot back too, or its clock would break the ruin again.
            for (const button of ["document.querySelector('#mend')", `${panel}.querySelector('#reset')`]) {
                await page.run(`${button}.click()`);
                assert.equal(await look('scenery.damage.hits+scenery.damage.own.size'), 0);
                assert.equal(await page.run(`${panel}.querySelector('[type=range]').valueAsNumber`), 0);
                await seek(true);
                await settled('scenery.damage.own.size>0', 'The next hit');
            }
            assert.deepEqual(page.errors, []);
        });

        await t.test('the Alien Dimension has none of it', async () => {
            await city(page, server.url, 'alien');
            await page.run("document.querySelector('#fly').click()");
            await key('keyDown', ' ', 'Space', 32);
            await key('keyUp', ' ', 'Space', 32);
            assert.deepEqual(await page.run(`[document.querySelector('#cockpit').classList.contains('armed'),document.querySelector('#mend').hidden,performance.getEntriesByType('resource').some(({name})=>/toronto|ruins/.test(name))]`), [false, true, false]);
            assert.deepEqual(page.errors, []);
        });
    } finally {
        await page.close();
        server.close();
    }
});
