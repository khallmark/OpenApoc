// Store one planted mesh per suit. C++ supplies facing and placement at draw time.
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';

const [, , viewer, output] = process.argv;
if (!output) throw Error('Usage: node bake_ground_armour.mjs VIEWER_ROOT SITE/ground/armour.bin');
const { createGroundCharacter } = await import(pathToFileURL(join(viewer, 'characters/ground.js')));
const { armourMesh } = await import(pathToFileURL(join(viewer, 'ground/effects.js')));
const chunks = [];
for (const name of ['xcom2', 'xcom3', 'xcom4']) {
    const mesh = new Float32Array(armourMesh(createGroundCharacter(name)));
    if (!mesh.length || mesh.length % 30 || !mesh.every(Number.isFinite)) throw Error(`Invalid ${name}`);
    chunks.push(Buffer.from(new Uint32Array([mesh.length]).buffer), Buffer.from(mesh.buffer));
}
writeFileSync(output, Buffer.concat(chunks));
