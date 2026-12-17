// Check the direct WebGL readback, before CSS backgrounds, labels or controls.
import { strict as assert } from 'node:assert';
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { gunzipSync } from 'node:zlib';
import { launchBrowser, nativeFrames } from './pixel_driver.mjs';

const [, , root, file, executable, chrome, output] = process.argv;
if (!chrome)
    throw Error(
        'usage: node tools/check_ground_fx.mjs ground/ full-{02,15,19,27,53}.bin OpenApoc_Explorer chrome-headless-shell [output-dir]',
    );
const map = gunzipSync(readFileSync(file));
const { set } = JSON.parse(map.subarray(-map.readUInt32LE(12)));
const armour = existsSync(join(dirname(file), 'armour.bin'));
let cases =
    set.id === '27CONSTR'
        ? [1, 0.75].map((scale) => {
              // Same world point and clock through a floor switch, without HUD or camera shake.
              const yaw = Math.PI / 4,
                  pitch = 0.85,
                  zoom = 2.6 * scale;
              return {
                  key: 'plan0',
                  seed: 7,
                  yaw,
                  pitch,
                  zoom,
                  x: -1512 * zoom,
                  y: -13 * 2.30940108 * Math.cos(pitch) * zoom,
                  level: 3,
                  solo: false,
                  width: 512 * scale,
                  height: 360 * scale,
                  frames: [
                      [0, 3],
                      [0.62, 3],
                      [0.62, 2],
                      [0.62, 3],
                      [20.85, 3],
                      [20.85, 2],
                      [20.85, 3],
                  ],
              };
          })
        : [
              {
                  key: 'plan0',
                  seed: 7,
                  yaw: 1.31,
                  pitch: 0.68,
                  zoom: 2.15,
                  x: -483.09246498105216,
                  y: 836.4267767912447,
                  solo: false,
                  frames: [3.59, 3.739, 3.74, 3.79, 4.24, 3.59].map((t) => [t, 2]),
              },
              {
                  key: '13',
                  seed: 8,
                  yaw: Math.PI / 4,
                  pitch: 0.65,
                  zoom: 1.82,
                  x: -40.04,
                  y: -67.47976456752336,
                  solo: true,
                  frames: [
                      [17.94, 2],
                      [18.261, 2],
                      [18.262, 2],
                      [18.39, 2],
                      [19.59, 2],
                      [19.64, 1],
                      [17.94, 2],
                  ],
              },
          ];
if (set.id === '15ACPOSH') {
    // Stage at street level, then reveal the glass above the same actors and rewind.
    const yaw = 175 * Math.PI / 180, pitch = 7 * Math.PI / 180, zoom = 1.7;
    const v = (21.5 - 12.5) * 24 * Math.SQRT2, z = (1.34 - 2) * 20 * 2.30940108;
    cases = [{
        key: '01', level: 1, seed: 23, width: 640, height: 400, solo: false,
        yaw, pitch, zoom, ambient: 700,
        x: zoom * v * Math.cos(yaw),
        y: zoom * (z * Math.cos(pitch) - v * Math.sin(yaw) * Math.sin(pitch)),
        frames: [[0, 1], [0, 2], [0.62, 2], [0.62, 1], [0, 2]],
    }];
}
if (set.id === '19SEWAGE' || set.id === '53UFO3') {
    // The walkway drops immediately. On the crash site a prop outlasts the floor by 3.27s.
    const ufo = set.id === '53UFO3';
    const level = ufo ? 2 : 3;
    const loss = ufo ? 20.89989940895808 : 20.89642721574538;
    const times = ufo
        ? [17.62, 17.64, 20.89, loss, loss + 0.2, loss + 0.35]
        : [0, 10, 15, 21].map((i) => loss - 0.38 + i * 0.04);
    const frames = times.map((t) => [t, level]);
    frames.push([27.9, 1], [27.9, level], frames[0]);
    cases = [{
        key: 'plan0', level, frames, solo: false, walls: false, spill: 0,
        seed: ufo ? 42 : 7,
        yaw: (ufo ? 317 : 305) * Math.PI / 180,
        pitch: ufo ? 0.43 : 0.33,
        zoom: ufo ? 3.1 : 2.45,
        x: ufo ? 0.7075694444739042 : -3999.0303140363353,
        y: ufo ? -2172.4133900272896 : -420.9706875564099,
        profile: ufo ? 'ufo' : 'interior',
        ambient: ufo ? -1 : 2000,
    }];
}
if (armour && set.id === '02POLICE') {
    cases.push({
        key: 'plan0',
        seed: 7,
        yaw: 0.85,
        pitch: 0.82,
        zoom: 2.55,
        x: -854.6323890826349,
        y: 1166.0648082624843,
        solo: true,
        walls: false,
        frames: [3.39, 3.69, 3.74, 3.79, 3.99, 4.24, 3.74, 3.39].map((t) => [t, 2]),
    });
}
const browser = await launchBrowser(chrome, 1);
try {
    const page = await browser.newPage();
    await page.setRequestInterception(true);
    page.on('request', (request) => {
        const name = new URL(request.url()).pathname.slice(1);
        if (!name)
            return request.respond({
                contentType: 'text/html',
                body: '<style>body{margin:0}canvas{width:100%;height:100%}</style><canvas></canvas>',
            });
        if (name === 'map') return request.respond({ body: map });
        if (armour && /^characters\/[\w.]+\.js$/.test(name))
            return request.respond({ contentType: 'text/javascript', body: readFileSync(join(root, '..', name)) });
        if (!/^\w+\.js$/.test(name)) return request.abort();
        return request.respond({ contentType: 'text/javascript', body: readFileSync(join(root, name)) });
    });
    await page.goto('https://ground.test/');
    await page.addScriptTag({ path: join(root, '..', 'study.js') });
    await page.evaluate(async (armour) => {
        window.touchGPU = true;
        const { decode } = await import('./decode.js');
        const { renderer } = await import('./renderer.js');
        const { stage, sample } = await import('./battle.js');
        const data = decode(await (await fetch('map')).arrayBuffer());
        const canvas = document.querySelector('canvas'),
            gpu = renderer(canvas);
        gpu.setAtlas(data);
        if (armour) gpu.setRoster((await import('./characters/ground.js')).createGroundCharacter);
        const gl = canvas.getContext('webgl2');
        let scene, camera;
        window.selectScene = (settings) => {
            camera = settings;
            const index = data.views.findIndex((v) => v.key === camera.key);
            gpu.setMap(data.views[index]);
            scene = stage(data.views[index], {
                atlas: data.atlas, vertices: data.vertices, level: camera.level, seed: camera.seed,
            });
            return index;
        };
        const at = (t, level) => sample(scene, t, [camera.solo ? (level - 1) * 20 : -Infinity, level * 20]);
        window.counts = (samples) => {
            return samples.map(([t, level]) => {
                const f = at(t, level);
                return [
                    +scene.duration.toFixed(6),
                    f.sprites.length,
                    f.beams.length,
                    f.boxes.length,
                    f.lights.length,
                    f.scorch.length,
                    ...[...f.removed].sort((a, b) => a - b),
                ];
            });
        };
        window.frame = ([t, level]) => {
            gpu.draw(
                {
                    ...camera,
                    level,
                    fx: at(t, level),
                    walls: camera.walls ?? true,
                    mode: 'model',
                    lit: true,
                    profile: camera.profile ?? 'interior',
                    spill: camera.spill ?? 1,
                    glow: 1,
                    pass: 0,
                    rain: false,
                    storm: false,
                },
                camera.ambient < 0 ? null : camera.ambient ?? t * 1000,
            );
            const { width: w, height: h } = canvas;
            const pixels = new Uint8Array(w * h * 4);
            gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
            if (gl.getError() || gl.isContextLost()) throw Error('WebGL readback failed');
            let raw = '';
            for (let y = h - 1; y >= 0; y--)
                raw += String.fromCharCode(...pixels.subarray(y * w * 4, (y + 1) * w * 4));
            return btoa(raw);
        };
    }, armour);
    for (const camera of cases) {
        const { seed, frames, level = 2, width = 768, height = 432 } = camera;
        const bytes = width * height * 4;
        await page.setViewport({ width, height });
        const index = await page.evaluate((c) => window.selectScene(c), { ...camera, level });
        const input = (samples) =>
            [
                index,
                level,
                seed,
                width,
                height,
                camera.yaw,
                camera.pitch,
                camera.zoom,
                camera.x,
                camera.y,
                +camera.solo,
                +(camera.walls ?? true),
                camera.spill ?? 1,
                ...samples.flatMap(([t, cut]) => [t, cut, camera.ambient ?? t * 1000]),
            ].join(' ') + '\n';
        const samples = [...frames, ...Array.from({ length: 280 }, (_, i) => [i / 10, level])];
        const expected = await page.evaluate((t) => window.counts(t), samples);
        const actual = execFileSync(executable, ['--ground-timeline', file], {
            input: input(samples),
            encoding: 'utf8',
        })
            .trim()
            .split('\n');
        assert.equal(actual.length, expected.length);
        actual.forEach((line, i) => {
            const row = line.split(' ').map(Number);
            assert.deepEqual(
                [...row.slice(0, 6), ...row.slice(6).sort((a, b) => a - b)],
                expected[i],
                `seed ${seed}, t=${samples[i]}`,
            );
        });
        console.log(`seed ${seed}: ${samples.length} matching samples`);
        const native = nativeFrames(
            chrome,
            executable,
            ['--ground-fx', file],
            input(frames),
            bytes * frames.length,
        );
        for (const [i, [t, floor]] of frames.entries()) {
            const web = Buffer.from(await page.evaluate((t) => window.frame(t), frames[i]), 'base64');
            assert.equal(web.length, bytes);
            const cpp = native.subarray(i * bytes, (i + 1) * bytes);
            if (output) {
                const label = camera.walls === false ? 'squad' : camera.key;
                const name = `${set.id}-${width}x${height}-${label}-${i}-${t}-floor${floor}`;
                writeFileSync(join(output, `js-${name}.rgba`), web);
                writeFileSync(join(output, `cpp-${name}.rgba`), cpp);
            }
            let diff = 0;
            for (let j = 0; j < bytes; j += 4) if (web.readUInt32LE(j) !== cpp.readUInt32LE(j)) diff++;
            console.log(`${width}x${height} ${t}s floor ${floor}: ${diff} differing pixels of ${bytes / 4}`);
            if (diff) process.exitCode = 1;
        }
    }
} finally {
    await browser.close();
}
