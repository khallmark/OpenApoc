// Plays the Demo tour on a stepped clock and compares runs. Build _site first.
//   node audit/tour.mjs check [shot ...]         play twice, then at 30 and 10 fps,
//                                                then by day in Mesh, and compare
//   node audit/tour.mjs sheet NAME [query] [shot ...]   photograph shots into NAME
//   node audit/tour.mjs compare NAME OTHER       one page, one row per shot
import {existsSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {launch, out, serve} from './browser.mjs';

const wait = ms => new Promise(done => setTimeout(done, ms));
/** Wait until the tour stands ready on a shot, or has ended. */
async function ready(page, shot) {
    for (let i = 0; i < 1800; i++) {
        const at = await page.run(`window.tour && (tour.player.ended ? 'end' : tour.player.ready && tour.player.scene.id)`).catch(() => null);
        if (at && at !== shot) return at;
        await wait(100);
    }
    throw Error(`The tour stopped after ${shot ?? 'opening'}. ${page.errors.join(' ')}`);
}
export async function begin(page, url, {shot = 'novice-city', query = ''} = {}) {
    await page.send('Emulation.setEmulatedMedia', {features: [{name: 'prefers-reduced-motion', value: 'no-preference'}]});
    await page.go(`${url}/_site/?tour=${shot}${query && '&'+query}`);
    return ready(page);
}
/**
 * The state of a shot every tenth of a second. The steps run in one call, so
 * the page's own clock cannot add to them. `setup` runs in the page first.
 */
export function record(page, rate, setup = '') {
    return page.run(`(()=>{
        ${setup};
        const {player}=tour,rate=${rate},seen=[],{scene}=player;
        player.playing=true;player.tick=0;tour.advance(0);
        for(let n=0;;n++){
            if(n%(rate/10)===0)seen.push(JSON.stringify(tour.state()));
            if(player.tick+tour.tour.ticksPerSecond/rate>scene.ticks-1e-6)break;
            tour.advance(1/rate);
        }
        tour.pause();
        return seen;
    })()`);
}
/** Let the clock carry the tour out of its shot. */
export const cross = page => page.run('tour.player.playing=true;tour.player.tick=tour.player.scene.ticks-.001;tour.advance(.1)').catch(() => {});

/** Where two recordings of a shot differ, in words. */
export function differences(a, b) {
    const found = [];
    if (a.length !== b.length) found.push(`${a.length} and ${b.length} samples`);
    for (let i = 0; i < Math.min(a.length, b.length); i++) {
        if (a[i] === b[i]) continue;
        const [x, y] = [a[i], b[i]].map(text => JSON.parse(text));
        for (const key of new Set([...Object.keys(x), ...Object.keys(y)])) {
            if (JSON.stringify(x[key]) !== JSON.stringify(y[key])) found.push(`${key} at tick ${x.tick.toFixed(1)}`);
        }
        if (found.length > 5) break;
    }
    return found;
}

/** Record the listed shots, or the whole tour in order. */
export async function play(url, {rate = 60, query = '', shots} = {}) {
    const page = await launch({width: 800, height: 450, ratio: 1}), run = new Map();
    try {
        let at = await begin(page, url, {shot: shots?.[0], query});
        for (let i = 1; at !== 'end'; i++) {
            run.set(at, await record(page, rate));
            // The steps above draw nothing, so draw the last one to catch a broken picture.
            await page.run('new Promise(done => requestAnimationFrame(() => requestAnimationFrame(done)))');
            if (shots) {
                if (i === shots.length) break;
                at = await begin(page, url, {shot: shots[i], query});
            } else { await cross(page); at = await ready(page, at); }
        }
        if (page.errors.length) throw Error(page.errors.join('\n'));
        return run;
    } finally { await page.close(); }
}

async function check(url, shots) {
    const first = await play(url, {shots});
    let failed = false;
    for (const [name, options] of [['a second run', {}], ['30 fps', {rate: 30}], ['10 fps', {rate: 10}], ['Mesh by day', {query: 'mode=mesh&hour=13&weather=0'}]]) {
        const other = await play(url, {shots, ...options});
        const wrong = [...new Set([...first.keys(), ...other.keys()])].flatMap(id => differences(first.get(id) ?? [], other.get(id) ?? []).map(text => `  ${id}: ${text}`));
        console.log(`${name}: ${wrong.length ? 'different' : `${other.size} shots, the same`}`);
        if (wrong.length) { failed = true; console.log(wrong.join('\n')); }
    }
    if (failed) process.exitCode = 1;
}

/**
 * Three stamped photographs of the listed shots, or of the whole tour, kept in
 * build/audit/tour/NAME. On a battle map they are the whole map, the battle
 * camera and eye level. Fails if a shot is passed over or the page has an error.
 */
async function sheet(url, name, query, only) {
    const folder = join(out, 'tour', name), page = await launch({width: 960, height: 540, ratio: 1}), rows = [], wrong = [];
    mkdirSync(folder, {recursive: true});
    try {
        let at = await begin(page, url, {shot: only?.[0], query});
        const {shots} = await page.run('({shots:tour.tour.scenes.map(s=>({id:s.id,ticks:s.ticks}))})');
        for (let i = 1; at !== 'end'; i++) {
            if (only && at !== only[i-1]) wrong.push(`${only[i-1]}: passed over`);
            const {ticks} = shots.find(shot => shot.id === at), frames = [];
            for (const part of [.2, .4, .75]) {
                const tick = Math.round(ticks*part);
                // Glows and lifts pulse with the browser's frame time, so hold it still.
                await page.run(`tour.pause();
                    if(!('held' in window)){const next=requestAnimationFrame.bind(window);window.requestAnimationFrame=draw=>next(time=>draw(window.held??time))}
                    window.held=60000;tour.player.tick=${tick};tour.advance(0)`);
                await wait(2500);
                const {data} = await page.send('Page.captureScreenshot', {format: 'png'}), file = `${at}-${tick}.png`;
                writeFileSync(join(folder, file), Buffer.from(data, 'base64'));
                frames.push({file, stamp: await page.run(`['tick ${tick}',document.querySelector('#tour select').selectedOptions[0].textContent,document.querySelector('#display summary b').textContent,'time or glow '+document.querySelector('#amount').value].join(' · ')`)});
            }
            rows.push({id: at, frames});
            if (page.errors.length) wrong.push(`${at}: ${page.errors.splice(0).join(' ')}`);
            if (only) {
                if (i === only.length) break;
                at = await begin(page, url, {shot: only[i], query});
                continue;
            }
            await page.run('window.held=null');
            await cross(page);
            at = await ready(page, at);
        }
        if (!only) wrong.push(...shots.filter(shot => !rows.some(row => row.id === shot.id)).map(shot => `${shot.id}: passed over`));
        writeFileSync(join(folder, 'shots.json'), JSON.stringify({all: only ?? shots.map(shot => shot.id), rows}));
        console.log(wrong.length ? `Broken:\n  ${wrong.join('\n  ')}` : `${rows.length} shots, no errors.`, `\n${folder}`);
        if (wrong.length) process.exitCode = 1;
    } finally { await page.close(); }
}

/** A changed stamp, an empty row or a marked picture is what to look for. */
async function compare(url, a, b) {
    const read = name => ({name, ...JSON.parse(readFileSync(join(out, 'tour', name, 'shots.json')))});
    const [one, two] = [read(a), read(b)], page = await launch({width: 1500, height: 900, ratio: 1});
    try {
        await page.go(`${url}/_site/tour/showcase.json`);
        const load = run => Object.fromEntries(run.rows.map(row => [row.id, row.frames.map(f => ({...f, src: `data:image/png;base64,${readFileSync(join(out, 'tour', run.name, f.file)).toString('base64')}`}))]));
        const marked = [];
        await page.run(`document.body.innerHTML='<style>body{margin:8px;background:#15181c;color:#fff;font:12px system-ui}div{display:grid;grid-template-columns:repeat(6,1fr);gap:4px;margin-bottom:12px}h2{grid-column:1/-1;font-size:14px;margin:0}img{width:100%;display:block}.bad{outline:3px solid #f55}</style>'`);
        const [left, right] = [load(one), load(two)];
        for (const id of one.all) {
            const cells = JSON.stringify([0, 1, 2].flatMap(i => [left[id]?.[i], right[id]?.[i]]).map(f => f ?? null));
            const share = await page.run(`(async()=>{
                const cells=${cells},row=document.createElement('div'),title=document.createElement('h2'),shares=[];
                row.append(title);
                const pixels=[];
                for(const cell of cells){
                    const box=document.createElement('section');row.append(box);
                    if(!cell){box.textContent='No picture';box.className='bad';pixels.push(null);continue}
                    const img=new Image();img.src=cell.src;await img.decode();box.append(img,cell.stamp);
                    const g=new OffscreenCanvas(img.width,img.height).getContext('2d');g.drawImage(img,0,0);pixels.push(g.getImageData(0,0,img.width,img.height).data);
                }
                for(let i=0;i<6;i+=2){
                    const [a,b]=[pixels[i],pixels[i+1]];
                    let n=0;if(a&&b)for(let k=0;k<a.length;k+=4)if(Math.abs(a[k]-b[k])+Math.abs(a[k+1]-b[k+1])+Math.abs(a[k+2]-b[k+2])>24)n++;
                    const share=a&&b?n*400/a.length:100;shares.push(share);
                    if(share>.5)row.children[i+2].className='bad';
                }
                title.textContent=${JSON.stringify(id)}+' · changed '+shares.map(v=>v.toFixed(1)+'%').join(', ');
                document.body.append(row);
                return shares;
            })()`);
            if (share.some(v => v > .5)) marked.push(`${id}: ${share.map(v => v.toFixed(1)+'%').join(', ')}`);
        }
        const {data} = await page.send('Page.captureScreenshot', {format: 'jpeg', quality: 85, captureBeyondViewport: true, clip: {x: 0, y: 0, width: 1500, height: await page.run('document.body.scrollHeight+16'), scale: 1}});
        const file = join(out, 'tour', `${a}-${b}.jpg`);
        writeFileSync(file, Buffer.from(data, 'base64'));
        console.log(marked.length ? `Changed: \n  ${marked.join('\n  ')}` : 'No picture changed.', `\n${file}`);
    } finally { await page.close(); }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    if (!existsSync(new URL('../_site/index.html', import.meta.url))) throw Error('Build _site first.');
    const [task, ...rest] = process.argv.slice(2), server = await serve(out);
    try {
        if (task === 'check') await check(server.url, rest.length ? rest : undefined);
        else if (task === 'sheet' && rest[0]) {
            const [name, ...more] = rest, query = more[0]?.includes('=') ? more.shift() : '';
            await sheet(server.url, name, query, more.length ? more : undefined);
        }
        else if (task === 'compare' && rest[1]) await compare(server.url, rest[0], rest[1]);
        else throw Error('Say check, sheet NAME or compare NAME OTHER.');
    } finally { server.close(); }
}
