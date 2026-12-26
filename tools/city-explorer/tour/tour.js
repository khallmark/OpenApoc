// The playback strip and the order of events. A page gives it a camera and
// opens the shots it can show; see city.js and ground.js. A shot on another
// page is reached by its address, and this tab remembers the way back.
import {createPlayer} from './player.js';
import {plan} from './plan.js';
import {random} from '../ground/battle.js';

const KEPT='tour',BACK='back';
const icon=path=>`<svg viewBox="0 0 24 24" aria-hidden="true"><path fill="currentColor" stroke="none" d="${path}"/></svg>`;
const markup=`<style>
#tour{position:fixed;z-index:9;left:50%;bottom:var(--edge,18px);transform:translateX(-50%);display:grid;grid-template-columns:auto auto auto minmax(190px,1fr) auto auto;align-items:center;gap:2px;width:620px;max-width:calc(100% - 20px);white-space:nowrap;padding:4px;border:1px solid #415568;border-radius:9px;background:#0a1828f7;box-shadow:0 2px 12px #07101e5c;color:#e1edf8;font:550 13px/1.3 system-ui,sans-serif;user-select:none}
#tour[hidden]{display:none}
#tour button{min-height:36px;padding:0 11px;border-radius:5px;color:inherit;font:inherit}#tour .icon{width:38px;padding:0;display:grid;place-items:center}#tour svg{width:18px;height:18px;margin:0}
#tour #tourPlay{min-width:88px;background:#94e3f1;color:#0d2535}
#tour div{min-width:0;padding:0 10px}#tour p{display:flex;justify-content:space-between;gap:10px;margin:0 0 5px;font-size:13px}#tour p small{font-size:12px;color:#a9c0d1}
#tour select{flex:1 1 0;min-width:0;height:22px;padding:0;border:0;border-radius:4px;background:none;color:inherit;font:inherit;text-overflow:ellipsis;cursor:pointer}#tour select:hover{background:#2a465d}#tour option,#tour optgroup{background:#1d354a}
#tour progress{display:block;width:100%;height:4px;appearance:none;border:0;border-radius:2px;overflow:hidden;background:#24415a}#tour progress::-webkit-progress-bar{background:#24415a}#tour progress::-webkit-progress-value{background:#94e3f1}#tour progress::-moz-progress-bar{background:#94e3f1}
#tour.ended :is(#tourSkip,#tourReplay){visibility:hidden}
:is(.fighting,.airborne) #tour,.touring :is(#hint,#weapons){display:none}
@media(max-width:1040px){.touring footer{display:none}}
@media(max-width:600px){#tour{grid-template-columns:auto auto auto 1fr auto}#tour div{grid-area:1/1/2/-1;padding:5px 6px}#tour #tourReplay{justify-self:end}#tour button{min-height:42px}}
#tour #tourNote{position:absolute;left:0;bottom:calc(100% + 6px);max-width:100%;margin:0;padding:6px 10px;border-radius:6px;background:#0a1828f7;color:#ffce87;overflow:hidden;text-overflow:ellipsis}#tour #tourNote:empty{display:none}
</style>
<p id="tourNote" role="status"></p>
<button id="tourBack" class="icon" aria-label="Previous shot" title="Previous shot (←)">${icon('M5 5h3v14H5zM20 5v14L9 12z')}</button
><button id="tourPlay" title="Play or pause (Space)">Play</button
><button id="tourSkip" class="icon" aria-label="Next shot" title="Next shot (→)">${icon('M16 5h3v14h-3zM4 5l11 7L4 19z')}</button
><div><p><select aria-label="Shot" title="Go to a shot"></select><small role="status"></small></p><progress max="1" value="0" aria-label="Tour progress"></progress></div
><button id="tourReplay" title="Start the tour again with your settings">Replay</button
><button id="tourLeave" title="Go back to where you were (Esc)">Leave</button>`;

/**
 * `page` holds:
 *   view, root       'city' or 'battle', and the way to the site's root
 *   params, write()  the address's settings, and a way to store them there
 *   carry(params)    adds the viewer's current settings
 *   here(shot)       whether this page can show the shot without leaving
 *   open(shot)       prepares it: 'ready', or why it cannot be shown
 *   camera(shot,tick), place(pose), pose()   pose() is what place() left
 *   show(shot,tick)  everything but the camera
 *   settle()         leaves a view that only the tour can hold
 *   home(), back(home)   where the viewer was
 *   busy(), clear()  whether Fly, Battle or Weapons has the screen; end them
 *   caption(shot), state(shot,tick), prefetch(shot), takeover, button
 */
export async function mountTour(page){
 const response=await fetch(new URL('showcase.json',import.meta.url));
 if(!response.ok)throw Error('The tour could not be loaded.');
 // The catalog names every battle map there is. Without it the tour has the rest.
 const sets=await fetch(new URL('../ground/catalog.json',import.meta.url)).then(r=>r.json()).then(({sets})=>sets,()=>[]);
 const tour=plan(await response.json(),sets),player=createPlayer(tour),report=[],starts=[];
 tour.scenes.reduce((sum,scene)=>(starts.push(sum),sum+scene.ticks),0);
 const {params}=page,length=tour.scenes.reduce((sum,scene)=>sum+scene.ticks,0);
 const strip=Object.assign(document.createElement('div'),{id:'tour',hidden:true,innerHTML:markup});
 strip.setAttribute('role','group');strip.setAttribute('aria-label','Demo tour');
 const find=name=>strip.querySelector(name),play=find('#tourPlay'),list=find('select'),count=find('small'),bar=find('progress'),note=find('#tourNote');
 let open=false,home=null,shown=null,last=0,looping=false,entry=0,skipped='';

 const groups=new Map();
 tour.scenes.forEach((scene,i)=>{
  const {chapter}=scene;
  if(!groups.has(chapter))groups.set(chapter,Object.assign(document.createElement('optgroup'),{label:chapter}));
  const name=sets.find(set=>set.id===scene.map)?.title;
  groups.get(chapter).append(new Option(scene.view==='city'?page.view==='city'?page.caption(scene):`${scene.title}`:[name??scene.map,scene.title].filter(Boolean).join(' · '),i));
 });
 list.append(...groups.values());
 const moved=()=>page.busy()||!shown||page.pose().some((v,i)=>Math.abs(v-shown[i])>1e-6);
 function show(){
  // Rain, water, lamps and lightning follow the tour's own time, so that a shot
  // looks the same in every run. It is the time since the first shot began.
  window.sceneClock=(starts[player.index]+player.tick)/tour.ticksPerSecond*1000;
  page.show(player.scene,player.tick);
  page.place(page.camera(player.scene,player.tick));
  shown=page.pose();
 }
 const write=(el,text)=>{if(el.textContent!==text)el.textContent=text};
 function paint(){
  strip.classList.toggle('ended',player.ended);
  write(play,player.ended?'Play again':player.playing?'Pause':'Play');
  if(document.activeElement!==list)list.value=player.index;
  write(count,player.ended?'End of the tour':player.ready?`${player.index+1} of ${tour.scenes.length}`:'Loading…');
  write(note,skipped||page.note?.()||'');
  bar.value=(starts[player.index]+player.tick)/length;
 }
 const keep=()=>sessionStorage.setItem(KEPT,JSON.stringify({home,playing:player.playing}));
 /** Go to another page, or load this one with another city. */
 function travel({view,map,layout,floor},shot){
  const target=new URL(page.root,location.href);
  if(view==='battle'){target.pathname+='ground/';target.hash=`${map.slice(0,2)}/${layout??''}/${floor??''}`}
  else params.set('map',map);
  if(shot)params.set('tour',shot);else params.delete('tour');
  target.search=params;
  // Replacing the page also lets the browser free the last map.
  location.replace(target);
 }
 /** Show the player's current shot, or pass over it if this viewer cannot. */
 async function enter(direction=1){
  const {scene}=player,mine=++entry;
  player.ready=false;shown=null;
  page.carry(params);
  if(scene.view==='city')for(const key of ['view','fit'])params.delete(key);
  if(!page.here(scene)){keep();travel(scene,scene.id);return}
  params.set('tour',scene.id);page.write();paint();
  const result=await page.open(scene);
  // Skip, Leave or another shot came first.
  if(mine!==entry||!open)return;
  if(report.at(-1)?.id!==scene.id)report.push({id:scene.id,result});
  if(result!=='ready'){
   console.warn(`Tour: ${page.caption(scene)}: ${result}`);
   skipped=`Skipped ${page.caption(scene)}: ${result}`;
   if(direction<0&&player.index)player.back();else{direction=1;player.skip()}
   if(player.ended)paint();else enter(direction);
   return;
  }
  player.ready=true;
  window.chance=random(player.index+1);window.calm?.();
  // The first frame of a shot is tick 0, however long its map took.
  show();paint();last=performance.now();run();
  const next=tour.scenes[player.index+1];
  if(next&&page.here(next))page.prefetch?.(next);
 }
 function advance(seconds){
  const {index}=player;
  player.step(seconds);
  if(player.tick>4*tour.ticksPerSecond)skipped='';
  if(player.index!==index)enter();else{show();paint()}
 }
 function loop(now){
  looping=false;
  if(!open||!player.playing||!player.ready)return;
  if(moved()){pause();return}
  advance((now-last)/1000);last=now;
  run();
 }
 function run(){if(!looping&&open&&player.playing&&player.ready){looping=true;requestAnimationFrame(loop)}}
 function pause(){player.playing=false;paint()}
 function resume(){
  if(player.ended)player.open(0);
  page.clear();player.playing=true;enter();
 }
 /** Back and Skip keep playing, or stay paused, as they were. */
 function go(move,direction){
  if(player.ended)player.playing=true;
  move();page.clear();skipped='';
  if(player.ended){entry++;show();paint()}else enter(direction);
 }
 async function start(id){
  if(open)return leave();
  const kept=id!==undefined&&JSON.parse(sessionStorage.getItem(KEPT)??'null');
  if(id===BACK){
   if(kept?.home?.view===page.view)await page.back(kept.home);
   return release();
  }
  open=true;page.clear();
  // A tour opened from a link has no earlier view to go back to.
  home=kept?kept.home:id===undefined?{...page.home(),city:['map','view','fit'].map(key=>[key,params.get(key)])}:null;
  strip.hidden=false;document.body.classList.add('touring');page.button.setAttribute('aria-pressed','true');
  player.open(Math.max(0,tour.scenes.findIndex(scene=>scene.id===id)));
  player.playing=kept?kept.playing:true;
  play.focus({preventScroll:true});
  await enter();
 }
 /** Close the tour where it stands. */
 function release(){
  open=player.playing=false;entry++;
  delete window.sceneClock;window.chance=Math.random;window.calm?.();page.settle?.();
  strip.hidden=true;document.body.classList.remove('touring');page.button.setAttribute('aria-pressed','false');
  sessionStorage.removeItem(KEPT);params.delete('tour');page.write();
 }
 async function leave(){
  const back=home;
  page.clear();
  if(!back)return release();
  // The City link goes back to the city camera the viewer had, too.
  page.carry(params);
  for(const [key,value] of back.city)if(value===null)params.delete(key);else params.set(key,value);
  if(page.here(back)){release();await page.back(back);page.button.focus({preventScroll:true});return}
  open=player.playing=false;entry++;
  if(back.view==='city'){
   sessionStorage.removeItem(KEPT);
   params.set('view',back.pose.join(','));
   if(back.fit)params.set('fit','1');else params.delete('fit');
   travel(back);
  }else{keep();travel(back,BACK)}
 }

 play.onclick=()=>player.playing?pause():resume();
 find('#tourBack').onclick=()=>go(player.back,-1);
 find('#tourSkip').onclick=()=>go(player.skip);
 find('#tourReplay').onclick=()=>{player.playing=true;go(()=>player.open(0))};
 find('#tourLeave').onclick=leave;
 list.onchange=()=>{const index=+list.value;list.blur();go(()=>player.open(index))};
 addEventListener('keydown',e=>{
  if(!open||page.busy()||e.altKey||e.ctrlKey||e.metaKey||e.target.closest?.('select,input,#divider'))return;
  if(e.key===' '&&e.target.closest?.('button,a,summary'))return;
  const act={' ':play.onclick,ArrowLeft:find('#tourBack').onclick,ArrowRight:find('#tourSkip').onclick,Escape:leave}[e.key];
  if(!act)return;
  e.preventDefault();e.stopImmediatePropagation();
  if(!e.repeat)act();
 },true);
 // The viewer rescales its camera when the canvas changes size. This observer
 // runs after the viewer's own, so a paused shot is framed again last.
 new ResizeObserver(()=>{if(open&&!player.playing&&player.ready&&!moved())show()}).observe(document.querySelector('canvas'));
 // Pan and Orbit hand the camera over. Any other change to it is seen in loop().
 // Choosing another map or destination ends the tour there.
 for(const type of ['click','change'])document.addEventListener(type,e=>{
  if(!open||e.ctrlKey||e.metaKey||e.shiftKey)return;
  if(type==='click'&&e.target.closest('#pan,#orbit'))pause();
  if(e.target.closest('#places a:not([aria-current])')||(e.target.closest(page.takeover)&&(type==='change')===e.target.matches('select')))release();
 },true);
 document.body.append(strip);
 return {start,tour,player,report,advance,pause,camera:page.camera,state:()=>({shot:player.scene.id,tick:+player.tick.toFixed(6),camera:page.camera(player.scene,player.tick),...page.state(player.scene,player.tick)})};
}
