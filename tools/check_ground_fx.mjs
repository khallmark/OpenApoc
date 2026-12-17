// Check the direct WebGL readback, before CSS backgrounds, labels or controls.
import {strict as assert} from 'node:assert';
import {execFileSync} from 'node:child_process';
import {readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {gunzipSync} from 'node:zlib';
import {launchBrowser, nativeFrames} from './pixel_driver.mjs';

const [, , root, file, executable, chrome, output] = process.argv;
if (!chrome) throw Error('usage: node tools/check_ground_fx.mjs ground/ full-02.bin OpenApoc_Explorer chrome-headless-shell [output-dir]');
const width = 1280, height = 610, bytes = width * height * 4;
const camera = {yaw: Math.PI/4, pitch: Math.PI/6, zoom: 1.2960000000000003,
    x: -443.23200000000026, y: 252.71999989085535, level: 2, solo: false, walls: true, mode: 'model'};
const times = [.62, 3.73, 8.72, 10.55, 15.45, 21.25, 27.5, .62];
const input = (seed, samples) => [0, camera.level, seed, width, height, camera.yaw,
    camera.pitch, camera.zoom, camera.x, camera.y, ...samples].join(' ')+'\n';
const browser = await launchBrowser(chrome, 1);
try {
    const page = await browser.newPage();
    await page.setViewport({width, height});
    await page.setRequestInterception(true);
    page.on('request', request => {
        const name = new URL(request.url()).pathname.slice(1);
        if (!name) return request.respond({contentType:'text/html', body:
            '<style>body{margin:0}canvas{width:100%;height:100%}</style><canvas></canvas>'});
        if (name === 'map') return request.respond({body:gunzipSync(readFileSync(file))});
        if (!/^\w+\.js$/.test(name)) return request.abort();
        return request.respond({contentType:'text/javascript', body:readFileSync(join(root,name))});
    });
    await page.goto('https://ground.test/');
    await page.evaluate(async camera => {
        const {decode} = await import('./decode.js');
        const {renderer} = await import('./renderer.js');
        const {stage,sample} = await import('./battle.js');
        const data = decode(await (await fetch('map')).arrayBuffer());
        const canvas = document.querySelector('canvas'), gpu = renderer(canvas);
        gpu.setAtlas(data);
        gpu.setMap(data.views[0]);
        const gl = canvas.getContext('webgl2');
        const timeline = seed => stage(data.views[0], {atlas:data.atlas, level:camera.level, seed});
        const at = (scene,t) => sample(scene,t,[-1e9,camera.level*20+6]);
        window.counts = (seed,times) => {
            const scene = timeline(seed);
            return times.map(t => {
                const f = at(scene,t);
                return [+scene.duration.toFixed(6),f.sprites.length,f.beams.length,f.boxes.length,
                    f.lights.length,f.scorch.length,...[...f.removed].sort((a,b)=>a-b)];
            });
        };
        const scene = timeline(7);
        window.frame = t => {
            const fx = at(scene,t);
            gpu.hide(fx.removed);
            gpu.draw({...camera,fx,x:camera.x+fx.shake*6*Math.sin(t*90*1.7),
                y:camera.y+fx.shake*5*Math.cos(t*90*2.3)});
            const {width:w,height:h} = canvas;
            const pixels = new Uint8Array(w*h*4);
            gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
            if (gl.getError() || gl.isContextLost()) throw Error('WebGL readback failed');
            let raw = '';
            for (let y=h-1;y>=0;y--) raw+=String.fromCharCode(...pixels.subarray(y*w*4,(y+1)*w*4));
            return btoa(raw);
        };
    },camera);
    const samples = [...times, ...Array.from({length:280},(_,i)=>i/10)];
    for (const seed of [7, 1, 42]) {
        const expected = await page.evaluate((s,t)=>window.counts(s,t),seed,samples);
        const actual = execFileSync(executable,['--ground-timeline',file],{input:input(seed,samples),encoding:'utf8'}).trim().split('\n');
        assert.equal(actual.length,expected.length);
        actual.forEach((line,i)=>{
            const row = line.split(' ').map(Number);
            assert.deepEqual([...row.slice(0,6),...row.slice(6).sort((a,b)=>a-b)],expected[i],`seed ${seed}, t=${samples[i]}`);
        });
        console.log(`seed ${seed}: ${samples.length} matching samples`);
    }
    const native = nativeFrames(chrome,executable,['--ground-fx',file],input(7,times),bytes*times.length);
    for (const [i,t] of times.entries()) {
        const web = Buffer.from(await page.evaluate(t=>window.frame(t),t),'base64');
        assert.equal(web.length,bytes);
        const cpp = native.subarray(i*bytes,(i+1)*bytes);
        if (output) {
            writeFileSync(join(output,`js-${t}.rgba`),web);
            writeFileSync(join(output,`cpp-${t}.rgba`),cpp);
        }
        let diff = 0;
        for (let j=0;j<bytes;j+=4) if (web.readUInt32LE(j)!==cpp.readUInt32LE(j)) diff++;
        console.log(`${t}s: ${diff} differing pixels of ${bytes/4}`);
        if (diff) process.exitCode = 1;
    }
} finally {
    await browser.close();
}
