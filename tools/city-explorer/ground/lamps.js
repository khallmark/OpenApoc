// Fixed lights of the ground maps: which sprites are painted as a light source,
// where each one hangs, and the light it leaves in the rooms around it.
//
// A map can hold thousands of lamps, far more than a shader can loop over, so
// their light is traced once per map into a small 3D texture. Walls and floors
// stop it, and a little of it spreads around corners.
import {project, lensGLSL} from './effects.js';

// Shared by every lit surface. The native viewer bakes its shaders without this.
export const LAMP_LIGHT = 13, LAMP_GLOW = 14;
export const lampGLSL = `
#define FIXED_LAMPS
uniform highp sampler3D lampLight;
uniform highp sampler2D lampGlow;
uniform vec4 lampRoom; // Map size, and how strong the lamps are
// Sample the open air in front of a surface, clear of the wall behind it.
vec3 lampsAt(vec3 at, vec3 n) {
    vec3 s=texture(lampLight,(at+n*vec3(6.,6.,5.))/lampRoom.xyz).rgb*1.417;
    s*=s;
    // Rows of lamps add up. Roll them off so the paint under them survives.
    return s/(1.+.7*max(s.r,max(s.g,s.b)));
}
// How much of the even room light the lamps replace here: none far from any.
float lampRoomAt(vec3 at, vec3 n) {
    return lampRoom.w*texture(lampLight,(at+n*vec3(6.,6.,5.))/lampRoom.xyz).a;
}
// A pane mirrors the lit air in front of it: a few steps along the mirrored
// ray, wider each time, since the light it finds there is soft anyway.
vec3 lampMirror(vec3 at, vec3 ray) {
    vec3 rgb=vec3(0.);
    for (int i=1;i<4;i++) {
        vec3 s=texture(lampLight,(at+ray*vec3(1.,1.,.612)*float(i*(i+5)))/lampRoom.xyz).rgb*1.417;
        rgb+=s*s;
    }
    return rgb/(3.+max(rgb.r,max(rgb.g,rgb.b)));
}
// Only a sprite's own light source shines, not the case or wall around it.
float lampShine(int sprite, vec3 paint) {
    vec4 g=texelFetch(lampGlow,ivec2(sprite&63,sprite>>6),0);
    float hi=max(paint.r,max(paint.g,paint.b));
    float bright=mix(hi,max(paint.r,paint.g)-.6*paint.b,g.b);
    return g.r*smoothstep(g.g-.12,g.g+.12,bright);
}`;

// A soft halo in the air around each lamp. It shows through the haze, and fades
// where a surface cuts into it instead of ending on a hard line. Units and
// moving props are not in the scene's depth, so the glow comes in slices from
// front to back. A unit hides the ones behind it. Each slice holds a quarter of
// the light, so they lie close to the lamp, where the glow is densest.
export const haloSlices = 4;
export const haloVertex = `#version 300 es
${project}
layout(location=0) in vec4 lamp;
layout(location=1) in vec3 tint;
uniform vec2 cut;
uniform float time, strength;
out vec2 q;
flat out vec3 glow;
flat out float size, behind;
void main() {
    behind=.6+.27*float(gl_InstanceID%${haloSlices});
    q=vec2(gl_VertexID&1,gl_VertexID>>1)*2.-1.;
    size=lamp.w*1.414;
    glow=tint*strength/${haloSlices}.*(.94+.06*sin(time*2.3+dot(lamp.xy,vec2(.31,.17))));
    if (lamp.z<cut.x || lamp.z>=cut.y) { gl_Position=vec4(2.,2.,2.,1.); return; }
    gl_Position=project(lamp.xyz);
    gl_Position.xy+=q*size*scale;
    gl_Position=pulled(gl_Position,size);
}`;
export const haloFragment = `#version 300 es
precision highp float;
in vec2 q;
flat in vec3 glow;
flat in float size, behind;
uniform highp sampler2D sceneDepth;
${lensGLSL}
out vec4 color;
void main() {
    float r=dot(q,q);
    if (r>=1.) discard;
    float scene=texelFetch(sceneDepth,ivec2(gl_FragCoord.xy),0).r, near=nearness(gl_FragCoord.z*2.-1.), room=near-nearness(scene*2.-1.);
    // The still scene never cuts a slice: the fade below already ends there.
    float slice=optics.y==0. ? gl_FragCoord.z+behind*size/12000. : .5+.5*(optics.y+optics.z/(optics.x-near+behind*size));
    gl_FragDepth=min(slice,scene-.00001);
    color=vec4(glow*(exp(-4.*r)+1.2*exp(-26.*r))*(1.-r)*clamp(room/size,0.,1.),0.);
}`;

// Color, reach in tiles, strength, and height above the floor in map units.
// Halo is the strength of the haze around it, low where lamps stand in rows.
// Glow is how much of the sprite's own paint shines, from which brightness up.
// Cool cases hold warm lights: on those, blue paint does not count as bright.
// Tubes hang on white tiles, which would shine along with them.
const kinds = {
    amber: {color:[1,.67,.22], reach:4.5, power:.95, height:11, glow:1, from:.7},
    strip: {color:[1,.82,.3], reach:3, power:.2, height:12, glow:.9, halo:.1},
    coil: {color:[1,.78,.2], reach:2.5, power:.3, height:6, glow:.9, halo:.12},
    blue: {color:[.3,.45,1], reach:3, power:.4, height:12, glow:.9, halo:.1},
    globe: {color:[1,.82,.52], reach:5, power:.68, height:14, glow:1, from:.92},
    pink: {color:[1,.5,.72], reach:4, power:.75, height:13, glow:1, from:.92},
    tube: {color:[.8,.93,1], reach:4.5, power:.36, height:15, glow:0, halo:.1},
    candle: {color:[1,.62,.24], reach:3.5, power:.7, height:9, glow:1},
    flood: {color:[.9,.96,1], reach:5, power:.42, height:15, glow:.6, halo:.07},
    fire: {color:[1,.42,.1], reach:5, power:1.1, height:6, glow:1},
    magma: {color:[1,.45,.12], reach:3.5, power:.5, height:5, glow:1, from:.62, halo:.22},
    acid: {color:[.4,1,.25], reach:3.5, power:.5, height:5, glow:1, from:.62, halo:.22},
    matrix: {color:[.15,1,.25], reach:3.5, power:.6, height:10, glow:1},
    red: {color:[1,.2,.12], reach:3, power:.45, height:10, glow:1, halo:.16},
    neon: {color:[.2,.85,1], reach:4.5, power:.85, height:10, glow:1},
    screen: {color:[.45,.75,1], reach:2.5, power:.42, height:11, glow:.9, from:.55, cool:1, halo:.12},
    arcade: {color:[.8,.45,1], reach:3, power:.55, height:11, glow:.9, from:.55, cool:1, halo:.16},
    spores: {color:[.75,1,.4], reach:4, power:.75, height:9, glow:1},
    pod: {color:[.68,1,.42], reach:3.5, power:.5, height:8, glow:1},
    plasma: {color:[.35,1,.95], reach:4.5, power:.9, height:10, glow:1},
    fresnel: {color:[1,.84,.56], reach:7, power:1.9, height:15, glow:.3, from:.92, halo:.2, cone:46},
    barndoor: {color:[1,.93,.76], reach:7, power:1.6, height:15, glow:.6, halo:.2, cone:42},
    gel: {color:[.36,1,.7], reach:5.5, power:.45, height:4.5, glow:.6, halo:.1, cone:44}
};

// Studio lights throw a beam. Each sprite has its own direction, as a true vector
// on the map, and a place on its tile where the middle would be off the lamp.
// Kinds with a cone, in degrees from the axis to the edge, need an entry here.
const beams = {
    '50': {331:{aim:[.2,0,-.98], at:[7.8,6.9]}, 342:{aim:[0,.79,-.61], at:[12,13.5]}, 346:{aim:[.79,0,-.61], at:[13.5,12]},
        352:{aim:[.98,0,-.21], at:[14.7,12]}, 353:{aim:[0,.98,-.21], at:[12,14.7]}}
};

// Local sprite numbers, which both GND formats share. Read off the original
// sprites, not found by color: white baths and yellow crates are not lamps.
const catalog = {
    '01': {pink:[136], tube:[141], candle:[116]},
    '02': {candle:[288], flood:[280,281,283], screen:[302], arcade:[326]},
    '03': {globe:[76], tube:[62], flood:[202], screen:[157,162,165,166,167,195], arcade:[161]},
    '04': {globe:[62], tube:[124], screen:[321]},
    '05': {globe:[115], screen:[196,197,198,207,208]},
    '06': {globe:[134,180], pink:[178], flood:[343]},
    '07': {globe:[174], pink:[170]},
    '08': {globe:[229], tube:[133], flood:[333,334,335,337], screen:[233,358,361,363,364,365], arcade:[317,321,357]},
    '10': {matrix:[141,142,143,144,145,146,147,148], pink:[408,417], arcade:[381,384]},
    '11': {tube:[85], screen:[238,248,249,260,261,263], arcade:[244]},
    '12': {globe:[158,181], arcade:[314,317]},
    '15': {globe:[140,146]},
    '18': {flood:[221,222,224,225,226,227], amber:[126,134]},
    '19': {screen:[108]},
    '20': {flood:[115,116,117,118], screen:[105]},
    '21': {arcade:[139]},
    '22': {globe:[88]},
    '23': {arcade:[172]},
    '26': {blue:[84], arcade:[119]},
    '27': {arcade:[183]},
    '28': {screen:[300]},
    '30': {strip:[27,28,29,48,49,50], arcade:[145]},
    '32': {red:[60], flood:[143,144,146,147,148,149,150], screen:[142,165], arcade:[139]},
    '33': {screen:[71,74,76,77,79], arcade:[73]},
    '35': {globe:[125], arcade:[270,271,272]},
    '37': {amber:[119,204], coil:[292,293]},
    '39': {magma:[49,50,51,52], pod:[152,193]},
    '40': {magma:[48,49,50,51], neon:[61,71], pod:[137,157]},
    '41': {magma:[71,72,73,74], pod:[132,134,136]},
    '42': {magma:[81,82,83,84], spores:[91,92], pod:[204]},
    '43': {magma:[41,42,43,44], spores:[54,55,56,69,70,71], pod:[155]},
    '44': {magma:[53,54,55,56], pod:[193]},
    '45': {magma:[48,49,50,51], pod:[131]},
    '46': {magma:[67,68,69,70], spores:[82,96], pod:[172]},
    '47': {magma:[35,36,37,38], spores:[115,117,119,122,133], pod:[125,171]},
    '48': {acid:[56,57,58,59], plasma:[60,61,62,98,99,100,101,102,103]},
    '50': {pink:[134], globe:[138], flood:[229,230,232,233], fresnel:[342,346], barndoor:[352,353], gel:[331], screen:[262]},
    '51': {fire:[134]},
    '52': {fire:[104]},
    '53': {fire:[125]},
    '54': {fire:[147]},
    '55': {plasma:[215,217]},
    '56': {fire:[115]},
    '57': {fire:[131], plasma:[226]},
    '58': {fire:[171]}
};

// Sprite number to kind of lamp, for one tileset.
export function lampSprites(setId) {
    const found = new Map();
    for (const [kind, sprites] of Object.entries(catalog[setId.slice(0,2)] ?? {}))
        for (const sprite of sprites) found.set(sprite, {...kinds[kind], ...beams[setId.slice(0,2)]?.[sprite]});
    return found;
}

// One RGBA texel per sprite, 64 to a row: glow, brightness it starts at, cool.
export function glowTable(setId) {
    const table = new Uint8Array(64*64*4);
    for (const [sprite, {glow, from = .74, cool = 0}] of lampSprites(setId)) table.set([glow, from, cool, 1].map(v => Math.round(255*v)), 4*sprite);
    return table;
}

// The original draws only the south and east faces of a wall, so a wall lamp
// hangs on that side. Everything else stands in the middle of its tile.
export function findLamps(setId, [w, h, d], cells) {
    const sprites = lampSprites(setId), lamps = [];
    if (sprites.size) for (let i = 0; i < cells.length; i += 4) {
        const [x, y, z, c] = cells.subarray(i, i+4), lamp = sprites.get(c>>3), kind = c&3;
        if (!lamp || x >= w || y >= h || z >= d) continue;
        const [u, v] = lamp.at ?? [kind===1 ? 4.8 : 12, kind===2 ? 4.8 : 12];
        lamps.push({position:[x*24+u, y*24+v, z*20+lamp.height],
            color:lamp.color, radius:lamp.reach*24, intensity:lamp.power, halo:lamp.halo ?? .34,
            ...(lamp.aim && {aim:lamp.aim, edge:Math.cos(lamp.cone*Math.PI/180)})});
    }
    return lamps;
}

// How much of a lamp's light goes toward a point: all of it inside the beam,
// none past its edge, and all around for a lamp without one.
export function beamAt({position, aim, edge}, at) {
    if (!aim) return 1;
    const way = at.map((v, k) => (v-position[k])*(k === 2 ? 1.633 : 1));
    const along = way.reduce((sum, v, k) => sum+v*aim[k], 0)/(Math.hypot(...way) || 1);
    const t = Math.max(0, Math.min(1, 2*(along-edge)/(1-edge)));
    return t*t*(3-2*t);
}

// Close all six sides of a tile filled by a solid block. Lamps the original
// buried inside rock stay dark, and none shine through it.
export function sealBlock([w, h, d], stops, x, y, z) {
    const close = (x, y, z, side) => { if (x < w && y < h && z < d) stops[4*(x+w*(y+h*z))+side] = 255; };
    for (const side of [0,1,2]) close(x, y, z, side);
    close(x, y, z+1, 0);
    close(x+1, y, z, 1);
    close(x, y+1, z, 2);
}

// Whether light passes between two points, 0 to 1. Stops hold four bytes per
// tile: floor, wall on the low X edge, wall on the low Y edge, and one spare.
// Relighting calls this for every sample a lamp reaches, so it allocates nothing.
export function clearPath([w, h, d], stops, from, to) {
    const ax = from[0]/24, ay = from[1]/24, az = from[2]/20;
    const runX = to[0]/24-ax || 1e-9, runY = to[1]/24-ay || 1e-9, runZ = to[2]/20-az || 1e-9;
    const eachX = 1/Math.abs(runX), eachY = 1/Math.abs(runY), eachZ = 1/Math.abs(runZ);
    let x = Math.floor(ax), y = Math.floor(ay), z = Math.floor(az), open = 1;
    let nextX = (x+(runX > 0 ? 1 : 0)-ax)/runX, nextY = (y+(runY > 0 ? 1 : 0)-ay)/runY, nextZ = (z+(runZ > 0 ? 1 : 0)-az)/runZ;
    for (;;) {
        // A tile stores its low edges, so moving up reads the tile entered.
        let cx = x, cy = y, cz = z, side;
        if (nextX < nextY && nextX < nextZ) {
            if (nextX >= 1) return open;
            side = 1;
            nextX += eachX;
            if (runX > 0) cx = ++x; else x--;
        } else if (nextX >= nextY && nextY < nextZ) {
            if (nextY >= 1) return open;
            side = 2;
            nextY += eachY;
            if (runY > 0) cy = ++y; else y--;
        } else {
            if (nextZ >= 1) return open;
            side = 0;
            nextZ += eachZ;
            if (runZ > 0) cz = ++z; else z--;
        }
        if (cx < 0 || cy < 0 || cz < 0 || cx >= w || cy >= h || cz >= d) continue;
        open *= 1-stops[4*(cx+w*(cy+h*cz))+side]/255;
        if (open < .02) return 0;
    }
}

// Two samples per tile along each axis. Light keeps the direction it came from
// only roughly: surfaces sample the room in front of them, never the wall.
export const detail = 2;
export function traceLamps(size, stops, lamps) {
    const [w, h, d] = size.map(n => n*detail), step = [24/detail, 24/detail, 20/detail];
    const light = new Float32Array(w*h*d*3);
    for (const lamp of lamps) {
        const {position, color, radius, intensity} = lamp;
        const low = position.map((p, k) => Math.max(0, Math.floor((p-radius/(k === 2 ? 1.633 : 1))/step[k])));
        const high = position.map((p, k) => Math.min([w,h,d][k]-1, Math.floor((p+radius/(k === 2 ? 1.633 : 1))/step[k])));
        for (let z = low[2]; z <= high[2]; z++) for (let y = low[1]; y <= high[1]; y++) for (let x = low[0]; x <= high[0]; x++) {
            const at = [(x+.5)*step[0], (y+.5)*step[1], (z+.5)*step[2]];
            const far = Math.hypot(at[0]-position[0], at[1]-position[1], 1.633*(at[2]-position[2]))/radius;
            if (far >= 1) continue;
            const sent = intensity*(1-far)**2*beamAt(lamp, at);
            if (sent < .003) continue;
            const power = sent*clearPath(size, stops, position, at);
            if (power < .003) continue;
            const j = 3*(x+w*(y+h*z));
            for (let k = 0; k < 3; k++) light[j+k] += color[k]*power;
        }
    }
    return bounce(size, stops, light);
}

// How lamplit each tile is, 0 to 255. Rooms far from any lamp keep their even
// light. Ask once, for the undamaged map: a room whose lamps break goes dark.
export function lampRooms([w, h, d], lamps) {
    const rooms = new Uint8Array(w*h*d);
    for (const {position:[px, py, pz], radius} of lamps) {
        const wide = 3*radius/24, cx = px/24-.5, cy = py/24-.5, cz = Math.floor(pz/20);
        for (let z = 0; z < d; z++) for (let y = Math.max(0, Math.ceil(cy-wide)); y <= Math.min(h-1, cy+wide); y++)
            for (let x = Math.max(0, Math.ceil(cx-wide)); x <= Math.min(w-1, cx+wide); x++) {
                const far = Math.hypot(x-cx, y-cy, 2*(z-cz))*24/radius, i = x+w*(y+h*z);
                rooms[i] = Math.max(rooms[i], 255*Math.min(1, (3-far)/1.6));
            }
    }
    return rooms;
}

// Store that beside the light it belongs to, in the fourth channel.
export function markRooms([w, h], rooms, {origin, size, light}) {
    let i = 3;
    for (let z = 0; z < size[2]; z++) for (let y = 0; y < size[1]; y++) for (let x = 0; x < size[0]; x++, i += 4)
        light[i] = rooms[((origin[0]+x)/detail|0)+w*(((origin[1]+y)/detail|0)+h*((origin[2]+z)/detail|0))];
}

// After damage, trace again only where light can have changed: the longest reach
// of a lamp around the broken tiles, within a crop that holds every lamp and
// wall that matters there. Returns the texels to replace.
const reach = Math.ceil(Math.max(...Object.values(kinds).map(k => k.reach)))+1;
export function retraceLamps(size, stops, lamps, changed) {
    const grow = (box, by) => box.map(([a, b], k) => [Math.max(0, a-by), Math.min(size[k], b+by)]);
    const spots = [0,1,2].map(k => changed.map(tile => tile[k]));
    const inner = grow(spots.map(s => [Math.min(...s), Math.max(...s)+1]), reach), crop = grow(inner, reach);
    const [w, h, d] = crop.map(([a, b]) => b-a), from = crop.map(([a]) => a), near = new Uint8Array(w*h*d*4);
    for (let z = 0; z < d; z++) for (let y = 0; y < h; y++) {
        const row = 4*(from[0]+size[0]*(from[1]+y+size[1]*(from[2]+z)));
        near.set(stops.subarray(row, row+4*w), 4*w*(y+h*z));
    }
    const unit = [24,24,20];
    const local = lamps.map(lamp => ({...lamp, position:lamp.position.map((p, k) => p-from[k]*unit[k])}))
        .filter(({position}) => position.every((p, k) => p >= 0 && p < [w,h,d][k]*unit[k]));
    const light = traceLamps([w,h,d], near, local);
    const [iw, ih, id] = inner.map(([a, b]) => (b-a)*detail), skip = inner.map(([a], k) => (a-from[k])*detail), out = new Uint8Array(iw*ih*id*4);
    for (let z = 0; z < id; z++) for (let y = 0; y < ih; y++) {
        const row = 4*(skip[0]+w*detail*(skip[1]+y+h*detail*(skip[2]+z)));
        out.set(light.subarray(row, row+4*iw), 4*iw*(y+ih*z));
    }
    return {origin:inner.map(([a]) => a*detail), size:[iw,ih,id], light:out};
}

// Lit surfaces pass some light on to the samples beside them, which softens
// the edge of every shadow and lets a lit doorway spill into the hall.
function bounce(size, stops, direct) {
    const [w, h, d] = size.map(n => n*detail), strides = [1, w, w*h], from = Float32Array.from(direct);
    const out = new Uint8Array(w*h*d*4);
    let source = direct;
    for (let pass = 0; pass < 2; pass++) {
        const spread = new Float32Array(direct.length);
        for (let axis = 0; axis < 3; axis++) {
            const stride = strides[axis], side = axis === 2 ? 0 : axis+1;
            for (let z = axis === 2 ? 1 : 0, i = z*w*h; z < d; z++) for (let y = 0; y < h; y++) for (let x = 0; x < w; x++, i++) {
                const step = axis === 0 ? x : axis === 1 ? y : z, a = 3*i, b = a-3*stride;
                if (!step || !(source[a]+source[a+1]+source[a+2]+source[b]+source[b+1]+source[b+2])) continue;
                let share = .11;
                if (step%detail === 0) share *= 1-stops[4*((x/detail|0)+size[0]*((y/detail|0)+size[1]*(z/detail|0)))+side]/255;
                if (share) for (let k = 0; k < 3; k++) {
                    spread[a+k] += share*source[b+k];
                    spread[b+k] += share*source[a+k];
                }
            }
        }
        for (let i = 0; i < from.length; i++) from[i] += spread[i];
        source = spread;
    }
    // Square roots keep faint light smooth in eight bits. The shader squares.
    for (let i = 0; i < w*h*d; i++) {
        for (let k = 0; k < 3; k++) out[4*i+k] = Math.min(255, Math.round(180*Math.sqrt(from[3*i+k])));
        out[4*i+3] = 255;
    }
    return out;
}
