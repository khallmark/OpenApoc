// The air of the Alien Dimension: a low fog that drifts over the ground, takes on
// the light of lava and crystals, and hides the edge of the world. One pass over
// the finished picture, so a still view only repeats this and the reflections.
const murk=sites&&link(`#version 300 es
out vec2 st;
void main(){st=vec2(gl_VertexID&1,gl_VertexID>>1)*2.;gl_Position=vec4(st*2.-1.,0.,1.);}`,
`#version 300 es
precision highp float;
uniform highp sampler2D depthMap,cloudMap;
uniform highp sampler3D bounce;
uniform vec2 scale;
uniform vec4 basis;
uniform vec3 camera;
uniform float time,night,parted;
uniform vec4 gap;
uniform bool flight;
uniform int steps;
in vec2 st;
out vec4 color;
${viewGLSL}
const float ceiling=150.;
float cloud(vec2 p){return textureLod(cloudMap,p,0.).r;}
// Fog finer than its own height would stand in stripes, so flight reads blurred copies.
float puff(vec2 p,float blur){return textureLod(cloudMap,p,blur).r;}
// Banks roll one way and their wisps another, so the pattern never repeats.
// Folds are where the fog billows toward the light, 0 to 1.
float thickness(vec3 p,vec2 q,float away,out float sick,out float folds){
 // The wisps push the banks about, which tears their edges into fingers.
 float rise=flight?p.z:.12*p.z,fine=flight?0.:1.;
 float wisp=puff((q-vec2(5.,11.)*time+rise*vec2(1.7,-1.1))/360.,4.-fine);
 // A whole map of one tile shows its rows, so from above two turned copies break them up.
 if(!flight){
  float broad=puff(mat2(.8,.6,-.6,.8)*(q-vec2(7.,3.)*time)/1370.,2.),curl=puff(mat2(.28,.96,-.96,.28)*(q+vec2(3.,6.)*time)/610.,2.);
  wisp=.5+1.25*(.26*wisp+.4*broad+.34*curl-.5);
 }
 float bank=puff((q+vec2(9.,4.)*time+150.*(wisp-.5))/(flight?1050.:1730.),3.);
 sick=smoothstep(.44,.62,puff((q-vec2(4.,-2.)*time)/(flight?1900.:2900.)+.31,3.));
 // Close up, threads of it part around the eye. Far away they would only flicker.
 float thread=exp(-away/160.)*(puff((q+vec2(3.,-8.)*time+rise*vec2(.8,-1.3))/110.,3.5-fine)-.5);
 float body=smoothstep(flight?.24:.16,flight?.58:.54,bank+.9*(wisp-.5)+.4*thread);
 folds=clamp(.5+2.2*(wisp-.5)+1.4*thread,0.,1.);
 // It has a top like a cloud bank, with a thin haze above.
 float top=17.+(78.*body+34.*(folds-.4))*(.35+.65*body);
 float over=.2*exp(-max(0.,p.z-15.)/45.)+smoothstep(top,top*.45,p.z);
 // More of it boils up where the ground ends.
 vec2 past=max(-p.xy,p.xy-3200.);
 float edge=max(past.x,past.y);
 // It parts around the selected site, with a torn edge and a last thin haze inside.
 vec2 off=max(gap.xz-q,q-gap.yw);
 float clear=parted*(1.-smoothstep(20.,230.,length(max(off,0.))+150.*(wisp-.5)));
 return (1.-.9*clear)*(flight?.75:1.15)*(1.+4.1*body+2.1*smoothstep(-300.,30.,edge)*(.4+body))*over*(1.-smoothstep(60.,900.,length(max(past,0.))));
}
// Now and then something glows deep in the fog, swells and sinks again.
vec3 stirring(vec2 p){
 float where=puff(p/760.+vec2(.013,-.009)*time,3.),when=puff(p/2600.+vec2(-.011,.017)*time+.6,3.);
 return vec3(.5,.035,.06)*smoothstep(.55,.72,where)*smoothstep(.48,.64,when);
}
vec3 sky(vec3 ray){
 // A low, slow ceiling with a bruise of light behind it.
 float h=max(0.,ray.z);
 vec2 p=(camera.xy+ray.xy*(430.-min(camera.z,300.))/sqrt(h*h+.04)-vec2(9.,4.)*time)/1500.;
 float high=cloud(p*1.7+.4),low=cloud(p+.03*high);
 vec3 dark=mix(vec3(.05,.035,.07),vec3(.03,.021,.052),night),pale=mix(vec3(.37,.27,.36),vec3(.25,.165,.3),night);
 vec3 far=mix(vec3(.29,.24,.31),vec3(.16,.125,.215),night);
 return mix(far,mix(dark,pale,smoothstep(.38,.72,low+.4*(high-.5))),smoothstep(-.02,.3,ray.z));
}
void main(){
 bool open=texture(depthMap,st).r>=1.;
 float d=depth(st);
 // Both cameras move through the world evenly along a pixel's ray.
 vec3 from=worldPoint(st,0.),way=worldPoint(st,1.)-from;
 vec3 even=way*vec3(1.,1.,.8165);
 float unit=length(even),enter=(ceiling-from.z)/way.z,near=flight?0.:enter;
 float far=!open?d:flight?760./unit:(8.-from.z)/way.z;
 if(flight){
  if(way.z<0.)near=max(near,enter);
  else far=from.z<ceiling?min(far,enter):0.;
  far=min(far,760./unit);
 }
 vec3 rgb=vec3(0.);
 float through=1.;
 // Breathing light, slow enough to doubt.
 float pulse=.86+.14*sin(time*.55)*sin(time*.23+1.);
 vec3 air=mix(vec3(.34,.31,.39),vec3(.25,.2,.33),night),ill=mix(vec3(.25,.36,.25),vec3(.13,.28,.21),night);
 if(far>near){
  float jitter=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715)))),before=0.;
  for(int i=0;i<steps;i++){
   // Shorter steps near the eye in flight, even ones from above.
   float f=(float(i)+1.)/float(steps),end=flight?f*f:f,at=mix(before,end,flight?.44+.12*jitter:jitter);
   vec3 p=from+way*mix(near,far,at);
   // From above, every step reads the noise where the ray crosses one height. Any
   // other slant would smear the banks into streaks across the whole map.
   vec2 q=flight?p.xy:p.xy-(p.z-40.)*way.xy/way.z;
   float sick,folds,dense=thickness(p,q,flight?at*far*unit:.12*2./scale.x,sick,folds),span=(end-before)*(far-near)*unit;
   before=end;
   float a=1.-exp(-dense*span*(flight?.0036:.0058));
   vec3 glow=textureLod(bounce,(p+vec3(0.,0.,4.))/vec3(3200.,3200.,192.),0.).rgb;
   // Black at the bottom, pale where it rolls over.
   vec3 lit=mix(air,ill,sick)*(.22+1.15*folds)*(.5+.009*min(p.z,80.))+glow*pulse*mix(.8,1.8,night)+stirring(q)*exp(-p.z/60.);
   rgb+=through*a*lit;through*=1.-a;
  }
 }
 vec3 veil=mix(vec3(.29,.24,.31),vec3(.16,.125,.215),night);
 if(flight&&!open){float a=1.-exp(-max(0.,d*unit-170.)*.0032);rgb+=through*a*veil;through*=1.-a;}
 if(open&&flight){rgb+=through*sky(normalize(even));through=0.;}
 // The corners of the view close in.
 vec2 rim=2.*st-1.;
 float dim=1.-.5*smoothstep(.4,1.9,dot(rim,rim));
 color=vec4(rgb*dim,1.-through*dim);
}`);
const calm=matchMedia('(prefers-reduced-motion: reduce)');
let murkFrame=0,murkCost=0,gap=[0,0,0,0],parted=0,murkTime=0;
/** Lay the fog over the picture on the canvas. The bare model is for looking at shapes. */
function drawMurk(moving){
 if(!sites||lightingPass||$('mesh').getAttribute('aria-pressed')==='true')return;
 clouds??=cloudTile();
 gl.useProgram(murk);
 const loc=name=>gl.getUniformLocation(murk,name);
 gl.activeTexture(gl.TEXTURE12);gl.bindTexture(gl.TEXTURE_2D,targets[2]);
 gl.activeTexture(gl.TEXTURE0);
 gl.uniform1i(loc('depthMap'),12);gl.uniform1i(loc('cloudMap'),13);gl.uniform1i(loc('bounce'),9);
 gl.uniform1f(loc('time'),calm.matches?40:window.sceneTime()/1000);
 gl.uniform1f(loc('night'),sceneLight.night);
 // The gap opens and closes within a second. Another site starts its own.
 const now=performance.now(),step=calm.matches?1:(now-murkTime)/900;murkTime=now;
 if(selectedSite&&gap!==selectedSite.box){gap=selectedSite.box;parted=0}
 parted=Math.max(0,Math.min(1,parted+(selectedSite?step:-step)));
 gl.uniform4fv(loc('gap'),gap);gl.uniform1f(loc('parted'),parted*parted*(3-2*parted));
 gl.uniform1i(loc('steps'),window.touchGPU||moving&&!flying?12:18);
 view(loc);
 gl.disable(gl.CULL_FACE);gl.disable(gl.DEPTH_TEST);gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
 gl.drawArrays(gl.TRIANGLES,0,3);
 gl.disable(gl.BLEND);gl.enable(gl.DEPTH_TEST);gl.enable(gl.CULL_FACE);
 gl.useProgram(program);
}
/** Let the fog drift over a still view. Flights, battles and the ray tracer draw their own frames. */
function driftMurk(){
 clearTimeout(murkFrame);
 if(!sites||calm.matches||document.hidden||flying||playing||queued||sunHour===null||lightingPass||tracing()||!picture.hidden||gl.isContextLost())return;
 // A gate lies over the fog and moves by its own clock.
 if(!gatePlay.hidden)return;
 // Lava moves under the fog, so refresh the scene as well as the overlay.
 murkFrame=setTimeout(()=>requestAnimationFrame(()=>{
  if(queued||flying||playing||!targetW||city.width!==targetW||city.height!==targetH)return;
  const from=performance.now();
  draw();
  requestAnimationFrame(()=>{murkCost=performance.now()-from});
 }),Math.max(24,Math.min(100,murkCost*.5)));
}
