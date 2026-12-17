// Extract only static art, palette cues and GLSL from the trusted viewer checkout.
// The native preview stages the scene against the selected map at runtime.
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

export function groundEffects(root, art) {
    const read = (name) => readFileSync(join(root, name + '.js'), 'utf8');
    const local = (src) => src.replace(/^import .*$/gm, '').replace(/^export /gm, '');
    const constants = (source, names) => Function(local(source) + `\nreturn {${names}}`)();
    const { weapons, suits, program, RISE } = constants(read('battle'), 'weapons,suits,program,RISE');
    const { arms, figure } = constants(read('arms'), 'arms,figure');
    const fx = constants(
        read('effects'),
        'sceneFx,boxVertex,boxFragment,beamVertex,beamFragment,spriteVertex,spriteFragment,cube',
    );
    const blocks = (rows) =>
        '{' +
        rows
            .map(([x, y, z, u, v, w, c, g = 0]) => `{{${x},${y},${z}},{${u},${v},${w}},{${c}},${g}}`)
            .join(',') +
        '}';
    const cues = program.map(([name, index]) => {
        const { kind, color, burst, gap, speed, power, radius = 0 } = weapons[name];
        return `{${index},Kind::${kind},{${color}},${burst},${gap},${speed},${power},${radius},${blocks(arms[name])}}`;
    });
    writeFileSync(
        art,
        `constexpr double rise=${RISE};\nconst std::vector<Block> figures[]={${suits.map((s) => blocks(figure(s)))}};\nconst Cue cues[]={${cues}};\n`,
    );
    return fx;
}
