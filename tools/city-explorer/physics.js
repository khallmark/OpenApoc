// A flight leg sweeps an ellipsoid. Stretch Z so the hull is a sphere, then
// measure the shortest distance between the entire segment and each triangle.
function flightSpace(items,vertices,faces,land){
 const sub=(a,b)=>[a[0]-b[0],a[1]-b[1],a[2]-b[2]];
 const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
 const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
 const along=(a,d,t)=>[a[0]+t*d[0],a[1]+t*d[1],a[2]+t*d[2]];
 const unit=t=>Math.max(0,Math.min(1,t));
 // Toronto batches span many city tiles. Use larger buckets there so a
 // late download doesn't allocate a city-sized grid for every district.
 const cityCells=new Map(),districts=new Map();
 function cells(grid,x,y,X,Y,visit){
  const size=grid===districts?256:32;
  for(let j=Math.floor(y/size);j<=Math.floor(Y/size);j++)for(let i=Math.floor(x/size);i<=Math.floor(X/size);i++)
   if(visit(j*1024+i))return true;
  return false;
 }
 function add(low,high,entry){
  const grid=entry.mesh?districts:cityCells;
  cells(grid,low[0],low[1],high[0],high[1],key=>{
   if(!grid.has(key))grid.set(key,[]);
   grid.get(key).push(entry);
  });
 }
 for(const it of items){
  const {x,y,radius:r}=it;
  add([x-r,y-r],[x+r,y+r],{it,low:it.low,high:it.high});
 }
 // The offline build also draws unreplaced voxel faces. Layer 16 is
 // the original box behind a replacement, visible only in diagnostic modes.
 for(let i=0;i<faces.length;i+=8){
  const z=faces[i+2];if(z&16)continue;
  add([32*faces[i],32*faces[i+1]],[32*faces[i]+32,32*faces[i+1]+32],{face:i,low:16*(z&15),high:16*(1+(z&15))});
 }
 // The ruins arrive after the city and change under fire. The index of the city stays.
 function settle(meshes){
  land=meshes;districts.clear();
  for(const mesh of land)add(mesh.low,mesh.high,{mesh,low:mesh.low[2]-(mesh.part==='deck'?2.6:0),high:mesh.high[2]});
 }
 settle(land);
 function corridor(from,to,r){
  if(sweep(from,to,r))return true;
  // Standing still asks whether a place is free.
  if(!land.length||from.x===to.x&&from.y===to.y&&from.z===to.z)return false;
  // A hit can bring the land into a hull that only touched it. Such a hull may move wherever it
  // goes no deeper: as the largest one that fits where it is.
  const fit=gap(from,r);
  if(fit<r&&sweep(from,to,r,{fit}))return true;
  if(to.z<=from.z)return false;
  // Rubble can land on a craft, or under it. It may climb out through that.
  const buried=gap(from,r,'rubble')<r||gap(from,.01,'rubble',32)<.01;
  return buried&&sweep(from,to,r,{fit:gap(from,r,'firm'),part:'firm'});
 }
 // The nearest place where a hull fits, or null. Only if there is none on this side of the land
 // may a surface lie between, for a craft whose middle is in a wall now.
 function free(from,r){
  if(sweep(from,from,r))return from;
  for(const across of [false,true])for(let k=1;k<=(across?48:16);k++)for(let i=0;i<26;i++){
   const [a,b,c]=[i<13?i:i+1].flatMap(n=>[n%3-1,(n/3|0)%3-1,(n/9|0)-1]),far=k/8*r/Math.hypot(a,b,c);
   const to={x:from.x+a*far,y:from.y+b*far,z:from.z+c*far};
   if(sweep(to,to,r)&&(across||sweep(from,to,.01)))return to;
  }
  return null;
 }
 // How far the land is from the middle of a hull, up to its radius. `up` looks above it as well.
 function gap(from,r,part,up=0){
  const found={least:r*r};
  sweep(from,{...from,z:from.z+up},r,{part,found});
  return Math.sqrt(found.least);
 }
 // The land may come as close as `fit`. `part` leaves only its rubble, or all but that. `found`
 // measures the land alone and does not stop at the first contact.
 function sweep(from,to,r,{fit=r,part,found}={}){
  const h=Math.min(8,r),stretch=r/h,rr=r*r,near=fit<r?fit*fit*(1-1e-9):rr;
  const x=Math.min(from.x,to.x)-r,X=Math.max(from.x,to.x)+r;
  const y=Math.min(from.y,to.y)-r,Y=Math.max(from.y,to.y)+r;
  const z=Math.min(from.z,to.z)-h,Z=Math.max(from.z,to.z)+h;
  if(z<0||to.z>=192)return false;
  if(!land.length&&(x<0||y<0||X>=3200||Y>=3200))return false;
  if(land.length){
   if(x< -6592||y< -6592||X>=9792||Y>=9792)return false;
   // Toronto draws ground at 16 outside, and an underlay at 14 under the city.
   // A hull that was already lower when the land arrived may only climb out.
   const floor=(x,y,X,Y)=>x<0||y<0||X>=3200||Y>=3200?16:14;
   const under=from.z-h<floor(from.x-r,from.y-r,from.x+r,from.y+r);
   if(z<floor(x,y,X,Y)&&!(under&&to.z>from.z))return false;
  }
  const d=[to.x-from.x,to.y-from.y,(to.z-from.z)*stretch],dd=dot(d,d);
  function edge(a,b){
   const e=sub(b,a),ee=dot(e,e),de=dot(d,e),ae=dot(a,e),ad=dot(a,d);
   const det=dd*ee-de*de;
   let t=det>0?unit((ad*ee-ae*de)/det):0;
   const u=ee?unit((de*t-ae)/ee):0;
   if(dd)t=unit((ad+u*de)/dd);
   const apart=along(along(a,e,u),d,-t);
   return dot(apart,apart);
  }
  // The square of the distance, or Infinity when it is out of reach.
  function triangle(ax,ay,az,bx,by,bz,cx,cy,cz){
   if(Math.max(ax,bx,cx)<x||Math.min(ax,bx,cx)>X||Math.max(ay,by,cy)<y||Math.min(ay,by,cy)>Y||
      Math.max(az,bz,cz)<z||Math.min(az,bz,cz)>Z)return Infinity;
   const a=[ax-from.x,ay-from.y,(az-from.z)*stretch],b=[bx-from.x,by-from.y,(bz-from.z)*stretch],c=[cx-from.x,cy-from.y,(cz-from.z)*stretch];
   const n=cross(sub(b,a),sub(c,a)),nn=dot(n,n);
   if(!nn)return Infinity;
   const nd=dot(n,d),na=dot(n,a),t=nd?unit(na/nd):0,dist=na-t*nd;
   if(dist*dist>=rr*nn)return Infinity;
   const p=[t*d[0],t*d[1],t*d[2]];
   const inside=(u,v)=>dot(n,cross(sub(v,u),sub(p,u)))>=0;
   return inside(a,b)&&inside(b,c)&&inside(c,a)?dist*dist/nn:Math.min(edge(a,b),edge(b,c),edge(c,a));
  }
  const seen=new Set();
  function blocked(entries){
   for(const entry of entries??[]){
    if(entry.high<z||entry.low>Z||seen.has(entry))continue;
    seen.add(entry);
    const {it,face,mesh}=entry;
    if(it){
     const v=vertices(it);
     for(let i=0;i<v.length;i+=24)if(triangle(v[i],v[i+1],v[i+2],v[i+8],v[i+9],v[i+10],v[i+16],v[i+17],v[i+18])<rr)return true;
    }else if(mesh){
     if(mesh.high[0]<x||mesh.low[0]>X||mesh.high[1]<y||mesh.low[1]>Y||part&&(part==='rubble')!==(mesh.part==='rubble'))continue;
     const {positions:v,indices,scale,origin:o}=mesh;
     // A ruin batch can span hundreds of units. Reject distant triangles
     // in packed coordinates before allocating their world-space points.
     const left=(x-o[0])/scale,right=(X-o[0])/scale,top=(y-o[1])/scale,bottom=(Y-o[1])/scale;
     const point=i=>[o[0]+scale*v[i],o[1]+scale*v[i+1],o[2]+scale*v[i+2]];
     for(let i=0;i<indices.length;i+=3){
      const u=3*indices[i],w=3*indices[i+1],q=3*indices[i+2];
      if(Math.max(v[u],v[w],v[q])<left||Math.min(v[u],v[w],v[q])>right||
         Math.max(v[u+1],v[w+1],v[q+1])<top||Math.min(v[u+1],v[w+1],v[q+1])>bottom)continue;
      const a=point(u),b=point(w),c=point(q);
      let away=triangle(...a,...b,...c);
      if(mesh.part==='deck'){
       a[2]-=2.6;b[2]-=2.6;c[2]-=2.6;
       away=Math.min(away,triangle(...a,...b,...c));
      }
      if(found)found.least=Math.min(found.least,away);
      else if(away<near)return true;
     }
    }else{
     const dir=faces[face+3]&7,p=faces[face+3]>>3,uv=faces[face+4],wh=faces[face+5];
     function corner(i,j){
      const u=(uv&31)+i*(wh&63),v=(uv>>5)+j*(wh>>6);
      return [32*faces[face]+(dir<2?p:u),32*faces[face+1]+(dir<2?u:dir<4?p:v),entry.low+(dir<4?v:p)];
     }
     const a=corner(0,0),c=corner(1,1);
     if(Math.min(triangle(...a,...corner(1,0),...c),triangle(...a,...c,...corner(0,1)))<rr)return true;
    }
   }
  }
  return (found||!cells(cityCells,x,y,X,Y,key=>blocked(cityCells.get(key))))&&
   (!land.length||!cells(districts,x,y,X,Y,key=>blocked(districts.get(key))));
 }
 return Object.assign(corridor,{settle,free});
}

// City units already include VELOCITY_SCALE_CITY (32,32,16). The explorer
// drops the native border and first floor, so level 6 is centered at Z=88.
function encounter(height,downtown,random=Math.random,space){
 const currentSolids=()=>typeof scenery==='undefined'?null:scenery?.solids??null;
 let solids=currentSolids();
 space??=flightSpace(instances,worldVertices,rectangles,solids??[]);
 const level=z=>1+Math.floor(z/16),center=l=>16*l-8;
 const distance=(a,b)=>Math.hypot(a.x-b.x,a.y-b.y,a.z-b.z);
 const heading=(a,b)=>Math.atan2(a.y-b.y,a.x-b.x);
 const delta=a=>Math.atan2(Math.sin(a),Math.cos(a));
 // Toronto extends beyond both edges of the 100-tile city. Reservations
 // must not wrap onto another row or altitude when crossing the curtain.
 const tile=p=>(p.x>>5)+1024*(p.y>>5)+1024*1024*level(p.z);
 const actors=[],pulses=[];
 let ticks=0,remainder=0;

 // Keep skyline checks for initial placement above roofs and weapon sight only.
 const roofs=new Uint8Array(800*800);
 for(let y=0;y<3200;y++)for(let x=0;x<3200;x++){
  const k=(y>>2)*800+(x>>2);
  roofs[k]=Math.max(roofs[k],height[3200*y+x]);
 }
 function clear(x,y,z,r){
  if(x-r<0||y-r<0||x+r>=3200||y+r>=3200||z>=192||z<0)return false;
  for(let j=(y-r)>>2;j<=(y+r)>>2;j++)for(let i=(x-r)>>2;i<=(x+r)>>2;i++){
   if(roofs[j*800+i]>z-Math.min(r,8))return false;
  }
  return true;
 }
 function corridor(a,b,r){
  const steps=Math.ceil(distance(a,b)/3);
  for(let i=1;i<=steps;i++){
   const t=i/steps;
   if(!clear(a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,r))return false;
  }
  return true;
 }
 function visible(v,target){
  if(!corridor(v,target,0))return false;
  const dx=target.x-v.x,dy=target.y-v.y,dz=target.z-v.z;
  for(const a of actors){
   if(a===v||a===target)continue;
   const t=((a.x-v.x)*dx+(a.y-v.y)*dy+(a.z-v.z)*dz)/(dx*dx+dy*dy+dz*dz);
   if(t>0&&t<1&&Math.abs(a.z-v.z-dz*t)<8&&Math.hypot(a.x-v.x-dx*t,a.y-v.y-dy*t)<a.radius)return false;
  }
  return true;
 }
 // Reserve the next segment as well as the current tile. A sidestep can
 // cross a neighbor's path even if both destinations are free.
 function available(v,p){
  for(const other of actors){
   if(other===v)continue;
   const q=other.goal||other;
   if(tile(p)===tile(other)||tile(p)===tile(q))return false;
   const gap=v.radius+other.radius;
   if(Math.max(v.x,p.x)+gap<Math.min(other.x,q.x)||Math.min(v.x,p.x)-gap>Math.max(other.x,q.x)||
      Math.max(v.y,p.y)+gap<Math.min(other.y,q.y)||Math.min(v.y,p.y)-gap>Math.max(other.y,q.y)||
      Math.max(v.z,p.z)+16<Math.min(other.z,q.z)||Math.min(v.z,p.z)-16>Math.max(other.z,q.z))continue;
   for(let i=0;i<=4;i++)for(let j=0;j<=4;j++){
    const dx=v.x+(p.x-v.x)*i/4-other.x-(q.x-other.x)*j/4;
    const dy=v.y+(p.y-v.y)*i/4-other.y-(q.y-other.y)*j/4;
    const dz=v.z+(p.z-v.z)*i/4-other.z-(q.z-other.z)*j/4;
    if(dx*dx+dy*dy<gap*gap&&Math.abs(dz)<16)return false;
   }
  }
  return space(v,p,v.radius);
 }

 // ISO non-4 UFO2P.EXE, vehicle records at 0x189c8c. Loaded speeds
 // include the default engines and VehicleType's light-load bonus.
 function spawn(model,x,y,speed,aggression,range,radius){
  const v={model,x:32*(downtown[0]+x)+16,y:32*(downtown[1]+y)+16,z:center(6),
   speed,aggression,range,radius,altitude:6,mode:1,turn:speed*Math.PI/(36*32*1.5),
   angle:model==='scout'?-Math.PI/2:Math.PI/2,bank:0,pitch:0,goal:null,target:null,
   action:'Patrol',nextAction:0,nextPulse:0};
  while(v.z<center(12)&&(!clear(v.x,v.y,v.z,radius)||!space(v,v,radius)))v.z+=16;
  actors.push(v);
  return v;
 }
 const bike=spawn('bike',0,5,14,120,350,5),valk=spawn('valk',1,3,13,350,600,17);
 spawn('hawk',-1,2,14,450,700,17);
 const scout=spawn('scout',0,-5,12,550,300,21);
 function acquire(v){
  let best=v.range;
  for(const other of actors){
   if((other===scout)===(v===scout)||!other.aggression)continue;
   const d=distance(v,other);
   if(d<best){best=d;v.target=other}
  }
 }
 function neighbor(p,i,j,k){
  return {x:((p.x>>5)+i)*32+16,y:((p.y>>5)+j)*32+16,z:center(level(p.z)+k)};
 }
 // Bounded A* toward the target's column at our own altitude. Keep only
 // the first hop: the target and the other craft can move before arrival.
 function route(v,target){
  const tx=target.x>>5,ty=target.y>>5;
  const remaining=p=>Math.hypot((p.x>>5)-tx,(p.y>>5)-ty,level(p.z)-v.altitude);
  const open=[{p:v,cost:0}],costs=new Map([[tile(v),0]]);
  let closest=Infinity,step;
  for(let n=0;n<80&&open.length;n++){
   let index=0;
   for(let i=1;i<open.length;i++)if(open[i].score<open[index].score)index=i;
   const {p,cost,first}=open[index];open[index]=open[open.length-1];open.pop();
   if(cost>costs.get(tile(p)))continue;
   const left=remaining(p);
   if(first&&left<closest){closest=left;step=first}
   if(first&&(left===0||v.target&&left<=1&&level(p.z)===v.altitude))break;
   for(let k=-1;k<=1;k++)for(let j=-1;j<=1;j++)for(let i=-1;i<=1;i++){
    if(!i&&!j&&!k)continue;
    const q=neighbor(p,i,j,k),id=tile(q),h=level(q.z);
    const toward=h===v.altitude||Math.sign(v.altitude-h)===k;
    const bias=toward ? .5 : 0;
    const g=cost+Math.sqrt(i*i+j*j+k*k)-bias;
    if(costs.get(id)<=g)continue;
    if(first?!space(p,q,v.radius):!available(v,q))continue;
    costs.set(id,g);open.push({p:q,cost:g,score:g+remaining(q),first:first||q});
   }
  }
  return step;
 }
 function sidestep(v,preferred){
  let best=Infinity,step;
  for(let i=0;i<6;i++){
   const q={x:v.x+64*random()-32,y:v.y+64*random()-32,z:v.z+16*Math.sign(v.altitude-level(v.z))};
   const error=Math.abs(distance(q,v.target)-preferred);
   if(error<best&&tile(q)!==tile(v)&&available(v,q)){best=error;step=q}
  }
  return step;
 }
 function dodge(v){
  if(!v.aggression||random()>=[.1,.5,.8,1][v.mode])return;
  const threat=pulses.find(p=>p.target===v&&distance(v,p.to)<v.radius);
  if(!threat)return;
  const choices=[];
  for(let i=-1;i<=1;i++)for(let j=-1;j<=1;j++){
   if(i||j){
    const a=Math.abs(delta(Math.atan2(j,i)-heading(threat.from,v)));
    if(a<Math.PI/2||a>Math.PI*.75)continue;
   }
   for(let k=-1;k<=1;k++){
    const q=neighbor(v,i,j,k);
    if((i||j||k)&&available(v,q))choices.push(q);
   }
  }
  return choices[Math.floor(random()*choices.length)];
 }
 function decide(v){
  if(!v.target){
   v.action='Patrol';
   if(!v.waypoint||tile(v.waypoint)===tile(v)){
    v.waypoint={x:32*(downtown[0]+random()*24-12),y:32*(downtown[1]+random()*24-12),z:center(v.altitude)};
   }
   return route(v,v.waypoint);
  }
  if(ticks>=v.nextAction){
   v.nextAction=ticks+36;
   const step=dodge(v);
   if(step){v.action='Dodging';return step}
  }
  const preferred=v.range/[4,3,2,1.5][v.mode];
  if(distance(v,v.target)<preferred&&visible(v,v.target)){
   v.action='Sidestep';
   return sidestep(v,preferred);
  }
  v.action='Pursuit';
  return route(v,v.target);
 }
 // FlyingVehicleMover advances facing and translation independently. A
 // short hop with a long turn slows down for the whole leg, not each frame.
 function startLeg(v,p){
  const d=distance(v,p),yaw=p.x===v.x&&p.y===v.y?v.angle:heading(v,p);
  const a=delta(yaw-v.angle),omega=Math.sign(a)*Math.min(v.turn,Math.abs(a));
  const turns=omega?Math.floor(a/omega):0;
  let speed=v.speed/36;
  if(Math.max(Math.floor(d/speed)-5,2)<turns)speed*=Math.abs(omega)*38.893;
  v.goal={...p,yaw,omega,turns,speed,move:Math.floor(d/speed)};
 }
 function move(v){
  const p=v.goal;
  if(!p)return;
  // Ease into the sprite's bank state instead of snapping the 3D mesh.
  v.bank+=((p.turns?-Math.sign(p.omega)*.35:0)-v.bank)*.1;
  v.pitch+=((!p.turns&&p.move?Math.sign(p.z-v.z)*.24:0)-v.pitch)*.1;
  if(p.turns){
   p.turns--;
   if(p.turns)v.angle+=p.omega;
   else{v.angle=p.yaw;v.nextAction=ticks}
  }
  if(p.move>1){
   const u=p.speed/distance(v,p);
   v.x+=(p.x-v.x)*u;v.y+=(p.y-v.y)*u;v.z+=(p.z-v.z)*u;p.move--;
  }else{v.x=p.x;v.y=p.y;v.z=p.z;p.move=0}
  if(!p.turns&&!p.move){v.goal=null;v.bank=v.pitch=0}
 }
 function pilot(v,controls){
  v.goal=null;v.bank=v.pitch=0;v.action='Manual';
  controls.angle+=controls.turn*v.turn;
  v.angle+=Math.max(-v.turn,Math.min(v.turn,delta(controls.angle-v.angle)));
  const d=v.speed/36/(Math.hypot(controls.forward,controls.up)||1);
  const q={x:v.x-Math.cos(v.angle)*controls.forward*d,y:v.y-Math.sin(v.angle)*controls.forward*d,z:v.z+controls.up*d};
  if(available(v,q))Object.assign(v,q);
 }
 function advance(dt,controls,paused=false){
  // Toronto publishes a complete mesh list asynchronously. Check once per
  // frame, including manual flight while the rest of the encounter is paused.
  const next=currentSolids();
  if(next!==solids){
   const hit=solids&&next;
   solids=next;
   space.settle(solids??[]);
   for(const v of actors){
    // What a hit leaves can reach a little into a craft that touched the wall.
    const place=hit&&space.free(v,v.radius);
    if(place&&place!==v)Object.assign(v,place,{goal:null});
    if(v.goal&&!space(v,v.goal,v.radius))v.goal=null;
   }
  }
  remainder+=dt*144;
  const count=Math.floor(remainder+1e-9);remainder-=count;
  for(let i=0;i<count;i++){
   if(controls)pilot(controls.v,controls);
   if(paused)continue;
   ticks++;
   while(pulses.length&&pulses[0].end<=ticks)pulses.shift();
   for(const v of actors){
    if(!v.target)acquire(v);
    if(v!==controls?.v){
     if(!v.goal&&ticks>=(v.retry||0)){
      const p=decide(v);
      if(p)startLeg(v,p);else v.retry=ticks+36;
     }
     move(v);
    }
    // Illustrative contact effects only. No timed kills or damage model.
    if(ticks>=v.nextPulse&&v.target&&v.mode!==3){
     v.nextPulse=ticks+144;
     if(distance(v,v.target)<v.range&&visible(v,v.target)){
      const point=({x,y,z})=>({x,y,z});
      pulses.push({from:point(v),to:point(v.target),target:v.target,source:v,end:ticks+72});
     }
    }
   }
  }
 }
 return {bike,valk,scout,actors,pulses,advance,heading,get ticks(){return ticks}};
}
