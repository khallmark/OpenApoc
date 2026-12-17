// Browser module served beside copies of Ground's decoder and renderer.
import {decode} from './decode.js';
import {renderer} from './renderer.js';

const canvas = document.body.appendChild(document.createElement('canvas'));
const gl = canvas.getContext('webgl2', {alpha:true, antialias:true});
const stock = renderer(canvas);
// A second program on its own context, with only the fragment output replaced.
// Keep geometry, depth and alpha rejection identical to the final pass.
const probe = document.body.appendChild(document.createElement('canvas'));
const diagnostic = probe.getContext('webgl2', {alpha:true, antialias:true});
const shaderSource = diagnostic.shaderSource.bind(diagnostic);
let hooked = false;
diagnostic.shaderSource = (shader, text) => {
    const classic = 'if (classic) { color=pixel; return; }';
    if (text.includes(classic)) {
        hooked = true;
        // Newer renderers call shade() from main(), which must stay intact.
        text = text.replace(classic, 'color=pixel; color.a=1.; return;');
    }
    shaderSource(shader,text);
};
const point = renderer(probe);
if (!hooked) throw Error('Check projection probe');
const defaults = {pitch:Math.PI/6, yaw:Math.PI/4, zoom:0.5, x:0, y:0, walls:true, solo:false, level:1};

async function load(id,build) {
    const response = await fetch(`./${build}/ground-${id}.bin`);
    if (!response.ok) throw Error(response.status);
    return decode(await new Response(response.body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer());
}

function resize(w,h) {
    if (devicePixelRatio!==2) throw Error('Use 2x viewport');
    for (const c of [canvas,probe]) c.style.cssText=`width:${w/2}px;height:${h/2}px`;
}

// Choose a crop from painter order, independent of batch or mesh changes.
// Include background changes in the error so disappearing surfaces count.
export async function room(id) {
    const full=await load(id,'full');
    const sectors=full.views.filter(v=>!v.key.startsWith('plan'));
    const view=sectors.sort((a,b)=>b.classic.length-a.classic.length)[0] ?? full.views[0];
    const features=[];
    for (let i=0;i<view.classic.length;i+=4) if ((view.classic[i+3]&3)===3) features.push(i);
    const offset=features[features.length>>1] ?? 4*Math.floor(view.classic.length/8);
    const [x,y,z]=view.classic.slice(offset,offset+3);
    const [w,h,d]=view.size;
    const camera={...defaults,level:z+1,x:12*((y-h/2)-(x-w/2)),
        y:20*(z+.5-d/2)-6*(x+y+1-(w+h)/2)};
    const sheet=document.createElement('canvas');
    sheet.width=1440; sheet.height=360;
    const ctx=sheet.getContext('2d');
    resize(480,360);
    function capture(bin,map,mode,column) {
        stock.setAtlas(bin);
        stock.setMap(map);
        stock.draw({...camera,mode},0);
        if (gl.getError() || gl.isContextLost()) throw Error(`Failed ${id} ${mode}`);
        ctx.drawImage(canvas,480*column,0);
        const pixels=ctx.getImageData(480*column,0,480,360).data;
        if (!pixels.some((v,i)=>i%4===3 && v)) throw Error(`Blank ${id} column ${column}`);
        return pixels;
    }
    const sprites=capture(full,view,'classic',0);
    const model=capture(full,view,'final',1);
    const reduced=await load(id,'reduced');
    const small=capture(reduced,reduced.views.find(v=>v.key===view.key),'final',2);
    function difference(other) {
        let total=0, union=0, missing=0;
        for (let i=0;i<model.length;i+=4) {
            if (!model[i+3] && !other[i+3]) continue;
            union++;
            if (!!model[i+3]!==!!other[i+3]) missing++;
            for (let c=i;c<i+3;c++) total+=Math.abs(model[c]*model[i+3]-other[c]*other[i+3])/255;
        }
        return {union,alphaDisagreement:missing,meanRGB:total/(3*union)};
    }
    return {id,key:view.key,level:z+1,center:[x+.5,y+.5,z+.5],sprites:difference(sprites),
        reduced:difference(small),image:sheet.toDataURL('image/webp',.92).split(',')[1]};
}

function spriteDraws(bin) {
    const seen = new Map();
    for (const view of bin.views) {
        const [w,h] = view.size;
        const slot = (a,i) => ((a[i+2]*h+a[i+1])*w+a[i])*4+(a[i+3]&3);
        const sprites = new Map();
        for (let i=0;i<view.classic.length;i+=4) sprites.set(slot(view.classic,i),view.classic[i+3]);
        for (const b of view.batches) for (let j=0;j<b.copies;j++) {
            const i=b.offset/2+4*j, code=sprites.get(slot(view.instances,i));
            seen.set(code>>3,{b,code,paint:view.instances[i+3]});
        }
    }
    return seen;
}

// Instance each local sprite once, separated by 96 source pixels in both axes.
// Measure the projected alpha, including shader cutouts, before judging paint.
export async function sweep(id,build='full',extended=false) {
    const bin = await load(id,build), seen = spriteDraws(bin);
    const cols=20, rows=Math.ceil(seen.size/cols), w=cols*96, h=rows*96;
    resize(w,h);
    const instances=[], classic=[], batches=[];
    for (const {b,code,paint} of seen.values()) {
        const i=batches.length, u=i%cols*2+1-cols, v=(Math.floor(i/cols)*2+1-rows)*2;
        const xyz=[cols+2*rows+u+v,cols+2*rows-u+v,0];
        batches.push({...b,copies:1,z:0,offset:i*8});
        instances.push(...xyz,paint);
        classic.push(...xyz,code);
    }
    const center=cols+2*rows;
    const grid={size:[2*center,2*center,2],instances:new Uint16Array(instances),
        classic:new Uint16Array(classic),batches};
    stock.setAtlas(bin);
    stock.setMap(grid);
    function pixels(mode,turn=0) {
        const r=mode==='point'?point:stock, context=r===point?diagnostic:gl;
        r.draw({...defaults,y:-20,mode,yaw:defaults.yaw+turn*Math.PI/2});
        const data=new Uint8Array(w*h*4);
        context.readPixels(0,0,w,h,context.RGBA,context.UNSIGNED_BYTE,data);
        if (context.getError() || context.isContextLost()) throw Error(id);
        return data;
    }
    const a=pixels('classic'), b=pixels('mesh');
    const extra=[];
    if (extended) {
        point.setAtlas(bin);
        point.setMap(grid);
        extra.push(pixels('point'),pixels('final'));
        // Rotate each tile center with the camera to keep the same readback box.
        for (let turn=1;turn<=3;turn++) {
            for (let i=0;i<grid.instances.length;i+=4) {
                const x=grid.instances[i], y=grid.instances[i+1];
                grid.instances[i]=2*center-1-y;
                grid.instances[i+1]=x;
            }
            stock.setMap(grid);
            extra.push(pixels('mesh',turn));
        }
    }
    const layers=extended ? [a,b,...extra.slice(2)] : [];
    const masks=new Uint8Array(layers.length*seen.size*96*96);
    const measurements=[...seen.keys()].map((sprite,i)=>{
        let src=0, mesh=0, both=0;
        const areas=extra.map(()=>0);
        let projected=0, final=0;
        for (let y=0;y<96;y++) for (let x=0;x<96;x++) {
            const j=4*((h-1-Math.floor(i/cols)*96-y)*w+i%cols*96+x)+3;
            if (a[j]>=128) src++;
            if (b[j]>=128) mesh++;
            for (let k=0;k<extra.length;k++) if (extra[k][j]>=128) areas[k]++;
            for (let k=0;k<layers.length;k++) if (layers[k][j]>=128) {
                if (!x || !y || x===95 || y===95) throw Error(`clipped ${id} ${sprite}`);
                masks[((sprite*layers.length+k)*96+y)*96+x]=1;
            }
            if (a[j]>=128 && b[j]>=128) {
                both++;
                if (extended) for (let c=j-3;c<j;c++) {
                    projected+=Math.abs(a[c]-extra[0][c]);
                    final+=Math.abs(a[c]-extra[1][c]);
                }
            }
        }
        if (extended) {
            if (areas[0]!==mesh || areas[1]!==mesh) throw Error(`alpha drift ${id} ${sprite}`);
            return [sprite,src,mesh,both,...areas.slice(2),projected,final];
        }
        return [sprite,src,mesh,both];
    });
    if (!extended) return measurements;
    const stream=new Blob([masks]).stream().pipeThrough(new CompressionStream('gzip'));
    const compressed=new Uint8Array(await new Response(stream).arrayBuffer());
    let binary='';
    for (let i=0;i<compressed.length;i+=8192) binary+=String.fromCharCode(...compressed.subarray(i,i+8192));
    return {rows:measurements,masks:btoa(binary)};
}

// Isolate complete feature volumes. Compare only the reference angle to source;
// side and reverse pixels are continuity checks, not original-game references.
export async function objects(build='full') {
    const results = {};
    for (const [name,id,key,x,y,z,w,h,count] of [
        ['interceptor','02','07',22,8,1,9,4,38], ['patrol','02','11',6,5,1,7,4,29],
        ['coupe','12','13',26,23,0,8,4,32], ['van','23','12',5,1,1,4,8,52],
        // The longer assembly also contains five non-vehicle features inside the body.
        ['extended','23','06',23,21,1,4,9,62], ['flyer','25','06',10,9,0,4,8,38],
        ['generator','23','11',38,3,0,2,3,12], ['regular','25','10',11,3,3,2,3,12],
        ['short','01','15',7,7,1,2,2,8]
    ]) {
        const bin=await load(id,build), view=bin.views.find(v=>v.key===key);
        const classic=[],instances=[],batches=[];
        function add(a,i,target) {
            const u=a[i]-x, v=a[i+1]-y, t=a[i+2]-z;
            if (u<0 || v<0 || t<0 || u>=w || v>=h || t>=2 || (a[i+3]&3)!==3) return false;
            target.push(u,v,t,a[i+3]);
            return true;
        }
        for (let i=0;i<view.classic.length;i+=4) add(view.classic,i,classic);
        for (const b of view.batches) for (let j=0;j<b.copies;j++) {
            const offset=instances.length*2;
            if (add(view.instances,b.offset/2+4*j,instances)) batches.push({...b,offset,z:b.z-z,copies:1});
        }
        if (classic.length!==4*count || instances.length!==4*count) throw Error(`${name}: ${classic.length/4} features`);
        resize(384,288);
        stock.setAtlas(bin);
        stock.setMap({size:[w,h,2],instances:new Uint16Array(instances),classic:new Uint16Array(classic),batches});
        function mask(mode,level,turn=0,solo=false) {
            stock.draw({...defaults,mode,level,solo,yaw:(1+turn)*Math.PI/4});
            const pixels=new Uint8Array(384*288*4);
            gl.readPixels(0,0,384,288,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
            if (gl.getError() || gl.isContextLost()) throw Error(name);
            const result=new Set();
            for (let i=3;i<pixels.length;i+=4) if (pixels[i]>=128) result.add(i);
            return result;
        }
        const a=mask('classic',2), b=mask('mesh',2), lower=mask('mesh',1), upper=mask('mesh',2,0,true);
        const turns=[2,4,6].map(t=>mask('mesh',2,t).size);
        if (!a.size || !b.size || !lower.size || turns.includes(0) || (name==='coupe')!==(!upper.size)) throw Error(name);
        results[name]={source:a.size,mesh:b.size,overlap:[...a].filter(i=>b.has(i)).length,
            lower:lower.size,upper:upper.size,turns};
    }
    return results;
}

// Retrieve the actual draw for each requested local sprite, including joined
// vehicle textures. Source members arrive in z/y/x/channel painter order.
function isolate(draws,slots) {
    const size=[0,1,2].map(i=>1+Math.max(...slots.map(s=>s[i])));
    const instances=[],classic=[],batches=[];
    for (const [x,y,z,sprite] of slots) {
        const {b,code,paint}=draws.get(sprite);
        batches.push({...b,z,copies:1,offset:instances.length*2});
        instances.push(x,y,z,paint);
        classic.push(x,y,z,code);
    }
    return {size,batches,instances:new Uint16Array(instances),classic:new Uint16Array(classic)};
}

// Crop by world-space center (tile units); keep surrounding occluders and shadows.
export async function strip({id,key,center,level,zoom=2,walls=true,solo=false,turn=0,build='full',slots,time}, draws) {
    const w=draws?192:480,h=w*3/4, sheet=document.createElement('canvas');
    sheet.width=4*w; sheet.height=h;
    const ctx=sheet.getContext('2d');
    ctx.fillStyle='#19232e'; ctx.fillRect(0,0,sheet.width,h);
    resize(w,h);
    let view;
    if (!draws) {
        const bin=await load(id,build);
        for (const r of [stock,point]) r.setAtlas(bin);
        if (slots) draws=spriteDraws(bin);
        else view=bin.views.find(v=>v.key===key);
    }
    if (slots) {
        view=isolate(draws,slots);
        const [x,y,z]=view.size;
        center=view.size.map(n=>n/2);
        level??=z;
        zoom=Math.min(3,210/(24*(x+y)),150/(12*(x+y)+40*z))*w/480;
    }
    const [a,b,c]=center.map((v,i)=>(v-view.size[i]/2)*(i===2?20:24));
    for (const r of [stock,point]) r.setMap(view);
    for (const [i,mode] of ['classic','mesh','point','final'].entries()) {
        if (mode==='classic' && build==='reduced') continue;
        const yaw=(mode==='classic'?1:1+turn)*Math.PI/4;
        const x=-Math.SQRT2*(a*Math.sin(yaw)-b*Math.cos(yaw))*zoom;
        const y=(2*c-(a*Math.cos(yaw)+b*Math.sin(yaw))/Math.SQRT2)*zoom;
        const r=mode==='point'?point:stock;
        r.draw({...defaults,x,y,yaw,zoom,level,walls,solo,mode}, mode==='final' ? time : undefined);
        ctx.drawImage(r===stock?canvas:probe,i*w,0);
        if (gl.getError() || diagnostic.getError() || gl.isContextLost() || diagnostic.isContextLost()) throw Error('WebGL draw failed');
    }
    return sheet.toDataURL(w===192?'image/webp':'image/png',.9).split(',')[1];
}

export async function openAtlas(id) {
    const bin=await load(id,'full'), draws=spriteDraws(bin);
    for (const r of [stock,point]) r.setAtlas(bin);
    const fixtures=await (await fetch(`./components/${id}.json`)).json();
    return async indices => {
        const rows=[];
        for (const i of indices) {
            const [family,idx,slots]=fixtures[i];
            rows.push([family,idx,await strip({slots},draws)]);
        }
        return rows;
    };
}
