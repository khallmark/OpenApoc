// Evaluate the trusted viewer's procedural meshes once, at build time. Keep
// both triangle streams and shader strings byte-identical to WebGL uploads.
import {readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';

const [, , root, output, controls] = process.argv;
const read = name => readFileSync(join(root, name), 'utf8');
const renderer = read('renderer.js');
const part = name => renderer.match(new RegExp('const '+name+'\\s*=\\s*`([^`]*)`'))[1];
const sunlight = part('sunlight'), projection = part('projection');
const shaders = [], buffers = [];
const gl = {
 createVertexArray(){}, bindVertexArray(){}, createBuffer(){}, bindBuffer(){},
 enableVertexAttribArray(){}, vertexAttribPointer(){},
 bufferData(_, data){buffers.push(Buffer.from(data.buffer,data.byteOffset,data.byteLength))}
};
const fleet = Function('gl','link','sunlight','projection','clamp',read('craft.js')+'\nreturn makeFleet()')(
 gl,(v,f)=>shaders.push(v,f),sunlight,projection,(v,min,max)=>Math.max(min,Math.min(max,v)));
const names = ['bike','valk','hawk','scout'];
if (buffers.length!==2 || shaders.length!==2 || names.some(n=>fleet[n]?.length!==4)) throw Error('Unknown fleet format');
const literal = data => data.toString('hex').match(/.{1,128}/g).map(row=>'"'+row.replace(/../g,'\\x$&')+'"').join('\n');
writeFileSync(output, `constexpr char fleetVertex[] = R"GLSL(${shaders[0]})GLSL";
constexpr char fleetFragment[] = R"GLSL(${shaders[1]})GLSL";
constexpr char movingFragment[] = R"GLSL(${part('movingFS').replaceAll('${sunlight}',sunlight)})GLSL";
constexpr int models[][4] = {${names.map(n=>`{${fleet[n]}}`)}};
constexpr char vertices[] = ${literal(buffers[0])};
constexpr char indices[] = ${literal(buffers[1])};\n`);

const template = read('explore.template');
const svg = template.match(/id="cockpit"[^>]*>\s*(<svg[^]*?<\/svg>)/)[1]
 .replace('<svg ', '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" ')
 .replace(/(<g id="handles">[^]*?<\/g>)([^]*?)<\/svg>/, '$1<g id="console">$2</g></svg>')
 .replaceAll('<use href=', '<use xlink:href=');
if (!svg.includes('id="console"')) throw Error('Unknown cockpit layers');
const places = [...template.match(/id="go"[^>]*>([^]*?)<\/select>/)[1].matchAll(/<option value="([^"]+)">([^<]+)/g)];
const portraits=Function('return '+read('flight.js').match(/const portraits=(\{[^]*?\});/)[1])();
writeFileSync(controls, `constexpr char cockpitSVG[]=R"SVG(${svg})SVG";
constexpr std::pair<const char*,const char*> places[]={${places.map(([,k,v])=>`{"${k}",${JSON.stringify(v)}}`)}};
constexpr Portrait portraits[]={${names.map(n=>`{${JSON.stringify(portraits[n]).slice(1,-1)}}`)}};\n`);
