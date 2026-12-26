// Project the same world point on each frame, including while the pilot turns.
function stormPoint([x,y,z]){
 const a=Math.cos(angle),b=Math.sin(angle),t=Math.sin(tilt),c=Math.cos(tilt);
 const forward=(x-X)*a+(y-Y)*b,up=(z-Z)*Math.sqrt(2/3);
 const depth=-forward*c-up*t;
 if(flying && depth<2)return null;
 const scale=flying?flightZoom/depth:s;
 return [innerWidth/2+scale*((x-X)*b-(y-Y)*a),innerHeight/2-scale*(up*c-forward*t),scale];
}
function roofHeight(x,y){
 return x>=0 && y>=0 && x<3200 && y<3200?height[Math.floor(x)+3200*Math.floor(y)]:0;
}
function exposed([x,y,z]){
 if(Math.abs(roofHeight(x,y)-z)>1)return false;
 const range=flying?Math.hypot(X-x,Y-y):Math.min(465,(165-z)*vertical(tilt)/Math.sin(tilt));
 const dx=flying?(X-x)/range:Math.cos(angle),dy=flying?(Y-y)/range:Math.sin(angle);
 const dz=flying?(Z-z)/range:Math.sin(tilt)/vertical(tilt);
 for(let i=1;i<range;i+=1.5)if(roofHeight(x+dx*i,y+dy*i)>z+dz*i+1)return false;
 return true;
}
function chooseRoof(){
 let score=-Infinity,hit;
 for(const point of rooftops){
  // Keep the impact inside the skyline even if adaptive resolution drops mid-flash.
  if(flying && (point[2]<=32 || Math.hypot(point[0]-X,point[1]-Y)>325))continue;
  const screen=stormPoint(point);
  if(!screen)continue;
  const u=screen[0]/innerWidth,v=screen[1]/innerHeight;
  if(u<.08 || u>.92 || v<.16 || v>.84)continue;
  const rank=window.chance()+point[2]/120-2*Math.hypot(u-.5,v-.48);
  if(rank>score && exposed(point)){score=rank;hit=point}
 }
 return hit;
}
function roofArcs([x,y,z]){
 const arcs=[];
 for(let i=0;i<8;i++){
  const angle=(i+window.chance()*.5)*Math.PI/4,dx=Math.cos(angle),dy=Math.sin(angle);
  const arc=[[x,y,z]],length=9+window.chance()*17;
  for(let r=1;r<length;r+=1.3){
   const jitter=window.chance()*1.8-.9,u=x+r*dx-jitter*dy,v=y+r*dy+jitter*dx;
   const h=roofHeight(u,v);
   if(h<22 || Math.abs(h-z)>4)break;
   arc.push([u,v,h+.45]);
  }
  if(arc.length>2)arcs.push(arc);
 }
 return arcs;
}
// Project a fixed set of world-space segments with the current flight frame.
// Expand them in pixels so narrow forks survive changes in render resolution.
function flightBolt(){
 const bolt=link(`#version 300 es
 layout(location=0) in vec4 a;
 layout(location=1) in vec4 b;
 uniform vec4 basis;
 uniform vec3 eye;
 uniform vec2 viewport;
 uniform float focal;
 out vec2 offset;
 flat out vec2 depths;
 flat out float span,strength;
 vec3 view(vec3 point){
  vec3 p=point-eye;
  float f=dot(p.xy,basis.xy),z=p.z*sqrt(2./3.);
  return vec3(dot(p.xy,vec2(basis.y,-basis.x)),z*basis.w-f*basis.z,-f*basis.w-z*basis.z);
 }
 void main(){
  vec3 u=view(a.xyz),v=view(b.xyz);
  if(max(u.z,v.z)<1.){gl_Position=vec4(2.,2.,2.,1.);return;}
  if(u.z<1.)u=mix(u,v,(1.-u.z)/(v.z-u.z));
  if(v.z<1.)v=mix(v,u,(1.-v.z)/(u.z-v.z));
  vec2 start=focal*u.xy/u.z,line=focal*v.xy/v.z-start;
  span=length(line);
  vec2 axis=span>.001?line/span:vec2(1.,0.);
  offset=vec2(gl_VertexID<2?-6.:span+6.,(gl_VertexID&1)==0?-6.:6.);
  vec2 pos=start+axis*offset.x+vec2(-axis.y,axis.x)*offset.y;
  gl_Position=vec4(2.*pos/viewport,0.,1.);
  depths=1./vec2(u.z,v.z);
  strength=a.w;
 }`, `#version 300 es
 precision highp float;
 uniform highp sampler2D depthMap;
 uniform float power;
 in vec2 offset;
 flat in vec2 depths;
 flat in float span,strength;
 out vec4 color;
 void main(){
  float x=clamp(offset.x,0.,span);
  float z=1.-.5*mix(depths.x,depths.y,x/max(.001,span));
  if(z>texelFetch(depthMap,ivec2(gl_FragCoord.xy),0).r+.000002)discard;
  float r=length(offset-vec2(x,0.));
  float core=1.-smoothstep(.24,1.65,r);
  float alpha=power*strength*(core+.45*exp(-r*.52));
  color=vec4(mix(vec3(.23,.48,1.),vec3(.91,.98,1.),core),1.)*min(alpha,1.);
 }`);
 const vao=gl.createVertexArray(),buffer=gl.createBuffer();
 gl.bindVertexArray(vao);gl.bindBuffer(gl.ARRAY_BUFFER,buffer);
 for(let i=0;i<2;i++){
  gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,32,16*i);gl.vertexAttribDivisor(i,1);
 }
 gl.bindVertexArray(null);
 const loc=name=>gl.getUniformLocation(bolt,name);
 let last,count;
 return power=>{
  if(last!==arcs){
   last=arcs;
   const data=[];
   function segment(a,b,k){data.push(...a,k,...b,0)}
   function fork(p,dx,dy,dz,n,k){
    for(let i=0;i<n;i++){
     const step=dz/n,jitter=()=>step*(window.chance()-.5)*.94;
     const q=[p[0]+dx/n+jitter(),p[1]+dy/n+jitter(),p[2]+step];
     if(k===1){
      const mid=[(p[0]+q[0])*.5+jitter()*.42,(p[1]+q[1])*.5+jitter()*.42,p[2]+step*.5];
      segment(p,mid,k);segment(mid,q,k);
     }else segment(p,q,k);
     p=q;
     if(k===1 && i%7===4)fork(p,(window.chance()-.5)*65,(window.chance()-.5)*65,32,9,.43);
    }
   }
   fork(impact,0,0,520,80,1);
   for(const arc of arcs)for(let i=1;i<arc.length;i++)segment(arc[i-1],arc[i],.78);
   gl.bindBuffer(gl.ARRAY_BUFFER,buffer);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(data),gl.DYNAMIC_DRAW);
   count=data.length/8;
  }
  gl.useProgram(bolt);gl.bindVertexArray(vao);
  gl.uniform4f(loc('basis'),Math.cos(angle),Math.sin(angle),Math.sin(tilt),Math.cos(tilt));
  gl.uniform3f(loc('eye'),X,Y,Z);gl.uniform2f(loc('viewport'),targetW,targetH);
  gl.uniform1f(loc('focal'),flightZoom*targetW/innerWidth);
  gl.uniform1i(loc('depthMap'),12);gl.uniform1f(loc('power'),power);
  gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
  gl.drawArraysInstanced(gl.TRIANGLE_STRIP,0,4,count);
  gl.disable(gl.BLEND);gl.bindVertexArray(null);
 };
}
let drawBolt,impact,channel,arcs,flash=0,waterTime=-1,lastWater=-Infinity;
function stormFrame(ctx,time,age,power,newStrike){
 if(newStrike){
  impact=chooseRoof();
  if(impact){
   channel=lightning(0,innerHeight);
   arcs=roofArcs(impact);
  }
 }
 const active=ctx && hangar.hidden;
 const detailed=flying || s*targetW/innerWidth>=.85;
 const changed=flash!==power || active && detailed && time-lastWater>=(window.touchGPU?83:50) || !active && waterTime>=0;
 flash=active?power:0;waterTime=active?time*.001:-1;
 if(changed && !document.hidden && !tracing() && !queued && !inMotion && targetW && !lightingPass && sunHour!==null && picture.hidden &&
    (!flying || paused && hangar.hidden) && !gl.isContextLost()){
  lastWater=time;reflectScene();
 }
 if(!flash || !impact)return;
 paintStrike(ctx,age);
 return paintStrike;
}
function paintStrike(ctx,age){
 if(flying)return;
 const p=stormPoint(impact);
 if(!p || !exposed(impact))return;
 const [x,y,scale]=p;
 ctx.save();ctx.translate(x,y-innerHeight);ctx.globalAlpha=flash;ctx.lineJoin='round';
 ctx.shadowColor='#98baff';ctx.shadowBlur=14;ctx.strokeStyle='#779fff';ctx.lineWidth=3;ctx.stroke(channel);
 ctx.shadowBlur=4;ctx.strokeStyle='white';ctx.lineWidth=1.3;ctx.stroke(channel);
 ctx.restore();
 ctx.save();ctx.globalCompositeOperation='lighter';ctx.globalAlpha=Math.sqrt(flash);
 const glow=ctx.createRadialGradient(x,y,0,x,y,clamp(scale*7,10,64));
 glow.addColorStop(0,'#e8ffff');glow.addColorStop(.26,'#509cffb0');glow.addColorStop(1,'#245aff00');
 ctx.fillStyle=glow;ctx.fillRect(x-64,y-64,128,128);
 ctx.shadowColor='#66bcff';ctx.shadowBlur=6;ctx.strokeStyle='#affaff';ctx.lineWidth=1.3;
 for(const [index,arc] of arcs.entries()){
  ctx.beginPath();ctx.moveTo(x,y);
  const end=arc.length*(.75+.25*Math.cos(index*5+age*.036));
  for(let i=1;i<end;i++){
   const q=stormPoint(arc[i]);if(!q)break;
   ctx.lineTo(q[0],q[1]-Math.sin(i*7+age*.042)*1.6);
  }
  ctx.stroke();
 }
 ctx.restore();
}
