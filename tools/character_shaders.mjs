// Three.js supplies these declarations around ShaderMaterial. The rig, texture
// projection and lighting bodies belong to the matching roster revision.
import {readFileSync,writeFileSync} from 'node:fs';
import {join} from 'node:path';
const [root,out]=process.argv.slice(2);
const viewer=readFileSync(join(root,'viewer.js'),'utf8');
const rig=readFileSync(join(root,'rig.js'),'utf8');
const common=`#version 300 es
precision highp float;
precision highp int;
uniform vec3 cameraPosition;
`;
const vertex=common+`#define attribute in
#define varying out
uniform mat4 modelViewMatrix, projectionMatrix;
uniform mat3 normalMatrix;
in vec3 position,normal;
in vec2 uv;
`;
const fragment=common+`#define varying in
#define texture2D texture
out vec4 pixel;
#define gl_FragColor pixel
`;
const [hull,plate]=[...viewer.matchAll(/fragmentShader:\s*`([^`]*)`/g)].map(m=>m[1]);
const shaders={hullVS:vertex+rig.match(/vertexShader\s*=\s*`([^`]*)`/)[1],hullFS:fragment+hull,
 plateVS:vertex+viewer.match(/vertexShader:\s*`([^`]*)`/)[1],plateFS:fragment+plate};
if(!plate||!hull)throw Error('Missing roster shader');
writeFileSync(out,Object.entries(shaders).map(([name,src])=>`constexpr char ${name}[]=R"GLSL(${src})GLSL";\n`).join(''));
