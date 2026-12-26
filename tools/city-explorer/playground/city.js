import {mix, projection} from './shot.js';
import {controls} from './controls.js';
import {cityGuns} from './ordnance.js';

// Intersect the actual triangles, not the skyline height field. A shot can
// pass under a bridge or through the open space between two supports.
export function firstSurface(instances, worldVertices, from, to) {
    const d = to.map((x,i) => x-from[i]);
    let best = 1, id = -1;
    instances.forEach((item,index) => {
        const {x,y,radius:r,low,high} = item;
        let near = 0, far = best;
        for (const [i,min,max] of [[0,x-r,x+r],[1,y-r,y+r],[2,low,high]]) {
            if (!d[i]) {
                if (from[i]<min || from[i]>max) return;
            } else {
                const a = (min-from[i])/d[i], b = (max-from[i])/d[i];
                near = Math.max(near,Math.min(a,b));
                far = Math.min(far,Math.max(a,b));
                if (near > far+1e-7) return;
            }
        }
        const v = worldVertices(item);
        for (let i=0; i<v.length; i+=24) {
            const ax=v[i+8]-v[i], ay=v[i+9]-v[i+1], az=v[i+10]-v[i+2];
            const bx=v[i+16]-v[i], by=v[i+17]-v[i+1], bz=v[i+18]-v[i+2];
            const px=d[1]*bz-d[2]*by, py=d[2]*bx-d[0]*bz, pz=d[0]*by-d[1]*bx;
            const det=ax*px+ay*py+az*pz;
            if (Math.abs(det)<1e-8) continue;
            const dx=from[0]-v[i], dy=from[1]-v[i+1], dz=from[2]-v[i+2];
            const u=(dx*px+dy*py+dz*pz)/det;
            if (u<0 || u>1) continue;
            const qx=dy*az-dz*ay, qy=dz*ax-dx*az, qz=dx*ay-dy*ax;
            const w=(d[0]*qx+d[1]*qy+d[2]*qz)/det;
            if (w<0 || u+w>1) continue;
            const t=(bx*qx+by*qy+bz*qz)/det;
            if (t>0 && t<=best+1e-7) { best=Math.min(best,t); id=index; }
        }
    });
    return {point:mix(from,to,best), id};
}

const words = text => text.split(' · ');
const AIR = words('Rendor Plasma Gun · Bolter 4000 Laser Gun · Lancer 7000 Laser Gun · Lineage Plasma Cannon · Plasma Multi-System · 40mm Auto Cannon · Janitor Missile Array · Prophet Missile Array · Justice Missile Launcher · Retribution Missile Launcher · Laser Defense Array · Plasma Defense Array');
const ALIEN = words('Light Disruptor Beam · Medium Disruptor Beam · Heavy Disruptor Beam · Disruptor Bomb Launcher · Disruptor Multi-Bomb Launcher · Stasis Bomb Launcher');
const GROUND = words('Rumble Cannon · 40mm Auto Cannon Turret · Airguard Anti-Air Cannon · Plasma Turret Cannon · GLM Array · GLM Air defense');
const SD = words('SD Standard · SD Deluxe · SD Sports · SD Turbo · SD Elite · SD Special');
const METRO = words('Metro Roadhog · Metro Roadgrav · Metro Turbograv · Metro Powergrav · Metro Multipower Plus');
const SHIPS = words('Small Disruption Shield · Large Disruption Shield · Cloaking Field · Teleporter · Dimension Shifter');
const BOTH = words('Missile Evasion Matrix · Light Weapons Control · Medium Weapons Control · Heavy Weapons Control · Advanced Control System · Cargo Module · Passenger Module · Bio-Transport Module');
const CRAFT = {
    hawk:{name:'Hawk Air Warrior', weapons:[...AIR,...ALIEN], engines:SD, devices:[...SHIPS,...BOTH], engine:'SD Elite'},
    valk:{name:'Valkyrie Interceptor', weapons:['Lancer 7000 Laser Gun',...AIR.filter(n=>!n.startsWith('Lancer')),...ALIEN], engines:SD, devices:[...SHIPS,...BOTH], engine:'SD Turbo'},
    scout:{name:'Alien Scout', weapons:ALIEN, engines:[], devices:SHIPS},
    bike:{name:'Hoverbike', weapons:['40mm Auto Cannon',...AIR.filter(n=>n!=='40mm Auto Cannon'),...ALIEN], engines:SD, devices:[], engine:'SD Standard'},
    tank:{name:'Griffon AFV', weapons:GROUND, engines:METRO, devices:SHIPS.slice(0,3).concat(BOTH), engine:'Metro Multipower Plus'}
};
const idOf = name => `VEQUIPMENTTYPE_${name.toUpperCase().replaceAll(' ','_')}`;
// Number of releases shown per demonstration, independent of reload time.
const BURSTS = {'40mm Auto Cannon':4,'40mm Auto Cannon Turret':4,'Airguard Anti-Air Cannon':2,'Rumble Cannon':3,
    'Plasma Multi-System':4,'Light Disruptor Beam':2,'Medium Disruptor Beam':2,
    'Janitor Missile Array':3,'Prophet Missile Array':4,'GLM Array':3,'GLM Air defense':3};
const SAYS = {'Small Disruption Shield':'Two hits absorbed','Large Disruption Shield':'Two hits absorbed','Cloaking Field':'Cloaked','Teleporter':'Moved to target',
    'Dimension Shifter':'Shifted out and back','Missile Evasion Matrix':'Missile misled','Light Weapons Control':'Target locked','Medium Weapons Control':'Target locked','Heavy Weapons Control':'Target locked',
    'Advanced Control System':'Four contacts tracked','Cargo Module':'Cargo aboard','Passenger Module':'Passengers aboard','Bio-Transport Module':'Specimens contained'};
// What a transport module takes in: the light of its lift and what rides it.
const LIFTS = {'Cargo Module':[1,.62,.16],'Passenger Module':[.45,.75,1],'Bio-Transport Module':[.25,1,.35]};
const ramp = (t,from,to) => Math.max(0,Math.min(1,(t-from)/.5,(to-t)/.5));

export function mountCity(host) {
    const {canvas, instances, worldVertices, fittings, view, show} = host;
    // The first contact with the city, or with the ruins around it and their land.
    function surface(a,b) {
        const city=firstSurface(instances,worldVertices,a,b), ruin=host.ruins()?.trace(a,city.point);
        return ruin ? {point:ruin.at,id:-1,ruin} : city;
    }
    const free = (a,b) => { const {id,ruin}=surface(a,b); return id<0 && !ruin; };
    const roof = (x,y) => surface([x,y,512],[x,y,0]).point[2];
    const far = (a,b) => Math.hypot(...a.map((x,i)=>x-b[i]));
    // Something flies in from the target's side, level with the craft.
    function approach(at,aim,distance) {
        const a=Math.atan2(aim[1]-at[1],aim[0]-at[0]);
        for (let up=8;up<200;up+=12) {
            const from=[at[0]+Math.cos(a)*distance,at[1]+Math.sin(a)*distance,at[2]+up];
            if (free(from,at)) return from;
        }
        throw Error('No clear way to the craft. Move it higher.');
    }
    function round(scene,w,points,t0,source,rest) {
        const path=host.trace(points.flat()), shot={w,t0,path,end:path.length,t1:t0+path.length/w.speed,muzzle:points[0],source,...rest};
        scene.shots.push(shot);
        return {...shot, fire:t0, impact:shot.t1, from:points[0], to:points.at(-1), color:w.runs.at(-1).rgb, radius:0, quiet:!source || rest?.quiet,
            tracer:w.explosion===1 || w.explosion===2 ? 4 : 44};
    }
    function use(name,craft,effects,radius,scene,at,aim) {
        const engine=/^(SD|Metro)/.test(name), rounds=[], away=at.map((v,i)=>(aim[i]-v)/far(at,aim));
        const pulse=host.weapon(idOf('Rendor Plasma Gun')), start=.5, end=5.4;
        let impact=1.7, to=at;
        if (engine) {
            // Idle, cruise, then full burn.
            scene.trial=(t,last)=>({shot:last,active:0,hit:0,throttle:.12+.6*ramp(t,.6,5.6),burner:ramp(t,2.8,5.4)});
            return {rounds,impact:3.8,duration:6.2,to,says:'Idle · cruise · full burn'};
        }
        if (/Shield/.test(name)) {
            const from=approach(at,aim,190), edge=mix(at,from,effects.reach(host.bearing(host.pose(craft,0),from)));
            for (const t0 of [1.35,2.5]) {
                const shot=round(scene,pulse,[from,edge],t0,null,{quiet:true});
                rounds.push(shot);
                scene.impact(shot.impact,edge,pulse,{craft,shield:radius*1.05});
            }
            impact=rounds[0].impact+.02;
        }
        if (name==='Missile Evasion Matrix') {
            const w=host.weapon(idOf('Janitor Missile Array')), from=approach(at,aim,210), dir=at.map((v,i)=>(v-from[i])/far(at,from));
            // It homes in, loses the craft among the echoes and spirals away.
            const points=[];
            for (let i=0;i<=40;i++) {
                const k=i/40, turn=Math.max(0,k-.42)/.58, a=turn*turn*13, out=turn*(26+radius);
                const p=mix(from,at.map((v,j)=>v+dir[j]*120),k);
                points.push([p[0]-dir[1]*Math.cos(a)*out,p[1]+dir[0]*Math.cos(a)*out,p[2]+Math.sin(a)*out*.6+turn*26]);
            }
            const shot=round(scene,w,points,1,null,{quiet:true});
            rounds.push(shot);
            scene.impact(shot.impact,points.at(-1),w,{craft});
            impact=1+shot.end*.55/w.speed;
        }
        if (name==='Teleporter') {
            // models/effects.js hides the craft from 2.4 s to 3.05 s.
            to=[aim[0],aim[1],Math.max(at[2],roof(aim[0],aim[1])+radius+6)];
            craft.track=Array.from({length:120},(_,k)=>k/20<2.72?at:to).flat();
            impact=3.07;
        }
        if (/Weapons Control/.test(name)) {
            const wide={Light:9,Medium:13,Heavy:18}[name.split(' ')[0]], tint=[1,.16,.06];
            scene.draw=(t,sprite,streak)=>{
                const on=ramp(t,.9,end), k=Math.min(1,Math.max(0,(t-.9)/.8)), r=wide*(1+2.4*(1-k)**2), lock=k===1?.75+.25*Math.sin(t*16):.8;
                if (!on) return;
                // Brackets close on the target from all sides, then blink.
                const side=[-away[1],away[0],0], up=[0,0,1];
                for (const [x,y] of [[-1,-1],[1,-1],[1,1],[-1,1]]) {
                    const point=(u,v)=>aim.map((c,i)=>c-away[i]*8+side[i]*u*r+up[i]*v*r);
                    streak(point(x,y),point(x*.45,y),1,4,tint,on*lock,.9);
                    streak(point(x,y),point(x,y*.45),1,4,tint,on*lock,.9);
                }
                if (k===1) {
                    sprite(true,aim.map((c,i)=>c-away[i]*8),2.2,7,tint,on*lock,0);
                    streak(aim.map((c,i)=>c-away[i]*8),at.map((c,i)=>c+away[i]*radius),.4,2,tint,on*lock*.7,.6);
                }
            };
        }
        if (name==='Advanced Control System') {
            // It follows several things at once and keeps a line to each.
            const tint=[.12,.5,1], reach=Math.max(46,radius*4);
            scene.draw=(t,sprite,streak,lights)=>{
                const on=ramp(t,.6,end);
                if (!on) return;
                const sweep=(t-.6)*2.4, ring=(c,r,wide,px,a)=>{for (let i=0;i<40;i++) {const p=k=>[c[0]+Math.cos(k/40*2*Math.PI)*r,c[1]+Math.sin(k/40*2*Math.PI)*r,c[2]];streak(p(i),p(i+1),wide,px,tint,a,.7)}};
                ring(at,radius*1.7,.4,2,on*.8);
                ring(at,reach*((t*.6)%1),.4,2,on*(1-(t*.6)%1));
                for (let i=0;i<4;i++) {
                    const a=i*1.571+.5+Math.sin(t*.7+i)*.25, r=reach*(.75+.25*Math.sin(i*2.3)), p=[at[0]+Math.cos(a)*r,at[1]+Math.sin(a)*r,at[2]+Math.sin(i*1.9+t)*6];
                    const seen=Math.min(1,Math.max(0,(t-.9-i*.35)*4))*on;
                    if (!seen) continue;
                    ring(p,4,.4,2,seen);
                    sprite(true,p,2.4,6,tint,seen*(.6+.4*Math.sin(t*12+i)),0);
                    streak(p,at.map((v,j)=>v+(p[j]-v)*radius*1.7/r),.35,1.8,tint,seen*.8,.6);
                }
                for (let j=0;j<10;j++) sprite(true,[at[0]+Math.cos(sweep-j*.09)*radius*1.7,at[1]+Math.sin(sweep-j*.09)*radius*1.7,at[2]],1.6-j*.12,4,[.7,.9,1],on*(1-j/10),0);
                lights.push([...at,60,tint.map(v=>v*on)]);
            };
        }
        const lift=LIFTS[name];
        if (lift) {
            // Whatever it carries comes up a beam from the ground beside it.
            // Take the lowest open spot, on the far side of the craft if it can,
            // so nothing in front hides the lift.
            const {angle}=view(), reach=radius+22, spots=Array.from({length:8},(_,k)=>{
                const a=angle+k*Math.PI/4, x=at[0]+Math.cos(a)*reach, y=at[1]+Math.sin(a)*reach;
                return {p:[x,y,roof(x,y)+1],score:roof(x,y)+14*Math.cos(k*Math.PI/4)};
            });
            const foot=spots.sort((a,b)=>a.score-b.score)[0].p, bay=[at[0],at[1],at[2]-radius*.2], bio=name.startsWith('Bio'), crates=name.startsWith('Cargo');
            scene.draw=(t,sprite,streak,lights)=>{
                const on=ramp(t,.6,end);
                if (!on) return;
                streak(foot,bay,6,14,lift,on*.45,.35);
                for (const k of [0,.5]) {const q=(t*.8+k)%1;sprite(true,mix(foot,bay,q),7*(1-.4*q),10,lift,on*Math.sin(q*Math.PI),4)}
                for (let i=0;i<5;i++) {
                    const q=(t*.42+i/5)%1, a=on*Math.min(1,q*8,(1-q)*8), p=mix(foot,bay,q);
                    if (crates) { if (a>.4) sprite(false,p,2.6,8,[.72,.5,.24],1,5,1,i,t*1.5+i); }
                    else if (bio) {
                        // A specimen in a sealed bubble.
                        sprite(true,p,3.4,10,lift,a,4);
                        sprite(true,[p[0]+Math.sin(t*9+i)*.6,p[1],p[2]+Math.cos(t*7+i)*.6],1.6,5,[.8,1,.6],a,0);
                    } else {
                        // A standing figure: body and head.
                        streak([p[0],p[1],p[2]+1.4],[p[0],p[1],p[2]-1.8],.9,3.4,[1,.95,.85],a,.95);
                        sprite(true,[p[0],p[1],p[2]+2.8],1.1,3.4,[1,.95,.85],a,0);
                    }
                }
                sprite(true,foot,9,12,lift,on*.8,0);
                sprite(true,bay,radius*.7,12,lift,on*(.45+.2*Math.sin(t*6)),0);
                lights.push([...foot,46,lift.map(v=>v*on*1.2)],[...bay,40,lift.map(v=>v*on*.7)]);
            };
        }
        scene.trial=(t,last)=>({shot:last,throttle:.25,burner:0,active:/Teleporter|Shifter/.test(name)?+(t>.3 && t<3.8):ramp(t,start,end)});
        return {rounds,impact,duration:name==='Teleporter'||name==='Dimension Shifter'?4.4:end+.8,to,says:SAYS[name]??'Working'};
    }
    const panel = controls({canvas, enter:host.enter, reset:()=>host.ruins()?.restore(), exit:()=>{host.lend();show(null,0)},
        shooters:Object.fromEntries(Object.entries(CRAFT).map(([key,{name}])=>[key,name])),
        weapons:model => [['weapons','Weapons'],['engines','Engines'],['devices','Equipment']]
            .flatMap(([list,label]) => CRAFT[model][list].map(name => [name,name,label])),
        initial() {
            const {X,Y} = view();
            const tower = instances.filter(it => it.high-it.low>28 && it.radius>12)
                .sort((a,b) => Math.hypot(a.x-X,a.y-Y)-Math.hypot(b.x-X,b.y-Y))[0];
            const x=tower.x+(tower.x>3000?-100:100), y=tower.y+(tower.y>3000?-32:32);
            return [[x,y,Math.max(roof(x,y)+35,tower.high+18)],[tower.x,tower.y,tower.high-8]];
        },
        screen(p) {
            const {X,Y,Z,angle,tilt,s} = view();
            return projection([X,Y,Z],angle,tilt,s,Math.sqrt(2/3)).screen(p);
        },
        focus(a,b) { host.focus(...mix(a,b,.5),Math.min(7,canvas.clientWidth/(2*far(a,b)+40))); },
        pick(u,v,place) {
            const [x,y,z] = host.pick(u,v,true);
            return [x,y,place ? roof(x,y)+40 : z];
        },
        prepare(model,name,place,aim) {
            const kit=CRAFT[model], weapon=kit.weapons.includes(name), [low,high]=host.ruins() ? [-6592,9792] : [0,3200];
            for (const [x,y,z] of [place,aim]) if (x<low || y<low || x>=high || y>=high || z<0 || z>512) throw Error('Choose a point inside the map.');
            // A ground vehicle stands on whatever is below the chosen point.
            const at=model==='tank' ? [place[0],place[1],roof(...place)+3] : place;
            if (at[2]<=roof(...at)) throw Error('Raise the ship above the roof.');
            let loan;
            if (host.library()) loan=host.lend(model,kit.name,[name,...kit.engine && !kit.engines.includes(name) ? [kit.engine] : []],()=>panel.retry());
            if (!loan) throw Object.assign(Error(`${name} is loading.`),{waiting:true});
            const craft = {model,from:0,to:Infinity,track:[...at,...at],facing:model==='tank' ? 0 : Math.atan2(at[1]-aim[1],at[0]-aim[0])};
            const scene = host.damageScene(seeded());
            Object.assign(scene,{ruins:[],crafts:[craft],doom:Infinity,crash:Infinity});
            const finish = shot => {
                scene.ruins.sort((a,b)=>a.t-b.t);
                scene.effects.sort((a,b)=>a.t-b.t);
                return {at,...shot,render:t=>show(scene,t)};
            };
            if (!weapon) {
                const {rounds,impact,duration,to,says}=use(name,craft,loan.effects,(loan.radius/.56)*.62,scene,at,aim);
                return finish({from:at,to,fire:.5,impact,rounds,color:[1,1,1],radius:0,duration,hit:name,result:says,device:true});
            }
            const w=host.weapon(idOf(name));
            if (model==='tank') loan.effects.aim(host.bearing(host.pose(craft,0),aim));
            // The Scout has integral weapons, not a GLB equipment slot.
            const integral=model==='scout' && fittings(model)[0].muzzles;
            const origin=(index,t)=>{
                const tip=integral ? integral[index%integral.length] : loan.muzzle(w.id,index);
                if (!tip) throw Error(`${name} has no fitted muzzle.`);
                const from=host.mount(host.pose(craft,t),tip);
                if (!free(at,from)) throw Error('The muzzle is obstructed. Move the ship.');
                return from;
            };
            const fire=.35, rounds=[], gap=cityGuns[w.row][0]/18;
            const from=origin(0,fire);
            if (/Defense Array/.test(name)) {
                // Point defence: it shoots down a missile on its way in.
                const missile=host.weapon(idOf('Janitor Missile Array')), start=approach(at,aim,230), stop=mix(at,start,w.range*.72/far(at,start));
                const threat=round(scene,missile,[start,stop],fire,null,{quiet:true}), caught=threat.impact;
                rounds.push(threat);
                const releases=Math.floor((caught-fire-far(from,stop)/w.speed)/gap);
                for (let i=releases;i>=0;i--) {
                    const miss=i ? stop.map((v,k)=>v+(start[k]-v)*i*.09+Math.sin(i*2.4+k*2)*5) : stop;
                    const t=caught-i*gap-far(from,stop)/w.speed, barrel=releases-i;
                    const tip=origin(barrel,t);
                    rounds.push(round(scene,w,[tip,miss],t,craft,{barrel}));
                }
                scene.impact(caught,stop,missile,{craft});
                const blast=scene.effects[0].blast;
                rounds.push({...threat,fire:-9,impact:caught,from,to:stop,color:blast.light,radius:blast.r*3,quiet:true});
                return finish({from,to:stop,fire:rounds[1].fire,impact:caught,rounds,color:blast.light,radius:0,duration:caught+3,hit:'Missile',result:'shot down'});
            }
            const {point:to,id,ruin}=surface(from,aim);
            if (far(from,to)>w.range) throw Error(`Out of range · ${w.range} units maximum`);
            const count=BURSTS[name] ?? 1, solid=k=>k>=0 && instances[k].high-instances[k].low>=6;
            const land=(shot,w,k,ruin)=>{
                if (ruin?.solid && ruin.solid.part!=='rubble' && w.damage) {
                    const [a,b]=[shot.path.points.slice(-6,-3),shot.to], cells=ruin.solid.part==='ruin';
                    scene.ruins.push({t:shot.impact,at:[...b],way:cells ? b.map((v,i)=>(v-a[i])/far(a,b)) : null,power:w.damage});
                }
                scene.impact(shot.impact,shot.to,w,{id:solid(k)?k:-1});
                const blast=scene.effects.at(-1).blast;
                rounds.push({...shot,color:blast.light,radius:blast.r*3});
            };
            if (name==='Disruptor Multi-Bomb Launcher') {
                // It opens on the way and the fragments spread over the target.
                const split=mix(from,to,.62), shell=round(scene,w,[from,split],fire,craft), shard=host.weapon(idOf('Disruptor Multi-Bomb Fragment'));
                rounds.push({...shell,color:[.8,.4,1],radius:20});
                scene.impact(shell.impact,split,shard,{craft});
                for (let i=0;i<7;i++) {
                    const a=i*2.4, r=i ? 9+i*3 : 0, goal=[to[0]+Math.cos(a)*r,to[1]+Math.sin(a)*r,to[2]+Math.sin(a*2)*r*.4];
                    const {point,id:struck,ruin}=surface(split,mix(split,goal,1.3));
                    land(round(scene,shard,[split,point],shell.impact+i*.03,craft,{quiet:true}),shard,struck,ruin);
                }
            } else for (let i=0;i<count;i++) {
                const from=origin(i,fire+i*gap);
                let points=[from,to], struck=id, wreck=ruin;
                if (i && w.guided) {
                    // The rest of a salvo fans out and closes in again.
                    const a=i*2.1, reach=far(from,to)*.14, side=[-(to[1]-from[1]),to[0]-from[0]].map(v=>v/far(from,to));
                    const curve=Array.from({length:13},(_,k)=>mix(from,to,k/12).map((v,j)=>v+Math.sin(k/12*Math.PI)*reach*(j<2 ? side[j]*Math.cos(a) : .5+.5*Math.sin(a))));
                    if (curve.slice(1,-1).every((p,k)=>free(curve[k],p))) points=curve;
                } else if (i) {
                    const stray=far(from,to)*.02, goal=aim.map((v,k)=>v+Math.sin(i*2.7+k*1.9)*stray), next=surface(from,mix(from,goal,1.05));
                    points=[from,next.point];
                    struck=next.id;
                    wreck=next.ruin;
                }
                land(round(scene,w,points,fire+i*gap,craft,{barrel:i}),w,struck,wreck);
            }
            rounds.sort((a,b)=>a.impact-b.impact);
            const first=rounds.find(r=>r.w!==w || name!=='Disruptor Multi-Bomb Launcher') ?? rounds[0];
            return finish({from,to:name==='Disruptor Multi-Bomb Launcher' ? to : first.to,fire,impact:first.impact,rounds,color:first.color,radius:first.radius,duration:rounds.at(-1).impact+7,
                hit:ruin?.solid && ruin.solid.part!=='rubble'?'Ruin':solid(id)?'Building':id>=0||ruin?'Terrain':'Point',
                result:w.row===14?'held in stasis':scene.falls.length?'Collapse':solid(id)?`${w.damage}${rounds.length>1?' each':''} damage`:''});
        }
    });
    return panel;
}

function seeded() {
    let state=7;
    return () => (state=(Math.imul(state,1664525)+1013904223)>>>0)/4294967296;
}
