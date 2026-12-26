import test from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {begin} from '../audit/tour.mjs';
import {launch,serve} from '../audit/browser.mjs';
import {arsenal} from '../ground/arsenal.js';
import {CRAFT} from '../playground/city.js';
import {plan} from './plan.js';

const read=file=>JSON.parse(readFileSync(new URL(file,import.meta.url)));

test('the tour visits every map at three scales, then uses every weapon and device',()=>{
    const {sets}=read('../_site/ground/catalog.json'),{scenes}=plan(read('./showcase.json'),sets);
    assert.equal(new Set(scenes.map(shot=>shot.id)).size,scenes.length);
    const fights=shot=>shot.chapter==='Battles',quiet=scenes.filter(shot=>!fights(shot)),maps=quiet.filter(shot=>shot.view==='battle');
    assert.deepEqual(maps.map(shot=>shot.map).sort(),sets.map(set=>set.id).sort());
    for(const shot of maps)assert.deepEqual(shot.camera.keys.map(key=>key.frame),['wide','battle','eye'],shot.id);
    assert.deepEqual([...new Set(quiet.filter(shot=>shot.view==='city').map(shot=>shot.map))],[1,2,3,4,5,'alien']);
    assert.ok(scenes.findIndex(fights)>scenes.findLastIndex(shot=>!fights(shot)),'battles come last');
    assert.deepEqual(scenes.flatMap(shot=>shot.arsenal??[]).map(({id})=>id).sort(),Object.keys(arsenal).sort());
    assert.deepEqual(scenes.filter(shot=>shot.craft).map(shot=>shot.craft.item).sort(),[...new Set(Object.values(CRAFT).flatMap(({weapons,devices})=>[...weapons,...devices]))].sort());
});

// The rest runs in Chromium on the built site.
const until=async(page,ready,what)=>{
    for(let i=0;i<1800;i++){
        if(await page.run(ready).catch(()=>false))return;
        await new Promise(done=>setTimeout(done,100));
    }
    throw Error(`Timed out: ${what}. ${page.errors.join(' | ')}`);
};
const press=(page,k)=>page.run(`document.body.dispatchEvent(new KeyboardEvent('keydown',{key:'${k}',bubbles:true,cancelable:true}))`).catch(()=>{});
const open=(width=800,height=450)=>launch({width,height,ratio:1});

test('a skipped map never appears, and Leave returns to the starting map',{timeout:600000},async()=>{
    const server=await serve('build/audit'),page=await open();
    try{
        // A reader from the Alien Dimension carries its camera and the city's.
        await page.go(`${server.url}/_site/ground/?mode=mesh&map=alien&city=3&view=700,800,40,.5,.6,2&cityView=900,1000,30,.4,.5,3#43/plan0/2`);
        await until(page,`!!window.groundFx && document.querySelector('#tileset')?.value==='43SLEEP' && !document.querySelector('#demo').hidden && document.querySelector('#message').hidden`,'the first map');
        await page.run('groundFx.focus([600,500,30],2)');
        const place=`(({yaw,pitch,x,y,zoom,level,mode})=>({yaw,pitch,x,y,zoom,level,mode,map:document.querySelector('#tileset').value}))(groundFx.camera)`;
        const start=await page.run(place);
        const links=`['alien','city'].map(name=>{const {hash,searchParams:p}=new URL(destinations[name].href);return [p.get('map'),p.get('view'),hash].join(' ')})`;
        const ways=await page.run(links);
        assert.deepEqual(ways,['alien 700,800,40,.5,.6,2 #s4','3 900,1000,30,.4,.5,3 ']);

        // The tour opens in the City, and Leave comes all the way back.
        await page.run("document.querySelector('#demo').click()").catch(()=>{});
        await until(page,`window.tour?.player.scene.id==='novice-city' && tour.player.ready`,'the City');
        await press(page,'Escape');
        await until(page,`location.pathname.endsWith('/ground/') && !!window.groundFx && !new URLSearchParams(location.search).has('tour') && sessionStorage.length===0 && document.querySelector('#message').hidden`,'the way back');
        assert.deepEqual(await page.run(links),ways,'both maps keep their cameras');
        const end=await page.run(place);
        for(const key of ['map','level','mode'])assert.equal(end[key],start[key],key);
        for(const key of ['yaw','pitch','x','y','zoom'])assert.ok(Math.abs(end[key]-start[key])<.01,`${key}: ${end[key]} and ${start[key]}`);

        // Skip away from a map while it is still on its way.
        await begin(page,server.url,{shot:'43sleep',query:'mode=mesh'});
        await page.run(`(()=>{
            const real=window.fetch;window.shown=new Set();window.held=0;
            window.fetch=async(...args)=>{
                const answer=await real(...args);
                if(/41(FOOD\\.gz|\\.bin)$/.test(args[0])){held++;await new Promise(done=>window.release=done)}
                return answer;
            };
            const watch=()=>{shown.add(document.querySelector('#name').textContent);requestAnimationFrame(watch)};watch();
        })()`);
        await press(page,'ArrowRight');
        await until(page,'held>0','the slow map');
        assert.equal(await page.run('tour.player.ready'),false,'the clock waits for the map');
        assert.equal(await page.run('tour.player.tick'),0);
        await press(page,'ArrowRight');
        await until(page,`tour.player.scene.id==='45farm' && tour.player.ready`,'the next map');
        await page.run('release()');
        await new Promise(done=>setTimeout(done,1500));
        const now=await page.run(`({map:document.querySelector('#tileset').value,shown:[...shown],shot:tour.player.scene.id,mode:groundFx.camera.mode})`);
        assert.deepEqual([now.map,now.shot,now.mode],['45FARM','45farm',start.mode]);
        assert.equal(now.shown.length,2,`only the first and last maps were shown: ${now.shown}`);
        assert.deepEqual(page.errors,[]);
    }finally{await page.close();server.close()}
});

test('a paused shot stays framed when the window changes size',{timeout:600000},async()=>{
    const server=await serve('build/audit'),page=await open();
    try{
        await begin(page,server.url,{shot:'02police',query:'mode=mesh'});
        await page.run('tour.pause()');
        await page.send('Emulation.setDeviceMetricsOverride',{width:800,height:620,deviceScaleFactor:1,mobile:false});
        await until(page,'innerHeight===620','the new size');
        const [now,want]=await page.run(`new Promise(done=>requestAnimationFrame(()=>requestAnimationFrame(()=>{
            const {yaw,pitch,x,y,zoom}=groundFx.camera;
            done([[yaw,pitch,x,y,zoom],tour.camera(tour.player.scene,tour.player.tick)]);
        })))`);
        now.forEach((value,i)=>assert.ok(Math.abs(value-want[i])<1e-6,`${now} and ${want}`));
        assert.deepEqual(page.errors,[]);
    }finally{await page.close();server.close()}
});

test('an explosion looks the same after seeking back and playing it again',{timeout:600000},async()=>{
    const server=await serve('build/audit'),page=await open(400,260);
    try{
        await begin(page,server.url,{shot:'purifier',query:'mode=mesh'});
        const seen=await page.run(`(async()=>{
            const {player}=tour,{ticks}=player.scene,second=tour.tour.ticksPerSecond;
            // The renderer works out its effects on the frame after a seek.
            const drawn=()=>new Promise(done=>requestAnimationFrame(()=>requestAnimationFrame(done)));
            const step=seconds=>{player.playing=true;tour.advance(seconds);player.playing=false};
            const read=async()=>{
                await drawn();
                const {fx}=groundFx.camera;
                return {state:JSON.stringify(tour.state()),effects:['units','sprites','beams','boxes','items','lights'].map(kind=>fx[kind].length).join(),actors:fx.units.length,removed:[...fx.removed].join()};
            };
            const run=async()=>{
                const at=[await read()];
                while(player.tick+second<ticks){for(let i=0;i<10;i++)step(.1);at.push(await read())}
                return at;
            };
            tour.pause();player.tick=0;step(0);
            const first=await run();
            player.tick=0;step(0);
            return {first,again:await run()};
        })()`);
        const broken=seen.first.map(({removed})=>removed&&removed.split(',').length||0);
        assert.ok(seen.first.length>=6);
        assert.ok(Math.max(...broken)>broken[0]+100,`the floor falls: ${broken}`);
        assert.ok(new Set(seen.first.map(({effects})=>effects)).size>3,'the effects change');
        assert.deepEqual(seen.again,seen.first);
        assert.equal(new Set(seen.first.map(({actors})=>actors)).size,1,'nobody is added twice');
        assert.deepEqual(page.errors,[]);
    }finally{await page.close();server.close()}
});

test('battles are skipped when the model library is missing',{timeout:600000},async()=>{
    const server=await serve('build/audit'),page=await open(400,260);
    try{
        await page.send('Network.enable');
        await page.send('Network.setBlockedURLs',{urls:['*/models/glb/*']});
        // Every shot from here on is a battle: one on a battle map, one in the City.
        assert.equal(await begin(page,server.url,{shot:'assault-ship',query:'mode=mesh'}),'end');
        assert.match(await page.run(`document.querySelector('#tourNote').textContent`),/Novice.*craft could not be loaded/);
    }finally{await page.close();server.close()}
});

test('the City battle draws from its first frame to the crash',{timeout:600000},async()=>{
    const server=await serve('build/audit'),page=await open(400,260);
    try{
        await begin(page,server.url,{shot:'city-battle',query:'mode=mesh'});
        // The start, the fight and the falling building, one drawn frame each.
        for(const part of [0,.5,.9])await page.run(`tour.pause();tour.player.tick=${part}*tour.player.scene.ticks;tour.advance(0);new Promise(done=>requestAnimationFrame(()=>requestAnimationFrame(done)))`);
        assert.deepEqual(page.errors,[]);
    }finally{await page.close();server.close()}
});
