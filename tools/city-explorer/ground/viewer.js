import {decode} from './decode.js?v=2';
import {renderer, rigs} from './renderer.js';
import {stage, sample, fitReleases} from './battle.js';
import {breakage, breaks, loose} from './debris.js';
import {inks, metalOf, modelsOf, propModels} from './props.js';
import {loadModels} from './library.js';
import {surfaceMap} from './surfaces.js';
import {mountGround} from '../playground/ground.js';
import {arsenal} from './arsenal.js';
let range;

const $ = id => document.getElementById(id);
const canvas = document.querySelector('canvas');
window.recoverViewer(canvas, $('message'));
const tileset = $('tileset'), layout = $('layout'), divider = $('divider');
const iso = {yaw: Math.PI/4, pitch: Math.PI/6};
// City and Ground name the same pictures differently.
const styles = {model: 'upscale', mesh: 'mesh', classic: 'sprites', compare: 'compare'};
const chosen = new URLSearchParams(location.search);
const camera = {...iso, mode: 'model', walls: chosen.get('walls') !== '0', solo: chosen.get('solo') === '1', split: .5};
const clamp = (v, min, max) => Math.max(min, Math.min(max, v));
const fight = {timeline: null, time: 0, playing: false, start: 0, seed: 7};
const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
let look = 'vanilla';
// False until the model library has loaded, undefined if it could not.
let units = false;
let gpu, catalog, model, pack, map, prepared, props, request, frame, fitZoom, pulse, checkFrame, configure, liftView, pieces;

reducedMotion.onchange = draw;
function draw() {
    if (!map || frame) return;
    clearTimeout(pulse);
    cancelAnimationFrame(checkFrame);
    frame = requestAnimationFrame(now => {
        const time = window.sceneTime(now);
        frame = null;
        range?.refresh();
        // The shot's own light, then that of fires, gas and devices.
        if (range?.active && camera.fx) camera.fx.nearby = [...range.lights, ...camera.fx.lights.filter(l => l.act)
            .map(({at, color, power, radius, size}) => ({position: at, color, intensity: power, radius, size}))].slice(0, 8);
        if (fight.playing && units) {
            // A queued frame can predate the click that resumed playback.
            fight.time = clamp((now-fight.start)/1000, fight.time, fight.timeline.duration);
            if (fight.time >= fight.timeline.duration) play(false);
        }
        if (fight.timeline) {
            const cut = [camera.solo ? (camera.level-1)*20 : -Infinity, camera.level*20];
            // Both looks play the same fight. Enhanced only draws what breaks differently.
            const {timeline} = fight, enhanced = look === 'enhanced';
            if (enhanced) fight.broken ??= breakage(map, timeline, {set: pack.set.id, atlas: prepared.atlas, metal: metalOf(pack.set.id)});
            // Without its soldiers and weapons, a fight shows only the intact map.
            camera.fx = units ? sample(enhanced ? fight.broken : timeline, fight.time, cut, units.muzzles) : null;
            if (enhanced && units) camera.fx.pieces = loose(fight.broken.pieces ?? [], fight.time, cut);
            $('clock').value = fight.time;
            $('clockText').textContent = `${fight.time.toFixed(1)} s`;
        }
        const shake = !reducedMotion.matches && camera.mode === 'model' && !camera.pass && !camera.eye && camera.fx?.shake;
        const t = fight.time*90;
        const view = shake ? {...camera, x: camera.x+shake*6*Math.sin(t*1.7), y: camera.y+shake*5*Math.cos(t*2.3)} : camera;
        const moving = gpu.draw(view, reducedMotion.matches ? null : time);
        if (!fight.timeline && units) {
            const lead = camera.mode === 'model' ? units.lead : '';
            if ($('clockText').textContent !== lead) $('clockText').textContent = lead;
        }
        $('zoom').value = `${Math.round(camera.zoom / fitZoom * 100)}%`;
        if (moving || fight.playing && units || reducedMotion.matches && $('dance').value && camera.mode === 'model') {
            if (moving === 'traced') return draw();
            // Pace the effect at 30 Hz. Back off after a slow frame
            // without permanently freezing the lift after a map load.
            checkFrame = requestAnimationFrame(next => {
                if (next-now < 30) draw();
                else pulse = setTimeout(draw, Math.min(250,(next-now)/2));
            });
        }
    });
}

function fitScale(top) {
    const [w,h,d] = map.size;
    const width = canvas.clientWidth, height = canvas.clientHeight;
    const narrow = width <= 770 && innerHeight > 500;
    const pad = narrow ? 24 : 160;
    const sx = top ? w * 24 * Math.SQRT2 : (w+h)*24;
    const sy = top ? h * 24 * Math.SQRT2 : (w+h)*12 + d*40;
    return Math.max(.02, Math.min((width-pad)/sx, (height-(narrow ? 200 : 124))/sy));
}

function fit(top = false) {
    if (!map) return;
    liftView = false;
    fitZoom = fitScale(top);
    const view = top ? {yaw: Math.PI/2, pitch: Math.PI/2} : iso;
    Object.assign(camera, view, {zoom: fitZoom, x: 0, y: -22, eye: 0});
    draw();
}

function zoom(factor, x = 0, y = 0) {
    if (!map) return;
    // Only the tour stands at eye level. The map's own controls start from outside.
    if (camera.eye) return fit();
    liftView = false;
    const target = clamp(camera.zoom*factor, fitZoom*.4, 10);
    camera.x = x + (camera.x-x)*target/camera.zoom;
    camera.y = y + (camera.y-y)*target/camera.zoom;
    camera.zoom = target;
    draw();
}

function changeMode(mode) {
    range?.close();
    camera.mode = mode;
    const locked = mode === 'classic' || mode === 'compare';
    for (const button of $('modes').children) {
        const on = button.dataset.mode === mode;
        button.setAttribute('aria-pressed', on);
        if (on) $('display').querySelector('summary b').textContent = button.textContent;
    }
    for (const id of ['turnLeft','turnRight','top']) $(id).disabled = locked;
    divider.hidden = mode !== 'compare';
    if (camera.profile) configure?.(rigs[camera.profile], mode === 'compare');
    if (locked) orbit(iso.yaw - camera.yaw, iso.pitch);
    $('hint').textContent = matchMedia('(pointer: coarse)').matches
        ? (locked ? 'Drag to pan · Pinch to zoom' : 'Drag to rotate · Two fingers to pan and zoom')
        : (locked ? 'Drag to pan · Scroll to zoom' : 'Drag to rotate · Shift + drag to pan · Scroll to zoom');
    draw();
}

function floor(level) {
    range?.close();
    if (!map) return;
    note();
    const direction = Math.sign(level - camera.level);
    while (direction && level > 0 && level <= map.size[2] && !map.occupied.has(level)) level += direction;
    if (!map.occupied.has(level)) return;
    showLevel(level);
    $('levels').querySelector('[aria-pressed=true]').scrollIntoView({block:'nearest',inline:'nearest'});
    $('solo').setAttribute('aria-pressed', camera.solo);
    $('walls').setAttribute('aria-pressed', camera.walls);
    keepPlace();
    if ($('lineup').value) gather();
    draw();
}
function showLevel(level) {
    camera.level = level;
    for (const button of $('levels').children) {
        button.setAttribute('aria-pressed', Number(button.value) === camera.level);
        button.classList.toggle('lower', !camera.solo && Number(button.value) < camera.level);
    }
}

/** Tilesets 39 to 48 are the ten sites of the Alien Dimension, in order. */
const siteOf = set => set.group === 'Alien buildings' ? Number(set.id.slice(0,2))-39 : -1;
function keepPlace() {
    const place = `#${pack.set.id.slice(0,2)}/${layout.value}/${camera.level}`;
    remember(chosen, 'solo', camera.solo ? '1' : '0', '0');
    remember(chosen, 'walls', camera.walls ? '1' : '0', '1');
    remember(chosen, 'props', look, 'vanilla');
    window.saveStudy?.(chosen);
    const address = new URL(location.href);
    address.search = chosen;
    address.hash = place+(look==='enhanced' ? '/enhanced' : '');
    history.replaceState(history.state, '', address);
    // The props stay as they are on this page, so a link must not bring back older ones.
    destinations.battlescape.hash = place;
    // From an alien building, the map opens on the site it belongs to.
    if (destinations.alien) destinations.alien.hash = siteOf(pack.set) < 0 ? '' : `s${siteOf(pack.set)}`;
    share();
}
// Every link carries the settings. The one that stays on this page must match
// its address up to the #, or it would load it again.
function share() {
    for (const [place, link] of Object.entries(destinations)) {
        const target = new URL(link.href);
        target.search = location.search;
        if (place === 'city' || place === 'alien') toMap(target, place === 'alien');
        // Leaving for the City or Models ends a tour.
        if (!target.pathname.endsWith('/ground/')) target.searchParams.delete('tour');
        link.href = target;
    }
}
function listMaps() {
    const {sets} = catalog;
    tileset.replaceChildren(...[...new Set(sets.map(s => s.group))].map(label => {
        const group = document.createElement('optgroup');
        group.label = label;
        group.append(...sets.filter(s => s.group === label).map(set => new Option(`${set.id.slice(0,2)} · ${set.title}`, set.id)));
        return group;
    }));
}
/** Open the map in the address: tileset, layout, floor and props. */
async function visit() {
    const [id, choice, level, props] = location.hash.slice(1).split('/');
    const set = catalog.sets.find(s => s.id.slice(0,2) === id) ?? catalog.sets.find(s => s.id === '02POLICE');
    tileset.value = set.id;
    if (props === 'enhanced') chooseLook(props);
    // Without a link, open on the police lift close-up from the city study.
    const lift = !location.hash || location.hash.startsWith('#02/13/');
    await load(lift ? '13' : choice, lift ? Number(level) || 1 : Number(level));
    if (tileset.value !== set.id || pack?.set !== set) return;
    liftView = lift;
    if (lift) closeUp();
}

// Lighting follows the setting: the X-COM base is underground, tilesets
// 39-48 are in the alien dimension and 51-58 are crash sites in the city.
// Only the park and the slum streets are open to the sky. Every other
// human building is inside a megastructure, even where the map cuts off
// the floors above.
function climate(id) {
    const n = Number(id.slice(0,2));
    return n === 37 ? 'base' : n >= 39 && n <= 48 ? 'alien' : n >= 51 ? 'ufo' : n === 11 || n === 28 ? 'city' : 'interior';
}

// Enhanced changes the props' meshes and names what walls and floors are made
// of. The camera, the floor and a running firefight all carry over.
function dress() {
    props[look] ??= propModels(prepared, look);
    const {vertices, coat, coats} = props[look];
    gpu.setAtlas({...prepared, vertices, coat, coats, surfaces: look === 'enhanced' ? surfaceMap(prepared) : null});
    if (look === 'enhanced') fetchProps(prepared);
    if (look === 'enhanced' && (breaks(prepared.set.id) || metalOf(prepared.set.id).size)) pieces ??= fetchPieces();
}
// Library models arrive after the map. Their places stay empty until then, and
// when one cannot be loaded the page says so.
async function fetchProps(wanted) {
    const {added, failed} = await loadModels(modelsOf(wanted.set.id), inks);
    if (prepared !== wanted) return;
    if (added) { delete props.enhanced; fight.broken = null; } // Robots break in their models' colors.
    if (look !== 'enhanced') return;
    if (failed.length) error(Error(`Could not load ${failed.length} prop model${failed.length === 1 ? '' : 's'}, so ${failed.length === 1 ? 'its place is' : 'their places are'} empty. Reload to try again.`));
    if (!added) return;
    dress();
    if (map) gpu.setMap(props[look].scene(map));
    draw();
}
// What Enhanced breaks into, for the tilesets that need it. A fight without the
// file shows its holes, but nothing lies in them.
async function fetchPieces() {
    try {
        gpu.setPieces(await (await import('./pieces.js')).openPieces());
        draw();
    } catch (e) {
        console.error('The broken pieces could not be loaded.', e);
        note('Broken pieces could not be loaded. Reload the page to try again.');
    }
}
// The ball of shields and cloaks. Without it a fight plays, but they are not seen.
async function fetchShell() {
    try {
        gpu.setShell(await (await import('./pieces.js')).openShell());
        draw();
    } catch (e) {
        console.error('Shields could not be loaded.', e);
        note('Shields could not be loaded. Reload the page to try again.');
    }
}
function chooseLook(name) {
    if (name === look) return;
    look = name;
    for (const button of $('looks').children) button.setAttribute('aria-pressed', button.dataset.look === look);
    if (!map) return;
    $('message').hidden = true;
    dress();
    gpu.setMap(props[look].scene(map));
    keepPlace();
    draw();
}

function showLayout(level) {
    liftView = false;
    const view = pack.views[layout.selectedIndex];
    map = model ? model.scene(pack, view.key) : view;
    gpu.setMap(props[look].scene(map));
    clearFight();
    const [w,h,d] = map.size;
    $('dimensions').textContent = `${view.label} · ${w} × ${h} × ${d} tiles`;
    $('levels').replaceChildren();
    map.occupied = new Set(map.batches.map(b => b.z + 1));
    for (let i = d; i >= 1; i--) {
        const button = document.createElement('button');
        button.value = button.textContent = i;
        button.disabled = !map.occupied.has(i);
        button.title = button.disabled ? 'Empty floor' : `View through floor ${i}`;
        button.onclick = () => floor(i);
        $('levels').append(button);
    }
    floor(map.occupied.has(level) ? level : view.floor ?? Math.max(...map.occupied));
    fit();
}

function error(e) {
    $('message').hidden = false;
    $('message').textContent = e.message;
    console.error(e);
}

async function load(choice,level) {
    request?.abort();
    request = new AbortController();
    const {signal} = request;
    const set = catalog.sets.find(s => s.id === tileset.value);
    $('message').textContent = `Loading ${set.title}…`;
    $('message').hidden = false;
    layout.disabled = true;
    try {
        const response = await fetch(model ? `${set.id}.gz` : set.file, {signal});
        if (!response.ok) throw Error(`Could not load ${set.title}. Choose another map or reload.`);
        const body = new Response(response.body.pipeThrough(new DecompressionStream('gzip')));
        const next = model ? await body.json() : decode(await body.arrayBuffer());
        if (signal.aborted) return;
        if (model) {
            next.set = set;
            next.views = model.choices(next);
        }
        prepared = model ? model.prepare(next, catalog.palette) : next;
        props = {};
        dress();
        pack = next;
        camera.profile = climate(set.id);
        configure?.(rigs[camera.profile], camera.mode === 'compare');
        $('name').textContent = set.title;
        document.title = `${set.title} · ${destinations.battlescape.textContent}`;
        $('source').textContent = `${set.group} · ${set.id} · ${set.count} sector${set.count === 1 ? '' : 's'}`;
        layout.replaceChildren();
        const group = document.createElement('optgroup');
        group.label = 'Sector previews';
        for (const {key,title} of pack.views) {
            const parent = key.startsWith('plan') ? layout : group;
            parent.append(new Option(title, key));
        }
        if (group.childElementCount) layout.append(group);
        if (pack.views.some(v=>v.key===choice)) layout.value = choice;
        layout.disabled = layout.options.length === 1;
        showLayout(level);
        $('message').hidden = true;
    } catch (e) {
        if (!signal.aborted) error(e);
    }
}

function step(delta) {
    tileset.selectedIndex = (tileset.selectedIndex + delta + tileset.length) % tileset.length;
    load();
}
// Pivot around the selected room in closeups, and the whole map at fit.
function orbit(delta, pitch = camera.pitch) {
    if (!map) return;
    if (camera.eye) return fit();
    if (delta || pitch !== camera.pitch) liftView = false;
    const {x, y} = camera;
    const focus = clamp(camera.zoom/fitZoom-1, 0, 1);
    const height = (camera.level-.5-map.size[2]/2)*20*2.30940108*camera.zoom*focus;
    const depth = (y+22-height*Math.cos(camera.pitch)) / Math.sin(camera.pitch);
    camera.x = x*Math.cos(delta) + depth*Math.sin(delta);
    camera.y = (depth*Math.cos(delta) - x*Math.sin(delta))*Math.sin(pitch) + height*Math.cos(pitch) - 22;
    camera.yaw += delta;
    camera.pitch = pitch;
    draw();
}
function note(text = '') {
    const failed = !text && units === undefined;
    if (fight.timeline && units === false) text ||= 'Loading soldiers and weapons…';
    if (failed) text = 'The models could not be loaded. ';
    $('battleNote').textContent = text;
    $('battleNote').hidden = !text;
    if (!failed) return;
    const button = document.createElement('button');
    button.textContent = 'Try again';
    button.onclick = openLibrary;
    $('battleNote').append(button);
}
// The map does not need the model library. A fight waits for it, also after a
// failed load.
async function openLibrary() {
    gpu.setUnits(units = false);
    note();
    try {
        const {openUnits} = await import('./units.js');
        units = await openUnits(canvas.getContext('webgl2'), () => { range.retry(); draw(); });
        if (fight.timeline) fitReleases(fight.timeline, units.muzzles);
        const {routines} = await import('../models/dances.js');
        for (const [id, title] of routines) $('dance').add(new Option(title, id));
        $('lineup').hidden = false;
        fetchShell();
    } catch (e) {
        console.warn('No fights: the model library could not be loaded.', e);
        units = undefined;
    }
    // Never undefined, which would bring in the renderer's own figures.
    gpu.setUnits(units ?? false);
    range.retry();
    note();
    // Start the clock of a fight that waited.
    if (fight.playing) play(true);
    else draw();
}
// Stand the line-up on this floor, near the middle of the view.
async function gather(show) {
    const here = map, {level, yaw, pitch} = camera, side = -camera.x/camera.zoom;
    const depth = ((level-1-map.size[2]/2)*20*2.30940108*Math.cos(pitch) - camera.y/camera.zoom)/Math.sin(pitch);
    const near = [map.size[0]*12+(depth*Math.cos(yaw)+side*Math.sin(yaw))/Math.SQRT2,
                  map.size[1]*12+(depth*Math.sin(yaw)-side*Math.cos(yaw))/Math.SQRT2];
    if (show) note('Loading the line-up…');
    try {
        const found = await units.gather($('lineup').value, map, level, near, chosen);
        if (!found || map !== here) return;
        const {missing, middle, width, height} = found;
        note(!(width > 0) ? 'No room for a line-up here. Choose another floor or layout.' : missing.length ? `No room on this floor for: ${missing.join(', ')}.` : '');
        changeDance();
        const solo = $('lineup').value === 'solo';
        if (show && width > 0) {
            focus(middle, Math.min(canvas.clientWidth*.75/width, canvas.clientHeight*(solo ? .34 : .5)/height)/Math.SQRT2/fitZoom);
            if (solo) camera.y += canvas.clientHeight*.09;
        }
        draw();
    } catch (e) {
        console.warn('The line-up could not be loaded.', e);
        lineUp('');
        note('The line-up could not be loaded. Try again.');
    }
}
function lineUp(kind, dance = $('dance').value) {
    range?.close();
    $('lineup').value = kind;
    for (const [group, id, title] of [['alien', 'finale', 'Victory finale'], ['everyone', 'battle', 'Humans vs aliens']]) {
        const option = $('dance').querySelector(`[value=${id}]`);
        if (kind === group && !option) $('dance').add(new Option(title, id));
        if (kind !== group) option?.remove();
    }
    $('dance').hidden = !kind;
    $('dance').value = kind && [...$('dance').options].some(o => o.value === dance) ? dance : '';
    if (map && (kind || chosen.has('lineup') || chosen.has('dancer'))) {
        remember(chosen, 'lineup', kind, chosen.has('dancer') ? 'solo' : '');
        remember(chosen, 'dance', $('dance').value, '');
        keepPlace();
    }
    note();
    if (units) units.dismiss();
    if (kind) gather(true);
    draw();
}
function clearFight() {
    range?.close();
    camera.fx = null;
    fight.timeline = fight.broken = null;
    note();
    fight.playing = false;
    fight.time = 0;
    $('clock').value = 0;
    $('fire').textContent = 'Fire';
    $('clock').disabled = $('replay').disabled = $('intact').disabled = true;
    $('clockText').textContent = '';
}
// Bake once per map, floor and seed; every frame after that is a lookup.
function arm() {
    range?.close();
    if (fight.timeline) return true;
    lineUp('');
    const {atlas, vertices} = prepared;
    const timeline = stage(map, {seed: fight.seed, level: camera.level, atlas, vertices});
    if (!timeline.shots.length) {
        note('No room for a firefight here. Choose another floor or layout.');
        return false;
    }
    if (units) fitReleases(timeline, units.muzzles);
    fight.timeline = timeline;
    note();
    $('clock').max = fight.timeline.duration;
    $('clock').disabled = $('replay').disabled = $('intact').disabled = false;
    return true;
}
function play(on) {
    fight.playing = on;
    fight.start = performance.now() - fight.time*1000;
    $('fire').textContent = on ? 'Pause' : fight.time && fight.time < fight.timeline.duration ? 'Resume' : 'Fire';
    if (on) draw();
}
function seek(time) {
    if (!arm()) return;
    fight.time = Math.max(0, Math.min(fight.timeline.duration, time));
    play(false);
    draw();
}
$('fire').onclick = () => {
    if (!map || !arm()) return;
    if (liftView) fit();
    if (camera.mode === 'classic') changeMode('model');
    if (fight.time >= fight.timeline.duration) fight.time = 0;
    play(!fight.playing);
};
$('replay').onclick = () => { seek(0); play(true); };
$('intact').onclick = () => { clearFight(); draw(); };
$('clock').oninput = () => seek(Number($('clock').value));
async function changeDance() {
    const name = $('dance').value;
    try {
        await units.changeDance(name);
    } catch (error) {
        if ($('dance').value !== name) return;
        console.warn(error);
        $('dance').value = '';
        await units.changeDance('');
        note('Dance unavailable. Try again.');
    }
    draw();
}
$('dance').onchange = () => {
    note();
    changeDance();
    remember(chosen, 'dance', $('dance').value, '');
    keepPlace();
};
$('lineup').onchange = () => {
    if (!map) return lineUp('');
    if ($('lineup').value) {
        clearFight();
        if (camera.mode === 'classic') changeMode('model');
    }
    lineUp($('lineup').value);
};
$('seed').onchange = () => {
    fight.seed = clamp(Math.floor(Number($('seed').value)), 1, 9999);
    $('seed').value = fight.seed;
    clearFight();
    draw();
};
// Fixed reference camera: centre a world point at a zoom relative to fit.
function focus(point, scale = 3, yaw = iso.yaw, pitch = iso.pitch) {
    liftView = false;
    Object.assign(camera, aim(point, fitZoom*scale, yaw, pitch));
    draw();
}
function aim(point, zoom, yaw, pitch) {
    const v = [(point[0]-map.size[0]*12)*Math.SQRT2, (point[1]-map.size[1]*12)*Math.SQRT2, (point[2]-map.size[2]*10)*2.30940108];
    const depth = v[0]*Math.cos(yaw)+v[1]*Math.sin(yaw);
    const sx = v[0]*Math.sin(yaw)-v[1]*Math.cos(yaw), sy = v[2]*Math.cos(pitch)-depth*Math.sin(pitch);
    return {yaw, pitch, zoom, x: -sx*zoom, y: sy*zoom};
}
// Reproducible captures: groundFx.load(seed, floor) then groundFx.seek(seconds).
window.groundFx = {
    seek,
    load: (seed = 7, level = camera.level) => { fight.seed = seed; $('seed').value = seed; floor(level); clearFight(); arm(); draw(); return fight.timeline; },
    get timeline() { return fight.timeline; },
    camera,
    look: chooseLook,
    focus
};
$('prev').onclick = () => step(-1);
$('next').onclick = () => step(1);
tileset.onchange = () => load();
layout.onchange = () => showLayout();
for (const button of $('modes').children) button.onclick = () => {
    changeMode(button.dataset.mode);
    remember(chosen, 'mode', styles[camera.mode], 'upscale');
};
for (const button of $('looks').children) button.onclick = () => chooseLook(button.dataset.look);
$('solo').onclick = () => { camera.solo = !camera.solo; floor(camera.level); };
$('walls').onclick = () => { camera.walls = !camera.walls; floor(camera.level); };
$('reset').onclick = () => fit();
$('top').onclick = () => fit(true);
$('minus').onclick = () => zoom(1/1.4);
$('plus').onclick = () => zoom(1.4);
$('turnLeft').onclick = () => orbit(-Math.PI/4);
$('turnRight').onclick = () => orbit(Math.PI/4);
// Hold the opening lift close-up until another view is chosen.
function closeUp() {
    const scale=Math.min(canvas.clientWidth/310,canvas.clientHeight/182);
    Object.assign(camera,{zoom:scale,x:-48*scale,y:-62*scale-20});
    draw();
}
new ResizeObserver(() => {
    if (!map || !canvas.clientWidth || !canvas.clientHeight) return;
    const scale = fitScale(camera.pitch === Math.PI/2);
    const ratio = scale / fitZoom;
    const fitted = camera.zoom === fitZoom && camera.x === 0 && camera.y === -22;
    fitZoom = scale;
    if (liftView) return closeUp();
    if (camera.eye) return draw();
    // Keep the default framing inset in screen pixels. Otherwise preserve the
    // world point under the canvas centre by scaling pan and zoom together.
    if (!fitted) return zoom(ratio);
    camera.zoom = scale;
    draw();
}).observe(canvas);
window.onkeydown = e => {
    // Back to the map the reader came from.
    if (e.key==='Escape') destinations[new URLSearchParams(location.search).get('map')==='alien' ? 'alien' : 'city']?.click();
    if (e.target.matches('select,input') || e.ctrlKey || e.metaKey || e.altKey || !map) return;
    const id = {q:'turnLeft',e:'turnRight',r:'reset',t:'top',w:'walls',i:'solo',f:'fire',b:'replay','+':'plus','=':'plus','-':'minus'}[e.key.toLowerCase()];
    if (id) $(id).click();
    if (e.key.toLowerCase() === 'v') chooseLook(look === 'vanilla' ? 'enhanced' : 'vanilla');
    if (e.key === 'ArrowUp' || e.key === 'ArrowDown') {
        e.preventDefault();
        floor(camera.level + (e.key === 'ArrowUp' ? 1 : -1));
    }
};

const pointers = new Map();
canvas.oncontextmenu = e => e.preventDefault();
canvas.onwheel = e => {
    e.preventDefault();
    zoom(Math.exp(-clamp(e.deltaY, -150, 150)*.002), e.offsetX-canvas.clientWidth/2, e.offsetY-canvas.clientHeight/2);
};
canvas.onpointerdown = e => {
    liftView = false;
    if (camera.eye) fit();
    canvas.setPointerCapture(e.pointerId);
    pointers.set(e.pointerId, e);
};
canvas.onlostpointercapture = e => pointers.delete(e.pointerId);
canvas.onpointermove = e => {
    const prev = pointers.get(e.pointerId);
    if (!prev) return;
    const dx = e.clientX-prev.clientX, dy = e.clientY-prev.clientY;
    pointers.set(e.pointerId, e);
    if (pointers.size === 2) {
        const other = [...pointers.values()].find(p => p !== e);
        const distance = p => Math.hypot(other.clientX-p.clientX, other.clientY-p.clientY);
        zoom(distance(e)/Math.max(1,distance(prev)), (other.offsetX+prev.offsetX-canvas.clientWidth)/2,
             (other.offsetY+prev.offsetY-canvas.clientHeight)/2);
        camera.x += dx/2;
        camera.y += dy/2;
    } else if (e.shiftKey || e.buttons !== 1 || $('top').disabled) {
        camera.x += dx;
        camera.y += dy;
    } else {
        orbit(dx*.008, clamp(camera.pitch+dy*.006, .05, Math.PI/2));
    }
    draw();
};
divider.onpointerdown = e => divider.setPointerCapture(e.pointerId);
divider.onpointermove = e => {
    if (!divider.hasPointerCapture(e.pointerId)) return;
    camera.split = clamp(e.clientX/canvas.clientWidth, .08, .92);
    divider.style.left = `${camera.split*100}%`;
    draw();
};

try {
    // The address keeps the city's camera for the way back.
    share();
    for (const link of Object.values(destinations)) link.addEventListener('click', () => { if (pack) keepPlace(); });
    // Without a # the browser would load this page again and forget the maps seen.
    destinations.battlescape.hash = '#02/13/1';
    gpu = renderer(canvas);
    // The Lighting button opens these. See lab.js.
    let measured = 0;
    async function openLab() {
        const lab = await import('../lab.js');
        const trial = lab.panel(['undither','mask','path'], () => draw(), () => {
            // Turn a little each time, so the whole scene is drawn, as in play.
            const gl = canvas.getContext('webgl2'), start = performance.now();
            camera.yaw += .0004*(measured++ % 2 ? -1 : 1);
            gpu.draw(camera, reducedMotion.matches ? null : start);
            gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4));
            return performance.now()-start;
        });
        try { gpu.setLab(lab.groundLab(trial.state)); }
        catch (e) { trial.remove(); throw e; }
        window.lab = {...lab, ...trial};
        if (map) draw();
        return trial;
    }
    catalog = await (await fetch('catalog.json?v=2',{cache:'no-cache'})).json();
    if (catalog.palette) model = await import('./model.js');
    else if (!catalog.full) {
        for (const button of document.querySelectorAll('[data-mode=classic], [data-mode=compare]')) button.remove();
    }
    const asked = Object.keys(styles).find(mode => styles[mode] === chosen.get('mode'));
    changeMode(document.querySelector(`[data-mode=${asked}]`) ? asked : 'model');
    if (chosen.get('props') === 'enhanced') chooseLook('enhanced');
    configure = window.study(false, (value, pass, rain, storm, day) => {
        Object.assign(camera, {lit: value != null, spill: value != null ? value/100 : 0, glow: (value ?? 100)/100, pass, rain, storm, day});
        // Only Enhanced knows what surfaces are made of.
        if (pass === 5) chooseLook('enhanced');
        draw();
    }, null, chosen, openLab);
    // Back, Forward and the link that stays on this page.
    window.onhashchange = visit;
    listMaps();
    await visit();
    range = mountGround({canvas, camera, getMap:()=>map, getUnits:()=>units, getVertices:()=>prepared.vertices, draw,
        enter:()=>{
            liftView=false;
            clearFight();
            lineUp('');
            if (camera.pass) $('passes').selectedIndex=0;
            changeMode('model');
        }});
    const figures = openLibrary();
    const solo = chosen.get('dancer');
    if (solo && /^[\w.-]+$/.test(solo)) $('lineup').add(new Option(solo, 'solo'));
    const group = chosen.get('lineup') ?? (solo ? 'solo' : '');
    if (group && [...$('lineup').options].some(o => o.value === group)) {
        await figures;
        if (units && map && camera.mode === 'model') lineUp(group, chosen.get('dance') ?? '');
    }
    // The tour's code loads on the first press, or for an address that names a shot.
    let demo;
    const openDemo = async shot => {
        demo ??= import('../tour/ground.js').then(({mountGroundTour}) => mountGroundTour({
            canvas, view: camera, params: chosen, button: $('demo'), aim, floor, fit, showLevel,
            vertices: () => prepared.vertices,
            /** Draw this moment of a battle that the tour put together. */
            moment(fx) { camera.fx = fx; draw(); },
            map: () => map, layout: () => layout.value, first: () => layout.options[0]?.value, arsenal,
            set: id => id ? catalog.sets.find(s => s.id === id) : pack?.set,
            file: set => model ? `${set.id}.gz` : set.file,
            async load(set, choice, level) {
                tileset.value = set.id;
                await load(choice, level);
            },
            look(pose) { liftView = false; Object.assign(camera, pose); draw(); },
            // Pan and zoom relative to Fit, so they hold in another window size.
            framing: () => liftView ? {lift: true} : {x: camera.x/camera.zoom, y: camera.y/camera.zoom, scale: camera.zoom/fitZoom},
            reframe({yaw, pitch, x, y, scale, lift}) {
                Object.assign(camera, {yaw, pitch, eye: 0});
                if (lift) { liftView = true; return closeUp(); }
                const zoom = fitZoom*scale;
                Object.assign(camera, {zoom, x: x*zoom, y: y*zoom});
                draw();
            },
            carry(params) { window.saveStudy(params); },
            write: () => pack && keepPlace(),
            /** The model library's soldiers and weapons, or nothing if they could not be loaded. */
            figures: () => figures.then(() => units),
            timeline: () => fight.timeline,
            /** Set up a battle on this floor, or clear it away. The viewer keeps their seed. */
            stage(seed) {
                clearFight();
                if (seed === null) return true;
                const own = fight.seed;
                fight.seed = seed;
                const room = arm();
                fight.seed = own;
                return room;
            },
            seek(time) { fight.time = Math.min(fight.timeline.duration, time); draw(); },
            sample: time => sample(fight.timeline, time, null, units.muzzles),
            clear() { range?.close(); clearFight(); lineUp(''); $('message').hidden = true; }
        }));
        try { window.tour = await demo; await window.tour.start(shot); }
        catch (e) { demo = null; console.warn('The tour is unavailable.', e); $('demo').title = 'Unavailable. Press to try again.'; }
    };
    if (destinations.models) {
        $('demo').hidden = false;
        $('demo').onclick = () => openDemo();
        if (chosen.has('tour')) openDemo(chosen.get('tour'));
    }
    if(location.search.includes('bench'))window.renderStudy=(spill,time)=>gpu.draw({...camera,spill},time);
} catch (e) { error(e); }
