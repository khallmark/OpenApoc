import {lightsAt} from './shot.js';
import {soundEvents} from './ordnance.js';
import {player,readSounds} from './sound.js';

const coordinates = name => `<div><button id="${name}" aria-pressed="false">${name}</button>${['X','Y','Z'].map(axis=>
    `<input type="number" step="any" required aria-label="${name} ${axis}" title="${axis} · world units">`).join('')}</div>`;

export function controls(adapter) {
    const {canvas}=adapter;
    const host=document.createElement('div');
    host.id='weapons';
    document.body.append(host);
    const root=host.attachShadow({mode:'open'});
    root.innerHTML=`<style>
    :host{position:fixed;inset:0;pointer-events:none;z-index:5;color:#edf6ff;font:13px system-ui;--ice:#8de8f6;--hot:#ffb47c}
    *{box-sizing:border-box} [hidden]{display:none!important}
    section,#open{pointer-events:auto;position:absolute;left:16px;top:50%;transform:translateY(-50%);background:#0c1b2af7;border:1px solid #39536a;border-radius:10px;box-shadow:0 6px 22px #00101e55}
    section{width:294px;padding:13px;top:calc(50% + var(--bar,0px)/2);max-height:calc(100dvh - var(--bar,0px) - 24px);overflow:auto}
    div{display:flex;align-items:center;gap:5px;margin-top:7px}div:first-child{margin:0 0 9px}
    b{font-size:14px;margin-right:auto}small{display:block;color:#adc6d9;margin:12px 0 4px}
    button,select,input{color:inherit;background:#192e42;border:1px solid #314c63;border-radius:5px;min-width:0;font:600 12px system-ui;padding:7px;cursor:pointer}
    button:hover,select:hover{background:#284960}button:disabled{opacity:.45;cursor:default}button:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--ice)}
    #open{font-size:14px;padding:11px 14px;color:var(--hot)}select{width:100%;font-size:13px}select+select{margin-top:5px}
    input{flex:1;width:0;font:12px monospace;appearance:textfield;padding:7px 4px;text-align:center;cursor:text}
    input::-webkit-inner-spin-button{appearance:none}input[type=range]{accent-color:var(--hot);cursor:pointer;padding:0}
    #Place,#Aim{width:62px;color:var(--ice)}button[aria-pressed=true]{background:#295560;border-color:var(--ice)}
    #fire{flex:1;background:var(--hot);color:#211409}#fire:hover{background:#ffd0a7}
    output{display:block;color:var(--ice);min-height:44px;font:12px/18px monospace;margin:9px 0;border-bottom:1px solid #314c63;padding-bottom:7px}
    time{font:12px monospace;color:#c6deec}svg{position:absolute;inset:0;width:100%;height:100%;filter:drop-shadow(0 1px 2px #001)}
    @media(max-width:680px){section{top:auto;bottom:8px;left:50%;transform:translateX(-50%);width:min(390px,100% - 16px);max-height:46dvh;padding:9px}#open{left:6px}}
    </style>
    <button id="open">⌖ Weapons</button>
    <svg hidden fill="none" stroke-width="1.7"><path stroke="#d1faff" stroke-dasharray="4 5"/>
    <g stroke="#8de8f6"><ellipse rx="12" ry="5"/></g><g stroke="#fff"><circle r="8"/><path d="M-13 0H13 M0 -13V13"/></g>
    <g stroke="#ff995b"><circle r="14"/><path d="M-5 -5L5 5 M5 -5L-5 5"/></g></svg>
    <section hidden aria-label="Weapons playground">
    <div><b>Weapons playground</b><button id="focus">Frame</button><button id="close" aria-label="Close weapons">✕</button></div>
    <select id="unit" aria-label="Shooter"></select><select id="gun" aria-label="Weapon"></select>
    <small>Pick on map or enter X · Y · Z in world units</small>
    ${coordinates('Place')}${coordinates('Aim')}
    <output role="status"></output>
    <div><button id="fire">Fire</button><button id="reset">Reset</button><button id="flash">Muzzle</button><button id="impact">Impact</button></div>
    <div><input type="range" min="0" step="0.001" value="0" aria-label="Shot time"><time>0.00 s</time></div>
    <div><button id="sound">Load sound from cd.iso</button><input hidden type="file" accept=".iso"></div>
    </section>`;
    const $=s=>root.querySelector(s), panel=$('section'), svg=$('svg'), unit=$('#unit'), gun=$('#gun'), clock=$('[type=range]');
    const inputs=[...root.querySelectorAll('[type=number]')], markers=[...svg.querySelectorAll('g')];
    // Rows are [key, name, group]; a list without groups stays flat.
    function options(rows) {
        const groups=new Map();
        for (const [key,name,label] of rows) {
            if (!groups.has(label)) groups.set(label,label ? Object.assign(document.createElement('optgroup'),{label}) : []);
            const group=groups.get(label), option=new Option(name,key);
            label ? group.append(option) : group.push(option);
        }
        return [...groups.values()].flat();
    }
    unit.replaceChildren(...options(Object.entries(adapter.shooters)));
    // The toolbar wraps onto more rows in a narrow window. Center the panel in the space below it.
    const bar=document.querySelector('#topbar');
    if (bar) new ResizeObserver(()=>host.style.setProperty('--bar',`${bar.getBoundingClientRect().bottom}px`)).observe(bar);
    let active=false, shot, frame, previous, t=0, picking, lights=[], at, aim, down, waiting=false;
    let context, audio, events, muted=false;
    const sound=$('#sound'), disc=$('[type=file]');
    sound.onclick=()=>{
        if (!audio) return disc.click();
        muted=!muted;
        if (muted) audio.stop();
        sound.textContent=muted?'Unmute weapons':'Mute weapons';
    };
    disc.onchange=async()=>{
        if (!disc.files.length) return;
        sound.textContent='Reading sounds…';
        try {
            context ??= new AudioContext();
            audio=player(context,await readSounds(disc.files[0]));
            sound.textContent='Mute weapons';
        } catch {
            sound.textContent='No sounds. Choose cd.iso again';
        }
        disc.value='';
    };
    function refresh() {
        if (!active || !shot) return;
        const {left,top,width,height}=canvas.getBoundingClientRect();
        const points=[at,aim,shot.to,shot.from].map(p=>{
            const [x,y]=adapter.screen(p);
            return [left+width/2+x,top+height/2+y];
        });
        markers.forEach((m,i)=>m.setAttribute('transform',`translate(${points[i]})`));
        svg.querySelector('path').setAttribute('d',`M${points[3]}L${points[2]}`);
        svg.style.clipPath=`inset(${top}px 0 ${innerHeight-top-height}px 0)`;
    }
    function pause() {
        audio?.stop();
        cancelAnimationFrame(frame);
        frame=null;
        $('#fire').textContent=t && t<shot?.duration?'Resume':t?'Repeat':shot?.device?'Use':'Fire';
        $('#flash').textContent=shot?.device?'Start':'Muzzle';
        $('#impact').textContent=shot?.device?'Effect':'Impact';
    }
    function seek(time) {
        t=Math.min(time,shot.duration);
        lights=lightsAt(shot,t);
        shot.render(t);
        clock.value=t;
        $('time').textContent=`${t.toFixed(2)} s`;
        const blocked=Math.hypot(...aim.map((v,i)=>v-shot.to[i]))>2;
        const label=shot.device ? (t>=shot.fire?'In use':'Ready') : t>=shot.impact?'Hit':blocked?'Blocked':'First contact';
        $('output').textContent=`${label} · ${shot.hit} · ${shot.to.map(x=>+x.toFixed(1)).join(', ')}${t>=shot.impact && shot.result?' · '+shot.result:''}`;
        svg.querySelector('path').style.opacity=t<shot.fire ? .7 : 0;
        refresh();
        if (!frame || t===shot.duration) pause();
    }
    function tick(now) {
        // Don't skip the entire flash on slow GPUs or after tab suspension.
        const next=t+Math.min(.05,Math.max(0,now-previous)/1000);
        if (!muted) audio?.play(events,t,next);
        seek(next);
        previous=now;
        if (frame) frame=requestAnimationFrame(tick);
    }
    function pick(mode) {
        picking=mode;
        for (const name of ['Place','Aim']) $('#'+name).setAttribute('aria-pressed',mode===name);
        canvas.style.cursor=mode?'crosshair':'';
    }
    function error(e) {
        waiting=!!e.waiting;
        shot=null;
        lights=[];
        t=0;
        clock.value=0;
        $('time').textContent='0.00 s';
        pause();
        svg.style.display='none';
        $('output').textContent=e.message;
        adapter.exit();
        for (const control of [clock,$('#fire'),$('#reset'),$('#flash'),$('#impact'),$('#focus')]) control.disabled=true;
    }
    function prepare() {
        pause();
        pick(null);
        at=inputs.slice(0,3).map(i=>i.valueAsNumber);
        aim=inputs.slice(3).map(i=>i.valueAsNumber);
        try {
            if (![...at,...aim].every(Number.isFinite)) throw Error('Enter all six coordinates.');
            if (at.every((x,i)=>x===aim[i])) throw Error('Choose a separate target.');
            shot=adapter.prepare(unit.value,gun.value,at,aim);
            events=soundEvents(shot,gun.value);
            waiting=false;
            // A ground vehicle settles below the chosen point. The fields keep
            // the typed height for the next ship.
            if (shot.at) at=shot.at;
            for (const control of root.querySelectorAll(':disabled')) control.disabled=false;
            clock.max=shot.duration;
            svg.style.display='';
            seek(0);
        } catch (e) { error(e); }
    }
    // The viewer calls this once its optional models arrive.
    function retry() {
        if (!active || !waiting) return;
        const mode=picking;
        prepare();
        pick(mode);
    }
    function setPoint(point,offset) {
        point.forEach((n,i)=>inputs[i+offset].value=+n.toFixed(6));
    }
    function close() {
        if (!active) return;
        active=false;
        host.removeAttribute('data-open');
        pause();
        pick(null);
        lights=[];
        shot=null;
        panel.hidden=true;
        svg.setAttribute('hidden','');
        $('#open').hidden=false;
        adapter.exit();
    }
    $('#open').onclick=()=>{
        adapter.enter();
        active=true;
        host.setAttribute('data-open','');
        panel.hidden=false;
        svg.removeAttribute('hidden');
        $('#open').hidden=true;
        gun.replaceChildren(...options(adapter.weapons(unit.value)));
        try {
            const [a,b]=adapter.initial();
            setPoint(a,0);setPoint(b,3);
            prepare();
            if (shot || waiting) adapter.focus(a,b);
        } catch (e) { inputs.forEach(i=>i.value='');error(e); }
    };
    $('#close').onclick=close;
    $('#focus').onclick=()=>adapter.focus(at,aim);
    unit.onchange=()=>{gun.replaceChildren(...options(adapter.weapons(unit.value)));prepare()};
    gun.onchange=prepare;
    inputs.forEach(i=>i.onchange=prepare);
    for (const name of ['Place','Aim']) $('#'+name).onclick=()=>pick(picking===name?null:name);
    canvas.addEventListener('pointerdown',e=>{down=picking && e.isPrimary ? e : null});
    canvas.addEventListener('pointerup',e=>{
        if (!picking || !down || down.pointerId!==e.pointerId || Math.hypot(e.clientX-down.clientX,e.clientY-down.clientY)>4) return;
        const r=canvas.getBoundingClientRect();
        setPoint(adapter.pick(e.clientX-r.left-r.width/2,e.clientY-r.top-r.height/2,picking==='Place'),picking==='Place'?0:3);
        prepare();
    });
    // Some of the scene can keep its damage from shot to shot. Reset puts that back too.
    const reset=()=>{pause();if(adapter.reset){adapter.reset();prepare()}else seek(0)};
    $('#reset').onclick=reset;
    $('#flash').onclick=()=>{pause();seek(shot.fire+Math.min(.025,(shot.impact-shot.fire)/2))};
    $('#impact').onclick=()=>{pause();seek(shot.impact+.045)};
    // The slider's last step can stop short of the end of the shot.
    clock.oninput=()=>{pause();seek(shot.duration-clock.valueAsNumber<clock.step ? shot.duration : clock.valueAsNumber)};
    $('#fire').onclick=()=>{
        if (frame) return pause();
        context?.resume();
        // What the last shot broke may no longer stop the next one.
        if (t===shot.duration) adapter.reset ? prepare() : seek(0);
        if (!shot) return;
        previous=performance.now();
        frame=requestAnimationFrame(tick);
        $('#fire').textContent='Pause';
    };
    host.addEventListener('keydown',e=>e.stopPropagation());
    window.addEventListener('keydown',e=>{
        if (active && e.key==='Escape') {e.stopImmediatePropagation();close()}
    },true);
    return {close,refresh,retry,reset,get active(){return active},get lights(){return lights}};
}
