// The top bar of the City, Battlescape and Models pages: the same four
// destinations in the same corner, and the look of the controls beside them.
// Each page writes its own controls into #topbar and an empty #places:
//   data-here  the destination this page shows
//   data-root  the way to the site's root
//   data-only  the destinations a private build has, when it lacks the rest
{
const style=document.createElement('style');
style.textContent=`
:where(#topbar){position:relative}
#topbar{--ice:#94e3f1;--amber:#ffce87;--line:#415568;z-index:10;display:flex;flex-direction:column;gap:6px;font:550 13px/1.3 system-ui,-apple-system,"Segoe UI",sans-serif;color:#e1edf8;user-select:none}
#topbar [hidden]{display:none}
#topbar .row{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:6px 8px}
#topbar .row>div:not(.bar){display:flex;flex-wrap:wrap;align-items:center;gap:6px}
#topbar .bar,#topbar .menu>div{border:1px solid var(--line);border-radius:9px;background:#0a1828f7;box-shadow:0 2px 12px #07101e5c;pointer-events:auto}
#topbar .bar{display:flex;align-items:center;gap:2px;padding:4px}
#topbar :is(button,a,select,summary){display:flex;align-items:center;gap:6px;width:auto;height:auto;min-width:0;min-height:36px;margin:0;padding:0 11px;border:0;border-radius:5px;background:none;color:inherit;font:inherit;text-decoration:none;white-space:nowrap;cursor:pointer;touch-action:manipulation}
#topbar select{display:block;padding:0 6px;background:#1d354a;text-overflow:ellipsis}
#topbar :is(button,a,select,summary):hover:not(:disabled){background:#2a465d;color:#fff}
#topbar :is(button,a,select,summary,input):focus-visible{outline:2px solid #ffd68a;outline-offset:-1px}
#topbar button:disabled{opacity:.45;cursor:default}
#topbar button[aria-pressed=true]:not(:disabled){background:var(--ice);color:#0d2535}
#topbar :is(button,summary).bar{gap:7px;min-height:46px;padding:0 14px;border:1px solid var(--line);border-radius:9px;background:#0a1828f7}
#topbar svg{width:18px;height:18px;margin:0}
#topbar #places a{color:var(--amber);font-weight:600}
#topbar #places a[aria-current]{background:var(--amber);color:#14202c}
#topbar .menu{position:relative}
#topbar summary{list-style:none}
#topbar summary::-webkit-details-marker{display:none}
#topbar summary::after{content:"";width:6px;height:6px;margin:-3px 0 0 3px;border:solid;border-width:0 1.7px 1.7px 0;transform:rotate(45deg)}
#topbar summary b{color:var(--ice);font-weight:600}
#topbar .menu[open] summary{background:#1d354a}
#topbar .menu>div{position:absolute;z-index:2;top:calc(100% + 6px);right:0;display:grid;gap:10px;width:236px;max-height:calc(100dvh - 130px);overflow:auto;padding:10px}
#topbar .menu [role=group]{display:grid;gap:2px}
#topbar .menu h2{margin:0 0 3px;font-size:12px;font-weight:500;letter-spacing:0;color:#a9c0d1}
#topbar .menu :is(button,select){width:100%}
#topbar .menu label{display:grid;gap:4px;font-size:12px;font-weight:500;color:#a9c0d1}
#topbar .menu label select{font-size:13px;color:#e1edf8}
#topbar .menu label.tick{display:flex;align-items:center;gap:9px;min-height:34px;padding:0 6px;border-radius:5px;font-size:13px;font-weight:550;color:inherit;cursor:pointer}
#topbar .menu label.tick:hover{background:#2a465d}
#topbar .menu input{width:17px;height:17px;margin:0;accent-color:var(--ice)}
#topbar .menu p{margin:0;font-size:12px;font-weight:400;color:#a9c0d1}
#topbar #light{display:none}
/* Without room for a second row, time and weather open below the bar. */
@media(max-width:1180px){
 #topbar #light{display:flex}
 #topbar #study{display:none;position:absolute;z-index:1;top:calc(100% + 6px);right:0;flex-wrap:wrap;max-width:100%}
 #topbar.lit #study{display:flex}
 #topbar.lit #light{background:#1d354a}
}
@media(max-width:770px){
 #topbar .row{gap:5px}
 #topbar .row>*{width:100%}
 #topbar #places a{flex:1 1 auto;justify-content:center;padding:0 6px}
 #topbar .row>div:not(.bar){flex-wrap:nowrap;gap:5px}
 #topbar :is(button,summary).bar{padding:0 10px}
 #topbar summary b{display:none}
 #topbar .menu{margin-left:auto}
 #topbar .menu>div{max-height:60dvh}
}
@media(max-width:380px){#topbar{font-size:12px}#topbar :is(.bar button,#places a){padding:0 5px}#topbar :is(button,summary).bar{padding:0 7px}}
@media(pointer:coarse){#topbar :is(button,a,select,summary,.tick){min-height:40px}#topbar :is(button,summary).bar{min-height:50px}}
@media(max-height:500px){#topbar{gap:4px}#topbar .bar{padding:2px}#topbar :is(button,a,select,summary){min-height:34px;padding:0 9px}#topbar summary b{display:none}#topbar :is(button,summary).bar{min-height:40px}}
`;
document.head.append(style);

const bar=document.getElementById('topbar'),nav=document.getElementById('places');
const {here,root,only}=nav.dataset,all={
 city:['City',''],
 alien:['Alien Dimension','?map=alien'],
 battlescape:['Battlescape','ground/'],
 models:['Models','models/']
};
/** The links of this page by destination. */
window.destinations={};
for(const [place,[name,path]] of Object.entries(all)){
 if(only && !only.split(' ').includes(place))continue;
 const link=document.createElement('a');
 link.textContent=name;link.href=(root+path)||'./';link.dataset.place=place;
 destinations[place]=link;nav.append(link);
}
nav.classList.add('bar');
nav.hidden=nav.children.length<2;
/** Mark where the reader is. Pressing that link again must not reload the scene. */
window.arrive=place=>{
 for(const link of nav.children)link.toggleAttribute('aria-current',false);
 destinations[place]?.setAttribute('aria-current','page');
};
arrive(here);
/** Point an address at the city or the Alien Dimension. They share a page, so
 * each keeps its own camera while the reader is on the other. */
window.toMap=(target,alien)=>{
 const params=target.searchParams,from=params.get('map')==='alien';
 if(from===alien)return target;
 const [mine,other]=from?['alienView','cityView']:['cityView','alienView'];
 if(params.has('view'))params.set(mine,params.get('view')+(params.get('fit')==='1'?',fit':''));
 for(const key of ['view','fit'])params.delete(key);
 const back=params.get(other);
 if(back){
  params.set('view',back.replace(',fit',''));
  if(back.endsWith(',fit'))params.set('fit','1');
  params.delete(other);
 }
 if(alien){
  if(params.has('map'))params.set('city',params.get('map'));
  params.set('map','alien');
 }else{
  if(params.has('city'))params.set('map',params.get('city'));else params.delete('map');
  params.delete('city');
 }
 return target;
};
nav.addEventListener('click',e=>{
 if(e.target.closest('[aria-current]') && !(e.ctrlKey || e.metaKey || e.shiftKey))e.preventDefault();
});

// One panel is open at a time. A press elsewhere or Escape closes a menu;
// time and weather stay open, so the scene can be watched while they change.
const light=document.getElementById('light'),menus=[...bar.querySelectorAll('.menu')];
const lit=on=>{bar.classList.toggle('lit',on);light?.setAttribute('aria-expanded',on)};
if(light)light.onclick=()=>lit(!bar.classList.contains('lit'));
for(const menu of menus)menu.addEventListener('toggle',()=>{if(menu.open)lit(false)});
addEventListener('pointerdown',e=>{for(const menu of menus)if(!menu.contains(e.target))menu.open=false},true);
addEventListener('keydown',e=>{
 const open=menus.find(menu=>menu.open),shown=bar.classList.contains('lit');
 if(e.key==='Escape' && (open || shown)){
  e.stopImmediatePropagation();
  if(open)open.open=false;
  lit(false);
  (open?.querySelector('summary') ?? light).focus();
 }
 // The scene's shortcuts take the arrows and Space.
 else if(e.target.closest?.('.menu'))e.stopImmediatePropagation();
},true);
}
