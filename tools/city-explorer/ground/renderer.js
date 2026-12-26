import {effects, sceneFx, lensGLSL, LIGHT_WALLS} from './effects.js';
import {RISE} from './battle.js';
import {casinoGLSL, GAME_CODES} from './casino.js';
import {piles, settle} from './remains.js';
import {groundLight, nearbyGLSL, bindNearby} from '../scene-light.js';
import {finishGLSL, detailGLSL, sheenGLSL, nearbySheenGLSL, chartGLSL} from '../surface-light.js';
import {choose} from '../models/tiers.js';
import {LAMP_LIGHT, LAMP_GLOW, beamAt, lampGLSL, haloVertex, haloFragment, haloSlices, clearPath, detail, findLamps, glowTable, lampRooms, markRooms, retraceLamps, sealBlock, traceLamps} from './lamps.js';

// City explorer's light projection, fitted to the current tactical map.
// Tactical z steps project to twice the height of a horizontal texel.
const COATS = 28; // Texture units above those of the ray tracers.
const eyeGLSL = `
uniform vec4 eyeAt; // Where the eye stands, on equal axes, and 1. Zero without perspective.
vec3 eyeward(vec3 p) {
    return eyeAt.w==0. ? vec3(angle.xy*angle.w,angle.z) : normalize(eyeAt.xyz-p*vec3(1.,1.,1.633));
}`;
const lighting = `
uniform vec4 angle;
${eyeGLSL}
uniform vec3 center;
uniform bool casting, glazing, overhead;
const vec3 sun=vec3(-.72,.46,1.);
vec3 lightSpace(vec3 world) {
    vec3 p=world-center;
    vec2 extent=center.xy+center.z*abs(sun.xy)+4.;
    return .5+.5*vec3((p.xy-p.z*sun.xy)/extent,-p.z/(center.z+1.));
}
// Straight down from the sky. The nearest surface in each texel is the
// roof that shelters everything below it, whatever floor the camera cuts.
vec3 skySpace(vec3 world) {
    vec3 p=world-center;
    return .5+.5*vec3(p.xy/(center.xy+4.),-p.z/(center.z+1.));
}
float skyHeight(float depth) {
    return center.z+(1.-2.*depth)*(center.z+1.);
}`;

// Shared by the surface, composite and rain passes so that puddles,
// ripples and splashes agree on where water collects.
const weatherNoise = `
float hash(vec2 p) { return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453); }
float noise(vec2 p) {
    vec2 i=floor(p), f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1.,0.)),f.x),mix(hash(i+vec2(0.,1.)),hash(i+1.),f.x),f.y);
}
float puddles(vec2 xy) {
    return smoothstep(.5,.63,.65*noise(xy*.043)+.35*noise(xy*.17+3.1));
}
vec2 octEncode(vec3 n) {
    n/=abs(n.x)+abs(n.y)+abs(n.z);
    vec2 e=n.z>=0. ? n.xy : (1.-abs(n.yx))*vec2(n.x>=0. ? 1. : -1.,n.y>=0. ? 1. : -1.);
    return e*.5+.5;
}
vec3 octDecode(vec2 e) {
    e=e*2.-1.;
    vec3 n=vec3(e,1.-abs(e.x)-abs(e.y));
    float t=max(-n.z,0.);
    n.xy+=vec2(n.x>=0. ? -t : t,n.y>=0. ? -t : t);
    return normalize(n);
}`;

const projection = `
${lighting}
${lensGLSL}
layout(location=2) in vec4 cell;
uniform vec2 scale, pan;
out vec2 fieldUV;
out vec3 world;
vec4 project(vec3 p) {
    world=p;
    if (casting) return vec4(2.*(overhead ? skySpace(p) : lightSpace(p))-1.,1.);
    vec3 v = (p-center) * vec3(1.41421356,1.41421356,2.30940108);
    float depth = dot(v.xy,angle.xy);
    vec2 screen = vec2(dot(v.xy,vec2(angle.y,-angle.x)), v.z*angle.w-depth*angle.z);
    fieldUV=screen*vec2(1.,-1.);
    return throughLens(screen*scale+pan, depth*angle.w+v.z*angle.z);
}`;

const vertex = `#version 300 es
${projection}
${weatherNoise}
layout(location=0) in vec3 position;
layout(location=1) in vec3 surface;
layout(location=3) in vec2 spriteUV;
layout(location=4) in float behind;
layout(location=5) in float weave;
layout(location=6) in vec3 sheet; // Smooth color of an unframed pane, or black
layout(location=7) in uvec2 coat; // Place on a library model's picture, and its layer from 1
uniform vec2 floors;
uniform bool walls, classic, decal, frames;
uniform int metal;
uniform vec3 shell;
uniform int layer;
uniform float spin;
uniform vec3 pivot, axle;
out vec2 uv;
out vec2 padXY;
out vec2 spindle;
out vec3 shellNormal;
flat out float dither;
flat out vec3 tint;
flat out int tissue;
flat out vec3 normal;
flat out int coating, upright;
flat out vec3 grainway;
out vec3 smoothed;
out float openness;
flat out int cutout;
flat out int finish;
flat out int sprite;
flat out vec3 slab; // The corner of a carpet's sprite, and 1 if it is speckled.
uniform ivec4 carpet; // Sprites plus one. The native viewer leaves it at zero.
uniform uvec4 speckled[2]; // One bit for each speckled carpet that Enhanced names.
void main() {
    int kind = int(cell.w) & 3;
    slab=vec3(-1.);
    dither=weave;
    tint=sheet;
    // Slim glass wall posts share the membrane finish with alien tissue.
    tissue=metal==3 && kind==3 ? 1 : 0;
    if (layer>0 && int(weave)+1!=layer) {
        gl_Position=vec4(2.,2.,2.,1.);
        return;
    }
    bool curtain=glazing && spriteUV.x==-251.;
    if (cell.z<floors.x || cell.z>floors.y || (!walls && (kind==1 || kind==2 || curtain))) {
        gl_Position=vec4(2.,2.,2.,1.);
        return;
    }
    cutout = int(cell.w) & 4;
    // The original never drew the north and west sides of a wall.
    bool rear=!classic && !decal && spriteUV.y<127.5 && ((kind==1 && surface.x<-.9) || (kind==2 && surface.y<-.9));
    float id = rear ? behind : floor(cell.w/8.);
    sprite=int(id);
    vec2 base = vec2(mod(id,32.)*64.,floor(id/32.)*80.)+vec2(8.,16.);
    vec3 origin = cell.xyz*vec3(24.,24.,20.);
    normal=vec3(0.,0.,1.);
    finish=0;
    if (classic || decal) {
        vec2 q = vec2(gl_VertexID & 1, (gl_VertexID >> 1) & 1);
        if (classic) {
            // The shared translation of the sprite origin cancels when framing
            // the scene. Adjacent tile centers advance by (±24,12) or (0,-40).
            uv = base + q*vec2(49.,65.);
            gl_Position = project(origin);
            gl_Position.xy += (uv-base-vec2(24.,40.))*vec2(1.,-1.)*scale;
            return;
        }
        // Decorative sprites with neither mask get an alpha-tested plane.
        vec3 local = vec3(q*24.,2.1);
        if (kind==1) local=vec3(.1,q.x*24.,q.y*20.);
        if (kind==2) local=vec3(q.x*24.,.1,q.y*20.);
        if (kind==3) local=vec3(q.x*24.,24.-q.x*24.,q.y*20.);
        if (kind==1) normal=vec3(1.,0.,0.);
        if (kind==2) normal=vec3(0.,1.,0.);
        if (kind==3) normal=normalize(vec3(1.,1.,0.));
        if (dot(normal.xy,angle.xy)<0.) normal.xy=-normal.xy;
        uv=base+vec2(24.+local.x-local.y,40.+.5*(local.x+local.y)-2.*local.z);
        gl_Position=project(origin+local);
        return;
    }
    vec3 point=position;
    normal=surface;
    if (metal==4) {
        // Quarter ellipses. Domes turn about the axis behind the glass,
        // necks about the one in front of it. Straight panels have no
        // curvature along their extrusion. Keep the outward normals
        // continuous across the seams before orienting them to the eye.
        // Tiles are 24 texels square and 20 high, and heights are drawn
        // 1.633 times taller on screen.
        float radius=shell.x, rise=shell.y;
        vec2 side=sign(surface.xy);
        vec2 radial=(position.xy-12.+12.*side)*abs(side);
        if (shell.z==1.) {
            vec2 axis=12.+12.*side-position.xy;
            float reach=max(.001,length(axis));
            radial=axis/reach*max(0.,24.-reach);
        }
        float height=surface.z<0. ? 20.-position.z : position.z-20.+rise;
        shellNormal=vec3(radial/radius,sign(surface.z)*height/rise*radius/(rise*1.633));
        // Flat gussets fill the corners beyond a neck.
        if (abs(surface.z)>.999) shellNormal=surface;
    }
    if (spin!=0.) {
        // Turn in real space: a vertical unit is 1.633 horizontal ones.
        float c=cos(spin), s=sin(spin);
        vec3 r=(point-pivot)*vec3(1.,1.,1.633);
        r=r*c+cross(axle,r)*s+axle*dot(axle,r)*(1.-c);
        point=pivot+r/vec3(1.,1.,1.633);
        normal=normal*c+cross(axle,normal)*s+axle*dot(axle,normal)*(1.-c);
    }
    // Panes show both sides. A solid membrane shows only its near side.
    vec3 toward=casting ? sun*vec3(1.,1.,1.633) : eyeward(origin+point);
    if ((glazing || frames) && !curtain && metal!=3 && dot(normal,toward)<0.) normal=-normal;
    if (!overhead && dot(normal,toward)<=0.) {
        gl_Position=vec4(2.,2.,2.,1.);
        return;
    }
    gl_Position=project(origin+point);
    // Break exact ties between coplanar features, walls and floors. Decor
    // wins on a wall's inner face. The wall wins on its outer face and top,
    // so goods stacked against it don't show on the outside. Masonry blocks
    // are part of the building and keep their own faces.
    bool outer=kind==3 && ((behind<65535. && ((normal.x<-.9 && point.x<.01) || (normal.y<-.9 && point.y<.01))) ||
                           (behind<65534. && normal.z>.5 && point.z>19.99));
    gl_Position.z-=(outer ? .5 : float(kind))*.000001*gl_Position.w;
    finish=int(max(0.,-spriteUV.x));
    uv=finish>0 ? vec2(-8.*spriteUV.x+4.,4.) : base+spriteUV;
    coating=-1;
    if (spriteUV.y>127.5) {
        // Enhanced props. enhanced.js packs the surface into the two numbers.
        int bits=int(spriteUV.y)-128, look=int(abs(spriteUV.x));
        smoothed=octDecode(vec2(bits&511,(bits>>9)&511)/510.);
        if (spin!=0.) smoothed=smoothed*cos(spin)+cross(axle,smoothed)*sin(spin)+axle*dot(axle,smoothed)*(1.-cos(spin));
        openness=float(bits>>18)/15.;
        finish=1023;
        if (spriteUV.x>0.) {
            coating=15;
            uv=base+vec2(look&511,look>>9)/8.;
        } else {
            coating=(look>>8)&15;
            upright=look>>20&1;
            float turn=float((look>>12)&255)*.0245436926;
            grainway=vec3(cos(turn),sin(turn),0.);
            uv=vec2(8*(look&255)+4,4.);
        }
        int layer=int(coat.x>>12u|(coat.y>>12u)<<4u);
        if (layer>0) {
            coating=16;
            // A game is -2 or less, and shines like a lamp. A picture brings its prop's dull flag.
            grainway=layer>${255-GAME_CODES} ? vec3(float(layer-257),1.,.4) : vec3(float(layer-1),spriteUV.x<0. ? float(look>>21) : 0.,0.);
            padXY=vec2(coat&4095u)/4095.;
        } else if (coat.x>0u) {
            coating=16;
            grainway=vec3(-1.,float(coat.x)/128.,float(coat.y)/4095.);
        }
    // Painted props: a plain coat, without the generated grain.
    } else if (finish>0 && spriteUV.y>.5) finish+=512;
    if (kind==0 && finish==0 && surface.z>.9) {
        bool speck=id<256. && (speckled[int(id)>>7][(int(id)>>5)&3]>>uint(int(id)&31)&1u)==1u;
        if (speck || any(equal(ivec4(id)+1,carpet))) slab=vec3(base,speck);
    }
    // The stone plinth has square corners outside the turned metalwork.
    if (metal==2 || (metal==1 && length(position.xy-12.)<12.)) {
        spindle=position.xy-12.;
        finish=255+metal;
    }
    if (finish>0 && spriteUV.y<0.) {
        int quarter=int(-spriteUV.y)-1;
        padXY=position.xy-24.*vec2(quarter&1,quarter>>1);
        // All vertices on a lens belong to the same spoke. Interpolate
        // the offset across the dome, including across the quadrant join.
        if (finish==216) {
            if (length(padXY)<4.) padXY/=3.85;
            else {
                vec2 p=abs(padXY);
                vec2 axis=min(p.x,p.y)<2. ? vec2(1.,0.) : vec2(.8660254,.5);
                vec2 centre=17.3*sign(padXY)*(p.x>p.y ? axis : axis.yx);
                padXY=(padXY-centre)/1.97;
            }
        }
        finish=-finish;
    }
}`;

// The travel clock and radius follow the whole shaft. A cutaway moves
// the clipping planes and the two rims, never the rings or particles.
const fluxVertex = `#version 300 es
${projection}
uniform float phase;
uniform vec3 beam;
uniform vec2 floors;
uniform bool walls;
out vec2 q;
flat out int kind;
flat out float strength;
float radius(float z) {
    return mix(19.5,24.,clamp((z-3.6)/16.4,0.,1.));
}
void main() {
    int i=gl_VertexID/6;
    int corner=int[6](0,1,2,2,1,3)[gl_VertexID%6];
    q=vec2(corner&1,corner>>1)*2.-1.;
    vec3 p=cell.xyz*vec3(24.,24.,20.)+vec3(24.,24.,0.);
    float height=20.*beam.x;
    float lo=max(3.6,(floors.x-cell.z)*20.);
    float hi=min(height,(floors.y+1.-cell.z)*20.);
    // Looking down the shaft stacks many additive lights on the fan.
    float exposure=1./(1.+.55*smoothstep(.74,1.,angle.z)*(hi-lo)/20.);
    vec2 right=vec2(angle.y,-angle.x);
    gl_Position=vec4(2.,2.,2.,1.);
    if (i>=12 && i<18 && !walls) return;
    if (i<12) {
        kind=1;
        float a=float(i)*.52359878;
        strength=.72+.28*cos(2.*a-6.283185*phase);
        float z=mix(lo,hi,q.y*.5+.5);
        q.y=(z-3.6)/16.4;
        p+=vec3(17.3*vec2(cos(a),sin(a))+right*q.x*3.5,z);
    } else if (i<14) {
        kind=4;
        float z=i==12 ? lo : hi;
        strength=i==12 ? .63 : .95;
        p+=vec3(q*radius(z)/.86,z);
    } else if (i<18) {
        // Tangents to each side of the flare, then the vertical tube.
        kind=3;
        float z0=i<16 ? lo : max(lo,20.);
        float z1=i<16 ? min(hi,20.) : hi;
        if (z0>=z1) return;
        vec2 foot=vec2(radius(z0),z0), mouth=vec2(radius(z1),z1);
        vec2 slope=mouth-foot;
        float front=min(1.,slope.x*angle.z/(1.633*slope.y*max(.001,angle.w)));
        float side=sqrt(1.-front*front);
        vec2 axis=angle.xy*front+right*((i&1)==0 ? side : -side);
        vec4 start=project(p+vec3(foot.x*axis,foot.y));
        vec4 end=project(p+vec3(mouth.x*axis,mouth.y));
        ahead(start,end);
        vec2 line=(end.xy/end.w-start.xy/start.w)/scale;
        float len=length(line);
        strength=.94*smoothstep(0.,.5,side);
        float t=q.y*.5+.5;
        gl_Position=mix(start,end,t);
        q.y=mix(z0,z1,t)/20.;
        gl_Position.xy+=scale*vec2(-line.y,line.x)/max(.01,len)*q.x*2.4;
        return;
    } else if (i==18) {
        // Join the cone and cylinder tangents around the shoulder. Their
        // contact points separate as the camera tilts toward overhead.
        if (!walls || lo>=20. || hi<=20.) return;
        kind=4;
        strength=.64*angle.z;
        p+=vec3(q*24./.86,20.);
    } else if (i<19+int(beam.y)) {
        kind=0;
        float t=fract(beam.z+float(i-19)/beam.y);
        float z=mix(3.6,height,t);
        if (z<lo || z>=hi) return;
        strength=exposure*smoothstep(0.,8.,min(z-3.6,height-z));
        p+=vec3(q*radius(z)/.86,z);
    } else {
        kind=2;
        float id=float(i-19)-beam.y;
        float seed=fract(id*.618034);
        float t=fract(beam.z*(1.+mod(id,2.))+seed);
        float z=mix(4.,height-.8,t*(.72+.28*t));
        if (z<lo || z>=hi) return;
        strength=exposure*smoothstep(0.,7.,min(z-lo,hi-z))*(.5+.5*seed);
        float a=id*.52359878+z*(.024+.036*seed)+2.*seed;
        float r=radius(z)*(.2+.68*fract(id*.7548777));
        vec3 up=vec3(-angle.xy*angle.z,angle.w/1.633);
        p+=vec3(r*vec2(cos(a),sin(a)),z);
        p+=(vec3(right,0.)*q.x+up*q.y*1.45)*(.72+.68*seed);
    }
    gl_Position=project(p);
}`;

const fluxFragment = `#version 300 es
precision highp float;
in vec2 q;
flat in int kind;
flat in float strength;
uniform vec2 liftColor;
uniform float phase;
out vec4 color;
void main() {
    vec3 glow=mix(vec3(.04,.98,.97),vec3(0.,liftColor),.45);
    float light;
    float opacity=0.;
    if (kind==0 || kind==4) {
        float r=length(q), d=abs(r-.86);
        float width=max(.007,fwidth(r));
        float arc=1.-smoothstep(0.,width,d);
        light=.92*arc*(.007/width)+.36*exp(-38.*d);
        if (kind==4) opacity=.52*exp(-1500.*d*d)*strength;
        else light+=.16*max(0.,1.-r);
        glow+=vec3(.33,.13,.12)*arc;
    } else if (kind==1) {
        float d=abs(q.x);
        float wave=.5+.5*cos(6.283185*(q.y*.82-2.*phase));
        // The amber flare belongs at the foot. Keep a travelling core all
        // the way up, including cutaways that don't show the landing.
        float width=max(.11,fwidth(q.x));
        float core=exp(-d*d/(width*width))*.11/width;
        light=(.22*exp(-5.*d*d)+.56*core)*(.34+.36*wave+.48*exp(-3.*q.y));
        glow=mix(vec3(1.,.46,.04),glow,smoothstep(.0,.18,q.y));
    } else if (kind==3) {
        float d=abs(q.x);
        float pulse=pow(.5+.5*cos(6.283185*(q.y-2.*phase)),6.);
        float width=max(.07,fwidth(q.x));
        float core=(1.-smoothstep(0.,width,d))*(.07/width);
        light=(.78*core+.34*exp(-7.*d)+.12*exp(-5.*d*d))*(.78+.52*pulse);
        glow+=vec3(.18,.18,.16)*core;
        // Tint the bright pad behind the silhouette.
        opacity=.57*exp(-20.*d*d)*strength;
    } else {
        float d=dot(q,q);
        float tail=exp(-55.*q.x*q.x-3.*(q.y+.36)*(q.y+.36));
        light=.34*exp(-4.*d)+1.35*exp(-45.*d)+.2*tail;
        glow+=vec3(.55,.12,.1)*exp(-20.*d);
    }
    color=vec4(glow*min(1.,light*strength),opacity);
}`;

// Half the texels are clear in a pane, and none in its frame. The reduced
// atlas can't hold a checkerboard, so it clears the frame instead.
const paneFrame = `
float framed(sampler2D atlas, vec2 at, float lod) {
    bool full=textureSize(atlas,0).x==2048;
    float filled=textureLod(atlas,at,max(full ? 1. : 0.,lod)).a;
    return full ? smoothstep(.55,.85,filled) : 1.-filled;
}`;

// Keep the expensive color filter out of the depth pass, including on
// drivers that evaluate both branches of a uniform conditional.
const shadowFragment = `#version 300 es
precision highp float;
in vec2 uv;
flat in int cutout;
uniform sampler2D atlas;
uniform bool decal, frames;
uniform highp int metal;
${paneFrame}
void main() {
    vec2 p=uv*(float(textureSize(atlas,0).x)/2048.);
    if (frames) {
        if (cutout!=0 || metal==3 || framed(atlas,p/vec2(textureSize(atlas,0)),0.)<.9) discard;
        return;
    }
    if ((decal || cutout!=0) && texelFetch(atlas,ivec2(p),0).a<.5) discard;
}`;

const fragment = `#version 300 es
precision highp float;
#define NEARBY_WALLS
${nearbyGLSL}
${lampGLSL}
${lighting}
in vec2 uv;
in vec2 fieldUV;
in vec2 padXY;
in vec2 spindle;
in vec3 shellNormal;
uniform vec3 shell;
flat in float dither;
flat in vec3 tint;
flat in int tissue;
uniform bool layered, under;
uniform highp sampler2D oddGlass, evenGlass;
uniform highp int metal;
in vec3 world;
flat in vec3 normal;
flat in int coating, upright;
flat in vec3 grainway;
in vec3 smoothed;
in float openness;
flat in int cutout;
flat in int finish;
flat in int sprite;
flat in vec3 slab;
uniform sampler2D atlas;
uniform highp sampler2DArray coatColor, coatForm;
uniform highp sampler2DShadow sunDepth;
uniform bool classic, decal, mesh, frames;
${paneFrame}
uniform vec4 source;
${globalThis.relief}
${weatherNoise}
vec3 shadingNormal;
uniform vec2 liftColor;
uniform float phase, clock;
uniform int effect;
// Dynamic lighting rig, chosen per setting: 0 open-air city block,
// 1 underground base, 2 alien dimension, 3 crashed craft in the city,
// 4 megastructure interior. Roofless top floors of an interior map are
// cut off by the map, not open to the sky.
uniform highp sampler2D skyDepth;
uniform bool relit, animated;
uniform int profile, passView;
uniform vec3 skyLight, roomLight, keyLight;
uniform float night, wet, glow;
float exposure, reflectivity, emission, sunlit, pane, span;
${finishGLSL}
// A carpet's painted diamond sits below the projected slab. Line them up, and
// stay inside the diamond so its joins don't pick up the filler or the trim.
vec2 paintUV() {
    if (slab.x<0. || classic) return uv;
    vec2 p=uv-slab.xy-vec2(24.,36.);
    // A reduced texel is twice as wide, so it reaches the trim sooner.
    float top=1.5, low=.5, high=textureSize(atlas,0).x==2048 ? 23.5 : 22.5;
    // Speckled diamonds start a row apart, and those that start early or late are a
    // row shorter. Stay half a texel inside each, so its joins never blend with the
    // trim. Vanilla and the reduced atlas have no speckled floors.
    if (slab.z>.5) {
        bool early=texelFetch(atlas,ivec2(slab.xy)+ivec2(4,46),0).a>.5, late=texelFetch(atlas,ivec2(slab.xy)+ivec2(24,37),0).a<.5;
        top=early ? .5 : late ? 1.5 : 1.;
        if (early || late) { low=1.; high=23.; }
    }
    p=clamp(vec2(p.y+.5*p.x,p.y-.5*p.x),low,high);
    return slab.xy+vec2(24.+p.x-p.y,36.+top+.5*(p.x+p.y));
}
layout(location=0) out vec4 color;
layout(location=1) out vec4 info;
// City explorer renderer.js: use the lower-contrast diagonal when enlarging
// pixel art. Reweight RGB triples together to preserve the palette's hues.
vec3 reconstruct(vec2 coord) {
    vec2 p=coord-.5, f=fract(p);
    ivec2 i=ivec2(floor(p));
    vec3 a=texelFetch(atlas,i,0).rgb, b=texelFetchOffset(atlas,i,0,ivec2(1,0)).rgb;
    vec3 c=texelFetchOffset(atlas,i,0,ivec2(0,1)).rgb, d=texelFetchOffset(atlas,i,0,ivec2(1,1)).rgb;
    float ad=length(a-d), bc=length(b-c);
    float edge=(bc-ad)/(ad+bc+.08);
    float w=mix(f.x*f.y,edge>0.?min(f.x,f.y):max(f.x+f.y-1.,0.),abs(edge));
    vec4 weights=vec4(1.-f.x-f.y+w,f.x-w,f.y-w,w);
    // Check both ends of a 2:1 isometric run before smoothing its steps.
    vec3 tl=texelFetchOffset(atlas,i,0,ivec2(-1,0)).rgb, tr=texelFetchOffset(atlas,i,0,ivec2(2,0)).rgb;
    vec3 bl=texelFetchOffset(atlas,i,0,ivec2(-1,1)).rgb, br=texelFetchOffset(atlas,i,0,ivec2(2,1)).rgb;
    float down=mix(length(tl-d),length(a-br),f.x), up=mix(length(bl-b),length(c-tr),f.x);
    float slope=(up-down)/(up+down+.025);
    float t=2.*f.y-(slope>0.?f.x:1.-f.x);
    vec4 run=max(vec4(0.),1.-abs(t-vec4(0.,-1.,2.,1.)));
    weights=mix(weights,slope>0.?run:run.yxwz,smoothstep(.4,.95,abs(slope)));
    mat4x3 taps=mat4x3(a,b,c,d);
    vec3 v=taps*weights;
    vec4 dist=vec4(dot(a-v,a-v),dot(b-v,b-v),dot(c-v,c-v),dot(d-v,d-v));
    weights/=.002+dist+.32*dot(weights,dist);
    return taps*weights/dot(weights,vec4(1.));
}
// Anchor detail to the model, not the camera. Fade fine patterns before
// they alias when an entire factory fits on screen.
vec3 material(vec3 base, float detail) {
    vec3 p=world*vec3(1.,1.,1.633);
    float u=p.x+p.y, v=abs(normal.z)>.7 ? p.y : p.z;
    float grain=sin(v*4.7+sin(u*.37)+.5*sin(v*2.+u*.2));
    if (finish>=230 && finish<=236) {
        float veins=sin(dot(p,vec3(.7,.4,.85))+1.7*sin(u*.27)+.5*grain);
        return base*(1.-detail*.16*smoothstep(.77,1.,veins));
    }
    if (finish==21 || finish==22 || finish==95) {
        float weave=cos(u*8.)*cos(v*7.);
        return base*(1.+detail*(.08*weave-.11*pow(abs(sin(v*.85)),10.)));
    }
    if (finish==169 || finish==170 || (finish>=114 && finish<=117))
        return base*(1.+detail*(.11*grain+.06*sin(v*2.+sin(u*.12))));
    float band=sin(v*.9+normal.x*2.-normal.y+u*.13);
    return base*(1.+detail*(.04*grain+.1*band)) + vec3(.07,.09,.12)*detail*smoothstep(.83,1.,band);
}
// Sample in front of walls, but keep the vertical bias in world units
// below the two-unit slab that may rest directly on top of a prop.
float skyExposure(vec3 n) {
    vec3 s=skySpace(world+vec3(n.xy*3.,.5));
    vec2 texel=1./vec2(textureSize(skyDepth,0));
    float open=0.;
    for (int i=0;i<4;i++) {
        vec2 o=(vec2(i&1,i>>1)-.5)*texel;
        open+=step(s.z,texture(skyDepth,s.xy+o).r);
    }
    return open*.25;
}
#ifdef SURFACES
// The material number of this texel, see ../materials. Zero is unknown, and
// keeps the color rules below.
int known=0;
layout(location=2) out vec4 surfaceTraits;
// A named pane is half clear and its frame is solid, see evenTint. Average along
// the slope of the wall, where the painted bars step down every second texel.
float barsAt(vec2 at, float footprint) {
    vec2 size=vec2(textureSize(atlas,0)), way=vec2(1.,abs(normal.x)>abs(normal.y) ? -.5 : .5)/size;
    float lod=log2(max(1.,footprint));
    // Written out, since a loop here costs a Mac 2.5 ms a frame while the camera turns.
    float filled=.25*(textureLod(atlas,at-way*.75,lod).a+textureLod(atlas,at-way*.25,lod).a+
        textureLod(atlas,at+way*.25,lod).a+textureLod(atlas,at+way*.75,lod).a);
    return smoothstep(-1.,1.,(filled-.75)/max(.03,.2*footprint));
}
#define framed(atlas,at,lod) (known>0 && textureSize(atlas,0).x==2048 ? barsAt(at,exp2(lod)) : framed(atlas,at,lod))
// What a named surface mirrors: only the shade of the room, bright above and dark
// below. A flat floor mirrors one single spot of the room at a time, so a lamp
// or window in it would turn the whole floor white at some camera angles.
vec3 roomShade(vec3 ray, float rough) {
    return (relit ? mix(roomLight,skyLight,exposure) : vec3(.74))*mix(.4,1.,smoothstep(-.4-.5*rough,.5+.5*rough,ray.z));
}
#define grain2 noise
${detailGLSL}
// Light of a named material, added up in linear light. The even and the direct
// light keep the strength they have in Vanilla on a matte surface.
vec3 surfaceLight(vec3 paint, vec3 even, vec3 key, float direct, vec3 lamps) {
    if (known==17) return paint;
    vec4 m=finishes[known-1];
    vec3 eye=eyeward(world), n=shadingNormal, p=world*vec3(1.,1.,1.633);
    materialDetail(known,p,n,1.-smoothstep(.2,1.,length(fwidth(world))),paint,m);
    vec3 base=toLinear(paint), dim=toLinear(even);
    vec3 sun1=toLinear(even+key)-dim, glow=toLinear(even+lamps)-dim;
    vec3 body=base*(dim+sun1*direct+glow);
    // Panes add their reflection after this, over what lies behind them.
    if (glazing) return toDisplay(body);
    float facing=max(.001,dot(n,eye)), rim=pow(1.-min(1.,facing),5.);
    // Gold colors what it mirrors. Steel and chrome barely do.
    vec3 tint=mix(vec3(1.),base/max(.02,max(base.r,max(base.g,base.b))),known==13 ? m.z : .4*m.z);
    // The dark marks stamped into a metal sheet mirror less than the sheet.
    float polish=mix(1.,min(1.,.05+dot(paint,vec3(.39,.77,.14))),m.z);
    vec3 straight=m.y*polish*tint, grazing=vec3((1.-m.x)*(1.-m.y)*rim), mirror=straight+grazing;
    // The room is close by, so a flat face mirrors more of the ceiling higher up.
    vec3 seen=reflect(-eye,n)+vec3(0.,0.,(fract(world.z*.05)-.5)*.5*(1.-abs(n.z)));
    // The painter already added what the surface mirrors seen straight on, so the
    // room only shades the paint there. Added again, it would gray dark metal.
    vec3 room=toLinear(roomShade(seen,m.x)), full=toLinear(roomShade(vec3(0.,0.,1.),m.x));
    vec3 rgb=body*(1.-mirror+straight*room/max(full,vec3(.001)))+room*grazing;
    // Indoors the key light stands for a whole ceiling, which has no highlight of
    // its own. One would gray a flat floor, or turn it white from some angles.
    rgb+=sun1*sunlit*exposure*sheenOf(n,eye,normalize(sun*vec3(1.,1.,1.633)),m.x)*mirror;
    rgb+=body*m.w*pow(1.-min(1.,facing),2.5);
    rgb=toDisplay(rgb);
    return rgb-.6*max(rgb-.94,vec3(0.));
}
#else
const int known=0;
#endif
float vividOf(vec3 paint) {
    float hi=max(paint.r,max(paint.g,paint.b)), lo=min(paint.r,min(paint.g,paint.b));
    return smoothstep(.3,.55,hi-lo)*smoothstep(.5,.85,hi);
}
// Room light alone leaves dark paint darker than its art. The baked map, read here
// from its blue channel, makes up for it, and dims bright paint a little.
float artLift(float baked) { return mix(1.,baked*1.992,.6); }
// A shader compiler copies this into every place that calls it. Named materials make
// it long, so only one place in shade() asks for them. The others pass 0, which drops
// that part again.
vec3 lightMaterial(vec3 paint, int number) {
    vec3 albedo=paint;
    bool guess=number==0, lifted=true;
    float least=0.;
#ifdef SURFACES
    lifted=number!=17; // Painted lights show their own paint.
    if (number==3) least=1.; // Chrome would look dull if it were dimmed.
#endif
    if(relit && finish==0 && !glazing && lifted){
        // Name the mip level. An automatic one also reads the neighboring
        // pixels, which have no value here once they are discarded.
        vec2 size=vec2(textureSize(atlas,0));
        vec4 m=textureLod(materials,paintUV()*(size.x/2048.)/size,log2(max(.001,span*(size.x/2048.))));
        paint*=max(least,artLift(m.b));
        if (guess) shadingNormal=mappedNormal(normal,world*vec3(1.,1.,1.633),uv,(m.rg-.502)*1.25);
    }
    vec3 p=lightSpace(world);
    float visible=.25*(textureOffset(sunDepth,p,ivec2(-1,0))+textureOffset(sunDepth,p,ivec2(1,0))+
                       textureOffset(sunDepth,p,ivec2(0,-1))+textureOffset(sunDepth,p,ivec2(0,1)));
    sunlit=visible;
    vec3 key=normalize(sun*vec3(1.,1.,1.633));
    vec3 eye=eyeward(world);
    float direct=max(0.,dot(shadingNormal,key))*visible;
    vec3 ambient=vec3(.71,.76,.84)+.055*shadingNormal.z;
    vec3 keyColor=vec3(.36,.29,.19);
    float glass=smoothstep(.16,.44,paint.b-paint.r)*smoothstep(.25,.6,paint.b);
#ifdef SURFACES
    if (!guess) glass=number==10 ? 1. : 0.;
#endif
    float sheen=0.;
    if (relit) {
        // Underground and alien interiors never see rain. Everywhere else
        // the overhead map decides between room light and the night sky.
        exposure=profile==1 || profile==4 ? 0. : skyExposure(normal);
        ambient=mix(roomLight,skyLight,exposure)+.05*shadingNormal.z;
        keyColor=keyLight;
        // Pool on level slabs, leave a thin wet sheen on inclined faces.
        // Alien floors are always wet, but the props on them are not.
        float level=glazing || (profile==2 && coating>=0) ? 0. : smoothstep(.88,.995,normal.z);
        float pool=puddles(world.xy)*level;
#ifdef SURFACES
        // Grass and leaves get wet, but the water sinks in.
        if (number==14 || number==16) pool=0.;
#endif
        // Organic alien floors glisten without rain.
        float soak=profile==2 ? .55*level*(.35+.65*pool) : wet*exposure*(glazing ? 0. : 1.-glass);
        paint*=1.-soak*(.16+.32*pool);
        sheen=soak*(.25+.75*pool);
        reflectivity=wet*exposure*pool*(1.-glass)*.82+(profile==2 ? .42*pool*level : 0.);
#ifdef FIXED_LAMPS
        // Lamps take over part of the even room light, and hard floors mirror
        // them, dark ones most: a mirror would only gray a white floor. Woven
        // floors and the open sky keep their own light. So do alien grounds,
        // where rock arches cut away from the view would leave dark patches.
        float lamplit=profile==2 ? 0. : lampRoomAt(world,normal)*(1.-exposure);
        ambient*=1.-.42*lamplit;
        keyColor*=1.-.45*lamplit;
        float neutral=1.-smoothstep(.1,.3,max(albedo.r,max(albedo.g,albedo.b))-min(albedo.r,min(albedo.g,albedo.b)));
        if (slab.x<0.) reflectivity=max(reflectivity,.62*lamplit*level*neutral*smoothstep(.1,.4,albedo.g)*(1.-.8*smoothstep(.4,.8,albedo.g)));
#endif
        if (passView==1) return paint;
        if (passView==2) return shadingNormal*.5+.5;
        if (passView==3) return mix(vec3(.85,.46,.16),vec3(.32,.7,1.),exposure)*(.35+.65*dot(albedo,vec3(.3,.59,.11)));
        if (passView==4) return vec3(sheen,reflectivity,soak);
    }
    vec3 rgb=paint*(ambient+keyColor*direct);
#ifdef SURFACES
    if (!guess) {
        vec3 lamps=vec3(0.);
#ifdef FIXED_LAMPS
        if (relit && lampRoom.w>0.) lamps=lampsAt(world,normal)*lampRoom.w*1.5;
#endif
        rgb=surfaceLight(paint,ambient,keyColor,direct,lamps);
        float white=smoothstep(.45,.85,dot(paint,vec3(.3,.59,.11)));
        // Pale stone is dull and stops at its own paint. The rest may shine a little.
        rgb-=max(rgb-(number==11 ? paint : max(paint,vec3(.82))),vec3(0.))*white;
    }
#endif
#ifdef FIXED_LAMPS
    if (guess && relit && lampRoom.w>0.) {
        rgb+=(.05+.95*paint)*lampsAt(world,normal)*lampRoom.w*1.5;
        // Dark paint may glare under a lamp. White tiles stop at their own
        // paint, or their joints and fittings would wash out.
        float pale=smoothstep(.45,.85,dot(paint,vec3(.3,.59,.11)));
        rgb-=max(rgb-paint,vec3(0.))*pale;
    }
#endif
    if (sheen>0.) {
        float fresnel=pow(1.-clamp(dot(shadingNormal,eye),0.,1.),4.);
        rgb+=mix(roomLight,skyLight,exposure)*sheen*(.05+.35*fresnel)+keyColor*sheen*pow(max(0.,dot(shadingNormal,normalize(key+eye))),60.)*visible*2.;
    }

#ifdef SURFACES
    if (!guess) {
#ifdef FIXED_LAMPS
        if (relit) rgb=mix(rgb,min(vec3(1.),albedo*1.4+.08),lampShine(sprite,albedo)*min(1.,glow));
#endif
        // Alien and craft lights keep the glow and pulse of the composite pass.
        if (relit && number==17 && (profile==2 || profile==3)) {
            emission=vividOf(paint)*(profile==2 ? 1. : .7);
            rgb=mix(rgb,paint*(1.+.4*glow),emission*glow*.55);
        }
        return rgb;
    }
#endif
    // Use the city palette cues conservatively: rooms also have blue paint
    // and wooden furniture, and their sprites already contain highlights.
    float brass=smoothstep(.25,.58,paint.r-paint.b)*smoothstep(.07,.31,paint.g-paint.b);
    float chroma=max(abs(paint.b-paint.r),abs(paint.b-paint.g));
    float steel=(1.-smoothstep(.12,.25,chroma))*smoothstep(.28,.64,paint.b);
    float shine=pow(max(0.,dot(shadingNormal,normalize(key+eye))),24.)*visible;
    float rim=pow(1.-clamp(dot(shadingNormal,eye),0.,1.),3.);
    vec3 reflection=glass*vec3(.65,.89,1.)*(.04+.18*rim+.24*shine);
    reflection+=(steel*vec3(.86,.92,1.)+brass*vec3(1.,.79,.39))*(.22*shine+.065*rim);
    rgb+=(1.-rgb)*reflection;
    float lamp=smoothstep(.83,.97,min(paint.r,paint.g))*(1.-smoothstep(.72,.87,paint.b));
    if (relit && !glazing) {
        // Night windows: glazing on an outside wall shows the lit room behind it.
        float upright=1.-smoothstep(.2,.5,abs(normal.z));
        float pane=glass*upright*exposure*night;
        vec3 roomGlow=mix(vec3(1.,.63,.27),vec3(.78,.9,1.),step(.5,fract(sin(dot(floor(world/vec3(24.,24.,20.)),vec3(12.9,78.2,37.7)))*437.6)));
        rgb=mix(rgb,roomGlow*(.55+.45*paint.b),pane*.72*glow);
        // Saturated cells on alien tissue and craft hulls glow and pulse
        // in the composite pass. A library model marked dull is only painted so.
        bool dull=coating==16 && grainway.x>=0. && grainway.y>0.;
        emission=!dull && (profile==2 || profile==3) ? vividOf(paint)*(profile==2 ? 1. : .7) : 0.;
        emission=max(emission,lamp*night);
        rgb=mix(rgb,paint*(1.+.5*glow*night),lamp);
#ifdef FIXED_LAMPS
        rgb=mix(rgb,min(vec3(1.),albedo*1.4+.08),lampShine(sprite,albedo)*min(1.,glow));
#endif
        return mix(rgb,paint*(1.+.4*glow),emission*glow*((profile==2 || profile==3) ? .55 : 0.));
    }
    return mix(rgb,paint,lamp);
}
vec3 lightSurface(vec3 paint) { return lightMaterial(paint,0); }
// Let the sprite supply the patina, not a second fixed reflection. The
// bright ceiling strips slide along the ridges as the viewer turns.
vec3 columnFinish(vec3 paint) {
    float r=length(spindle);
    vec3 eye=eyeward(world);
    vec3 n=normal;
    bool gilt=finish==257;
    float crest=gilt ? 1. : smoothstep(7.,10.4,r);
    if (gilt) {
        // A turned section has a smooth circumference but sharp grooves.
        n.xy=spindle*(length(n.xy)/max(.001,r));
    } else if (abs(n.z)<.01 && r<10.5) {
        // The slope changes sign at the crown of each of eight ribs.
        // Smooth it across one flank, retaining the sharp inside crease.
        vec2 axis=spindle/r;
        float slope=sin(8.*atan(axis.y,axis.x));
        vec2 curved=normalize(axis+vec2(axis.y,-axis.x)*slope*(1.+.6*crest));
        n.xy=normalize(mix(n.xy,curved,.76));
    }
    vec3 ray=reflect(-eye,n);
    float band=dot(ray.xy,vec2(.87,.49))+.06*sin(world.z*.24+ray.x);
    float window=exp(-17.*pow(abs(band+.32),2.))+.7*exp(-42.*pow(abs(band-.58),2.));
    float glint=exp(-210.*pow(abs(band+.19),2.));
    float grain=sin(11.*r+1.7*sin(world.z*.27+spindle.y*4.))*(1.-smoothstep(.1,.28,fwidth(r)));
    vec3 metalColor=gilt ? vec3(.84,.64,.29) : vec3(.73,.44,.235);
    metalColor*=.71+.57*paint.r+.032*grain;
    if (n.z>.99) {
        // Circular machining scatters the ceiling light across the cut face.
        float radial=dot(spindle,angle.xy)/max(.15,r);
        float sheen=exp(-18.*radial*radial)*smoothstep(0.,1.,r);
        return lightSurface(mix(metalColor,paint,.2))*(.83+.025*grain)+vec3(.39,.31,.23)*sheen;
    }
    vec3 alloy=mix(metalColor,paint,.32)*(.55+.45*crest);
    float fresnel=pow(1.-clamp(dot(n,eye),0.,1.),3.);
    vec3 shine=vec3(1.,.75,.47)*(.46*window+.38*glint)+vec3(.4,.58,.79)*.29*fresnel;
    return lightSurface(alloy)*(.86+.19*n.z)+shine*(.2+.8*crest)*(.82+.18*sin(world.z*.33));
}
// The CD artwork has a white-hot centre, amber lenses and a silver
// collar. Keep the machining fixed to the pad as the reflections move.
vec3 liftFinish(vec3 base) {
    float r=length(padXY);
    vec3 eye=eyeward(world);
    if (finish==-216) {
        vec3 lens=vec3(padXY,sqrt(max(0.,1.-r*r)));
        float glint=pow(max(0.,dot(lens,normalize(eye+normalize(sun)))),48.);
        float hot=smoothstep(.61,1.,dot(lens,eye));
        vec3 amber=mix(base*.72,vec3(1.,.41,.035),1.-smoothstep(.18,.97,r));
        return mix(amber,vec3(1.,1.,.76),hot)+vec3(.4,.68,.95)*glint;
    }
    vec2 radial=padXY/max(.001,r);
    float detail=1.-smoothstep(.09,.24,fwidth(r));
    float brush=detail*(.035*sin(23.*r)+.023*sin(16.*r+radial.x));
    vec3 paint=lightSurface(base);
    if (finish==-244) return paint*(.63+.24*cos(r*3.)+brush);
    float side=dot(radial,vec2(-eye.y,eye.x));
    float sheen=dot(radial,normalize(sun.xy+eye.xy*.55));
    float bright=smoothstep(-.6,.88,sheen);
    float strip=pow(max(0.,1.-abs(side+.38)),7.);
    float polish=r>19. ? .94 : .43;
    vec3 silver=paint*(1.+polish*(.59*bright-.51)+brush);
    vec3 reflected=reflect(-eye,normal);
    float sky=smoothstep(.22,.86,reflected.z);
    float edge=finish==-1 || finish==-16 ? .44 : .04;
    vec3 rgb=mix(silver,vec3(.94,.97,1.),edge)+vec3(.69,.84,1.)*polish*(.36*strip+.1*sky);
    // Roll off bright reflections so the brushed surface stays visible.
    return rgb-.65*max(rgb-.87,vec3(0.));
}
// What a polished prop mirrors: a dim floor, paler walls and two rows of
// ceiling lights. Rough surfaces blur it.
vec3 roomMirror(vec3 ray, float rough) {
    vec3 room=relit ? mix(roomLight,skyLight,exposure) : vec3(.74);
    float soft=mix(.05,.6,rough);
    vec3 view=room*mix(.3,.92,smoothstep(-.55-soft,.5+soft,ray.z));
    vec2 q=ray.xy/max(.12,ray.z+.18);
    float across=abs(abs(dot(q,vec2(.8,-.6)))-.75);
    // Tall windows on two walls put a bright line down a turned side.
    float level=smoothstep(-.75,-.35,ray.z)*(1.-smoothstep(.35,.8,ray.z));
    float bay=max(dot(normalize(ray.xy+.0001),vec2(.35,-.94)),dot(normalize(ray.xy+.0001),vec2(-.98,.2)));
    float window=level*smoothstep(.93-.5*rough,.97+.03*rough,bay);
    float strip=(1.-smoothstep(.2-.15*rough,.2+soft,across))*smoothstep(-.1,.25,ray.z)*(1.-smoothstep(2.2,4.,abs(dot(q,vec2(.6,.8)))));
    return view+(room+.25)*(strip*mix(1.25,.25,rough)+window*mix(1.1,.22,rough));
}
// The bumps of a library model, as models/live.js draws them.
vec3 bumped(vec3 n, vec3 p, vec2 bump) {
    vec3 dp=dFdx(p), dq=dFdy(p);
    vec2 du=dFdx(padXY), dv=dFdy(padXY);
    vec3 a=cross(dq,n), b=cross(n,dp), t=a*du.x+b*dv.x, u=a*du.y+b*dv.y;
    float s=max(dot(t,t),dot(u,u));
    if (s<1e-12) return n;
    vec2 m=bump*2.-1.;
    float hand=dot(cross(dp,dq),n)<0. ? -1. : 1.;
    return normalize((t*m.x-u*m.y)*hand*inversesqrt(s)+n*sqrt(max(.01,1.-dot(m,m))));
}
// Real materials for the enhanced props, in the order of enhanced.js.
vec3 propSurface(vec3 paint) {
    vec3 eye=eyeward(world), n=normalize(smoothed);
    if (dot(n,eye)<.02) n=normalize(n+eye*(.02-dot(n,eye)));
    // Anchor the pattern to the prop, so a turned copy carries its grain along.
    vec3 p=(world-vec3(floor((world.xy-.01*normal.xy)/24.)*24.+12.,0.))*vec3(1.,1.,1.633);
    vec3 side=vec3(-grainway.y,grainway.x,0.);
    float along=upright>0 ? p.z : dot(p,grainway);
    float over=dot(p,side)+(upright>0 ? dot(p,grainway) : p.z);
    float pixelSize=max(length(dFdx(p)),length(dFdy(p)));
    float detail=1.-smoothstep(.12,.7,pixelSize), micro=1.-smoothstep(.04,.2,pixelSize);
    float blot=noise(p.xy*.35+p.z*.21)-.5, speck=noise(p.xy*5.+p.z*3.7)-.5;
    vec4 m=finishes[min(coating,15)]; // 16 brings its own
    if (coating==1) {
        // Powder coat with a faint orange peel.
        n=normalize(n+.035*micro*(vec3(noise(p.xy*7.+p.z*7.),noise(p.yx*7.+p.z*6.+9.),noise(p.xy*6.-p.z*7.+4.))-.5));
        paint*=1.+.05*blot;
    } else if (coating==3) {
        float hair=noise(vec2(along*.35,over*9.))*.6+noise(vec2(along*1.1,over*23.))*.4-.5;
        m.x+=.25*hair*detail;
        paint*=1.+.2*hair*detail;
    } else if (coating==4) {
        // Growth rings drift along the board, with pores between them.
        float drift=noise(vec2(along*.09,over*.5))*3.2;
        float ring=.5+.5*sin((over*1.5+drift)*3.1);
        float pore=noise(vec2(along*.5,over*11.));
        paint*=1.+detail*(.2*(ring-.5)-.16*smoothstep(.62,.95,pore))+.1*blot+.05;
        paint.b*=.95;
        m.x+=.2*(1.-ring);
    } else if (coating==5) {
        vec2 t=vec2(along,over)*5.5;
        float weave=sin(t.x*3.14159)*sin(t.y*3.14159);
        paint*=1.+.13*weave*micro+.09*blot;
    } else if (coating==6) {
        float a=noise(vec2(along,over)*3.1), b=noise(vec2(over,along)*6.3+7.);
        float crack=smoothstep(.36,.5,abs(a-b)+.25);
        paint*=1.+.13*(crack-.7)*micro+.1*blot;
        n=normalize(n+.1*micro*vec3(a-.5,b-.5,a-b));
    } else if (coating==8) paint*=1.+.04*blot;
    else if (coating==10) paint*=1.+.24*speck*detail+.16*blot;
    else if (coating==11) paint*=1.+.03*speck;
    else if (coating==12) paint=mix(paint,vec3(.86,.62,.27),.35)*(1.+.1*blot);
    else if (coating==13) paint*=1.+.22*blot;
    else if (coating==14) {
        float vein=abs(noise(p.xy*.5+p.z*.4)+.5*noise(p.yx*1.3-p.z*.9)-.75);
        paint*=mix(.93,1.,smoothstep(0.,.16,vein));
    }
    float corner=1.;
    bool shines=coating==16 && grainway.x<0.;
    if (shines) m=vec4(max(.05,grainway.z),mix(.18,.015,grainway.z),0.,0.);
    else if (coating==16) {
        vec3 at=vec3(padXY,grainway.x);
        vec4 tone=texture(coatColor,at), form=texture(coatForm,at);
        paint=tone.rgb;
        m=vec4(max(.05,tone.a),mix(mix(.18,.015,tone.a),.6,form.b),form.b,0.);
        corner=form.a;
        n=bumped(n,world*vec3(1.,1.,1.633),form.rg);
    }
    shadingNormal=n;
    float shade=mix(.5,1.,min(openness,corner));
    // Pines wear the original art, which has its own shadows painted in.
    if (coating==15) {
        shade=mix(.75,1.,openness);
        vec2 size=vec2(textureSize(atlas,0));
        if (relit) paint*=artLift(textureLod(materials,uv*(size.x/2048.)/size,0.).b);
    }
    float facing=clamp(dot(n,eye),0.,1.), rim=pow(1.-facing,5.);
    vec3 body=lightSurface(paint)*shade;
    if (passView>0) return body;
    vec3 key=normalize(sun*vec3(1.,1.,1.633)), mirror=reflect(-eye,n);
    float power=2./max(.004,pow(m.x,4.)), lobe=pow(max(0.,dot(n,normalize(key+eye))),min(power,400.));
    vec3 light=relit ? keyLight : vec3(.3);
    float fresnel=m.y+(1.-m.x)*(1.-m.y)*rim;
    vec3 tint=mix(vec3(1.),paint/max(.35,max(paint.r,max(paint.g,paint.b)))*1.08,m.z);
    // Corners hide the room from the mirror as well.
    vec3 seen=roomMirror(mirror,m.x)*mix(.12,1.,openness*openness);
    vec3 rgb=body*mix(1.-fresnel*.35,.42,m.z)+seen*tint*fresnel*mix(1.,1.15,m.z);
    rgb+=light*tint*lobe*sunlit*mix(1.4,.1,sqrt(m.x))*(m.z>.5 ? 1.3 : 1.);
    rgb+=paint*m.w*pow(1.-facing,2.5)*shade*(relit ? roomLight : vec3(.75));
    // Leaves glow a little where the light comes through them.
    if (coating==13 || coating==15) rgb+=paint*vec3(.5,.62,.2)*light*max(0.,-dot(n,key)+.35)*.5;
    // Lamps of a library model add their own light, whatever the hour.
    if (shines) rgb=pow(pow(max(rgb,0.),vec3(2.2))+pow(paint,vec3(2.2))*grainway.y,vec3(1./2.2));
    return rgb-.6*max(rgb-.94,vec3(0.));
}
${casinoGLSL}
// Clear panes on the reusable props: one even tint, with what stands behind them
// easy to see. Only a slanting view turns them into a mirror.
uniform float paneAlpha; // The alpha of its material
vec4 clearPane(vec3 paint) {
    vec3 eye=eyeward(world), n=normalize(smoothed);
    shadingNormal=n;
    pane=.5; // A lamp beside it must not hide what it covers.
    lightSurface(paint); // Finds the sky exposure.
    float rim=pow(1.-clamp(dot(n,eye),0.,1.),5.);
    vec3 level=relit ? min(vec3(1.),mix(roomLight,skyLight,exposure)+.5*keyLight) : vec3(1.);
    return vec4(mix(paint*level,roomMirror(reflect(-eye,n),.6),.3+.7*rim),paneAlpha+.6*rim);
}
// Screens, lamps and light cones on the reusable props. Neighbors start at
// different points in the cycle.
vec4 propLight(vec3 paint) {
    vec2 tile=floor(world.xy/24.);
    float t=clock+7.*hash(tile);
    if (effect==1) {
        // Blocks of the picture trade colors, with a scan line rolling down.
        vec2 block=floor(vec2(world.x-world.y,world.z*1.633)*.9);
        float swap=hash(block+floor(t*2.5)+tile);
        vec3 rgb=mix(paint,paint.brg,step(.72,swap))*(.86+.28*step(.4,swap));
        float roll=fract(world.z*.09+t*.35);
        // A casino game has a picture of its own, and a calmer screen.
        ${casinoGLSL && `
        if (coating==16 && grainway.x<-1.5) rgb=gameScreen(int(-grainway.x-1.5),padXY,clock,hash(tile))*.92+.03*exp(-40.*roll*roll);
        else`}
        rgb=rgb*1.18+.13*exp(-40.*roll*roll)+.03*sin(world.z*18.);
        // Enhanced screens sit behind curved glass.
        if (coating>=0) rgb=rgb*1.08+.2*roomMirror(reflect(-eyeward(world),normalize(smoothed+vec3(0.,0.,.18*sin(world.z*.9)))),.1);
        return vec4(rgb,1.);
    }
    if (effect==2) return vec4(paint*(1.16+.1*sin(t*2.2))+.05,1.);
    float facing=abs(dot(normal,eyeward(world)));
    return vec4(paint,.12*facing*(.9+.1*sin(t*2.2)));
}
void shade() {
    // Measure the paint before any pixel is discarded.
    vec2 dx=dFdx(uv), dy=dFdy(uv);
    span=sqrt(max(dot(dx,dx),dot(dy,dy)));
#ifdef SURFACES
    float across=float(textureSize(atlas,0).x)/2048.;
    // Read one whole texel, since two numbers have no average. Plain inks look
    // theirs up in the corner of the sprite's cell, by palette block.
    int ink=finish>512 ? finish-512 : finish;
    if (coating<0 && ink>=0 && ink<256) known=int(texelFetch(materials,ink==0 ? ivec2(paintUV()*across) :
        ivec2(vec2(sprite&31,sprite>>5)*vec2(64.,80.)*across+vec2(ink>>4,8.*across)),0).a*255.+.5);
    if (passView==5) {
        vec4 paint=texelFetch(atlas,ivec2(paintUV()*across),0);
        if ((decal || (cutout!=0 && !glazing)) && paint.a<.5) discard;
        // A library model's picture has no name, but its lamps are lights.
        int shown=coating==16 ? (grainway.x<0. ? 17 : 0) : coating>=0 ? coating+1 : known;
        color=vec4(chartOf(shown)*(.62+.38*abs(dot(normal,normalize(vec3(.35,.55,.8))))),1.);
        return;
    }
#endif
    if (metal==4 && !mesh) {
        // The sprite holds one fixed view of the glass, and its clear texels
        // hold filler. Projecting either would smear them over the shell.
        vec3 eye=eyeward(world);
        vec3 n=normalize(shellNormal);
        if (dot(n,eye)<0.) n=-n;
        shadingNormal=n;
        // Paint measured from the sprites against the normal on screen:
        // right, up and toward the viewer. Both sides share one ramp.
        vec3 v=vec3(dot(n.xy,vec2(angle.y,-angle.x)),n.z*angle.w-dot(n.xy,angle.xy)*angle.z,dot(n,eye));
        float key=dot(v,vec3(-.34,.17,.925));
        vec3 paint=mix(vec3(.08,.13,.13),vec3(.02,.45,.41),smoothstep(-.02,.18,key));
        paint=mix(paint,vec3(.157,.38,.827),smoothstep(.24,.42,key));
        paint=mix(paint,vec3(.302,.541,.859),smoothstep(.42,.58,key));
        // Flat roofs are one color. Their sprites also draw a slab edge that
        // the next tile covers, which would rule lines across the glass.
        if (shell.z>1.) paint=vec3(.173,.51,.557);
        float glint=shell.z>1. ? 0. : smoothstep(.965,.996,dot(v,vec3(-.247,.062,.967)));
#ifdef SURFACES
        // The real lights make this highlight, so it can move.
        if (known>0) glint=0.;
#endif
        // Only rounded corners glint. Along a straight side the normal stays
        // the same, which would stretch the oval into a bar.
        glint*=smoothstep(.1,.6,2.*abs(n.x*n.y)/max(.0001,dot(n.xy,n.xy)));
        paint=mix(paint,vec3(1.),glint);
        lightSurface(paint); // Finds the sky exposure.
#ifdef SURFACES
        if (known>0) {
            float rim=pow(1.-abs(dot(n,eye)),5.);
            vec3 body=toLinear(paint*(relit ? min(vec3(1.),mix(roomLight,skyLight,exposure)+.5*keyLight) : vec3(1.)));
            vec3 seen=toLinear(roomShade(reflect(-eye,n),.5));
            vec3 beam=toLinear(relit ? keyLight : vec3(.36,.29,.19))*sheenOf(n,eye,normalize(sun*vec3(1.,1.,1.633)),.3)*sunlit;
            float mirror=.04+.96*rim;
            color=vec4(toDisplay(mix(body,seen,mirror)+.04*beam),min(.92,.5+.42*rim+.04*max(beam.r,beam.g)));
            return;
        }
#endif
        vec3 level=relit ? min(vec3(1.),mix(roomLight,skyLight,exposure)+.5*keyLight) : vec3(1.);
        color=vec4(paint*mix(level,vec3(1.),.35*glint),.5+.3*glint);
        return;
    }
    vec2 size=vec2(textureSize(atlas,0));
    vec2 coord=paintUV()*(size.x/2048.);
    vec4 pixel=texelFetch(atlas,ivec2(coord),0);
    if ((classic || decal || (cutout!=0 && !glazing)) && pixel.a<.5) discard;
    if (classic) { color=pixel; return; }
    if (glazing && cutout!=0) {
        // Project one odd/odd dot per 2x2 square across the whole shaft.
        // The original isometric UVs would shear the top and opposite side
        // in different directions on a quarter turn. At close range let
        // light through the lattice so the animated interior is visible.
        float spacing=max(.001,fwidth(fieldUV.x));
        if (finish==251 || pixel.g-pixel.r>.45) {
            vec2 dist=abs(mod(fieldUV-.5,2.)-1.);
            vec2 dotMask=clamp(.5+(.5-dist)/spacing,0.,1.);
            float coverage=mix(dotMask.x*dotMask.y,.25,smoothstep(1.,1.5,spacing));
            float close=mesh ? 0. : 1.-smoothstep(.2,.95,spacing);
            float wave=.5+.5*cos(6.283185*(world.z/10.-phase*2.));
            float soft=exp(-5.*dot(dist,dist));
            coverage=mix(coverage,.048+soft*(.16+.32*wave),close);
            // Square access shafts have only cap and side sprites, no fan
            // or radial beam. Run a luminous wave along their actual sides.
            // Caps lie over each other and would hide the shaft below.
            if (!mesh && finish==0 && abs(normal.z)<.5) {
                float band=pow(wave,6.);
                float strand=cos((world.x+world.y)*1.5707963);
                coverage+=.055+.12*band+.08*strand*strand*close;
            }
            if (coverage==0.) discard;
            vec3 field=mix(vec3(0.,liftColor),vec3(.08,1.,.94),.34+.28*wave);
            color=vec4(mesh ? vec3(.65,.72,.78) : field,min(1.,coverage));
            return;
        }
        if (pixel.a<.5) discard;
    }
    if (frames) {
        if (cutout!=0 || metal==3) discard;
        if (framed(atlas,coord/size,log2(max(.001,span*(size.x/2048.))))<.9) discard;
    }
    if (mesh) { color=vec4(lightSurface(vec3(.65,.72,.78)),1.); return; }
    // The debug passes show these parts like any other surface.
    if (effect>0 && effect<4 && passView==0) { color=propLight(pixel.rgb); return; }
    if (effect==5) { color=clearPane(coating==16 && grainway.x>=0. ? texture(coatColor,vec3(padXY,grainway.x)).rgb : pixel.rgb); return; }
    if (coating>=0) { color=vec4(propSurface(coating==15 ? textureLod(atlas,coord/size,0.).rgb : pixel.rgb),1.); return; }
    if (finish<0) { color=vec4(liftFinish(pixel.rgb),1.); return; }
    float footprint=span*(size.x/2048.);
    // Plain shapes have one ink all over, and nothing to filter.
    bool inked=finish>512 || (finish>0 && finish<=255);
    // An unframed pane has nothing to draw but its color. Projecting its
    // dithered sprite would repeat stray specks and filler on every tile.
    bool plain=tint!=vec3(0.) && !inked;
    vec3 rgb=plain ? tint : inked ? pixel.rgb : textureLod(atlas,coord/size,log2(max(.001,footprint))).rgb;
    if (inked && finish<=255) rgb=material(rgb,1.-smoothstep(.2,1.,length(fwidth(world))));
    if (!plain && !inked && footprint<1.) {
        vec3 near;
        if (slab.x>=0. && size.x==2048.) {
            // Edge reconstruction joins woven speckle into diagonal streaks.
            // Keep each texel whole and antialias only its border.
            vec2 seam=floor(coord+.5), width=max(vec2(.001),(abs(dx)+abs(dy))*(size.x/2048.));
            near=textureLod(atlas,(seam+clamp((coord-seam)/width,-.5,.5))/size,0.).rgb;
        } else near=reconstruct(coord);
        rgb=mix(near,rgb,smoothstep(.4,1.,footprint));
    }
    if (finish>255 && !inked) color=vec4(columnFinish(rgb),1.);
    else color=vec4(lightMaterial(rgb,known),1.);
    if (glazing && cutout==0 && !inked) {
        float facing=clamp(dot(normal,eyeward(world)),0.,1.);
        float rim=pow(1.-facing,3.);
        vec3 sky=vec3(.62,.83,1.);
        vec4 frame=color;
        // Alien tissue lets light through but doesn't reflect the sky.
        if (metal!=3) {
            if (relit) {
                vec3 ray=reflect(-eyeward(world),normal);
                vec3 environment=mix(roomLight,skyLight,exposure);
                float horizon=smoothstep(-.28,.32,ray.z);
                sky=environment*(.46+.68*horizon)+keyLight*pow(max(0.,dot(ray,normalize(sun*vec3(1.,1.,1.633)))),36.);
            }
            color.rgb=mix(color.rgb,sky,layered ? .04+.6*rim : .14+.54*rim+.09*abs(normal.z));
        }
        color.a=metal==3 ? .55 : layered ? .5+.23*rim : .31+.42*rim;
        // Alien tissue keeps its sprite's pattern near 1:1. Glass stays smooth,
        // except in the native viewer, which does not layer its panes.
        if ((metal==3 || !layered) && size.x==2048.) {
            float skew=max(length(dx-vec2(1.,0.)),length(dy+vec2(0.,1.)));
            color=mix(textureLod(atlas,coord/size,0.),color,smoothstep(0.,.45,skew));
        }
        // The frame is already in the opaque scene. Blend only its edge here.
        if (!plain && tissue==0) {
            float solid=framed(atlas,coord/size,log2(max(.001,footprint)));
            if (metal!=3) color=mix(color,frame,solid);
            pane-=solid;
        }
    }
}
void main(){
    shadingNormal=normal;
    exposure=reflectivity=emission=0.;
    pane=layered && tissue==0 ? 1. : 0.; // How much of this is clear glass
    info=vec4(0.);
    shade();
#ifdef SURFACES
    vec4 traits=finishes[max(0,known-1)];
    surfaceTraits=known>0 && known!=17 && !glazing ? vec4(1.-traits.x,traits.yz,1.) : vec4(0.);
#endif
    if (classic) return;
    if (layered) {
        // Sprites dither glass on alternate pixels. Panes on the same pixels
        // hide each other, so only the nearest shows. Panes on opposite
        // pixels fill each other's gaps and hide what lies behind both.
        float slack=fwidth(gl_FragCoord.z)+.0000005;
        float odd=texelFetch(oddGlass,ivec2(gl_FragCoord.xy),0).r, even=texelFetch(evenGlass,ivec2(gl_FragCoord.xy),0).r;
        if (gl_FragCoord.z>(dither>.5 ? even : odd)+slack) discard;
        // One pane at most is left on each half. The one behind goes first
        // and is opaque. Coplanar panes count the odd half as behind.
        float other=dither>.5 ? odd : even;
        bool behind=other<gl_FragCoord.z-slack || (dither<.5 && other<=gl_FragCoord.z+slack);
        if (behind!=under) discard;
        if (under) color.a=1.;
    }
#ifdef NEARBY_LIGHT
    vec3 local=vec3(0.);
    bool sheer=layered || effect==5;
    if (animated && (relit || layered) && passView==0 && !mesh) {
        local=nearbyLight(world,shadingNormal)*(.16+.84*color.rgb)*(sheer ? color.a : 1.);
        // Reflections add to a pane without making it more opaque.
        if (pane>0. && nearbyCount>0) local=max(local,.58*pane*glassLight(world,shadingNormal,eyeward(world)));
#ifdef FIXED_LAMPS
        if (pane>0. && relit && lampRoom.w>0.) {
            vec3 eye=eyeward(world);
            float rim=pow(1.-abs(dot(shadingNormal,eye)),3.);
            local+=(.3+.7*rim)*pane*lampRoom.w*lampMirror(world,reflect(-eye,shadingNormal));
        }
#endif
    }
    if (sheer) color.rgb=min(color.rgb,1.)*color.a;
    color.rgb+=local;
#endif
    if (effect>0) { if (effect!=3 && effect!=5) color.a=1.; return; }
    // Normal, sky exposure and puddle reflectivity for the composite.
    info=vec4(octEncode(shadingNormal),exposure,reflectivity);
    // The rotor also draws straight to the canvas. Its alpha is opacity,
    // never the spill or emission channel of the cached scene.
    if (glazing || animated) return;
    // Without lift spill the same alpha carries emission for the pulse.
    if (relit && source.w==0.) color.a=(128.+126.*emission)/255.;
    if(source.w>0.){
        // Cache the response in opaque alpha. The lower half remains reserved for empty space.
        vec3 delta=(source.xyz-world)*vec3(1.,1.,1.633);
        float fall=1.-smoothstep(12.,153.,length(delta));
        // Floors and ceilings stop the spill.
        fall*=smoothstep(-15.,-12.,world.z-source.z)*(1.-smoothstep(5.,8.,world.z-source.z));
        float incidence=max(0.,dot(shadingNormal,normalize(delta)));
        color.a=(128.+127.*fall*fall*(.15+.85*incidence))/255.;
    }
}`;

// Rebuild the world point under a composite pixel from the scene depth.
// This inverts project() above, including its depth.
const viewMath = `
${lensGLSL}
uniform vec2 scale, pan, viewport;
vec3 toWorld(vec2 frag, float d, out float near) {
    float z=nearness(2.*d-1.);
    vec2 s=(((frag/viewport)*2.-1.)*(optics.y==0. ? 1. : optics.x-z)-pan)/scale;
    near=z*angle.w-s.y*angle.z;
    float h=z*angle.z+s.y*angle.w;
    vec2 xy=near*angle.xy+s.x*vec2(angle.y,-angle.x);
    return center+vec3(xy/1.41421356,h/2.30940108);
}
vec4 toClip(vec3 p) {
    vec3 v=(p-center)*vec3(1.41421356,1.41421356,2.30940108);
    float depth=dot(v.xy,angle.xy);
    vec2 screen=vec2(dot(v.xy,vec2(angle.y,-angle.x)),v.z*angle.w-depth*angle.z);
    return throughLens(screen*scale+pan,depth*angle.w+v.z*angle.z);
}`;

const fullScreen = `#version 300 es
void main(){ gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0.,1.); }`;

// Runs every animated frame over the cached scene: lift spill, alien
// pulse, puddle reflections and ripples, wall runoff, lightning and fog.
const compositeFragment = `#version 300 es
precision highp float;
#define NEARBY_WALLS
${nearbyGLSL}
uniform vec4 angle;
uniform vec3 center;
${eyeGLSL}
${viewMath}
${weatherNoise}
uniform highp sampler2D image, normals, sceneDepth;
uniform highp sampler3D windows;
uniform vec2 floors;
uniform vec3 light, flashColor, fogColor, skyColor;
uniform vec4 flash;
uniform vec2 fog;
uniform float time, rain, front;
uniform int profile, steps;
uniform bool weather;
uniform float splitPixel;
${sceneFx}
out vec4 color;
#ifdef SURFACES
uniform highp sampler2D traits;
${nearbySheenGLSL}
#endif
vec2 ripples(vec2 xy, float t) {
    vec2 g=xy/6.5, base=floor(g-.5), push=vec2(0.);
    for (int j=0;j<4;j++) {
        vec2 id=base+vec2(j&1,j>>1);
        float h=hash(id);
        vec2 o=(id+.2+.6*vec2(h,hash(id+7.31)))*6.5;
        float life=fract(t*(.8+.4*h)+h*13.7);
        vec2 d=xy-o;
        float r=length(d);
        float ring=exp(-6.*(r-.5-4.*life)*(r-.5-4.*life))*(1.-life)*(1.-life);
        push+=d/max(r,.01)*ring;
    }
    return push;
}
void main() {
    ivec2 px=ivec2(gl_FragCoord.xy);
    vec4 c=texelFetch(image,px,0);
    float d=texelFetch(sceneDepth,px,0).r;
    gl_FragDepth=d;
    color=c;
    if (c.a==0. || gl_FragCoord.x<splitPixel) return;
    color.a=min(1.,c.a*2.);
    float response=max(0.,(255.*c.a-128.)/127.);
    vec4 n4=texelFetch(normals,px,0);
    float near;
    vec3 world=toWorld(gl_FragCoord.xy,d,near);
    vec3 rgb=c.rgb;
    if (light!=vec3(0.)) {
        float beat=1.;
        // Alien tissue and craft lights breathe out of phase across the map.
        if ((profile==2 || profile==3)) beat=.35+.65*(.5+.5*sin(time*(profile==2 ? 1.6 : 3.1)+dot(world.xy,vec2(.023,.017))+6.*noise(world.xy*.012)));
        rgb+=light*beat*response*(.17+rgb);
    }
    if (weather && n4!=vec4(0.)) {
        vec3 n=octDecode(n4.rg);
        float sky=n4.b, mirror=n4.a;
        vec3 eye=eyeward(world);
        if (rain>0. && sky>0.) {
            if (n.z>.7) {
                vec2 push=ripples(world.xy,time);
                n=normalize(n+vec3(push*(mirror>.05 ? .7 : .25),0.));
                // Drops striking the open floor between puddles.
                vec2 cell=floor(world.xy/2.3);
                float spark=step(.985,hash(cell+floor(time*7.)));
                rgb+=vec3(.55,.65,.8)*spark*sky*.18;
            } else if (abs(n.z)<.35) {
                // Runoff: rivulets follow the wall down at uneven speeds.
                vec2 side=normalize(vec2(-n.y,n.x));
                float u=dot(world.xy,side)/2.4, lane=floor(u);
                float h=hash(vec2(lane,3.7));
                float flow=smoothstep(.52,.86,noise(vec2(lane*1.9,(world.z+time*(14.+16.*h))*.11)));
                float bead=1.-abs(fract(u)-.5)*2.;
                float streak=flow*smoothstep(.25,.85,bead)*sky*rain;
                float grazing=pow(1.-abs(dot(n,eye)),2.);
                rgb=rgb*(1.-.22*streak)+skyColor*streak*(.12+.45*grazing)+vec3(.6,.7,.85)*streak*.06;
            }
        }
        if (mirror>.02 && n.z>.5) {
            // Screen-space reflection: march the mirrored view ray through
            // the cached depth. Misses fall back to the sky colour.
            vec3 ray=reflect(-eye,n);
            vec3 hit=skyColor+flashColor*flash.w*sky*.6;
            float stride=5.;
            for (int i=0;i<24;i++) {
                if (i>=steps) break;
                vec3 p=world+ray*stride*float(i+1)*(1.+.12*float(i));
                vec4 clip=toClip(p);
                vec2 st=clip.xy/clip.w*.5+.5;
                if (any(lessThan(st,vec2(0.))) || any(greaterThan(st,vec2(1.)))) break;
                ivec2 probe=ivec2(st*viewport);
                float scene=texelFetch(sceneDepth,probe,0).r;
                if (clip.z/clip.w*.5+.5>scene+.00002 && texelFetch(image,probe,0).a>0.) {
                    hit=texelFetch(image,probe,0).rgb;
                    break;
                }
            }
            float fresnel=.35+.65*pow(1.-clamp(dot(n,eye),0.,1.),3.);
            rgb=mix(rgb,hit*.85,clamp(mirror*fresnel,0.,.8));
        }
        if (flash.w>0.) {
            vec3 toward=flash.xyz-world;
            float dist=length(toward*vec3(1.,1.,1.633));
            float close=1./(1.+dist*dist/4900.);
            float facing=max(0.,dot(n,normalize(toward)));
            // Filter across a room, never between storeys or above the cut.
            float storey=clamp(floor(world.z/20.),floors.x,floors.y);
            vec3 cellPos=vec3((world.xy+n.xy*2.)/24.,storey+.5);
            vec2 glazing=texture(windows,cellPos/vec3(textureSize(windows,0))).rg;
            float pane=profile==4 ? glazing.r : max(glazing.r,glazing.g);
            float lit=flash.w*(sky*(.3+1.4*close*facing)+(1.-sky)*pane*(.3+.9*close));
            rgb+=flashColor*lit*(.1+rgb);
        }
    }
    if (weather && fog.x>0.) {
        float haze=1.-exp(-max(0.,front-near)*fog.x);
        // Ground mist outdoors; spores drift through alien rooms as well.
        float open=n4==vec4(0.) ? 1. : n4.b;
        haze+=fog.y*exp(-max(0.,world.z)/26.)*(profile==2 ? .6+.8*noise(world.xy*.011+vec2(time*.05,time*.031)) : open);
        rgb=mix(rgb,fogColor+flashColor*flash.w*n4.b*.15,clamp(haze,0.,.75));
    }
    vec3 normal=octDecode(n4.rg);
    color.rgb=fxSurface(rgb,c.rgb,world,normal)+nearbyLight(world,normal)*(.16+.84*c.rgb);
#ifdef SURFACES
    vec4 m=texelFetch(traits,px,0);
    if (m.a>.5 && nearbyCount>0) color.rgb=toDisplay(toLinear(color.rgb)+(1.-min(1.,1.6*fxBurnt))*nearbySheen(world,normal,eyeward(world),toLinear(c.rgb),vec4(1.-m.x,m.yz,0.)));
#endif
}`;

// Streaks fall to the first surface the overhead map finds. A drop above
// a roof that the floor cutaway hides is not drawn at all.
const rainVertex = `#version 300 es
${lighting}
${viewMath}
uniform highp sampler2D skyDepth;
uniform float time, cut, top;
uniform vec4 area;
uniform vec2 pixel, wind;
out vec2 q;
out vec3 roofProbe;
flat out float fade;
flat out int splash;
float h1(float n) { return fract(sin(n*12.9898+4.1)*43758.5453); }
void main() {
    float id=float(gl_InstanceID);
    int corner=int[6](0,1,2,2,1,3)[gl_VertexID%6];
    q=vec2(corner&1,corner>>1)*2.-1.;
    vec2 xy=mix(area.xy,area.zw,vec2(h1(id),h1(id+.37)));
    float ground=skyHeight(texture(skyDepth,skySpace(vec3(xy,0.)).xy).r);
    float t=fract(time*(.75+.35*h1(id+.71))+h1(id+.13));
    splash=0;
    fade=0.;
    gl_Position=vec4(2.,2.,2.,1.);
    // The next floor starts at the cut. Its roof surface sits above it.
    if (ground>cut) return;
    if (t<.88) {
        float z=mix(top,ground,t/.88);
        vec3 tip=vec3(xy-wind*(z-ground),z), tail=tip+vec3(wind,1.)*10.;
        vec4 a=toClip(tip), b=toClip(tail);
        ahead(a,b);
        vec2 line=(b.xy/b.w-a.xy/a.w)/pixel;
        float along=q.y*.5+.5;
        roofProbe=skySpace(vec3(mix(tip.xy,tail.xy,along),cut));
        gl_Position=mix(a,b,along);
        gl_Position.xy+=pixel*vec2(-line.y,line.x)/max(.01,length(line))*q.x*.9*gl_Position.w;
        fade=.32+.3*h1(id+.5);
    } else {
        float s=(t-.88)/.12;
        vec2 ripple=xy+q*(.8+3.4*s);
        roofProbe=skySpace(vec3(ripple,cut));
        gl_Position=toClip(vec3(ripple,ground+.4));
        fade=(1.-s)*.75;
        splash=1;
    }
}`;

// A storm outside a building can project over its cutaway at a low angle.
// Use the visible surface's cached sky exposure, leaving empty sky alone.
const weatherCover = `
uniform highp sampler2D normals;
bool sheltered() {
    vec4 surface=texelFetch(normals,ivec2(gl_FragCoord.xy),0);
    return surface!=vec4(0.) && surface.b==0.;
}`;

const rainFragment = `#version 300 es
precision highp float;
${weatherCover}
in vec2 q;
in vec3 roofProbe;
flat in float fade;
flat in int splash;
uniform highp sampler2D skyDepth;
uniform vec3 tint;
out vec4 color;
void main() {
    // Wind and splash rings can cross a hidden roof beside the landing point.
    if (sheltered() || texture(skyDepth,roofProbe.xy).r<roofProbe.z) discard;
    float a;
    if (splash==1) {
        float r=length(q);
        a=exp(-60.*(r-.8)*(r-.8))*step(r,1.);
    } else a=(1.-q.x*q.x)*(.25+.75*(q.y*.5+.5));
    color=vec4(tint,1.)*a*fade;
}`;

// Bolt channels and arcs as instanced segments widened on screen.
const boltVertex = `#version 300 es
uniform vec4 angle;
uniform vec3 center;
${viewMath}
layout(location=0) in vec3 from;
layout(location=1) in vec3 to;
layout(location=2) in vec2 style;
uniform vec2 pixel;
out vec2 q;
flat out float power;
void main() {
    int corner=int[6](0,1,2,2,1,3)[gl_VertexID%6];
    q=vec2(corner&1,corner>>1)*2.-1.;
    vec4 a=toClip(from), b=toClip(to);
    ahead(a,b);
    vec2 line=(b.xy/b.w-a.xy/a.w)/pixel;
    float len=max(.01,length(line));
    gl_Position=mix(a,b,q.y*.5+.5);
    gl_Position.xy+=pixel*(vec2(-line.y,line.x)/len*q.x+line/len*q.y*.5)*style.x*gl_Position.w;
    power=style.y;
}`;

const boltFragment = `#version 300 es
precision highp float;
${weatherCover}
in vec2 q;
flat in float power;
uniform vec3 tint;
out vec4 color;
void main() {
    if (sheltered()) discard;
    float d=abs(q.x);
    float core=exp(-40.*d*d), halo=exp(-4.*d)*.4;
    color=vec4((tint*(core+halo)+vec3(core*core*.9))*power,0.);
}`;

// Settings by tileset group. Night city rigs match the city study at 21:00.
export const rigs = {
    city: {sky:[.42,.48,.66], room:[.88,.82,.72], key:[.26,.3,.42], night:1, fog:[.1,.15,.25], haze:[.00032,.1],
           flash:[.72,.84,1], bolt:[.6,.74,1], skyColor:[.2,.27,.42], rain:true, storm:true},
    base: {sky:[.82,.88,.92], room:[.82,.88,.92], key:[.27,.29,.31], night:0, fog:[.1,.13,.16], haze:[.0002,0],
           flash:[0,0,0], bolt:[0,0,0], skyColor:[.42,.48,.54], rain:false, storm:false},
    alien: {sky:[.9,.72,.72], room:[.74,.66,.86], key:[.46,.32,.18], night:0, fog:[.3,.16,.34], haze:[.00018,.09],
            flash:[.82,.55,1], bolt:[.8,.45,1], skyColor:[.62,.4,.56], rain:false, storm:true, psi:true, bio:[.2,.95,.55]},
    interior: {sky:[.86,.84,.8], room:[.86,.84,.8], key:[.24,.24,.26], night:0, fog:[.1,.12,.16], haze:[.00015,0],
               flash:[.72,.84,1], bolt:[0,0,0], skyColor:[.3,.36,.46], rain:false, storm:true, indoor:true},
    ufo: {sky:[.42,.48,.66], room:[.84,.84,.82], key:[.26,.3,.42], night:1, fog:[.1,.15,.25], haze:[.00032,.1],
          flash:[.72,.84,1], bolt:[.6,.74,1], skyColor:[.2,.27,.42], rain:true, storm:true, bio:[.35,.9,1], arcs:true},
};
// The fixed light of the Current view, for units that stand in it.
const plain = {sky:[.71,.76,.84], room:[.71,.76,.84], key:[.36,.29,.19], fog:[0,0,0], haze:[0,0]};
const profiles = ['city','base','alien','ufo','interior'];
const daylight = {sky:[.79,.84,.91], key:[.42,.36,.26], night:0, fog:[.58,.69,.78], skyColor:[.68,.8,.92]};
const dayRigs = {city:{...rigs.city,...daylight}, ufo:{...rigs.ufo,...daylight}};

// Batch offsets, lift spans and hits all refer to the same baked slots.
// Hide a destroyed part above every floor without changing its neighbours.
export function damagedInstances(instances, removed) {
    if (!removed.size) return instances;
    const cells = instances.slice();
    for (const i of removed) cells[4*i+2] = 65535;
    return cells;
}

// A draw can contain fans with different ceilings. Keep adjacent fans
// instanced only when their entire paths match, including in Solo mode.
export function liftSpans({size,instances,batches}) {
    const spans=[], columns=new Map();
    for (const {z,copies,offset,effect} of batches) {
        if (effect!=='lift' && effect!=='shaft') continue;
        for (let n=0;n<copies;n++) {
            const i=offset/2+4*n;
            if (instances[i+2]!==z) continue;
            const key=instances[i]+instances[i+1]*size[0];
            if (effect==='lift') {
                const span={z,top:z+1,offset:2*i,copies:1};
                spans.push(span);
                columns.set(key,span);
            } else if (columns.get(key)?.top===z) columns.get(key).top++;
        }
    }
    const groups=[];
    for (const span of spans) {
        const last=groups.at(-1);
        if (last && last.z===span.z && last.top===span.top && last.offset+last.copies*8===span.offset)
            last.copies++;
        else groups.push(span);
    }
    return groups;
}

// Radius, rise and shape: 0 for a dome, 1 for a flared neck, 2 for a flat
// roof. The supports are separate truss meshes, so the glass needs no paint.
const shells = {
    '15ACPOSH': {first:174, last:185, necks:[178,181], dome:[21,19,0], neck:[21,19,1]}, // 15F23–34
    '18HYDRO': {first:156, last:179, necks:[164,171], dome:[22,20,0], neck:[22,20,1], roofs:[55,62,63], roof:[22,20,2]} // 18F143–170
};
function curvedShell(id,cell) {
    const sprite=cell>>3, set=shells[id];
    if (set?.roofs?.includes(sprite)) return set.roof;
    if (!set || sprite<set.first || sprite>set.last) return;
    return sprite>=set.necks[0] && sprite<=set.necks[1] ? set.neck : set.dome;
}

// Woven floors whose pattern has to join across tiles. Up to four per set.
const carpetSprites = {
    '01SENATE': [35,36,37],
    '06OFFICE': [15,16,17,18],
    '07CORPHQ': [40],
    '15ACPOSH': [19,20,21,48]
};

// The game gives these floors the collision shape of the Offices grate,
// sprite 3, but the art paints them solid. Draw them with the plain slab.
const solidFloors = {'06OFFICE': [15,35,36,47,48]};
function plainFloors(scene, id) {
    const floors = solidFloors[id];
    if (!floors) return scene.batches;
    // A grate can share a batch with them. Split it in place so every part
    // keeps its instance, for damage and Classic.
    return scene.batches.flatMap(batch => {
        const runs = [];
        for (let offset=batch.offset; offset<batch.offset+8*batch.copies; offset+=8) {
            const plain = floors.includes(scene.instances[offset/2+3]>>3);
            if (runs.at(-1)?.plain===plain) runs.at(-1).copies++;
            // The first mesh in the pack is the slab.
            else runs.push({...batch, offset, copies:1, plain, ...(plain && {start:0, count:36})});
        }
        return runs;
    });
}

// Both GND formats keep the same local sprite numbers, but the reduced
// atlas loses checkerboard transparency. Use the identified wall panes,
// not blue paint (also used on handrails, doors and striped wallpaper).
export const windowSprites = {
    '01SENATE': [122,123,161,162],
    '03HOSPIT': [26,27,57,58],
    '04SCHOOL': [68,79,98,99,131,132,145,156],
    '05RESCUE': [58,112],
    '07CORPHQ': [100,143,144,183,208,209],
    '10ASTRO': [92,149,165,200],
    '12SHOPS': [89,114,115,161,185,186],
    '15ACPOSH': [106,108,154,156],
    '20WATER': [55,65,66,87,96,97],
    '26LFLYER': [45,84],
    '32POWER': [54,83],
    '35TUBES': [82,120]
};

// Choose the paint for the side of each wall that the original never drew.
// Outdoors it takes the finish of the same building's visible front. Indoors
// it takes the finish of the wall that the same room shows across from it.
// Doors, windows and partial walls keep their own paint on both sides.
// Masonry blocks, and every object in packs without finishes, are marked 65535.
// Objects that cover just the top edge of a wall are marked 65534.
export function rearFinishes({size,instances,batches}, finishes, windows=[], tops=[]) {
    const [w,h,d]=size, plane=w*h, n=instances.length/4;
    const behind=Uint16Array.from({length:n},(_,i)=>instances[4*i+3]>>3);
    const plain=new Set(finishes), rims=new Set(tops);
    for (const id of windows) plain.delete(id);
    // 1: an object stands here and may cover the wall behind it. 2: masonry.
    const blocks=new Uint8Array(plane*d);
    for (let i=0;i<n;i++) {
        const [x,y,z,c]=instances.subarray(4*i,4*i+4);
        if ((c&3)!==3) continue;
        const masonry=!plain.size || plain.has(c>>3);
        if (masonry) behind[i]=65535;
        else if (rims.has(c>>3)) behind[i]=65534;
        if (x<w && y<h && z<d) blocks[x+y*w+z*plane]=masonry ? 2 : 1;
    }
    if (!plain.size) return behind;
    // Slot of each opaque wall, by direction, and the highest floor per column.
    const walls=[1,2].map(()=>new Int32Array(plane*d).fill(-1)), roof=new Int16Array(plane).fill(-1);
    for (const {offset,copies,glass} of batches) for (let i=offset/8;i<offset/8+copies;i++) {
        const [x,y,z,c]=instances.subarray(4*i,4*i+4), kind=c&3;
        if (x>=w || y>=h || z>=d) continue;
        if (kind===0) roof[x+y*w]=Math.max(roof[x+y*w],z);
        else if (kind<3) walls[kind-1][x+y*w+z*plane]=glass ? -2 : i;
    }
    // Many rooms have no ceiling tiles, so also count the directions in which
    // a cell meets a wall on its own floor. Streets and yards on the edge of
    // the map stay open on two sides or more.
    const met=new Uint8Array(plane*d);
    for (let z=0;z<d;z++) for (const [wall,long,wide,step,row] of [[walls[0],w,h,1,w],[walls[1],h,w,w,1]]) {
        for (let b=0;b<wide;b++) {
            const start=b*row+z*plane;
            let seen=0;
            for (let a=0;a<long;a++) {
                const i=start+a*step;
                if (wall[i]!==-1 || blocks[i]===2) seen=1;
                met[i]+=seen;
            }
            seen=0;
            for (let a=long-1;a>=0;a--) {
                const i=start+a*step;
                met[i]+=seen;
                if (wall[i]!==-1 || blocks[i]===2) seen=1;
            }
        }
    }
    const own=behind.slice();
    for (const kind of [1,2]) {
        const wall=walls[kind-1], long=kind===1 ? w : h, wide=kind===1 ? h : w;
        const at=(a,b,z)=>(kind===1 ? a+b*w : b+a*w)+z*plane;
        const outdoors=(a,b,z)=>a<0 || a>=long || (roof[at(a,b,0)]<=z && met[at(a,b,z)]<3);
        // Skip lone posters and lamps, but keep a repeating pattern in step.
        const runs=new Map();
        function finish(a,b,z) {
            let first=b;
            const cell=at(a,b,z), i=wall[cell];
            if (!runs.has(cell)) {
                const run={counts:new Map(),total:0,best:-1};
                while (first>0 && wall[at(a,first-1,z)]!==-1) first--;
                for (let c=first;c<wide && wall[at(a,c,z)]!==-1;c++) {
                    const key=at(a,c,z), i=wall[key];
                    runs.set(key,run);
                    if (i<0 || !plain.has(own[i]) || blocks[key]) continue;
                    run.total++;
                    run.counts.set(own[i],(run.counts.get(own[i])??0)+1);
                }
                for (const [id,count] of run.counts) if (count>(run.counts.get(run.best)??0)) run.best=id;
            }
            const {counts,total,best}=runs.get(cell), id=i>=0 ? own[i] : -1;
            return counts.get(id)>=total/4 ? id : best;
        }
        // Whether a cell is open to the sky. A gap of up to five tiles with
        // roof on all four sides is a stairwell, which is still indoors.
        function bare(a,b,z) {
            if (roof[at(a,b,0)]>z) return false;
            const gap=(n,size,cell)=>{
                let low=n-1, high=n+1;
                while (low>=0 && high-low<7 && roof[cell(low)]<=z) low--;
                while (high<size && high-low<7 && roof[cell(high)]<=z) high++;
                return high-low<7 && low>=0 && high<size;
            };
            return !gap(b,wide,n=>at(a,n,0)) || !gap(a,long,n=>at(n,b,0));
        }
        // The wall that faces the first open air. A building that runs off the
        // map shows no front, unless a wall stands in the outermost cells.
        function front(a,b,z) {
            // A building with a roof ends where the roof does. A gap of up to
            // five tiles is a stairwell.
            const roofed=roof[at(a,b,0)]>z;
            const open=c=>{
                if (!roofed) return outdoors(c,b,z);
                for (let n=c;n<c+6 && n<long;n++) if (roof[at(n,b,0)]>z) return false;
                return true;
            };
            let c=a+1;
            while (c<long && !open(c)) c++;
            if (c===long) for (c=long-1;c>long-3 && c>a && wall[at(c,b,z)]===-1;) c--;
            return c<=a || c<long-2 && !open(c) || wall[at(c,b,z)]===-1 || blocks[at(c,b,z)]===2 ? -1 : c;
        }
        const votes=Array.from({length:d},()=>new Map());
        const cut=[];
        for (let z=0;z<d;z++) for (let a=0;a<long;a++) {
            // Judge a rear wall as a whole. A front that faces only part of
            // it is a staircase or a pillar further inside, unless a roof
            // shows that this is a building which partly runs off the map.
            let run=[], room=[];
            const settle=()=>{
                // Across the open floor of a room, tiles that face no wall take
                // the usual finish of those that do. If most face none, the
                // whole wall keeps its own.
                const across=new Map();
                for (const [,id] of room) if (id>=0) across.set(id,(across.get(id)??0)+1);
                const faced=[...across.values()].reduce((n,c)=>n+c,0);
                const [main]=[...across].sort((p,q)=>q[1]-p[1])[0] ?? [-1];
                if (faced && faced>=room.length/2) for (const [i,id] of room) behind[i]=id<0 ? main : id;
                room=[];
                const matched=new Map();
                let count=0, roofed=0;
                for (const [,id,b] of run) {
                    if (roof[at(a,b,0)]>z) roofed++;
                    if (id<0) continue;
                    count++;
                    matched.set(id,(matched.get(id)??0)+1);
                }
                const whole=count && count>=(roofed>=run.length/2 ? .4 : .6)*run.length;
                const [most]=[...matched].sort((p,q)=>q[1]-p[1])[0] ?? [-1];
                for (const [i,id] of run) {
                    if (!whole) { cut.push([i,z]); continue; }
                    if (id>=0) votes[z].set(id,(votes[z].get(id)??0)+1);
                    behind[i]=id<0 ? most : id;
                }
                run=[];
            };
            // Decide once per wall whether the open floor behind it is a room.
            // Behind a building with a roof it is not.
            let open=false;
            for (let b=0;b<wide;b++) {
                const i=wall[at(a,b,z)];
                if (i===-1) { settle(); continue; }
                if (b===0 || wall[at(a,b-1,z)]===-1) {
                    let yard=0, total=0;
                    for (let c=b;a>0 && c<wide && wall[at(a,c,z)]!==-1;c++) {
                        if (!bare(a-1,c,z)) continue;
                        total++;
                        if (met[at(a-1,c,z)]<3 || roof[at(a,c,0)]>z) yard++;
                    }
                    open=yard>=total/2;
                }
                if (i<0 || !plain.has(own[i])) continue;
                const plainer=finish(a,b,z);
                if (plainer>=0) behind[i]=plainer;
                if (a===0 || (open && bare(a-1,b,z))) {
                    const c=front(a,b,z);
                    run.push([i,c<0 ? -1 : finish(c,b,z),b]);
                } else {
                    let id=-1;
                    for (let c=a-1;c>=0;c--) {
                        if (blocks[at(c,b,z)]===2 || (bare(c,b,z) && met[at(c,b,z)]<3)) break;
                        if (wall[at(c,b,z)]===-1) continue;
                        id=finish(c,b,z);
                        break;
                    }
                    // Rooms under a roof are separate. Open floor is one room.
                    if (roof[at(a-1,b,0)]<=z) room.push([i,id]);
                    else if (id>=0) behind[i]=id;
                }
            }
            settle();
        }
        // Where the front is missing, borrow it from the rest of the floor if
        // that clearly has one. Otherwise the wall keeps its own plain paint.
        const usual=votes.map((floor,z)=>{
            const [id,count]=[...floor].sort((p,q)=>q[1]-p[1])[0] ?? [-1,0];
            const total=[...floor.values()].reduce((n,c)=>n+c,0);
            return count>=.6*total && count>=cut.filter(c=>c[1]===z).length ? id : -1;
        });
        for (const [i,z] of cut) if (usual[z]>=0) behind[i]=usual[z];
    }
    return behind;
}

// Every second texel each way, averaged, for the pictures on a phone.
function halved(from, size) {
    const half = size/2, out = new Uint8Array(half*half*4);
    for (let y = 0; y < half; y++) for (let x = 0; x < half; x++) for (let k = 0; k < 4; k++) {
        const i = 4*(2*y*size+2*x)+k;
        out[4*(y*half+x)+k] = (from[i]+from[i+4]+from[i+4*size]+from[i+4*size+4])/4;
    }
    return out;
}

// Enhanced compiles the scene again with this in front, so Vanilla and the
// native viewer run the same code as before.
const surfaceHeader = `#version 300 es
#define SURFACES
precision highp float;
${sheenGLSL}
${chartGLSL}`;

export function renderer(canvas) {
    // The opaque scene is cached offscreen. Animated frames redraw only the
    // composite, glass, lift light, rain and lightning on top of it.
    const gl = canvas.getContext('webgl2', {alpha:true, antialias:!window.touchGPU});
    if (!gl) throw Error('WebGL 2 is unavailable. Enable hardware acceleration and reload.');
    function link(fs, vs=vertex, names=[]) {
        const program = gl.createProgram();
        for (const [type, source] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
            const shader = gl.createShader(type);
            gl.shaderSource(shader, source);
            gl.compileShader(shader);
            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
            gl.attachShader(program, shader);
            gl.deleteShader(shader);
        }
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
        const uniforms = {program};
        for (const name of ['angle','pan','scale','center','optics','eyeAt','floors','walls','classic','decal','frames','casting','sunDepth','mesh','glazing','liftColor','phase','metal','shell','layer','overhead',...names]) {
            uniforms[name] = gl.getUniformLocation(program, name);
        }
        return uniforms;
    }
    const names = ['pivot','axle','effect','paneAlpha','clock','layered','under','oddGlass','evenGlass','source','skyDepth','relit','animated','profile','passView','skyLight','roomLight','keyLight','night','wet','glow','carpet','speckled','lampRoom','lampLight','lampGlow'];
    const caster = link(shadowFragment);
    let uniforms = link(fragment, vertex, names);
    // The still scene gets its shot light in the composite. Leave the walk
    // through the walls out of it: even unused, it doubles the frame time.
    let still = link(fragment.replace('#define NEARBY_WALLS', ''), vertex, names);
    for (const pass of [caster, uniforms]) {
        pass.spin = gl.getUniformLocation(pass.program,'spin');
    }
    const fx = effects(gl);
    let units;
    const flux = link(fluxFragment,fluxVertex,['beam']);
    const compositeNames = ['image','normals','sceneDepth','light','flashColor','fogColor',
        'skyColor','flash','fog','time','rain','front','profile','steps','weather','viewport','windows','splitPixel',
        'fxLight','fxTint','fxLights','fxScorch','fxBurn','fxScorches','nearbyWalls','traits'];
    let composite = link(compositeFragment, fullScreen, compositeNames);
    const rain = link(rainFragment, rainVertex, ['normals','skyDepth','time','cut','top','area','pixel','wind','tint']);
    const bolt = link(boltFragment, boltVertex, ['normals','pixel','tint']);
    gl.useProgram(bolt.program);
    gl.uniform1i(bolt.normals, 3);
    gl.useProgram(rain.program);
    gl.uniform1i(rain.normals, 3);
    gl.uniform1i(rain.skyDepth, 6);
    gl.useProgram(caster.program);
    gl.uniform1i(caster.casting, true);
    function bindUnits() {
        gl.useProgram(composite.program);
        for (const [name, unit] of [['image',2],['normals',3],['sceneDepth',4],['windows',7],['nearbyWalls',LIGHT_WALLS],['traits',15]]) gl.uniform1i(composite[name], unit);
        for (const pass of [still, uniforms]) {
            gl.useProgram(pass.program);
            gl.uniform1i(pass.sunDepth, 1);
            gl.uniform1i(pass.skyDepth, 6);
            gl.uniform1i(pass.oddGlass, 8);
            gl.uniform1i(pass.evenGlass, 9);
            gl.uniform1i(pass.lampLight, LAMP_LIGHT);
            gl.uniform1i(pass.lampGlow, LAMP_GLOW);
            gl.uniform1i(gl.getUniformLocation(pass.program,'materials'),5);
            gl.uniform1i(gl.getUniformLocation(pass.program,'coatColor'),COATS);
            gl.uniform1i(gl.getUniformLocation(pass.program,'coatForm'),COATS+1);
            gl.uniform1i(gl.getUniformLocation(pass.program,'nearbyWalls'),LIGHT_WALLS);
        }
    }
    bindUnits();
    // Both looks keep their programs. Enhanced builds its own on first use.
    const looks = {plain:{uniforms, still, composite}};
    let named = false;
    function useSurfaces(on) {
        if (on === named) return;
        named = on;
        if (on && !looks.named) {
            const rich = source => source.replace('#version 300 es', () => surfaceHeader);
            looks.named = {uniforms:link(rich(fragment), vertex, names),
                still:link(rich(fragment.replace('#define NEARBY_WALLS', '')), vertex, names),
                composite:link(rich(compositeFragment), fullScreen, compositeNames)};
            looks.named.uniforms.spin = gl.getUniformLocation(looks.named.uniforms.program,'spin');
            ({uniforms, still, composite} = looks.named);
            bindUnits();
        }
        ({uniforms, still, composite} = on ? looks.named : looks.plain);
        // The scene gains or loses the picture that holds each surface's traits.
        targetW = null;
    }
    const depth = gl.createTexture(), shadow = gl.createFramebuffer(), resolution = window.touchGPU ? 1024 : 1536;
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, depth);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT16, resolution, resolution);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.bindFramebuffer(gl.FRAMEBUFFER, shadow);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, depth, 0);
    gl.drawBuffers([gl.NONE]);
    gl.readBuffer(gl.NONE);
    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw Error('Cannot create shadow map.');
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAX_LEVEL, 3);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
    const vertices = gl.createBuffer(), sprites = gl.createBuffer(), instances = gl.createBuffer(), rears = gl.createBuffer();
    for (const i of [2, 4]) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribDivisor(i, 1);
    }
    function upload(buffer, data) {
        gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
        gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    }
    const materials = gl.createTexture();
    const artwork = gl.getParameter(gl.TEXTURE_BINDING_2D);
    // The Lighting button brings these. Until then nothing here changes.
    let lab, trial;
    const lampTexture = gl.createTexture(), lampSpriteTexture = gl.createTexture();
    const halo = link(haloFragment, haloVertex, ['sceneDepth','cut','time','strength']);
    gl.useProgram(halo.program);
    gl.uniform1i(halo.sceneDepth, 4);
    const haloVAO = gl.createVertexArray(), haloBuffer = gl.createBuffer();
    gl.bindVertexArray(haloVAO);
    gl.bindBuffer(gl.ARRAY_BUFFER, haloBuffer);
    for (const [i, size, offset] of [[0,4,0],[1,3,16]]) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i, size, gl.FLOAT, false, 28, offset);
        gl.vertexAttribDivisor(i, haloSlices);
    }
    gl.bindVertexArray(null);
    let lampShare = 0, lamps = [], stops, rooms, broken = null;
    let moving=[], panes, rotor, model, art, setId, finishes, rims, carpet;
    // The pictures of the library models on this map, several to a layer. They stay
    // until another map needs others.
    const coatBuffer = gl.createBuffer(), coatTextures = [gl.createTexture(), gl.createTexture()];
    let coatsShown = null, coated = null;
    gl.vertexAttribI4ui(7, 0, 0, 0, 0);
    function setCoats(coat, coats) {
        coated = coat;
        if (!coat) { gl.disableVertexAttribArray(7); return; }
        gl.bindBuffer(gl.ARRAY_BUFFER, coatBuffer);
        gl.bufferData(gl.ARRAY_BUFFER, coat, gl.STATIC_DRAW);
        gl.enableVertexAttribArray(7);
        gl.vertexAttribIPointer(7, 2, gl.UNSIGNED_SHORT, 4, 0);
        if (coatsShown === coats) return;
        coatsShown = coats;
        const {side, layers, spots} = coats, shrink = window.touchGPU ? 2 : 1;
        ['color', 'form'].forEach((name, i) => {
            gl.deleteTexture(coatTextures[i]);
            coatTextures[i] = gl.createTexture();
            gl.activeTexture(gl.TEXTURE0+COATS+i);
            gl.bindTexture(gl.TEXTURE_2D_ARRAY, coatTextures[i]);
            gl.texStorage3D(gl.TEXTURE_2D_ARRAY, 5, gl.RGBA8, side/shrink, side/shrink, layers);
            for (const {layer, x, y, size, coat: picture} of spots.values())
                gl.texSubImage3D(gl.TEXTURE_2D_ARRAY, 0, x/shrink, y/shrink, layer, size/shrink, size/shrink, 1, gl.RGBA, gl.UNSIGNED_BYTE,
                    shrink > 1 ? halved(picture[name], size) : picture[name]);
            gl.generateMipmap(gl.TEXTURE_2D_ARRAY);
            for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR],
                                  [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]])
                gl.texParameteri(gl.TEXTURE_2D_ARRAY, k, v);
        });
        gl.activeTexture(gl.TEXTURE0);
    }
    function setAtlas({vertices: data, atlas, rotor: fan, set, finishes: walls, tops, surfaces, coat, coats}) {
        useSurfaces(!!surfaces);
        rotor = fan;
        finishes = walls ?? [];
        rims = tops ?? [];
        setId = set.id;
        model = data;
        fills.clear();
        art = atlas;
        panes = windowSprites[set.id] ?? [];
        carpet = [0,1,2,3].map(i => (carpetSprites[set.id]?.[i] ?? -1)+1);
        const speckled = new Uint32Array(8);
        for (const i of surfaces?.speckled ?? []) speckled[i>>5] |= 1<<(i&31);
        for (const pass of [still, uniforms]) {
            gl.useProgram(pass.program);
            gl.uniform4iv(pass.carpet, carpet);
            gl.uniform4uiv(pass.speckled, speckled);
        }
        upload(vertices, data);
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 32, 0);
        gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 32, 12);
        gl.vertexAttribPointer(3, 2, gl.FLOAT, false, 32, 24);
        setCoats(coat, coats);
        if (trial) gl.bindTexture(gl.TEXTURE_2D, artwork);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, atlas.width, atlas.height, 0,
                      gl.RGBA, gl.UNSIGNED_BYTE, null);
        window.uploadRows(gl, atlas.width, atlas.height, gl.RGBA, gl.UNSIGNED_BYTE, atlas.pixels);
        for (const {x,y,width,height,pixels} of surfaces?.panes ?? []) gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, width, height, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
        gl.generateMipmap(gl.TEXTURE_2D);
        window.materialMap(gl,atlas.width,atlas.height,atlas.pixels,null,materials,surfaces?.numbers);
        gl.activeTexture(gl.TEXTURE0+LAMP_GLOW);
        gl.bindTexture(gl.TEXTURE_2D, lampSpriteTexture);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 64, 64, 0, gl.RGBA, gl.UNSIGNED_BYTE, glowTable(set.id));
        for (const side of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, side, gl.NEAREST);
        gl.activeTexture(gl.TEXTURE0);
        trial?.art.adopt(artwork,materials,atlas.width,atlas.height);
    }

    // Overhead depth for shelter. One texel covers about three units, a
    // little over one sprite pixel, and it is rebuilt only for a new map.
    const skyFrame = gl.createFramebuffer();
    let skyTexture, skySize = 0;
    function buildSky() {
        const size = Math.min(window.touchGPU ? 1024 : 2048,
            Math.max(256, 2**Math.ceil(Math.log2(Math.max(map.size[0], map.size[1])*8))));
        gl.activeTexture(gl.TEXTURE6);
        if (size !== skySize) {
            gl.deleteTexture(skyTexture);
            skyTexture = gl.createTexture();
            gl.bindTexture(gl.TEXTURE_2D, skyTexture);
            gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT16, size, size);
            for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST],
                                  [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]])
                gl.texParameteri(gl.TEXTURE_2D, k, v);
            gl.bindFramebuffer(gl.FRAMEBUFFER, skyFrame);
            gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, skyTexture, 0);
            gl.drawBuffers([gl.NONE]);
            gl.readBuffer(gl.NONE);
            skySize = size;
        }
        gl.bindTexture(gl.TEXTURE_2D, null);
        gl.bindFramebuffer(gl.FRAMEBUFFER, skyFrame);
        gl.useProgram(caster.program);
        gl.uniform1i(caster.overhead, true);
        for (const i of [0, 1, 3]) gl.enableVertexAttribArray(i);
        setView(caster, map.size[2], false, true);
        gl.disable(gl.SCISSOR_TEST);
        gl.enable(gl.DEPTH_TEST);
        gl.viewport(0, 0, size, size);
        gl.clear(gl.DEPTH_BUFFER_BIT);
        gl.enable(gl.POLYGON_OFFSET_FILL);
        gl.polygonOffset(1, 2);
        gl.bindBuffer(gl.ARRAY_BUFFER, instances);
        drawParts(caster, map.size[2], false, parts);
        gl.disable(gl.POLYGON_OFFSET_FILL);
        gl.uniform1i(caster.overhead, false);
        gl.bindTexture(gl.TEXTURE_2D, skyTexture);
        gl.activeTexture(gl.TEXTURE0);
        gl.useProgram(uniforms.program);
    }

    // Color, normal/exposure/reflectivity and depth for the composite.
    // Desktop renders multisampled and resolves; phones render directly.
    const samples = window.touchGPU ? 0 : Math.min(4, gl.getParameter(gl.MAX_SAMPLES));
    const sceneFrame = gl.createFramebuffer(), resolveFrame = gl.createFramebuffer();
    const sceneTextures = [gl.createTexture(), gl.createTexture(), gl.createTexture()], traits = gl.createTexture();
    let renderbuffers = [], targetW, targetH;
    // Color, normals, and in Enhanced the traits of the surface.
    const colors = () => [0, 1, 2].slice(0, named ? 3 : 2).map(i => gl.COLOR_ATTACHMENT0+i);
    function sizeTargets(w, h) {
        if (w === targetW && h === targetH) return;
        targetW = w;
        targetH = h;
        for (const [i, texture] of sceneTextures.entries()) {
            gl.activeTexture(gl.TEXTURE2+i);
            gl.bindTexture(gl.TEXTURE_2D, texture);
            gl.texImage2D(gl.TEXTURE_2D, 0, i===2 ? gl.DEPTH_COMPONENT24 : gl.RGBA8, w, h, 0,
                          i===2 ? gl.DEPTH_COMPONENT : gl.RGBA, i===2 ? gl.UNSIGNED_INT : gl.UNSIGNED_BYTE, null);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
        }
        // One texel is enough while nothing uses it.
        gl.activeTexture(gl.TEXTURE15);
        gl.bindTexture(gl.TEXTURE_2D, traits);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, named ? w : 1, named ? h : 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
        for (const side of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, side, gl.NEAREST);
        gl.activeTexture(gl.TEXTURE0);
        const attach = (frame, targets, buffer) => {
            gl.bindFramebuffer(gl.FRAMEBUFFER, frame);
            for (const [i, target] of targets.entries()) {
                const point = i===2 ? gl.DEPTH_ATTACHMENT : gl.COLOR_ATTACHMENT0+Math.min(i,2);
                if (buffer) gl.framebufferRenderbuffer(gl.FRAMEBUFFER, point, gl.RENDERBUFFER, target);
                else gl.framebufferTexture2D(gl.FRAMEBUFFER, point, gl.TEXTURE_2D, target, 0);
            }
            if (!named) {
                if (buffer) gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT2, gl.RENDERBUFFER, null);
                else gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT2, gl.TEXTURE_2D, null, 0);
            }
            gl.drawBuffers(colors());
            if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw Error('Cannot create the scene buffer.');
        };
        const textures = named ? [...sceneTextures, traits] : sceneTextures;
        if (samples) {
            for (const buffer of renderbuffers) gl.deleteRenderbuffer(buffer);
            renderbuffers = [gl.RGBA8, gl.RGBA8, gl.DEPTH_COMPONENT24, ...(named ? [gl.RGBA8] : [])].map(format => {
                const buffer = gl.createRenderbuffer();
                gl.bindRenderbuffer(gl.RENDERBUFFER, buffer);
                gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, format, w, h);
                return buffer;
            });
            attach(sceneFrame, renderbuffers, true);
            attach(resolveFrame, textures, false);
        } else attach(sceneFrame, textures, false);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }
    // Nearest glass on each half of the checkerboard. The scene keeps its own
    // depth, so smoke, rain and units still sort against what they should.
    const glassFrame = gl.createFramebuffer(), glassDepths = [gl.createTexture(), gl.createTexture()];
    let glassW, glassH;
    function sizeGlass(w, h) {
        if (glassW===w && glassH===h) return;
        [glassW, glassH] = [w, h];
        glassDepths.forEach((texture, i) => {
            gl.activeTexture(gl.TEXTURE8+i);
            gl.bindTexture(gl.TEXTURE_2D, texture);
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT24, w, h, 0, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null);
            for (const side of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, side, gl.NEAREST);
        });
        gl.activeTexture(gl.TEXTURE0);
    }
    function resolve() {
        if (!samples) return;
        gl.disable(gl.SCISSOR_TEST);
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER, sceneFrame);
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, resolveFrame);
        for (const [i, target] of colors().entries()) {
            gl.readBuffer(target);
            gl.drawBuffers(colors().slice(0, i+1).map(each => each === target ? each : gl.NONE));
            gl.blitFramebuffer(0, 0, targetW, targetH, 0, 0, targetW, targetH,
                               gl.COLOR_BUFFER_BIT | (i ? 0 : gl.DEPTH_BUFFER_BIT), gl.NEAREST);
        }
        gl.drawBuffers(colors());
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }

    // Weather geometry has its own vertex state.
    const rainVAO = gl.createVertexArray(), boltVAO = gl.createVertexArray(), boltBuffer = gl.createBuffer();
    gl.bindVertexArray(boltVAO);
    gl.bindBuffer(gl.ARRAY_BUFFER, boltBuffer);
    for (const [i, size, offset] of [[0,3,0],[1,3,12],[2,2,24]]) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i, size, gl.FLOAT, false, 32, offset);
        gl.vertexAttribDivisor(i, 1);
    }
    gl.bindVertexArray(null);

    // Give each pane its own vertices, grouped by floor and finish, so a whole
    // floor of glass takes a few draws. The shader inputs don't change.
    const paneVAO = gl.createVertexArray(), paneVertices = gl.createBuffer(), paneCells = gl.createBuffer();
    gl.bindVertexArray(paneVAO);
    gl.bindBuffer(gl.ARRAY_BUFFER, paneVertices);
    for (const [i, size, offset] of [[0,3,0],[1,3,12],[3,2,24]]) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i, size, gl.FLOAT, false, 32, offset);
    }
    gl.bindBuffer(gl.ARRAY_BUFFER, paneCells);
    for (const [i, size, offset] of [[2,4,0],[4,1,8],[5,1,10],[6,3,12]]) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i, size, gl.UNSIGNED_SHORT, i===6, 18, offset);
    }
    gl.bindVertexArray(null);
    let paneFirst, paneTotal, paneRuns, rearSprites;
    function expandPanes(behind) {
        paneFirst = new Map();
        paneRuns = [];
        paneTotal = 0;
        const groups = new Map();
        for (const batch of glass) {
            // Field layers share a tint and can stay instanced.
            if (map.instances[batch.offset/2+3]&4) {
                paneRuns.push(batch);
                continue;
            }
            const key = [batch.z, batch.effect, batch.shell].join();
            if (!groups.has(key)) {
                const {z, effect, shell} = batch;
                groups.set(key, {z, effect, shell, batches:[]});
                paneRuns.push(groups.get(key));
            }
            groups.get(key).batches.push(batch);
        }
        for (const run of groups.values()) {
            run.first = paneTotal;
            for (const {offset, count, copies} of run.batches) {
                for (let i=0; i<copies; i++, paneTotal+=count) paneFirst.set(offset+8*i, paneTotal);
            }
            run.vertices = paneTotal-run.first;
        }
        const data = new Float32Array(paneTotal*8);
        for (const {offset, start, count, copies} of glass) {
            for (let i=0; i<copies; i++) {
                const first = paneFirst.get(offset+8*i);
                if (first!==undefined) data.set(model.subarray(start*8, (start+count)*8), first*8);
            }
        }
        upload(paneVertices, data);
        rearSprites = behind;
    }
    // Tile steps keep the parity, so a sprite always paints the same half.
    // Mostly clear or solid art counts as odd, like nearly every wall pane.
    // Reduced packs lose the pattern, so they only ever show the nearest pane.
    function evenDither(sprite) {
        if (art.width!==2048) return false;
        let even = 0, odd = 0;
        for (let y=0; y<80; y++) for (let x=0; x<64; x++) {
            const at = ((sprite>>5)*80+y)*2048+(sprite&31)*64+x;
            if (art.pixels[4*at+3]>127) (x+y)&1 ? odd++ : even++;
        }
        return even>9*odd;
    }
    // The mean paint of a pane that is glass from edge to edge, or black for one
    // with a frame, a grid or a picture. Those have solid paint in the full art
    // and clear texels in the reduced art, and a plain pane has neither.
    function sheetColor(sprite) {
        const {width, pixels} = art, scale = width/2048, sum = [0,0,0];
        const left = ((sprite&31)*64+8)*scale, top = ((sprite>>5)*80+16)*scale;
        const painted = (x,y) => pixels[4*((top+y)*width+left+x)+3]>127;
        let texels = 0;
        for (let y=0; y<64*scale; y++) for (let x=0; x<48*scale; x++) {
            if (!painted(x,y)) {
                if (scale<1) return [0,0,0];
                continue;
            }
            if (scale===1 && (painted(x+1,y) || painted(x,y+1))) return [0,0,0];
            for (let k=0; k<3; k++) sum[k] += pixels[4*((top+y)*width+left+x)+k];
            texels++;
        }
        return sum.map(v => texels ? Math.round(257*v/texels) : 0);
    }
    // Damage moves a pane's cell above every floor, as for instanced parts.
    function placePanes() {
        const data = new Uint16Array(paneTotal*9);
        for (const {offset, count, copies, even, sheet} of glass) {
            for (let i=0; i<copies; i++) {
                const slot = offset/8+i, first = paneFirst.get(8*slot);
                if (first===undefined) continue;
                for (let v=first*9; v<(first+count)*9; v+=9) {
                    for (let k=0; k<4; k++) data[v+k] = cells[4*slot+k];
                    data[v+4] = rearSprites[slot];
                    data[v+5] = +even;
                    data.set(sheet, v+6);
                }
            }
        }
        upload(paneCells, data);
    }
    let map, shadowKey, built, solid, nearFirst, glass, framedGlass, lifts, fans, parts, cells, savedView, tops, hull, skyReady, hidden;
    const intact = new Set(), unharmed = [];
    // Light from a storm reaches a room only near glazing in an outside wall:
    // on the map edge or facing a column open to the sky.
    const windowTexture = gl.createTexture();
    function buildWindows() {
        const [w, h, d] = map.size, n = w*h, src = cells;
        const roof = new Int16Array(n).fill(-1);
        for (let i = 0; i < src.length; i += 4) if (src[i+2]<d && (src[i+3]&3) === 0) roof[src[i]+src[i+1]*w] = Math.max(roof[src[i]+src[i+1]*w], src[i+2]);
        const open = (x, y, z) => x < 0 || y < 0 || x >= w || y >= h || roof[x+y*w] <= z;
        // R: glazing on the map's outer walls. G: glazing beside a column
        // open to the sky, which counts only in open-air settings.
        const light = new Uint8Array(n*d*2);
        for (let i = 0; i < src.length; i += 4) {
            const [x, y, z, c] = src.subarray(i, i+4), kind = c&3;
            if (z>=d || (kind !== 1 && kind !== 2) || !panes.includes(c>>3)) continue;
            const edge = x <= 1 || y <= 1 || x >= w-2 || y >= h-2;
            const sky = kind === 1 ? open(x-1, y, z) || open(x, y, z) : open(x, y-1, z) || open(x, y, z);
            if (!edge && !sky) continue;
            for (let v = Math.max(0, y-3); v <= Math.min(h-1, y+3); v++) for (let u = Math.max(0, x-3); u <= Math.min(w-1, x+3); u++) {
                const f = Math.max(0, 1-Math.hypot(u-x+(kind===1 ? .5 : 0), v-y+(kind===2 ? .5 : 0))/3.2);
                const j = 2*(u+v*w+z*n)+(edge ? 0 : 1);
                light[j] = Math.max(light[j], Math.round(255*f));
            }
        }
        gl.activeTexture(gl.TEXTURE7);
        gl.bindTexture(gl.TEXTURE_3D, windowTexture);
        // RG8 rows have no trailing padding, even on odd-width maps.
        const alignment = gl.getParameter(gl.UNPACK_ALIGNMENT);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, 2);
        gl.texImage3D(gl.TEXTURE_3D, 0, gl.RG8, w, h, d, 0, gl.RG, gl.UNSIGNED_BYTE, light);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, alignment);
        gl.texParameteri(gl.TEXTURE_3D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        for (const axis of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T, gl.TEXTURE_WRAP_R]) gl.texParameteri(gl.TEXTURE_3D, axis, gl.CLAMP_TO_EDGE);
        gl.activeTexture(gl.TEXTURE0);
    }
    // What stands in the way of light: floors, and the walls on the low X and
    // low Y edges of each tile. Glass lets most of it through.
    function lampWalls() {
        const [w, h, d] = map.size, stops = new Uint8Array(w*h*d*4);
        for (let i = 0; i < cells.length; i += 4) {
            const [x, y, z, c] = cells.subarray(i, i+4), kind = c&3;
            if (x < w && y < h && z < d && kind < 3) stops[4*(x+w*(y+h*z))+kind] = panes.includes(c>>3) ? 60 : 255;
        }
        for (const {start, count, offset, copies, glass} of solid) {
            if (glass || (cells[offset/2+3]&3) !== 3 || !fillsTile(start, count)) continue;
            for (let i = offset/2; i < offset/2+4*copies; i += 4) if (cells[i+2] < d) sealBlock(map.size, stops, cells[i], cells[i+1], cells[i+2]);
        }
        return stops;
    }
    // A block is solid when its top covers the tile at full height. That never
    // changes, and damage asks about every block again.
    const fills = new Map();
    function fillsTile(start, count) {
        if (!fills.has(start)) fills.set(start, topArea(start, count) > 500);
        return fills.get(start);
    }
    function topArea(start, count) {
        let area = 0;
        for (let i = start; i < start+count; i += 3) {
            const [a, b, c] = [i,i+1,i+2].map(j => model.subarray(8*j, 8*j+6));
            if (Math.min(a[2], b[2], c[2]) > 18 && a[5] > .9) area += Math.abs((b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]))/2;
        }
        return area;
    }
    // Trace the fixed lamps once per map, then only around damage. Only Dynamic
    // light needs them, so this waits for the first frame that shows it.
    // `broken` holds the tiles that changed since, or null for a new map.
    function buildLamps() {
        if (broken && !broken.length) return;
        if (!broken) {
            const whole = findLamps(setId, map.size, map.instances);
            // The fewer lamps a map has, the weaker they are.
            lampShare = whole.length && Math.min(1, .45+whole.length*70/(map.size[0]*map.size[1]));
            rooms = lampRooms(map.size, whole);
        }
        const changed = broken;
        broken = [];
        lamps = findLamps(setId, map.size, cells);
        if (!lampShare) return;
        upload(haloBuffer, new Float32Array(lamps.flatMap(({position, color, radius, halo}) => [...position, radius*.24, ...color.map(c => c*halo)])));
        // Drawing the still parts expects their own buffer.
        gl.bindBuffer(gl.ARRAY_BUFFER, instances);
        gl.activeTexture(gl.TEXTURE0+LAMP_LIGHT);
        gl.bindTexture(gl.TEXTURE_3D, lampTexture);
        stops = lampWalls();
        if (changed) {
            const part = retraceLamps(map.size, stops, lamps, changed);
            markRooms(map.size, rooms, part);
            gl.texSubImage3D(gl.TEXTURE_3D, 0, ...part.origin, ...part.size, gl.RGBA, gl.UNSIGNED_BYTE, part.light);
        } else {
            const whole = {origin:[0,0,0], size:map.size.map(n => n*detail), light:traceLamps(map.size, stops, lamps)};
            markRooms(map.size, rooms, whole);
            gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, ...whole.size, 0, gl.RGBA, gl.UNSIGNED_BYTE, whole.light);
        }
        for (const side of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_3D, side, gl.LINEAR);
        for (const axis of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T, gl.TEXTURE_WRAP_R]) gl.texParameteri(gl.TEXTURE_3D, axis, gl.CLAMP_TO_EDGE);
        gl.activeTexture(gl.TEXTURE0);
    }
    // A post stands on the edge of its tile like a wall, but light and soot pass
    // it. It covers at most half of the edge.
    function narrow(start, count, kind) {
        if (kind !== 1 && kind !== 2) return false;
        let low = 24, high = 0;
        for (let j = start*8+2-kind; j < (start+count)*8; j += 8) {
            low = Math.min(low, model[j]);
            high = Math.max(high, model[j]);
        }
        return count > 0 && high-low <= 12;
    }
    // What stands in the way of a shot's light. A wall that breaks lets it out.
    const wallTexture = gl.createTexture();
    function lightWalls() {
        const [w, h, d] = map.size, stops = new Uint8Array(w*h*d*4);
        for (const {start, count, offset, copies} of solid) {
            let top = 0;
            for (let j = start*8+2; j < (start+count)*8; j += 8) top = Math.max(top, model[j]);
            if (narrow(start, count, cells[offset/2+3]&3)) continue;
            for (let i = offset/2; i < offset/2+4*copies; i += 4) {
                const [x, y, z, c] = cells.subarray(i, i+4), kind = c&3;
                if (z >= d) continue;
                stops[4*(x+w*(y+h*z)) + kind] = kind === 3 ? Math.min(255, Math.round(top/20*255)) : panes.includes(c>>3) ? 60 : 255;
            }
        }
        // Glass on its own lets most of the light through. Lift fields and
        // glass objects do not dim it.
        for (const {offset, copies, glass} of map.batches) if (glass) for (let i = offset/2; i < offset/2+4*copies; i += 4) {
            const [x, y, z, c] = cells.subarray(i, i+4);
            if (z < d && (c&3) < 3 && !(c&4)) stops[4*(x+w*(y+h*z)) + (c&3)] ||= 60;
        }
        gl.activeTexture(gl.TEXTURE0+LIGHT_WALLS);
        gl.bindTexture(gl.TEXTURE_3D, wallTexture);
        gl.texImage3D(gl.TEXTURE_3D, 0, gl.RGBA8, w, h, d, 0, gl.RGBA, gl.UNSIGNED_BYTE, stops);
        for (const filter of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_3D, filter, gl.NEAREST);
        gl.activeTexture(gl.TEXTURE0);
    }
    function setMap(scene) {
        map = scene;
        built = plainFloors(scene, setId).filter(b=>!b.glass);
        glass = scene.batches.filter(b=>b.glass && b.effect!=='joined').map(b=>{
            const shell=curvedShell(setId,scene.instances[b.offset/2+3]);
            const sprite = scene.instances[b.offset/2+3]>>3;
            return {...b, shell, even:evenDither(sprite), sheet:b.effect==='membrane' ? [0,0,0] : sheetColor(sprite)};
        });
        framedGlass = glass.filter(b=>!b.shell);
        moving = scene.moving ?? [];
        storm.next = 0;
        storm.hullNext = 0;
        if (map.classic) upload(sprites, map.classic);
        const behind = rearFinishes(map, finishes, panes, rims);
        upload(rears, behind);
        expandPanes(behind);
        hidden = null;
        pilesShown = '';
        settled = null;
        heap([]);
        hide();
    }
    // Piles take slots after those of the map, which keep their numbers.
    let pileCells = [], pilesShown = '', settled = null;
    function heap(found) {
        const first = map.instances.length/4;
        pileCells = found.flatMap(({cell}) => [...cell, 3]);
        // A collapse leaves hundreds. Those alike on one floor are drawn together.
        const rubble = [];
        found.forEach(({cell:[,,z], ...pile}, i) => {
            const last = rubble.at(-1);
            if (last?.z===z && last.start===pile.start) last.copies++;
            else rubble.push({...pile, z, offset:8*(first+i), copies:1});
        });
        solid = built.concat(rubble);
        nearFirst = [...solid].reverse();
        parts = solid.concat(glass);
        if (found.length) upload(rears, padded(rearSprites, found.length, 65535));
        trial?.tracer.load(model, traceable(), coated);
    }
    const padded = (list, count, value) => {
        const out = new Uint16Array(list.length+count).fill(value);
        out.set(list);
        return out;
    };
    const withPiles = list => pileCells.length ? Uint16Array.from([...list, ...pileCells]) : list;
    const traceable = () => pileCells.length ? {...map, instances:withPiles(map.instances), batches:map.batches.concat(solid.slice(built.length))} : map;
    function hide({removed=intact, removals=unharmed, t=0} = {}) {
        // One pass over a fight finds every heap it leaves, and when.
        if (settled?.removals!==removals) settled = {removals, ...settle(map, removals)};
        const found = piles(map, settled, t).sort((a, b) => a.cell[2]-b.cell[2] || a.start-b.start);
        const next = found.flatMap(({cell, start}) => [...cell, start]).join();
        if (next===pilesShown && hidden?.size===removed.size && [...removed].every(i=>hidden.has(i))) return;
        // Without earlier damage to compare with, the map itself is new.
        const changed = hidden && [...new Set([...hidden, ...removed])].filter(i => hidden.has(i) !== removed.has(i))
            .map(i => [...map.instances.subarray(4*i, 4*i+3)]).filter(([,,z]) => z < map.size[2]);
        hidden = removed;
        if (next !== pilesShown) heap(found);
        pilesShown = next;
        cells = withPiles(damagedInstances(map.instances, removed));
        lifts = liftSpans({...map, instances:cells});
        fans = rotor ? lifts.map(span=>({...span,...rotor})) : [];
        savedView = shadowKey = null;
        storm.strike = storm.hullArc = null;
        skyReady = false;
        upload(instances, cells);
        placePanes();
        trial?.tracer.place(cells, rearSprites);
        buildWindows();
        broken = changed && broken && [...broken, ...changed];
        lightWalls();
        // Highest surface per tile for picking lightning targets, and the
        // raised tiles of a craft hull for its arcs.
        const [w, h] = map.size;
        tops = new Float32Array(w*h);
        for (const {offset, copies} of parts) {
            for (let i = offset/2; i < offset/2+4*copies; i += 4) {
                const [x, y, z, kind] = cells.subarray(i, i+4);
                if (x >= w || y >= h || z >= map.size[2]) continue;
                const top = (kind&3) ? (z+1)*20 : z*20+2;
                tops[x+y*w] = Math.max(tops[x+y*w], top);
            }
        }
        hull = [];
        for (let i = 0; i < tops.length; i++) if (tops[i] > 22) hull.push(i);

    }
    function setView(pass, level, solo, walls) {
        gl.uniform3f(pass.center, map.size[0]*12, map.size[1]*12, map.size[2]*10);
        gl.uniform2f(pass.floors, solo ? level-1 : 0, level-1);
        gl.uniform1i(pass.walls, walls);
    }
    function setFinish(pass, effect, shell) {
        const metal=effect==='bronze' ? 1 : effect==='gilt' ? 2 : effect==='membrane' ? 3 : shell ? 4 : 0;
        if (shell) gl.uniform3fv(pass.shell,shell);
        if (metal) gl.uniform1i(pass.metal,metal);
        return metal;
    }
    function drawPanes(pass, level, solo, runs, visible) {
        for (const run of runs) {
            const {z, effect, shell, first, vertices} = run;
            if (!vertices) {
                if (visible(run)) drawParts(pass, level, solo, [run]);
                continue;
            }
            if (!run.batches.some(visible)) continue;
            if (z >= level || (solo && z !== level-1)) continue;
            gl.uniform1i(pass.decal, false);
            const metal=setFinish(pass, effect, shell);
            gl.bindVertexArray(paneVAO);
            gl.drawArrays(gl.TRIANGLES, first, vertices);
            gl.bindVertexArray(null);
            if (metal) gl.uniform1i(pass.metal,0);
        }
    }
    // `size` is device pixels per map unit. Shadows leave it out and keep full detail.
    function drawParts(pass, level, solo, batches=solid, size=Infinity) {
        for (const batch of batches) {
            const {z, offset, copies, effect, shell, held} = batch;
            if (z >= level || (solo && z !== level-1)) continue;
            if (held && size<Infinity) held.level = choose(batch.errors, size, held.level);
            const {start, count} = held && size<Infinity ? batch.levels[held.level] : batch;
            gl.uniform1i(pass.decal, !count);
            gl.vertexAttribPointer(2, 4, gl.UNSIGNED_SHORT, false, 0, offset);
            gl.bindBuffer(gl.ARRAY_BUFFER, rears);
            gl.vertexAttribPointer(4, 1, gl.UNSIGNED_SHORT, false, 0, offset/4);
            gl.bindBuffer(gl.ARRAY_BUFFER, instances);
            const metal=setFinish(pass, effect, shell);
            if (count) gl.drawArraysInstanced(gl.TRIANGLES, start, count, copies);
            else gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, copies);
            if (metal) gl.uniform1i(pass.metal,0);
        }
    }
    // Window frames hide and shade like any solid part. Their panes blend later.
    function drawFrames(pass, level, solo) {
        gl.uniform1i(pass.frames, true);
        drawParts(pass, level, solo, framedGlass);
        gl.uniform1i(pass.frames, false);
    }
    // A cutaway removes shadow casters too. Orbiting and sliding Compare
    // only move the observer, so both can reuse the same light-space depth.
    function castShadows(level, solo, walls) {
        const key = `${level}:${solo}:${walls}`;
        if (shadowKey === key) return;
        gl.useProgram(caster.program);
        setView(caster, level, solo, walls);
        gl.bindFramebuffer(gl.FRAMEBUFFER, shadow);
        gl.disable(gl.SCISSOR_TEST);
        gl.viewport(0, 0, resolution, resolution);
        gl.clear(gl.DEPTH_BUFFER_BIT);
        gl.enable(gl.POLYGON_OFFSET_FILL);
        gl.polygonOffset(1.5, 6);
        drawParts(caster, level, solo);
        drawFrames(caster, level, solo);
        gl.disable(gl.POLYGON_OFFSET_FILL);
        gl.bindFramebuffer(gl.FRAMEBUFFER, sceneFrame);
        gl.useProgram(still.program);
        gl.viewport(0, 0, canvas.width, canvas.height);
        gl.enable(gl.SCISSOR_TEST);
        shadowKey = key;
    }

    // One localized strike at a time: a forked channel from the clouds to
    // the tallest exposed point near a random spot in view, then arcs that
    // crawl over the struck roof. Craft hulls arc on their own.
    const storm = {next: 0, strike: null, hullArc: null, hullNext: 0};
    const chance = () => (window.chance ?? Math.random)();
    window.calm = () => Object.assign(storm, {next: 0, strike: null, hullArc: null, hullNext: 0});
    function jagged(out, a, b, pieces, spread, width, power) {
        let p = a;
        const dx = b[0]-a[0], dy = b[1]-a[1], dz = b[2]-a[2];
        const length = Math.hypot(dx, dy, dz);
        for (let i = 1; i <= pieces; i++) {
            const t = i/pieces, wobble = i === pieces ? 0 : spread*length/pieces;
            const q = [a[0]+dx*t+(chance()-.5)*wobble*2, a[1]+dy*t+(chance()-.5)*wobble*2,
                       a[2]+dz*t+(chance()-.5)*wobble*.6];
            out.push([p, q, width, power]);
            p = q;
        }
        return out;
    }
    function surfacePoint(tile) {
        const w = map.size[0];
        return [(tile%w+.2+.6*chance())*24, (Math.floor(tile/w)+.2+.6*chance())*24, tops[tile]];
    }
    function nearbyPoint(tile, reach) {
        const [w, h] = map.size;
        const x = Math.min(w-1, Math.max(0, tile%w+Math.round((chance()-.5)*2*reach)));
        const y = Math.min(h-1, Math.max(0, Math.floor(tile/w)+Math.round((chance()-.5)*2*reach)));
        return surfacePoint(x+y*w);
    }
    function strikeAt(area, rig, now, ceiling) {
        const [w] = map.size;
        let best = -1;
        // Lightning favours the tallest of a few candidate spots in view,
        // skipping roofs that the floor cutaway hides.
        for (let i = 0; i < 24; i++) {
            const x = Math.floor((area[0]+chance()*(area[2]-area[0]))/24);
            const y = Math.floor((area[1]+chance()*(area[3]-area[1]))/24);
            const tile = Math.min(map.size[0]-1, Math.max(0, x))+Math.min(map.size[1]-1, Math.max(0, y))*w;
            if (tops[tile] <= ceiling && (best < 0 || tops[tile] > tops[best])) best = tile;
        }
        if (best < 0) return;
        const target = surfacePoint(best), cloud = map.size[2]*20+340;
        const start = [target[0]+(chance()-.5)*160, target[1]+(chance()-.5)*160, cloud];
        const channel = jagged([], start, target, 26, .45, 7, 1);
        for (let b = 0; b < 3; b++) {
            const [from] = channel[6+Math.floor(chance()*14)];
            const end = [from[0]+(chance()-.5)*130, from[1]+(chance()-.5)*130, from[2]-60-chance()*90];
            jagged(channel, from, end, 9, .5, 3.5, .55);
        }
        // Indoors the storm is outside the walls: no channel, only a
        // flicker through the building and thunder.
        if (rig.indoor) channel.length = 0;
        storm.strike = {target, channel, start: now, tile: best, color: rig.bolt, flash: rig.flash, indoor: rig.indoor};
        const middle = [map.size[0]*12, map.size[1]*12];
        const distance = Math.hypot(target[0]-middle[0], target[1]-middle[1]);
        window.rumble?.(.35+distance/1400, rig === rigs.alien);
    }
    // Strike power: return stroke, a dark gap, a restrike, then decay.
    function envelope(age) {
        if (age < 70) return 1;
        if (age < 140) return .3;
        if (age < 230) return .95;
        return Math.max(0, Math.exp(-(age-230)/260)-.02);
    }
    function weather(rig, camera, area, now) {
        const segments = [];
        const ceiling = camera.level*20;
        if (storm.strike?.target[2]>ceiling) storm.strike = null;
        if (storm.hullArc?.from[2]>ceiling) storm.hullArc = null;
        let flash = null;
        if (rig.storm && camera.storm) {
            if (now === null) {
                // Reduced motion: hold one strike at reduced brightness.
                if (!storm.strike) strikeAt(area, rig, 0, ceiling);
                if (!storm.strike) return {segments, flash};
                storm.strike.start = 0;
                flash = [...storm.strike.target, .6];
                for (const s of storm.strike.channel) segments.push([s[0], s[1], s[2], s[3]*.6]);
            } else {
                if (!storm.next) storm.next = now+1500;
                if (now >= storm.next) {
                    strikeAt(area, rig, now, ceiling);
                    storm.next = now+5500+chance()*8000;
                }
                const strike = storm.strike;
                if (strike) {
                    const age = now-strike.start, power = envelope(age);
                    if (age < 520) for (const s of strike.channel) segments.push([s[0], s[1], s[2]*(age<230 ? 1 : .7), s[3]*power]);
                    // Residual arcs crawl over the struck roof for a second.
                    if (age > 120 && age < 1500 && !strike.indoor) {
                        if (!strike.crawl || now-strike.crawl > 65) {
                            strike.crawl = now;
                            strike.arcs = [];
                            for (let i = 0; i < 3; i++)
                                jagged(strike.arcs, strike.target, nearbyPoint(strike.tile, 1.2), 6, .6, 2.4, .5+.5*chance());
                        }
                        const fade = 1-(age-120)/1380;
                        for (const s of strike.arcs) segments.push([s[0], s[1], s[2], s[3]*fade]);
                        power < .2 && (flash = [...strike.target, .18*fade]);
                    }
                    if (power >= .2) flash = [...strike.target, power];
                    if (age > 1600) storm.strike = null;
                }
            }
        }
        // Damaged craft short out across their hulls whenever lit.
        if (rig.arcs && hull.length && now !== null) {
            const shown = hull.filter(i => tops[i] <= ceiling);
            if (now >= storm.hullNext && shown.length) {
                const tile = shown[Math.floor(chance()*shown.length)];
                storm.hullArc = {tile, from: surfacePoint(tile), start: now, life: 280+chance()*420};
                storm.hullNext = now+900+chance()*2200;
            }
            const arc = storm.hullArc;
            if (arc && now-arc.start < arc.life) {
                if (!arc.shape || now-arc.shaped > 55) {
                    arc.shaped = now;
                    arc.shape = jagged([], arc.from, nearbyPoint(arc.tile, 1.5), 7, .7, 2.6, .7+.3*chance());
                }
                for (const s of arc.shape) segments.push(s);
                if (!flash || flash[3] < .25) flash = [...arc.from, .22*(.6+.4*chance())];
            }
        }
        return {segments, flash};
    }

    // At eye level the camera stands at one point, `eye` units toward the viewer
    // from the map's middle, and `zoom` is how many pixels a unit takes one away.
    function eyeOf({yaw, pitch, zoom, x, y, eye}) {
        if (!eye) return null;
        const cos = Math.cos(yaw), sin = Math.sin(yaw), tilt = Math.sin(pitch), rise = Math.cos(pitch);
        const side = -x/zoom, up = y/zoom, ahead = eye*rise-up*tilt;
        return [map.size[0]*12+(ahead*cos+side*sin)/Math.SQRT2, map.size[1]*12+(ahead*sin-side*cos)/Math.SQRT2, map.size[2]*10+(eye*tilt+up*rise)/(RISE*Math.SQRT2)];
    }

    // World rectangle under the screen, for placing rain near the camera.
    function visibleArea(camera, w, h) {
        const {yaw, pitch, zoom, x, y} = camera, eye = eyeOf(camera);
        if (eye) return [0, 1, 2, 3].map(i => Math.max(0, Math.min(map.size[i&1]*24, eye[i&1]+(i<2 ? -1 : 1)*240)));
        const cos = Math.cos(yaw), sin = Math.sin(yaw), tilt = Math.max(.05, Math.sin(pitch)), rise = Math.cos(pitch);
        const xs = [], ys = [];
        for (const px of [0, w]) for (const py of [0, h]) for (const z of [0, map.size[2]*20]) {
            const sx = (px-w/2-x)/zoom, sy = (h/2-py+y)/zoom;
            const vz = (z-map.size[2]*10)*2.30940108;
            const a = (vz*rise-sy)/tilt;
            xs.push((a*cos+sx*sin)/Math.SQRT2+map.size[0]*12);
            ys.push((a*sin-sx*cos)/Math.SQRT2+map.size[1]*12);
        }
        return [Math.max(0, Math.min(...xs)), Math.max(0, Math.min(...ys)),
                Math.min(map.size[0]*24, Math.max(...xs)), Math.min(map.size[1]*24, Math.max(...ys))];
    }

    // Enhanced lamps and screens light the room. The shaders take eight lights,
    // so the ones nearest the middle of the view win and fade in on the way.
    function glowsNear(camera) {
        if (!map.glows?.length) return [];
        const {yaw,pitch,zoom,x,y,level,solo}=camera, eye=eyeOf(camera);
        const cos=Math.cos(yaw), sin=Math.sin(yaw), tilt=Math.max(.05,Math.sin(pitch));
        const rise=((level-.7)*20-map.size[2]*10)*2.30940108, a=(rise*Math.cos(pitch)-y/zoom)/tilt, b=-x/zoom;
        const u=eye ? eye[0]-60*cos : (a*cos+b*sin)/Math.SQRT2+map.size[0]*12, v=eye ? eye[1]-60*sin : (a*sin-b*cos)/Math.SQRT2+map.size[1]*12;
        const list=map.glows.filter(({cell})=>cells[cell+2]<level && (!solo || cells[cell+2]===level-1))
            .map(g=>({...g,far:Math.hypot(g.position[0]-u,g.position[1]-v)+(level-1-cells[g.cell+2])*60})).sort((p,q)=>p.far-q.far);
        const edge=list[8]?.far ?? Infinity;
        return list.slice(0,8).map(({position,color,power,crowd,radius,far})=>
            ({position,color,radius,intensity:power/crowd*Math.min(1,(edge-far)/40)}));
    }

    // The models take eight lights each. Give a unit the ones that reach it
    // best, as strong as on the floor, and none from a lamp behind a wall.
    function lampsOn(at, frame, glow) {
        // A shot shines from the nearest point of its trail, as in nearbyLight.
        const reach = ({position, radius, intensity, tail = [0,0,0]}) => {
            const rise = [1,1,RISE], away = at.map((v, i) => (v-position[i])*rise[i]), trail = tail.map((v, i) => v*rise[i]);
            const dot = (p, q) => p.reduce((sum, v, i) => sum+v*q[i], 0);
            const along = Math.max(0, Math.min(1, dot(away, trail)/Math.max(dot(trail, trail), .001)));
            return intensity*(1-.6*along)*Math.max(0, 1-Math.hypot(...away.map((v, i) => v-trail[i]*along))/radius)**2;
        };
        const near = lamps.filter(lamp => reach(lamp) > .01)
            .map(lamp => ({...lamp, intensity:1.5*lamp.intensity*lampShare*glow*beamAt(lamp, at)*clearPath(map.size, stops, lamp.position, at)}));
        return {...frame, lights:[...frame.lights, ...near].sort((a, b) => reach(b)-reach(a)).slice(0, 8)};
    }

    function draw(camera, time) {
        if (!map) return;
        hide(camera.fx ?? undefined);
        const {yaw, pitch, zoom, x, y, level, solo, walls, mode, split} = camera;
        const w = canvas.clientWidth, h = canvas.clientHeight;
        // Phones and tablets keep about 2.2 million shaded pixels. That is
        // full resolution on an iPhone and close to it on an iPad.
        // Rays cost by the pixel. A large screen gets a coarser picture instead.
        const eye = eyeOf(camera);
        const traced = !!trial?.path?.on && !eye && mode === 'model' && !!camera.lit && !camera.pass;
        const ratio = Math.min(devicePixelRatio, 2, traced ? Math.sqrt(1100000/(w*h)) : 2, window.touchGPU ? Math.sqrt(2200000/(w*h)) : 2);
        if (canvas.width !== Math.round(w*ratio) || canvas.height !== Math.round(h*ratio)) {
            canvas.width = Math.round(w*ratio);
            canvas.height = Math.round(h*ratio);
        }
        sizeTargets(canvas.width, canvas.height);
        sizeGlass(canvas.width, canvas.height);
        if (!skyReady) {
            buildSky();
            skyReady = true;
        }
        const cut = mode === 'compare' ? Math.round(canvas.width*split) : mode === 'classic' ? canvas.width : 0;
        const close=mode!=='mesh' && cut<canvas.width && zoom*ratio>2/3;
        // Stop scheduling frames when zoomed into a room away from the
        // lifts. A 2×2 landing fits within 54 projected units of its center.
        const cos=Math.cos(yaw), sin=Math.sin(yaw), tilt=Math.sin(pitch), rise=Math.cos(pitch);
        function visible({z,offset,copies,top,effect}) {
            const bottom=solo ? level-1 : z, end=Math.min(level,top ?? z+1);
            if (z>=level || bottom>=end) return false;
            if (eye) return true;
            const center=top || effect==='shaft' ? 1 : .5;
            for (let i=offset/2;i<offset/2+4*copies;i+=4) {
                if (cells[i+2]!==z) continue;
                const u=(cells[i]+center-map.size[0]/2)*24*Math.SQRT2;
                const v=(cells[i+1]+center-map.size[1]/2)*24*Math.SQRT2;
                const px=w/2+x+zoom*(u*sin-v*cos);
                const py=y+zoom*((u*cos+v*sin)*tilt-(bottom+.5-map.size[2]/2)*20*2.30940108*rise);
                const height=zoom*(end-bottom-1)*20*2.30940108*rise;
                const extent=(camera.spill && top ? 220 : 54)*zoom;
                if (px+extent>=cut/ratio && px-extent<w && py>=-h/2-extent && py-height<h/2+extent) return true;
            }
            return false;
        }
        const lit = !!camera.lit && mode !== 'classic';
        const rig = (camera.day && dayRigs[camera.profile]) || rigs[camera.profile] || rigs.city;
        const pass = lit ? camera.pass || 0 : 0;
        const live = lit && !pass && cut < canvas.width;
        if (lit) buildLamps();
        const wet = lit && rig.rain && camera.rain;
        const raining = live && wet;
        // Freeze distant beams instead of dropping them with the animation.
        const emit=mode!=='mesh' && cut<canvas.width && lifts.some(visible);
        const animate=time!=null && (live && (raining || (rig.storm && camera.storm) || rig.bio) ||
            close && (emit || moving.some(b=>b.motion.kind!=='clear' && visible(b)) || glass.some(b=>(cells[b.offset/2+3]&4) && visible(b))));
        const spill=camera.spill && emit ? camera.spill : 0;
        const glow = camera.glow ?? 1, size = zoom*ratio*Math.SQRT2/(eye ? 68 : 1);
        const at = 3, far = 6000, optics = eye ? [camera.eye, (far+at)/(far-at), -2*far*at/(far-at), at] : [0,0,0,0];
        const eyeAt = eye ? [eye[0], eye[1], eye[2]*RISE, 1] : [0,0,0,0];
        const view=[w,h,ratio,yaw,pitch,zoom,x,y,camera.eye,level,solo,walls,cut,!!spill,mode,lit,camera.profile,rig.night,wet,pass,glow,lab?.state.undither,lab?.state.mask].join(':');
        const reuse=view===savedView;
        const phase=time!=null && animate ? time%2000/2000 : .28;
        const pulse=.5-.5*Math.cos(phase*2*Math.PI);
        gl.bindFramebuffer(gl.FRAMEBUFFER, sceneFrame);
        gl.viewport(0, 0, canvas.width, canvas.height);
        function cameraView(pass) {
            gl.uniform4f(pass.angle, cos, sin, tilt, rise);
            gl.uniform4fv(pass.optics, optics);
            gl.uniform4fv(pass.eyeAt, eyeAt);
            gl.uniform2f(pass.scale, 2*zoom/w, 2*zoom/h);
            gl.uniform2f(pass.pan, 2*x/w, -2*y/h);
            setView(pass, level, solo, walls);
        }
        if (!reuse) {
            gl.disable(gl.SCISSOR_TEST);
            gl.clearColor(0, 0, 0, 0);
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
            gl.enable(gl.SCISSOR_TEST);
            // Spill from the highest lit landing in view. It stays on that floor.
            let i=0, landing=-1;
            if (spill) for (const span of lifts) {
                const z=Math.min(level,span.top)-1;
                if (z<=landing) continue;
                for (let n=0;n<span.copies;n++) {
                    const offset=span.offset+n*8;
                    if (!visible({...span,offset,copies:1})) continue;
                    i=offset/2;
                    landing=z;
                    break;
                }
            }
            // Moving parts and glass keep these until the view changes.
            for (const target of [uniforms, still]) {
                gl.useProgram(target.program);
                cameraView(target);
                gl.uniform1i(target.relit, lit);
                gl.uniform1i(target.profile, profiles.indexOf(camera.profile) < 0 ? 0 : profiles.indexOf(camera.profile));
                gl.uniform1i(target.passView, pass);
                gl.uniform3fv(target.skyLight, rig.sky);
                gl.uniform3fv(target.roomLight, rig.room);
                gl.uniform3fv(target.keyLight, rig.key);
                gl.uniform1f(target.night, rig.night);
                gl.uniform1f(target.wet, wet ? 1 : 0);
                gl.uniform1f(target.glow, glow);
                gl.uniform4f(target.lampRoom, map.size[0]*24, map.size[1]*24, map.size[2]*20, lampShare*Math.min(1, glow));
                gl.uniform2f(target.liftColor,(101+122*pulse)/255,(182-81*pulse)/255);
                gl.uniform4f(target.source,(cells[i]+1)*24,(cells[i+1]+1)*24,landing*20+13,spill);
                gl.uniform1i(target.mesh, mode==='mesh');
            }
            if (cut) {
                gl.disable(gl.DEPTH_TEST);
                gl.scissor(0, 0, cut, canvas.height);
                gl.uniform1i(still.classic, true);
                trial?.art.bind({});
                gl.disableVertexAttribArray(0);
                gl.disableVertexAttribArray(1);
                gl.disableVertexAttribArray(3);
                gl.bindBuffer(gl.ARRAY_BUFFER, sprites);
                gl.vertexAttribPointer(2, 4, gl.UNSIGNED_SHORT, false, 0, 0);
                // Unused here, but it must still cover every sprite.
                gl.bindBuffer(gl.ARRAY_BUFFER, rears);
                gl.vertexAttribPointer(4, 1, gl.UNSIGNED_SHORT, false, 0, 0);
                gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, map.classic.length/4);
            }
            if (cut < canvas.width) {
                gl.enable(gl.DEPTH_TEST);
                gl.scissor(cut, 0, canvas.width-cut, canvas.height);
                gl.uniform1i(still.classic, false);
                trial?.art.bind(lab.state);
                gl.enableVertexAttribArray(0);
                gl.enableVertexAttribArray(1);
                gl.enableVertexAttribArray(3);
                gl.bindBuffer(gl.ARRAY_BUFFER, instances);
                castShadows(level, solo, walls);
                // Each floor lists its slabs before what stands on them. Backwards, most
                // of what is hidden is never shaded. Of two parts at the same depth,
                // the one listed first still wins. Copies of one part may swap, so
                // Vanilla keeps its order.
                gl.depthFunc(named ? gl.LEQUAL : gl.LESS);
                drawParts(still, level, solo, named ? nearFirst : solid, size);
                gl.depthFunc(gl.LESS);
                if (mode!=='mesh') drawFrames(still, level, solo);
            }
            resolve();
            savedView=view;
        }

        // Composite onto the canvas and restore its depth for the overlays.
        const now = time ?? null;
        const area = visibleArea(camera, w, h);
        const sky = live ? weather(rig, camera, area, now) : {segments: [], flash: null};
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        gl.viewport(0, 0, canvas.width, canvas.height);
        gl.disable(gl.SCISSOR_TEST);
        gl.enable(gl.DEPTH_TEST);
        gl.depthFunc(gl.ALWAYS);
        if (named) {
            // The models borrow this unit.
            gl.activeTexture(gl.TEXTURE15);
            gl.bindTexture(gl.TEXTURE_2D, traits);
            gl.activeTexture(gl.TEXTURE0);
        }
        gl.useProgram(composite.program);
        cameraView(composite);
        // A heap takes the place of the loose boxes of what fell there, once it lands.
        const battle = !pass && cut<canvas.width && camera.fx && {...camera.fx, boxes:camera.fx.boxes.filter(({part}) => !(settled.hushed.get(part) <= camera.fx.t))};
        // Cache the opaque scene, never a flash. The native viewer still uses fxLight.
        const lights = battle && (battle.nearby ?? battle.lights.map(({at,color,power,tail,radius=112}) =>
            ({position:at, color, intensity:power, radius, tail})));
        // Shots come first, so a lit prop never takes a blast's place.
        const near = lit && mode!=='mesh' ? glowsNear(camera) : [];
        const shown = lit ? traced ? trial.path.rig(rig) : rig : plain;
        const orbs = traced ? trial.path.nearby((now ?? 0)/1000) : [];
        const sceneLight = groundLight(shown, RISE, [...lights || [], ...orbs, ...near].slice(0,8), wet);
        fx.scene(composite, {scorch:battle?.scorch});
        bindNearby(gl, composite.program, sceneLight);
        gl.uniform1f(composite.splitPixel,cut);
        gl.uniform2f(composite.viewport, canvas.width, canvas.height);
        gl.uniform1i(composite.weather, live);
        gl.uniform1i(composite.profile, Math.max(0, profiles.indexOf(camera.profile)));
        gl.uniform1i(composite.steps, window.touchGPU ? 8 : 14);
        gl.uniform1f(composite.time, (now ?? 0)/1000);
        gl.uniform1f(composite.rain, raining ? 1 : 0);
        gl.uniform3fv(composite.skyColor, rig.skyColor);
        gl.uniform3fv(composite.fogColor, rig.fog);
        gl.uniform3fv(composite.flashColor, sky.flash ? (storm.strike?.flash ?? rig.flash) : [0, 0, 0]);
        gl.uniform4fv(composite.flash, sky.flash ?? [0, 0, 0, 0]);
        if (sky.flash && rig.arcs && !storm.strike) gl.uniform3f(composite.flashColor, .55, .85, 1);
        gl.uniform2fv(composite.fog, rig.haze);
        // Depth of the map's nearest corner: fog grows with distance from it.
        const front = eye ? camera.eye : 12*Math.SQRT2*(map.size[0]*Math.abs(cos)+map.size[1]*Math.abs(sin));
        gl.uniform1f(composite.front, front);
        if (spill) {
            const power=1.6*spill*(.8+.5*pulse);
            gl.uniform3f(composite.light,.015*power,(101+122*pulse)/255*power,((182-81*pulse)/255+.18)*power);
        } else if (live && rig.bio) gl.uniform3fv(composite.light, rig.bio.map(c => c*.9*glow));
        else gl.uniform3f(composite.light, 0, 0, 0);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
        const drawn = traced && trial.path.draw({camera, time:now ?? 0, viewport:[canvas.width,canvas.height], center:[map.size[0]*12,map.size[1]*12,map.size[2]*10],
            view:{angle:[cos,sin,tilt,rise], scale:[2*zoom/w,2*zoom/h], pan:[2*x/w,-2*y/h], floors:[solo ? level-1 : 0, level-1]},
            front, rig, lights:lights || [], lamps:near, fixed:{lamps, size:map.size, power:1.5*lampShare*Math.min(1,glow)}, carpet, battle, lifts, cells, walls, alien:profiles.indexOf(camera.profile)===2 || profiles.indexOf(camera.profile)===3 ? 1 : 0, texel:1/(zoom*ratio)});
        gl.depthFunc(gl.LESS);
        if (cut >= canvas.width) return false;
        gl.enable(gl.SCISSOR_TEST);
        gl.scissor(cut, 0, canvas.width-cut, canvas.height);
        // Let the glass depth-test against actors and debris as well as scenery.
        const lampLit = live && lamps.length ? at => lampsOn(at, sceneLight, Math.min(1, glow)) : null;
        const fxView = {units, sceneLight, lampLit, spots: [], mirror: drawn ? trial.path.mirror : null, rig: shown, hazy: live, front, angle:[cos,sin,tilt,rise], optics, eye:eye && eyeAt.slice(0,3), scale:[2*zoom/w,2*zoom/h], pan:[2*x/w,-2*y/h],
            viewport:[w,h], center:[map.size[0]*12,map.size[1]*12,map.size[2]*10]};
        if (battle) fx.opaque(battle, fxView);
        const parade = !pass && units && units.parade(fxView, time);
        fx.shadows(fxView);
        gl.useProgram(uniforms.program);
        gl.bindBuffer(gl.ARRAY_BUFFER, instances);
        cameraView(uniforms);
        // Flashes and tracers light the moving parts and the glass here, and
        // the cached scene in the composite.
        bindNearby(gl, uniforms.program, sceneLight);
        gl.uniform1i(uniforms.animated, true);
        // The cached scene holds only the still parts of the props.
        if (moving.length) {
            const seconds=(time ?? 0)/1000;
            gl.uniform1f(uniforms.clock,seconds%1000);
            for (const kind of ['spin','screen','lamp','beam','clear']) {
                const beam=kind==='beam', clear=kind==='clear';
                if ((beam || clear) && (pass || mode==='mesh')) continue;
                gl.uniform1i(uniforms.effect,{screen:1,lamp:2,beam:3,spin:4,clear:5}[kind]);
                if (beam || clear) {
                    gl.enable(gl.BLEND);
                    if (beam) gl.blendFunc(gl.SRC_ALPHA,gl.ONE);
                    else gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
                    gl.depthMask(false);
                }
                for (const batch of moving) {
                    const {motion}=batch;
                    if (motion.kind!==kind) continue;
                    if (clear) gl.uniform1f(uniforms.paneAlpha,motion.alpha);
                    if (kind==='spin') {
                        gl.uniform3fv(uniforms.pivot,motion.pivot);
                        gl.uniform3fv(uniforms.axle,motion.axis);
                        gl.uniform1f(uniforms.spin,seconds*motion.rate%1*2*Math.PI);
                    }
                    drawParts(uniforms,level,solo,[batch]);
                }
                gl.uniform1f(uniforms.spin,0);
            }
            gl.uniform1i(uniforms.effect,0);
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        }
        if (fans.length) {
            const spin=animate ? (time%30000)*2*Math.PI/30000 : 0;
            gl.uniform3f(uniforms.pivot,24,24,0);
            gl.uniform3f(uniforms.axle,0,0,1);
            gl.uniform1f(uniforms.spin,spin);
            drawParts(uniforms,level,solo,fans);
            gl.uniform1f(uniforms.spin,0);
        }
        // Every solid part is drawn by now, so none can cover a glow in front of it.
        if (live && glow && lamps.length && mode!=='mesh') {
            gl.useProgram(halo.program);
            cameraView(halo);
            gl.uniform2f(halo.cut, solo ? (level-1)*20 : 0, level*20);
            gl.uniform1f(halo.time, (now ?? 0)/1000);
            gl.uniform1f(halo.strength, Math.min(1, glow));
            gl.enable(gl.BLEND);
            gl.blendFunc(gl.ONE, gl.ONE);
            gl.depthMask(false);
            gl.bindVertexArray(haloVAO);
            gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, haloSlices*lamps.length);
            gl.bindVertexArray(null);
            gl.depthMask(true);
            gl.disable(gl.BLEND);
            gl.useProgram(uniforms.program);
        }
        // Test against the interior without occluding other panes.
        if (glass.length || lifts.length) {
            gl.depthMask(mode==='mesh');
            // Keep the two-second palette cycle in sync with the rising light.
            function field(pass) {
                gl.uniform1f(pass.phase,phase);
                gl.uniform2f(pass.liftColor,(101+122*pulse)/255,(182-81*pulse)/255);
            }
            field(uniforms);
            gl.uniform1i(uniforms.glazing, true);
            gl.enable(gl.BLEND);
            if (emit) {
                gl.useProgram(flux.program);
                cameraView(flux);
                field(flux);
                gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);
                for (const span of lifts) {
                    if (!visible(span)) continue;
                    const {top,z,offset,copies}=span, height=top-z;
                    const rings=height+1, sparks=48+24*height;
                    const period=1000*Math.max(2,height);
                    gl.uniform3f(flux.beam,height,rings,animate ? time%period/period : .28);
                    gl.vertexAttribPointer(2,4,gl.UNSIGNED_SHORT,false,0,offset);
                    gl.drawArraysInstanced(gl.TRIANGLES,0,6*(19+rings+sparks),copies);
                }
                gl.useProgram(uniforms.program);
            }
            gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            if (mode==='mesh') drawParts(uniforms, level, solo, glass);
            else {
                const sheets = paneRuns.filter(run=>run.vertices), pairs = glass.some(b=>b.even);
                if (sheets.length) {
                    gl.useProgram(caster.program);
                    cameraView(caster);
                    gl.uniform1i(caster.casting, false);
                    gl.uniform1i(caster.glazing, true);
                    gl.bindFramebuffer(gl.FRAMEBUFFER, glassFrame);
                    gl.drawBuffers([gl.NONE]);
                    gl.depthMask(true);
                    glassDepths.forEach((texture, i) => {
                        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, texture, 0);
                        gl.clear(gl.DEPTH_BUFFER_BIT);
                        if (i && !pairs) return;
                        gl.uniform1i(caster.layer, i+1);
                        drawPanes(caster, level, solo, sheets, visible);
                    });
                    gl.depthMask(false);
                    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
                    gl.uniform1i(caster.layer, 0);
                    gl.uniform1i(caster.glazing, false);
                    gl.uniform1i(caster.casting, true);
                    gl.useProgram(uniforms.program);
                }
                // Layered panes come premultiplied, the rest do not.
                function layer(on) {
                    gl.uniform1i(uniforms.layered, on);
                    gl.blendFuncSeparate(on ? gl.ONE : gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
                }
                if (pairs) {
                    layer(true);
                    gl.uniform1i(uniforms.under, true);
                    drawPanes(uniforms, level, solo, sheets, visible);
                    gl.uniform1i(uniforms.under, false);
                }
                for (const run of paneRuns) {
                    layer(!!run.vertices);
                    drawPanes(uniforms, level, solo, [run], visible);
                }
                layer(false);
            }
            gl.uniform1i(uniforms.glazing, false);
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        }
        gl.uniform1i(uniforms.animated, false);
        if (battle) {
            fx.translucent(traced ? trial.path.clear(battle, fxView.angle) : battle, fxView);
            gl.useProgram(uniforms.program);
        }
        if (raining || sky.segments.length) {
            gl.enable(gl.BLEND);
            gl.depthMask(false);
            gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            if (raining) {
                gl.bindVertexArray(rainVAO);
                gl.useProgram(rain.program);
                cameraView(rain);
                gl.uniform2f(rain.pixel, 2/w, 2/h);
                gl.uniform1f(rain.time, (now ?? 0)/1000);
                gl.uniform1f(rain.cut, level*20);
                gl.uniform1f(rain.top, map.size[2]*20+70);
                gl.uniform4fv(rain.area, area);
                gl.uniform2f(rain.wind, .16, -.07);
                gl.uniform3f(rain.tint, ...(storm.strike ? [.75, .82, .95] : [.42, .5, .62]));
                const drops = Math.round(Math.min(window.touchGPU ? 2400 : 4800, w*h/(window.touchGPU ? 380 : 240)));
                gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, drops);
            }
            if (sky.segments.length) {
                const data = new Float32Array(sky.segments.length*8);
                sky.segments.forEach(([a, b, width, power], i) => data.set([...a, ...b, width, power], i*8));
                gl.bindVertexArray(boltVAO);
                gl.bindBuffer(gl.ARRAY_BUFFER, boltBuffer);
                gl.bufferData(gl.ARRAY_BUFFER, data, gl.DYNAMIC_DRAW);
                gl.useProgram(bolt.program);
                cameraView(bolt);
                gl.uniform2f(bolt.pixel, 2/w, 2/h);
                gl.uniform3fv(bolt.tint, storm.strike?.color ?? [.55, .85, 1]);
                gl.blendFunc(gl.ONE, gl.ONE);
                gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, sky.segments.length);
            }
            gl.bindVertexArray(null);
            gl.useProgram(uniforms.program);
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        }
        return drawn ? 'traced' : traced || animate || (parade && time!=null);
    }
    /** Add the lab's filter and tracer, with the map already on screen if any. */
    function setLab(next) {
        const opened = next.open(gl, fragment, COATS);
        if (art) opened.art.adopt(artwork, materials, art.width, art.height);
        if (map) {
            opened.tracer.load(model, traceable(), coated);
            opened.tracer.place(cells, rearSprites);
        }
        lab = next;
        trial = opened;
    }
    return {setLab, setAtlas, setMap, setRoster: fx.setRoster, setPieces: fx.setPieces, setShell: fx.setShell, setUnits: u => { units = u; }, draw};
}
