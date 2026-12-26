// How a named material answers light. City and Ground Enhanced share this; the
// materials are in materials/.
import {gather, names, number} from './materials/index.js';

const decimal=v=>Number.isInteger(v) ? `${v}.` : String(v), finish=new Map(gather('finish'));
// Roughness, mirror at the center, metal, velvet edge.
export const finishGLSL = `
const vec4 finishes[${names.length-1}]=vec4[${names.length-1}](
    ${names.slice(1).map(name=>`vec4(${finish.get(name).map(decimal)})`).join(',')});`;

// Fine grain belongs to the object and fades before it can shimmer. p is a place
// in the world with equal axes in Ground, near is 1 up close, and wide is how much of
// the world one pixel covers. grain2 is the noise of each renderer.
//
// grain3 is for grain that runs through a solid, such as wood fibre and concrete. A
// material asks for up to three in "grain": where to read each, and how much it
// shows, so that one nobody can see costs nothing. They come back in grain.xyz. Only
// the loop below may call grain3. Called from each material, or three times in a row
// there, it made a Mac take 175 ms for a Battlescape frame instead of 7.
export const detailGLSL = `
float grainAt(vec3 p) { return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453); }
float grain3(vec3 p) {
    vec3 i=floor(p), f=fract(p);
    f=f*f*(3.-2.*f);
    vec4 a=vec4(grainAt(i),grainAt(i+vec3(1,0,0)),grainAt(i+vec3(0,1,0)),grainAt(i+vec3(1,1,0)));
    vec4 b=vec4(grainAt(i+vec3(0,0,1)),grainAt(i+vec3(1,0,1)),grainAt(i+vec3(0,1,1)),grainAt(i+vec3(1,1,1)));
    vec4 m=mix(a,b,f.z);
    vec2 q=mix(m.xy,m.zw,f.y);
    return mix(q.x,q.y,f.x);
}
void materialDetail(int number, vec3 p, vec3 n, float near, inout vec3 paint, inout vec4 m) {
    float wide=length(fwidth(p));
    mat3 at=mat3(0.);
    vec3 shows=vec3(0.), grain=vec3(.5);
${gather('grain').map(([name,code])=>`    if (number==${number(name)}) {${code}
    }`).join('\n')}
    for (int i=0;i<3;i++) if (shows[i]>0.) grain[i]=grain3(at[i]);
${gather('detail').map(([name,code])=>`    if (number==${number(name)}) {${code}
    }`).join('\n')}
}`;

export const sheenGLSL = `
vec3 toLinear(vec3 c) { return pow(max(c,vec3(0.)),vec3(2.2)); }
vec3 toDisplay(vec3 c) { return pow(max(c,vec3(0.)),vec3(1./2.2)); }
// GGX, as in models/live.js. Roughness is squared once, here.
float sheenOf(vec3 n, vec3 eye, vec3 light, float rough) {
    float a=max(.0025,rough*rough), k=a*.5, facing=max(0.,dot(n,light)), seen=max(.001,dot(n,eye));
    float h=max(0.,dot(n,normalize(light+eye))), d=h*h*(a*a-1.)+1.;
    return a*a/(d*d)*.25*facing/((facing*(1.-k)+k)*(seen*(1.-k)+k));
}`;

// The highlight of each shot, fire or lamp near a named surface. It lies where
// the surface mirrors the light toward the eye, so it follows both. Needs
// nearbyGLSL. The paint is linear, and m is an entry of finishes.
export const nearbySheenGLSL = `
vec3 nearbySheen(vec3 world, vec3 n, vec3 eye, vec3 paint, vec4 m) {
    vec3 rgb=vec3(0.), tint=mix(vec3(1.),paint/max(.02,max(paint.r,max(paint.g,paint.b))),m.z);
    m.y*=mix(1.,min(1.,.05+1.3*sqrt(dot(paint,vec3(.3,.59,.11)))),m.z);
    for (int i=0;i<8;i++) {
        if (i>=nearbyCount) break;
        vec3 delta=(nearbySource[i].xyz-world)*vec3(1.,1.,nearbyRise);
        float d=length(delta), fall=max(0.,1.-d/nearbySource[i].w);
        vec3 way=delta/max(d,.001);
        // A lamp has a size, so it never shrinks to a spark.
        float wide=min(1.,m.x+2.5/max(d,4.));
        float power=nearbyColor[i].w*fall*fall*sheenOf(n,eye,way,wide);
        if (power<.002) continue;
#ifdef NEARBY_WALLS
        power*=nearbyPath(world+n*vec3(3.,3.,2.),nearbySource[i].xyz);
#endif
        rgb+=nearbyColor[i].rgb*(m.y*tint+(1.-m.y)*pow(1.-max(0.,dot(eye,normalize(way+eye))),5.))*power;
    }
    return rgb/(1.+.7*max(rgb.r,max(rgb.g,rgb.b)));
}`;

// What the "Materials" pass paints each material. Textured models are dark blue, and
// unnamed surfaces are magenta.
export const chartGLSL = `
vec3 chartOf(int number) {
    const vec3 chart[27]=vec3[27](vec3(.45),vec3(.25,.45,.85),vec3(.9,.95,1.),vec3(.6,.7,.78),vec3(.6,.36,.15),
        vec3(.85,.35,.45),vec3(.4,.2,.1),vec3(.95,.6,.2),vec3(.3,.75,.95),vec3(.1,.9,.9),vec3(.7,.65,.5),
        vec3(.95,.93,.8),vec3(.95,.8,.1),vec3(.4,.8,.2),vec3(.85,.8,.95),vec3(.1,.6,.15),vec3(1.,1.,.35),
        vec3(.3,.32,.4),vec3(1.,.4,.05),vec3(.75,.45,1.),vec3(.8,.25,.3),vec3(.55,.75,.3),vec3(.72,.5,.25),
        vec3(.6,.15,.4),vec3(.45,.1,.1),vec3(.9,.87,.7),vec3(.1,.35,.6));
    return number>0 ? chart[number-1] : number<0 ? vec3(.12,.15,.24) : vec3(1.,0.,1.);
}`;
