// Where a camera or a soldier can stand on a battle map, worked out from the
// parts of the map that is loaded. The same map always gives the same answer.
import {openFloor} from '../ground/battle.js';

const TILE=24,STEPS=12,known=new WeakMap();

function grid(map,level){
 const {width:w,height:h,clear,z}=openFloor(map,level),free=new Uint8Array(w*h),links=Array.from({length:w*h},()=>[]);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++)free[y*w+x]=clear([[x,y]]);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){
  const at=y*w+x;
  if(!free[at])continue;
  for(const [a,b] of [[x+1,y],[x,y+1]])if(a<w&&b<h&&free[b*w+a]&&clear([[x,y],[a,b]])){links[at].push(b*w+a);links[b*w+a].push(at)}
 }
 return {w,h,z,free,links};
}
/** Every tile that can be reached, nearest first, and the tile before each. */
function reach({links},start){
 const before=new Map([[start,-1]]),order=[start];
 for(const at of order)for(const next of links[at])if(!before.has(next)){before.set(next,at);order.push(next)}
 return {before,order};
}
/** The longest way across the largest open part of a floor. */
function across(floor){
 const seen=new Uint8Array(floor.w*floor.h);
 let largest=[];
 floor.free.forEach((free,at)=>{
  if(!free||seen[at])return;
  const {order}=reach(floor,at);
  for(const tile of order)seen[tile]=1;
  if(order.length>largest.length)largest=order;
 });
 if(!largest.length)return [];
 const end=reach(floor,largest[0]).order.at(-1),{before,order}=reach(floor,end),path=[];
 for(let at=order.at(-1);at>=0;at=before.get(at))path.push(at);
 return path;
}
/** How open the floor is around a tile: the free tiles in each of four lines. */
function room({links},at){
 let open=0;
 for(const next of links[at]){
  const step=next-at;
  for(let tile=at,n=0;n<6&&links[tile].includes(tile+step);n++){tile+=step;open++}
 }
 return open;
}
/**
 * A walk at eye level: the floor it is on, and its line in map units. It keeps to
 * the most open stretch, so the camera does not look at a wall.
 */
export function walk(map,only){
 const key=only??0,cache=known.get(map)??known.set(map,new Map()).get(map);
 if(cache.has(key))return cache.get(key);
 let best=null;
 for(const level of only?[only]:[...map.occupied].sort((a,b)=>a-b)){
  const floor=grid(map,level),path=across(floor);
  if(path.length<2)continue;
  const rooms=path.map(at=>room(floor,at)),length=Math.min(STEPS,path.length-1);
  for(let from=0;from+length<path.length;from++){
   const score=rooms.slice(from,from+length+1).reduce((sum,n)=>sum+n,0);
   // A short floor loses to one with a whole walk.
   if(!best||score>best.score)best={score,level,z:floor.z,tiles:path.slice(from,from+length+1).map(at=>[at%floor.w,Math.floor(at/floor.w)])};
  }
 }
 if(best){
  let line=best.tiles.map(([x,y])=>[(x+.5)*TILE,(y+.5)*TILE]);
  // Cut the corners. Each cut stays inside the tiles on either side of it, so
  // the line still meets no wall.
  for(let n=0;n<3;n++)line=[line[0],...line.slice(1).flatMap((b,i)=>{const a=line[i];return [.25,.75].map(k=>a.map((v,j)=>v+(b[j]-v)*k))}),line.at(-1)];
  best.line=line;
 }
 cache.set(key,best);
 return best;
}
/** The point a share `u` of the way along a line. Before and after it, the line goes straight on. */
export function along(line,u){
 const sizes=line.slice(1).map((b,i)=>Math.hypot(b[0]-line[i][0],b[1]-line[i][1])),length=sizes.reduce((sum,n)=>sum+n,0);
 let left=u*length,i=0;
 while(i<sizes.length-1&&left>sizes[i])left-=sizes[i++];
 const [a,b]=[line[i],line[i+1]],k=left/(sizes[i]||1);
 return [a[0]+(b[0]-a[0])*k,a[1]+(b[1]-a[1])*k];
}
/**
 * Two rows of posts that face each other over open floor: [ours, theirs], in map
 * units. The widest and longest such place nearest to the middle of a floor. The
 * tile behind each of ours is open too, so a camera can stand there.
 */
export function arena(map){
 let best=null;
 for(const level of [...map.occupied].sort((a,b)=>a-b)){
  const floor=grid(map,level),{w,h,free,links}=floor;
  for(const [step,side] of [[1,w],[w,1]])for(let at=0;at<w*h;at++){
   if(!free[at])continue;
   for(const length of [8,7,6,5]){
    const rows=[];
    for(let row=0;row<3;row++){
     let tile=at+row*side,n=0;
     if(row&&!(links[at+(row-1)*side]??[]).includes(tile))break;
     while(n<length&&links[tile]?.includes(tile+step)){tile+=step;n++}
     if(n<length)break;
     rows.push([at+row*side+step,tile]);
    }
    if(!rows.length)continue;
    const x=at%w,y=Math.floor(at/w),score=rows.length*10+length-Math.hypot(x-w/2,y-h/2)/(w+h);
    if(!best||score>best.score)best={score,level,z:floor.z,rows,w};
    break;
   }
  }
 }
 if(!best)return null;
 const place=at=>[(at%best.w+.5)*TILE,(Math.floor(at/best.w)+.5)*TILE,best.z];
 return {level:best.level,rows:best.rows.map(row=>row.map(place))};
}
