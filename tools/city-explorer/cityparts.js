// Reads the City's GLB models into quads, for the private page that bakes the published
// scenes. cmake/CityModels.cmake and authored() in citymodel.cpp do the same for the game.
// The format is under "City parts" in models/README.md.
export function cityParts(files){
 const found=new Map();
 for(const file of files){
  const view=new DataView(file.buffer,file.byteOffset,file.byteLength),size=view.getUint32(12,true);
  if(view.getUint32(0,true)!==0x46546c67)throw Error('A City model is not a GLB file');
  const json=JSON.parse(new TextDecoder().decode(file.subarray(20,20+size)));
  if('images' in json||'textures' in json)throw Error('City models cannot contain images or textures');
  // A function that reads one value of an accessor.
  const reader=(index,type,number,width,get)=>{
   const {bufferView,byteOffset=0,...a}=json.accessors[index],v=json.bufferViews[bufferView];
   if(a.type!==type||a.componentType!==number||v.byteStride)throw Error(`City models need plain ${type} data of type ${number}`);
   const start=28+size+(v.byteOffset??0)+byteOffset;
   return i=>view[get](start+i*width,true);
  };
  for(const {name,mesh,rotation,scale,matrix} of json.nodes){
   if(rotation||scale||matrix)throw Error(`Apply the transform of ${name}`);
   if(found.has(name))throw Error(`${name} exists twice`);
   const quads=[];
   for(const {attributes,indices,material} of json.meshes[mesh].primitives){
    // Either one colour of the palette, or a picture that the caller of authored() lays on.
    const paint=json.materials[material].name,[,ink]=paint.match(/^ink-(\d+)$/)??[];
    if(ink?ink>255:!/^[a-z]+$/.test(paint))throw Error(`${name} has the material ${paint}, not ink-0 to ink-255 or a picture`);
    if(!ink&&attributes.TEXCOORD_0===undefined)throw Error(`${name} has no TEXCOORD_0 for its ${paint}`);
    const places=ink?null:reader(attributes.TEXCOORD_0,'VEC2',5126,4,'getFloat32');
    const points=reader(attributes.POSITION,'VEC3',5126,4,'getFloat32'),lights=reader(attributes.COLOR_0,'VEC4',5123,2,'getUint16');
    if(places&&json.accessors[attributes.TEXCOORD_0].count!==json.accessors[attributes.POSITION].count)
     throw Error(`${name} needs one UV per vertex`);
    const index=reader(indices,'SCALAR',5123,2,'getUint16'),count=json.accessors[indices].count;
    // The file has equal axes and Y up. The map's levels are lower than its tiles are wide.
    const exact=v=>Math.round(v*65536)/65536;
    const corner=i=>[exact(points(3*i)),exact(points(3*i+2)),exact(points(3*i+1)*Math.sqrt(1.5))];
    for(let i=0;i<count;i+=3){
     const a=index(i),b=index(i+1),c=index(i+2);
     // A triangle without a partner repeats its last corner.
     let d=c;
     if(i+5<count&&index(i+3)===a&&index(i+4)===c){d=index(i+5);i+=3}
     const quad={corners:[a,b,c,d].map(corner),light:lights(4*a)/lights(4*a+3)};
     quads.push(ink?{...quad,ink:+ink}:{...quad,picture:paint,uv:[a,b,c,d].map(i=>[places(2*i)*256,places(2*i+1)*256])});
    }
   }
   found.set(name,quads);
  }
 }
 return found;
}
