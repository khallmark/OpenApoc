// Evaluate shader declarations from the trusted viewer checkout, without a
// DOM, a GL context or game data. Keep desktop, fixed-light rendering here.
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { groundEffects } from './bake_ground_fx.mjs';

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
            declarations +
                `
        return {groundVertex:vertex, groundShadow:shadowFragment, groundFragment:fragment,
            fullScreen:typeof fullScreen==='undefined'?'':fullScreen,
            compositeFragment:typeof compositeFragment==='undefined'?'':compositeFragment,
            fluxVertex:typeof fluxVertex==='undefined'?'':fluxVertex,
            fluxFragment:typeof fluxFragment==='undefined'?'':fluxFragment}`,
        )(window, window, sceneFx),
        passes,
    );
    if (art) {
        if (!(shaders.compositeFragment || shaders.groundFragment).includes('fxSurface('))
            throw Error('Missing Ground FX surface hook');
        extra += `constexpr float fxCube[]={${cube}};\n`;
    }
    if (shaders.compositeFragment) {
        const lights = Function(
            'window',
            'globalThis',
            'sceneFx',
            declarations + '\nreturn profiles.map(name => rigs[name])',
        )(window, window, sceneFx);
        const rows = lights.map(
            ({ sky, room, key, night, fog, haze, skyColor, bio = [0, 0, 0] }) =>
                `{{${sky}},{${room}},{${key}},${night},{${fog}},{${haze}},{${skyColor}},{${bio}}}`,
        );
        extra += `#define GROUND_COMPOSITE\nconstexpr struct GroundRig {
            float sky[3], room[3], key[3], night, fog[3], haze[2], skyColor[3], bio[3];
        } groundRigs[]={${rows}};\n`;
    }
    extra += `constexpr bool liftSeams=${/walls\s*\?\s*8\s*:\s*0/.test(source)};\n`;
    extra += `constexpr bool sortCanopies=${source.includes('function canopyOrder(')};\n`;
    extra += `constexpr bool opaqueBeforeGlass=${source.includes('fx.opaque(')};\n`;
} else {
    const declarations = source.split(/^function link\s*\(|^const program\s*=/m)[0];
    const { vs, fs } = Function('window', declarations + '\nreturn {vs,fs}')(window);
    shaders.cityVertex = vs;
    shaders.cityFragment = typeof fs === 'function' ? fs(false) : fs;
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
