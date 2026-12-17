import {readFileSync} from 'node:fs'; import {gunzipSync} from 'node:zlib';
const [dir,id,...tags]=process.argv.slice(2);
const pack=JSON.parse(gunzipSync(readFileSync(`${dir}/${id}.gz`)));
for (const [key,sec] of Object.entries(pack.sectors)) { if(key.startsWith('cap')) continue;
  const recs=new Uint32Array(new Uint8Array(Buffer.from(sec.records,'base64')).buffer); const [w,h]=sec.size; const hits=[];
  for (const r of recs){const t=pack.parts[r&1023]?.[3]; if(tags.includes(t)){const i=r>>>10; hits.push(`${t}@${i%w},${Math.floor(i/w)%h},${Math.floor(i/(w*h))}`);}}
  if(hits.length) console.log(key,sec.size.join('x'),hits.join(' ')); }
