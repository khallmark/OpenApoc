// Reads the Ground rules of ../materials for the atlas. Enhanced lights walls,
// floors and panes from them. A picture that is missing there keeps the old color
// rules, and audit/surfaces.mjs reports it.
import {gather, number, once} from '../materials/index.js';
import {packed} from './packed.js';
import {unpack} from './props.js';

function parse(text) {
    const [first,...rest]=text.split(' '), [main,frame=main]=first.split('/');
    return {main:number(main),frame:number(frame),
        blocks:new Map(rest.filter(rule=>!rule.includes('-')).map(rule=>rule.split(':')).map(([block,name])=>[Number(block),number(name)])),
        // "209-217:light" lists single inks, as in City, and wins over their block.
        inks:new Map(rest.filter(rule=>rule.includes('-')).map(rule=>rule.split(/[-:]/)).flatMap(([from,to,name])=>
            Array.from({length:to-from+1},(_,i)=>[Number(from)+i,number(name)])))};
}
const pairs=(list,value)=>list.split(' ').flatMap(run=>{
    const [,prefix,from,to=from]=run.match(/^(\d\d[GLRF])(\d+)(?:-(\d+))?$/);
    return Array.from({length:to-from+1},(_,i)=>[prefix+(Number(from)+i),value]);
});
export const surfaces=once(gather('ground').flatMap(([text,tags])=>pairs(tags,parse(text))));
// A lamp shines on whatever wall another file names. Until one does, the wall
// keeps the old color rules, as material 0.
for (const [tag,lit] of once(gather('lamps').flatMap(([text,tags])=>pairs(tags,parse(`light ${text}`).inks)))) {
    const wall=surfaces.get(tag) ?? {main:0,frame:0,blocks:new Map(),inks:new Map()};
    surfaces.set(tag,{...wall,inks:new Map([...wall.inks,...lit])});
}
const speckles=new Set(gather('speckled').flatMap(([,tags])=>pairs(tags).map(([tag])=>tag)));

// `numbers` has one per texel, for the spare channel of the relief texture.
// `panes` holds new paint for glass: one even tint, with the frame as it was.
// `list` pairs atlas slots with their tags.
export function surfaceMap({set,atlas:{width,height,pixels}},list=unpack(packed[set.id.slice(0,2)])) {
    if (!list.length) return null;
    const numbers=new Uint8Array(width*height), panes=[], full=width===2048, scale=width/2048, glass=number('glass');
    const speckled=full ? list.filter(([,tag])=>speckles.has(tag)).map(([sprite])=>sprite) : [];
    // The first row holds one swatch per palette entry. The reduced atlas mixes
    // its texels, so there every picture keeps to its first material.
    const index=new Map();
    if (full) for (let i=255;i>=0;i--) index.set(pixels[32*i]<<16|pixels[32*i+1]<<8|pixels[32*i+2],i);
    for (const [sprite,tag] of list) {
        const {main,frame,blocks,inks}=surfaces.get(tag);
        const left=(sprite&31)*64*scale, top=((sprite>>5)*80+8)*scale, wide=64*scale, high=80*scale;
        for (let y=top;y<top+high;y++) for (let x=left;x<left+wide;x++) {
            const p=y*width+x, [r,g,b,a]=pixels.subarray(4*p,4*p+4);
            const entry=full && blocks.size+inks.size ? index.get(r<<16|g<<8|b) : 0;
            const ink=full ? inks.get(entry) ?? blocks.get(entry>>4) : 0;
            // Glass leaves every other texel clear. The reduced atlas mixes those
            // in, and clears the frame instead.
            numbers[p]=frame===main ? ink || main : (a<128)===full ? main : ink || frame;
        }
        if (full && main===glass) panes.push(evenTint(sprite));
        // Shapes painted in plain inks have no texel of their own. The empty
        // corner of the cell lists the material of each block for them.
        for (let block=0;block<16;block++) numbers[top*width+left+block]=blocks.get(block) ?? main;
    }
    // The painter dithered the glass. Mix that into the one color it stands for,
    // half clear everywhere, so that filtering finds the frame and nothing else.
    function evenTint(sprite) {
        const x=(sprite&31)*64, y=(sprite>>5)*80+8, w=64, h=80, paint=new Uint8Array(4*w*h), sum=[0,0,0], clear=[];
        // All four neighbors of a dithered texel are clear, whatever its ink. The
        // frame of a door window can share its palette block with the pane.
        const solid=(u,v)=>u>=0 && v>=0 && u<w && v<h && pixels[4*((y+v)*width+x+u)+3]>127;
        for (let v=0;v<h;v++) for (let u=0;u<w;u++) if (solid(u,v) &&
            [[1,0],[-1,0],[0,1],[0,-1]].filter(([du,dv])=>!solid(u+du,v+dv)).length>2) numbers[(y+v)*width+x+u]=glass;
        // A bar's shaded side is dithered into the pane as single texels.
        const isGlass=(u,v)=>u<0 || v<0 || u>=w || v>=h || numbers[(y+v)*width+x+u]===glass, teeth=[];
        for (let v=0;v<h;v++) for (let u=0;u<w;u++) if (!isGlass(u,v) && isGlass(u,v-1) && isGlass(u,v+1) &&
            [-1,1].some(side=>[-1,0,1].every(step=>isGlass(u+side,v+step)))) teeth.push((y+v)*width+x+u);
        for (const p of teeth) numbers[p]=0;
        // A row that ends in frame has no glass past it. The renderer reads a texel
        // or two out there along a door's upright edges.
        for (let v=0;v<h;v++) for (const step of [1,-1]) {
            let u=step>0 ? 0 : w-1;
            while (u>=0 && u<w && !solid(u,v)) u+=step;
            const edge=u>=0 && u<w ? numbers[(y+v)*width+x+u] : glass;
            if (edge && edge!==glass) while ((u-=step)>=0 && u<w) numbers[(y+v)*width+x+u]=edge;
        }
        let n=0;
        for (let q=0;q<w*h;q++) {
            const p=(y+Math.floor(q/w))*width+x+q%w, texel=pixels.subarray(4*p,4*p+4);
            paint.set(texel,4*q);
            if (numbers[p]!==glass && numbers[p]) continue;
            clear.push(q);
            if (numbers[p] && texel[3]>127) { n++; for (let c=0;c<3;c++) sum[c]+=texel[c]; }
            numbers[p]=glass;
        }
        if (n) for (const q of clear) paint.set([...sum.map(c=>Math.round(c/n)),128],4*q);
        return {x,y,width:w,height:h,pixels:paint};
    }
    return {numbers,panes,speckled};
}
