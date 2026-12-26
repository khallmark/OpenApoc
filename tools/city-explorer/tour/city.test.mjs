import test from 'node:test';
import assert from 'node:assert/strict';
import {serve,launch} from '../audit/browser.mjs';

// Runs in Chromium on the built site. The viewer starts on Easy, which the tour
// does not visit, and leaves from a battle map.
test('the city tour plays, pauses, skips, replays and leaves',{timeout:900000},async()=>{
    const server=await serve('build/audit'), page=await launch({width:800,height:450,ratio:1});
    const until=async(ready,what)=>{
        for (let i=0;i<1200;i++) {
            if (await page.run(ready).catch(()=>false)) return;
            await new Promise(done=>setTimeout(done,100));
        }
        throw Error(`Timed out: ${what}. ${page.errors.join(' | ')}`);
    };
    const leave=js=>page.run(js).catch(()=>{});
    const key=k=>leave(`document.body.dispatchEvent(new KeyboardEvent('keydown',{key:'${k}',bubbles:true,cancelable:true}))`);
    const shot=id=>until(`window.tour?.player.scene.id==='${id}' && new URLSearchParams(location.search).get('tour')==='${id}' && window.tour.player.ready`,id);
    const read=()=>page.run(`({tick:tour.player.tick,playing:tour.player.playing,pose:battlePose(),style:document.querySelector('#styles [aria-pressed=true]').id,hour:document.querySelector('#amount').value,rain:document.querySelector('#weather').getAttribute('aria-pressed')})`);
    const settings=({style,hour,rain})=>({style,hour,rain});
    try {
        await page.send('Emulation.setEmulatedMedia',{features:[{name:'prefers-reduced-motion',value:'no-preference'}]});
        await page.go(`${server.url}/_site/?map=2&view=1200,900,40,0.9,0.6,1.25&mode=mesh&hour=9.5&weather=0`);
        await until(`!!document.querySelector('#demo') && !document.querySelector('#demo').hidden`,'the Demo button');
        const start=await page.run('battlePose()');
        await leave("document.querySelector('#demo').click()");
        await shot('novice-city');
        const chosen={style:'mesh',hour:'9.5',rain:'false'};
        assert.deepEqual(settings(await read()),chosen,'the tour starts with the viewer\'s settings');

        // The camera depends on the tick alone, so every frame rate sees the same path.
        const paths=await page.run(`(async()=>{
            const {createPlayer}=await import('./tour/player.js');
            return [60,30,10].map(rate=>{
                const player=createPlayer({...tour.tour,scenes:tour.tour.scenes.slice(0,3)}),seen=[];
                player.playing=player.ready=true;
                for(let n=0;!player.ended;n++){
                    const {index}=player;
                    if(n%(rate/10)===0)seen.push([index,...tour.camera(player.scene,player.tick)]);
                    player.step(1/rate);
                    if(player.index!==index){player.ready=true;n=-1}
                }
                return seen;
            });
        })()`);
        assert.ok(paths[0].length>290);
        for (const path of paths.slice(1)) {
            assert.equal(path.length,paths[0].length);
            path.forEach((view,i)=>view.forEach((v,k)=>assert.ok(Math.abs(v-paths[0][i][k])<1e-6,`sample ${i}, value ${k}`)));
        }
        const flight=paths[2].filter(([index])=>index===1),speeds=flight.slice(1).map((v,i)=>Math.hypot(v[1]-flight[i][1],v[2]-flight[i][2],v[3]-flight[i][3]));
        assert.ok(Math.max(...speeds)<1.1*Math.min(...speeds),'the flight keeps an even speed');

        await until('tour.player.tick>0','the clock');
        await key(' ');
        const paused=await read();
        await new Promise(done=>setTimeout(done,700));
        assert.equal(paused.playing,false);
        assert.deepEqual(await read(),paused,'Pause holds the tick and the camera');

        await key('ArrowRight');
        await until(`tour.player.scene.id==='novice-flight'`,'Skip');
        assert.equal((await read()).playing,false,'Skip stays paused');
        await key('ArrowLeft');
        assert.equal(await page.run('tour.player.scene.id'),'novice-city');
        await key('ArrowRight');
        await key(' ');
        await until('tour.player.tick>0','the flight');

        // Moving the map by hand takes over, and Play returns to the path.
        await page.run(`document.querySelector('#city').dispatchEvent(new WheelEvent('wheel',{deltaY:-300,clientX:400,clientY:200,cancelable:true}))`);
        await until('!tour.player.playing','the wheel to pause the tour');
        const own=await read(), path=await page.run('tour.camera(tour.player.scene,tour.player.tick)');
        assert.notEqual(own.pose[5].toFixed(3),path[5].toFixed(3),'the viewer keeps the zoom they chose');
        await page.run("document.querySelector('#filled').click()");
        chosen.style='filled';
        await key(' ');
        await until(`tour.player.playing && Math.abs(battlePose()[5]-tour.camera(tour.player.scene,tour.player.tick)[5])<1e-6`,'the path');

        await key('ArrowRight');
        await shot('novice-garden');
        // Let the clock, not Skip, carry the tour into the next city.
        await page.run('tour.player.tick=tour.player.scene.ticks-1');
        await shot('city-2');
        // The list of shots goes anywhere, here to a battle map.
        await leave(`{const list=document.querySelector('#tour select');list.value=[...list.options].findIndex(o=>o.textContent.startsWith('Police'));list.dispatchEvent(new Event('change',{bubbles:true}))}`);
        await shot('02police');
        const carried=await page.run(`({playing:tour.player.playing,...Object.fromEntries(['mode','hour','weather'].map(key=>[key,new URLSearchParams(location.search).get(key)]))})`);
        assert.deepEqual(carried,{playing:true,mode:'filled',hour:'9.5',weather:'0'},'the battle maps keep a choice made during the tour');
        await until(`document.querySelector('#tourNote').textContent.includes('Filled')`,'the note about Filled');

        await key('Escape');
        await until(`document.querySelector('#district')?.value==='2' && window.battlePose && document.querySelector('#demo')?.hidden===false`,'the starting city');
        const now=await page.run(`({pose:battlePose(),tour:new URLSearchParams(location.search).has('tour'),kept:sessionStorage.length,style:document.querySelector('#styles [aria-pressed=true]').id})`);
        now.pose.forEach((v,i)=>assert.ok(Math.abs(v-start[i])<1e-6,`starting camera, value ${i}`));
        assert.deepEqual([now.tour,now.kept,now.style],[false,0,'filled']);
        assert.deepEqual(page.errors,[]);
    } finally {
        await page.close();
        server.close();
    }
});
