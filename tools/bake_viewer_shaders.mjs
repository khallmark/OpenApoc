// Evaluate shader declarations from the trusted viewer checkout, without a
// DOM, a GL context or game data. Keep desktop, fixed-light rendering here.
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { groundEffects } from './bake_ground_fx.mjs';
import { uncloakedGLSL } from './city-explorer/fields.js';
import { nearbyGLSL } from './city-explorer/scene-light.js';
import { lavaGLSL, lavaTerrainGLSL } from './city-explorer/lava.js';
import { hidingGLSL, outsidePaint, outsideVertex, wastelandGLSL } from './city-explorer/wasteland.js';
import { flameGLSL } from './city-explorer/ground/burning.js';
import { lensGLSL } from './city-explorer/ground/effects.js';
import * as surfaceLight from './city-explorer/surface-light.js';
import { GAME_CODES } from './city-explorer/ground/casino.js';
import { partOf } from './city-explorer/alien/terrain.mjs';

// GroundGL supplies no library picture layers. Compiling the unused casino
// screens crashes llvmpipe on the first native battle draw.
const casinoGLSL = '';

const [, , renderer, header, mode, art] = process.argv;
const ground = mode === 'ground';
const root = dirname(renderer);
const study = join(ground ? dirname(root) : root, 'study.js');
const source = readFileSync(renderer, 'utf8');
const window = { touchGPU: false };
if (/(window|globalThis)\.relief/.test(source)) {
    window.relief = readFileSync(study, 'utf8').match(/window\.relief\s*=\s*`([^`]*)`/)?.[1];
    if (!window.relief) throw Error(`Missing relief shader in ${study}`);
}
const shaders = {};
let extra = '';
if (ground) {
    const { sceneFx, cube, ...passes } = art ? groundEffects(root, art) : {};
    const lamps = await import(pathToFileURL(join(root, 'lamps.js')));
    const {lampGLSL, haloVertex, haloFragment, haloSlices, lampSprites, glowTable} = lamps;
    const declarations = source
        .split(/export function renderer\s*\(/)[0]
        .replace(/^import .*$/gm, '')
        .replace(/^export /gm, '');
    Object.assign(
        shaders,
        Function(
            'window',
            'globalThis',
            'sceneFx',
            'nearbyGLSL',
            'lampGLSL',
            'lensGLSL',
            'casinoGLSL',
            'GAME_CODES',
            ...Object.keys(surfaceLight),
            declarations +
                `
        return {groundVertex:vertex, groundShadow:shadowFragment, groundFragment:fragment,
            fullScreen:typeof fullScreen==='undefined'?'':fullScreen,
            compositeFragment:typeof compositeFragment==='undefined'?'':compositeFragment,
            fluxVertex:typeof fluxVertex==='undefined'?'':fluxVertex,
            fluxFragment:typeof fluxFragment==='undefined'?'':fluxFragment}`,
        )(window, window, sceneFx, nearbyGLSL, lampGLSL, lensGLSL, casinoGLSL, GAME_CODES, ...Object.values(surfaceLight)),
        {haloVertex, haloFragment},
        passes,
    );
    if (art) {
        if (!(shaders.compositeFragment || shaders.groundFragment).includes('fxSurface('))
            throw Error('Missing Ground FX surface hook');
        extra += `constexpr float fxCube[]={${cube}};\n`;
    }
    if (shaders.compositeFragment) {
        const {lights, windowSprites, carpetSprites, shells, curvedShell} = Function(
            'window',
            'globalThis',
            'sceneFx',
            'nearbyGLSL',
            'lampGLSL',
            'lensGLSL',
            'casinoGLSL',
            'GAME_CODES',
            ...Object.keys(surfaceLight),
            declarations + '\nreturn {lights:profiles.map(name => rigs[name]),windowSprites,carpetSprites,shells,curvedShell}',
        )(window, window, sceneFx, nearbyGLSL, lampGLSL, lensGLSL, casinoGLSL, GAME_CODES, ...Object.values(surfaceLight));
        const sources = [];
        for (let id = 1; id <= 58; id++) {
            const set = String(id).padStart(2,'0'), table = glowTable(set);
            for (const [sprite, l] of lampSprites(set)) {
                sources.push(`{${id},${sprite},${l.height},${l.reach*24},${l.power},${l.halo ?? .34},{${l.color}},{${l.at ?? [0,0]}},{${l.aim ?? [0,0,0]}},${l.aim ? Math.cos(l.cone*Math.PI/180) : -2},{${table.slice(sprite*4,sprite*4+4)}}}`);
            }
        }
        const curves = Object.keys(shells).flatMap(key => Array.from({length:shells[key].last+1}, (_,i) => {
            const shell = curvedShell(key,i<<3);
            return shell && `{${parseInt(key)},${i},{${shell}}}`;
        }).filter(Boolean));
        extra += `constexpr struct Shell { int set,sprite; float shape[3]; } curves[]={${curves}};
            constexpr int haloSlices=${haloSlices};
            constexpr struct LampType { int set,sprite; double height,radius,power,halo,color[3],at[2],aim[3],edge; unsigned char glow[4]; } lampTypes[]={${sources}};
            constexpr int paneIds[][2]={${Object.entries(windowSprites).flatMap(([key,ids])=>ids.map(i=>`{${parseInt(key)},${i}}`))}};
            constexpr int carpets[][5]={${Object.entries(carpetSprites).map(([key,ids])=>`{${parseInt(key)},${[0,1,2,3].map(i=>(ids[i]??-1)+1)}}`)}};\n`;
        const rows = lights.map(
            ({ sky, room, key, night, fog, haze, skyColor, bio = [0, 0, 0] }) =>
                `{{${sky}},{${room}},{${key}},${night},{${fog}},{${haze}},{${skyColor}},{${bio}}}`,
        );
        extra += `#define GROUND_COMPOSITE\nconstexpr struct GroundRig {
            float sky[3], room[3], key[3], night, fog[3], haze[2], skyColor[3], bio[3];
        } groundRigs[]={${rows}};\n`;
    }
    extra += `constexpr bool liftSeams=${/walls\s*\?\s*8\s*:\s*0/.test(source)};\n`;
    extra += `constexpr bool opaqueBeforeGlass=${source.includes('fx.opaque(')};\n`;
} else {
    const declarations = source.split(/^function link\s*\(|^const program\s*=/m)[0];
    // Only the Alien Dimension has a list of sites.
    const evaluate = (sites) =>
        Function('window', 'nearbyGLSL', 'sites', 'lavaGLSL', 'lavaTerrainGLSL', declarations +
            '\nreturn {vs,fs,project:sunlight+projection}')(window, nearbyGLSL, sites, lavaGLSL, lavaTerrainGLSL);
    const { vs, fs, project } = evaluate();
    // A screen pass as [vertex, fragment], from the call that links it in the viewer.
    const pass = (file, name) => {
        const text = readFileSync(join(root, file), 'utf8');
        const found = text.match(new RegExp(`const ${name}=(?:sites&&)?link\\((\`[^\`]*\`),\\s*(\`[^\`]*\`)\\);`));
        if (!found) throw Error(`Missing ${name} in ${file}`);
        // The view helpers that several passes share.
        const shared = readFileSync(join(root, 'reflections.js'), 'utf8').match(/^const viewGLSL=`[^`]*`;/m)?.[0] ?? '';
        return found.slice(1).map((glsl) => Function('window', `${shared}\nreturn ${glsl}`)(window));
    };
    if (mode === 'models') {
        // The model library's own surface shader, lit by the city's sun map.
        const models = readFileSync(join(root, 'models/live.js'), 'utf8')
            .split(/export function createPen/)[0]
            .replace(/^import .*$/gm, '');
        const { vertex, fragment } = Function('nearbyGLSL', 'cloakGLSL', models + '\nreturn {vertex,fragment}')(nearbyGLSL, uncloakedGLSL);
        shaders.modelVertex = vertex(project);
        shaders.modelFragment = fragment(
            `uniform bool dusk;
uniform float night;
uniform vec4 angle;
uniform vec3 focus;
vec3 finish(vec3 rgb,vec3 n,vec3 world){
 if(evening<0.)return dusk?rgb*vec3(1.,.81,.79):rgb;
 // The city's haze, see relight() in renderer.js.
 float away=max(0.,125.+dot(focus-world,normalize(vec3(angle.xy*angle.w,angle.z))));
 float fog=1.-exp(-max(0.,away-75.)*.00021*(1.+wet*1.45));
 return mix(rgb,mix(vec3(.67,.78,.86),vec3(.105,.17,.29),night),fog);
}`,
            `${project.split('uniform vec3 center')[0]}
uniform highp sampler2DShadow sunDepth;
vec3 shelter(vec3 world,vec3 normal,out float outside){
 outside=1.;
 return vec3(mix(.6,1.,texture(sunDepth,lightSpace(world+normal*2.)-vec3(0.,0.,.008))));
}`,
        );
        // The passes after the scene: reflections with rain and lightning, then the glow.
        [shaders.screenVertex, shaders.mirrorFragment] = pass('reflections.js', 'mirrors');
        [, shaders.glowFragment] = pass('renderer.js', 'glowProgram');
        const curtain = readFileSync(join(root, 'curtain.js'), 'utf8').split('async function loadCurtain')[0];
        [shaders.curtainVertex, shaders.curtainFragment] = Function(`${curtain}\nreturn curtainShaders`)()(project);
        // The dimension gate composes its shaders in a function. Run it up to its first draw.
        const linked = [];
        const nothing = {
            mesh: { name: 'bubble', geometry: { computeBoundingBox() {}, boundingBox: { min: { y: 0 }, max: { x: 0, y: 0 } } } },
            levels: [{}],
            material: { emissive: { toArray: () => [] }, opacity: 1 },
        };
        Function('link', 'model', `${readFileSync(join(root, 'portals.js'), 'utf8')}\nportalRenderer(null, link, model)`)(
            (...glsl) => linked.push(glsl),
            { parts: [nothing] },
        );
        if (linked.length !== 4) throw Error('The gate in portals.js no longer has four programs');
        [[shaders.gateVertex, shaders.gateGlass], [, shaders.gateBars], [, shaders.gateBubble],
            [shaders.sparkVertex, shaders.sparkFragment]] = linked;
        // Rain and lightning, as lines in pixels from the top left.
        shaders.lineVertex = `#version 300 es
layout(location=0) in vec2 position;
layout(location=1) in vec2 edge; // across the line, and its strength
uniform vec2 size;
out vec2 side;
void main(){
 side=edge;
 gl_Position=vec4(vec2(2.,-2.)*position/size+vec2(-1.,1.),0.,1.);
}`;
        shaders.lineFragment = `#version 300 es
precision highp float;
uniform vec3 color;
in vec2 side;
out vec4 result;
void main(){
 float x=1.-abs(side.x);
 result=vec4(color,side.y*x*x*(3.-2.*x));
}`;
        // Flat helpers share the projection: sprites and planar shadows.
        shaders.flatVertex = `#version 300 es
${project}
layout(location=0) in vec3 position;
uniform mat4 place;
uniform vec4 quad; // sprite rectangle around the projected origin, in clip space
uniform vec3 ground; // slopes along X and Y, and the height at the origin
uniform bool sprite;
out vec2 st;
void main(){
 if(sprite){
  vec2 q=vec2(gl_VertexID&1,(gl_VertexID>>1)&1);
  st=q;
  // Stand a little toward the camera, clear of the road it is painted on.
  gl_Position=project(place[3].xyz)+vec4(quad.xy+q*quad.zw,-.004,0.);
  return;
 }
 vec3 p=(place*vec4(position,1.)).xyz;
 float drop=max(0.,(p.z-dot(ground.xy,p.xy)-ground.z)/max(.2,1.-dot(ground.xy,toSun.xy)));
 st=vec2(0.);
 vec2 foot=p.xy-drop*toSun.xy;
 gl_Position=project(vec3(foot,dot(ground.xy,foot)+ground.z+.4));
}`;
        shaders.flatFragment = `#version 300 es
precision highp float;
uniform sampler2D picture;
uniform vec4 tint;
uniform bool sprite;
uniform vec3 plume;
in vec2 st;
out vec4 color;
${flameGLSL}
void main(){
 if(plume.x>0.){
  vec2 q=st*2.-1.;
  float seed=floor(plume.y), rise=fract(plume.y)*256.;
  if(plume.x==1.){
   float n=billow(q*2.6+vec2(seed,-rise));
   color=vec4(vec3(.21+.14*n),1.-smoothstep(.12,1.,length(q)+.42*n));
  }else if(plume.x==2.){
   color=burningGas(q,seed,rise);
   color.a*=smoothstep(-1.,-.53,q.y-.5*q.x*q.x);
  }
  else color=vec4(1.,.54,.12,exp(-dot(q,q)*4.));
  color.a*=plume.z;
  return;
 }
 color=tint;
 if(sprite)color*=texture(picture,st);
 if(color.a<.02)discard;
}`;
    } else {
        shaders.cityVertex = vs;
        shaders.cityFragment = typeof fs === 'function' ? fs(false) : fs;
    }
    // A falling part is drawn with a moved center, see State::fall() in citygl.cpp. Its haze and
    // street lamps still belong around the point the player looks at.
    if (mode === 'live') {
        const edit = (name, from, to) => {
            if (!shaders[name].includes(from)) throw Error(`Missing ${from} in ${name}`);
            shaders[name] = shaders[name].replaceAll(from, to);
        };
        shaders.cityFragment = shaders.cityFragment.replace(/\bcenter\b/g, 'focus');
        edit('cityVertex', 'void main(){', `// The middle of a tile, and 1 for a model that stays within it.
flat out vec3 column;
flat out float base; // where a model starts, or far below
uniform int outside; // see wasteland.js
uniform float sunk;
uniform bool surrounded;
out vec3 reach; // from the point the player looks at
const float level=16.; // the top of the bare land
void main(){
 column=vec3(0.);base=-1e3;${outsideVertex}`);
        edit('cityVertex', 'vertex=modelData(index);', `vertex=modelData(index);base=pose.z;
   int corner=index-gl_VertexID%3*2;
   vec3 a=modelData(corner).xyz,b=modelData(corner+2).xyz,c=modelData(corner+4).xyz;
   vec2 reach=max(max(abs(a.xy),abs(b.xy)),abs(c.xy)),middle=floor(pose.xy/32.)*32.+16.;
   if(max(reach.x,reach.y)<17. && distance(pose.xy,middle)<.1)column=vec3(middle,1.);`);
        // The land goes on past the end of the map, so the ground there has no side to show.
        edit('cityVertex', ' world=vec3(cell.xy,mod(cell.z,16.))*vec3(32.,32.,16.)+local;\n', `$&
 float end=dir<2?world.x:world.y;
 if(surrounded && dir<4 && mod(cell.z,16.)==0. && (end==0.||end==3200.)){gl_Position=vec4(2.,2.,2.,1.);return;}
`);
        // Only the depth passes need to know what is gone: the city then lights the pixels that
        // are left.
        const cells = `#version 300 es
precision highp float;
precision highp usampler3D;
in vec3 world;
flat in vec3 column;
flat in float base;
uniform vec3 toward;
uint cell(usampler3D cells,vec3 at){return texelFetch(cells,clamp(ivec3(floor(at/vec3(32,32,16))),ivec3(0),ivec3(99,99,9)),0).r;}
// The value of the part that this surface belongs to. That is the cell just behind it, or the one
// in front when seen from inside. A model within one tile asks that tile, or its far wall would pass
// for the road behind it, and an underside must not pass for the roof below.
uint part(usampler3D cells){
 vec3 back=world-.5*toward,front=world+.5*toward;
 if(column.z==1.){back=vec3(column.xy,world.z-.5);front=vec3(column.xy,world.z+.5);}
 back.z=max(back.z,base+.01);
 uint value=cell(cells,back);
 return value==0u?cell(cells,front):value;
}`;
        shaders.cityDepth = `${cells}
uniform usampler3D gone;
void main(){
 if(part(gone)==2u)discard;
}`;
        // The parts of the ruins that hide the city, or the others. What falls ends at the ground.
        shaders.ruinDepths = `#version 300 es
precision highp float;
in vec3 world;
uniform vec4 angle;
uniform sampler2D dryness;
uniform bool thin;
uniform float sunk;
${hidingGLSL}
void main(){
 if((sunk>0.&&world.z<16.)||(hiding(world)>.004)!=thin)discard;
}`;
        // The parts that fall together, by the same rule.
        shaders.cityFallen = `${cells}
uniform usampler3D cells;
uniform uint wanted;
void main(){
 if(part(cells)!=wanted)discard;
}`;
        // A faded model no longer covers what stands beside it. Without this the end of a wall next
        // to a faded gate stays as dark as if the gate were still against it.
        edit('cityFragment', 'vec3 relight(', `uniform highp usampler3D gone;
uniform bool parted;
float stands(vec3 q){
 return parted && texelFetch(gone,clamp(ivec3(q*vec3(100,100,12)),ivec3(0),ivec3(99,99,9)),0).r==3u?0.:1.;
}
vec3 relight(`);
        edit('cityFragment', 'texture(voxels,q).r', 'texture(voxels,q).r*stands(q)');
        edit('cityFragment', 'textureLod(voxels,q+vec3(0,0,.075),1.).r', '$&*stands(q+vec3(0,0,.075))');
        // What fades is drawn with the light that the viewer uses while the camera moves.
        edit('cityFragment', 'const bool inMotion=false;', 'uniform bool inMotion;');
        edit('cityFragment', 'if(inMotion || evening>=0.)', 'if(evening>=0.)');
        // The bare land in and around the city, and what stands on it.
        // The ruins stand far from the map's origin, where a normal taken from their place on the map
        // is too coarse for the windows. Take it from the point the player looks at instead.
        edit('cityFragment', ' vec3 normal=normalize(cross(dFdy(world),dFdx(world)));\n', ' vec3 normal=normalize(outside==2?cross(dFdy(reach),dFdx(reach)):cross(dFdy(world),dFdx(world)));\n');
        edit('cityFragment', 'in vec3 world;', 'in vec3 world;\nin vec3 reach;');
        edit('cityFragment', 'float hash2(vec2 p)', `${wastelandGLSL}${hidingGLSL}uniform bool thin;
float hash2(vec2 p)`);
        edit('cityFragment', ' color=vec4(rgb,1.);', ' color=vec4(rgb,thin?faint(hiding(world)):1.);');
        edit('cityFragment', `  if(!alien&&tile.y>=169.&&tile.y<=174.)
   sampleColor.rgb=mix(dusk?vec3(.16,.16,.22):vec3(.24,.30,.29),sampleColor.rgb,.09);`, `${outsidePaint}
  if(plain&&dusk)sampleColor.rgb*=vec3(.68,.6,.82);`);
        edit('cityFragment', 'bool flatColor=tile.z==1.', 'bool flatColor=plain || tile.z==1.');
        edit('cityFragment', ' if(passView==1)return albedo;', ' N=normalize(N+vec3(slope,0.));\n if(passView==1)return albedo;');
        edit('cityFragment', ' if(passView==3)return vec3(ao);', ' if(outside>0)ao=outside==2&&tile.z<3.5?mix(.55,1.5,glazing.y):1.;\n if(passView==3)return vec3(ao);');
        edit('cityFragment', 'vec3 indirect=texture(bounce,q).rgb;', 'vec3 indirect=outside>0?vec3(0.):texture(bounce,q).rgb;');
        edit('cityFragment', ' float glass=alien?.8*made(4.)', ' visibility=sunlit(p,visibility);\n float glass=plain?0.:alien?.8*made(4.)');
        edit('cityFragment', ' float windowLight=max(m.a,glass*.8)', ' float windowLight=plain?0.:max(m.a,glass*.8)');
        edit('cityFragment', 'int lampSlots=textureSize(street,0).x/400;', 'int lampSlots=outside>0?0:textureSize(street,0).x/400;');
        edit('cityFragment', ' float direct=max(0.,dot(n,sun))*visible;', ' visible=sunlit(p,visible);\n float direct=max(0.,dot(n,sun))*visible;');
        extra += '#define CITY_DEPTH\n';
        // What the live view never changes. A constant lets the compiler drop the code behind it.
        const fix = (glsl, constants) => {
            for (const [name, value] of Object.entries(constants)) {
                const line = new RegExp(`^uniform (\\w+) ([\\w,]*\\b${name}\\b[\\w,]*);$`, 'm');
                if (!line.test(glsl)) throw Error(`Missing uniform ${name}`);
                glsl = glsl.replace(line, (_, type, names) => {
                    const rest = names.split(',').filter((other) => other !== name);
                    return `const ${type} ${name}=${value};` + (rest.length ? `\nuniform ${type} ${rest};` : '');
                });
            }
            return glsl;
        };
        const constants = { style: 0, flight: false, traffic: false };
        shaders.cityVertex = fix(
            shaders.cityVertex.replace('#version 300 es', '$&\ninvariant gl_Position;'),
            constants,
        );
        shaders.cityFragment = fix(shaders.cityFragment, {
            ...constants,
            lighting: true,
            upscale: true,
            unpainted: false,
            passView: 0,
            blastCount: 0,
            beacon: 'vec2(-1e6)',
        });
        // The Alien Dimension is the viewer's own scene, whose shapes never change. Those of one
        // tile say which levels of it they stand for, see AlienCity::claim(). The rest go by cell.
        shaders.alienVertex = shaders.cityVertex;
        edit('alienVertex', 'column=vec3(0.);base=-1e3;', 'column=vec3(0.);base=-1e3;levels=ivec2(0);');
        edit('alienVertex', 'flat out float base;', 'flat out ivec2 levels;\nflat out float base;');
        edit('alienVertex', 'base=pose.z;\n', `base=pose.z;
   if(harm.z>0.){
    int code=int(harm.z)-1;
    levels=ivec2(code%10,code/10);column=vec3(floor(pose.xy/32.),2.);
   }else{
`);
        edit('alienVertex', 'column=vec3(middle,1.);', 'column=vec3(middle,1.);}');
        const { fs: alien } = evaluate([]);
        shaders.alienFragment = fix(alien(false).replace(/\bcenter\b/g, 'focus'), {
            ...constants,
            lighting: true,
            upscale: true,
            unpainted: false,
            passView: 0,
            blastCount: 0,
            beacon: 'vec2(-1e6)',
        });
        for (const [name, from] of [['alienDepth', 'cityDepth'], ['alienFallen', 'cityFallen']]) {
            shaders[name] = shaders[from];
            edit(name, 'flat in float base;', 'flat in ivec2 levels;\nflat in float base;');
            // Above the ten levels that the other shapes ask lie those of the single tiles.
            edit(name, 'ivec3(99,99,9)', 'textureSize(cells,0)-1');
            edit(name, 'uint part(usampler3D cells){\n', `uint part(usampler3D cells){
 if(column.z==2.){
  int z=clamp(int(floor((world.z-.5)/16.)),levels.x,levels.y);
  uint own=0u;
  for(;own==0u&&z>=levels.x;z--)own=texelFetch(cells,ivec3(column.xy,z+10),0).r;
  return own;
 }
`);
        }
        shaders.alienHoled = shaders.alienFallen;
        edit('alienHoled', 'part(cells)!=wanted', 'part(cells)==wanted');
        [shaders.murkVertex, shaders.murkFragment] = pass('murk.js', 'murk');
        const kinds = [null, 'rock', 'pillar', 'tube', 'organism'];
        extra += `constexpr unsigned char alienParts[]={${Array.from({ length: 960 }, (_, id) => kinds.indexOf(partOf(id)))}};\n`;
    }
    if (mode === 'layers') {
        // Encode the nearest surface's draw floor for the live painter pass.
        if (!shaders.cityFragment.includes('void main()')) throw Error('Missing city fragment entry point');
        shaders.cityFragment =
            shaders.cityFragment.replace('void main()', 'void shadeCity()') +
            '\nvoid main(){shadeCity();color.a=clamp(ceil(world.z/16.),1.,10.)/255.;}\n';
    }
}
writeFileSync(
    header,
    Object.entries(shaders)
        .map(([name, glsl]) => {
            if (typeof glsl !== 'string' || /\$\{|\bundefined\b/.test(glsl))
                throw Error(`Unresolved ${name} in ${renderer}`);
            return `constexpr char ${name}[] = R"GLSL(${glsl})GLSL";\n`;
        })
        .join('') + extra,
);
