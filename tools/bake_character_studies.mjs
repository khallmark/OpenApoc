// Bake the roster's procedural parts and bind-space texture projections, not
// camera views or animation frames. The native viewer moves the joints, casts
// shadows and shades the parts from its own camera. Keep the output private.
import {existsSync,mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {launchBrowser,rosterPage} from './pixel_driver.mjs';

function bake(){
 const gl=renderer.getContext();
 function encode(data){
  const bytes=new Uint8Array(data.buffer,data.byteOffset,data.byteLength);
  let result='';
  for(let i=0;i<bytes.length;i+=32768)result+=String.fromCharCode(...bytes.subarray(i,i+32768));
  return btoa(result);
 }
 // WebGL can't read depth directly. Preserve every bit of the sampled value.
 function depth(texture){
  const {width,height}=texture.image;
  const target=new T.WebGLRenderTarget(width,height);
  const m=new T.ShaderMaterial({uniforms:{z:{value:texture}},
   vertexShader:`void main(){gl_Position=vec4(position.xy,0.,1.);}`,
   fragmentShader:`uniform highp sampler2D z;
    void main(){uint bits=floatBitsToUint(texelFetch(z,ivec2(gl_FragCoord.xy),0).r);
     gl_FragColor=vec4((uvec4(bits)>>uvec4(0,8,16,24))&255u)/255.;}`});
  const quad=new T.Mesh(new T.PlaneGeometry(2,2),m);
  quad.frustumCulled=false;
  renderer.setRenderTarget(target);renderer.render(quad,camera);
  const data=new Uint8Array(width*height*4);
  renderer.readRenderTargetPixels(target,0,0,width,height,data);
  renderer.setRenderTarget(null);target.dispose();m.dispose();quad.geometry.dispose();
  return encode(data);
 }
 const programs={};
 function shader(material,name){
  if(programs[name])return;
  const p=renderer.properties.get(material).currentProgram.program;
  const [vs,fs]=gl.getAttachedShaders(p).sort((a,b)=>gl.getShaderParameter(b,gl.SHADER_TYPE)-gl.getShaderParameter(a,gl.SHADER_TYPE)).map(s=>gl.getShaderSource(s));
  const constants={};
  for(let i=0;i<gl.getProgramParameter(p,gl.ACTIVE_UNIFORMS);i++){
   const {name:key,type}=gl.getActiveUniform(p,i);
   const override=(name==='clay'||name==='wire')&&['diffuse','specular','shininess'].includes(key);
   if(!override&&!/^(directionalLightShadows|.*Lights\[\d+\]\..*[cC]olor|mapTransform|bumpMapTransform|bumpScale|opacity)/.test(key))continue;
   const v=gl.getUniform(p,gl.getUniformLocation(p,key));
   constants[key]=type===gl.FLOAT?[v]:Array.from(v);
  }
  // A rigid part has exactly two shapes, so select the vertex stream directly.
  programs[name]={vs:vs.replace(/^#define USE_MORPH\w+$/gm,''),fs,constants};
 }
 window.prepareStudies=keys=>{window.bakedStudies=createStudies(renderer,keys)};
 window.bakeStudy=async key=>{
  const model=(await window.bakedStudies)[key],{scene,offset,yaw}=model;
  model.update(0,0,0,true);renderer.render(scene,camera);
  const sun=scene.children.find(m=>m.castShadow&&m.isLight);
  const meshes=[],bones=[],vertices=[],indices=[];
  const lights=scene.children.filter(m=>m.isLight).map(m=>m.position.toArray());
  let turns;
  scene.traverse(m=>{
   if(m.isBone)bones.push(m);
   if(!m.isMesh)return;
   const g=m.geometry,mat=m.material;
   turns??=renderer.properties.get(mat).uniforms;
   const map=mat.map?.image.src.split('/').pop()||'';
   shader(mat,map?'mapped':'plain');
   const first=indices.length,base=vertices.length/24;
   for(const i of g.index.array)indices.push(base+i);
   const attrs=[g.attributes.position,g.attributes.normal,g.morphAttributes.position[0],g.morphAttributes.normal[0],
    g.attributes.uv,g.attributes.rest,g.attributes.restNormal,g.attributes.plate];
   for(let i=0;i<g.attributes.position.count;i++)for(const a of attrs)
    for(let c=0;c<a.itemSize;c++)vertices.push(a.array[i*a.itemSize+c]);
   if(!m.parent.isBone)throw Error(`Unexpected parent ${m.parent.type}`);
   meshes.push({first,count:indices.length-first,bone:bones.indexOf(m.parent),local:m.matrix.toArray(),
    equipment:mat.userData.equipment?1:0,emissive:mat.emissive.toArray(),
    color:mat.color.toArray(),specular:mat.specular.toArray(),shine:mat.shininess,map,order:mat.id,center:g.boundingSphere.center.toArray()});
  });
  const skeleton=bones.map(b=>({parent:bones.indexOf(b.parent),name:b.name,portrait:b.matrix.toArray()}));
  for(const [mode,name] of [[1,'clay'],[2,'wire']]){
   model.update(0,0,mode,false);renderer.render(scene,camera);shader(scene.overrideMaterial,name);
  }
  bones.forEach((b,i)=>skeleton[i].origin=b.position.toArray());
  // Register gameplay sprites against the standing mesh, never the portrait or a lifted foot.
  const floor=new T.Box3().setFromObject(scene,true).min.y;
  const meta={yaw,offset,extent:model.extent,floor,lights,meshes,skeleton,shadow:sun.shadow.matrix.toArray(),lightView:sun.shadow.camera.matrixWorldInverse.toArray(),
   lightProjection:sun.shadow.camera.projectionMatrix.toArray(),angles:turns.angles.value.flatMap(m=>m.toArray()),rays:turns.rays.value.flatMap(m=>m.toArray())};
  const result={meta,vertices:encode(new Float32Array(vertices)),indices:encode(new Uint32Array(indices)),front:depth(turns.front.value),depths:depth(turns.depths.value)};
  model.dispose?.();
  return result;
 };
 window.shaders=programs;
}

const [site]=process.argv.slice(2),dir=join(site,'rigs');
const browser=await launchBrowser(process.env.CITY_CHROME_HEADLESS_SHELL,1);
try{
 const page=await rosterPage(browser,site,bake,'xcom1');
 const keys=JSON.parse(readFileSync(join(site,'catalog.json'))).map(m=>m.key)
  .filter(key=>existsSync(join(site,key.replace(/^(chrys|mwegg)[12]$/,'$1')+'-fit.bin')));
 if(!keys.length)throw Error('No fitted studies in this roster');
 await page.evaluate(keys=>window.prepareStudies(keys),keys);
 mkdirSync(dir,{recursive:true});
 for(const key of keys){
  const {meta,...arrays}=await page.evaluate(k=>window.bakeStudy(k),key);
  writeFileSync(join(dir,key+'.json'),JSON.stringify(meta));
  for(const [name,data] of Object.entries(arrays))writeFileSync(join(dir,key+'.'+name),Buffer.from(data,'base64'));
  console.log(key,meta.meshes.length,'parts',meta.skeleton.length,'bones');
 }
 const shaders=await page.evaluate(()=>window.shaders);
 writeFileSync(join(dir,'materials.json'),JSON.stringify(shaders));
}finally{await browser.close()}
