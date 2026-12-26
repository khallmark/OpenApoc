// Turns showcase.json into a list of shots. A scene with `each` stands for every
// map of the catalog, or every item of a weapon list, so whatever is added to
// those lists joins the tour by itself.
import {arsenal,alienItems} from '../ground/arsenal.js';
import {CRAFT} from '../playground/city.js';

const SECOND=144;
/** One item starts a battle every BEAT ticks, and the last has TAIL to play out. */
export const BEAT=1.7*SECOND,TAIL=4*SECOND;
/** How long the City shows each weapon or device. */
export const TURN=Math.round(3.2*SECOND);

const slug=text=>text.toLowerCase().replace(/[^a-z0-9]+/g,'-');
const expand={
 map({except,maps,...shot},sets){
  // Every map that another `each` names is left to it.
  const list=maps?maps.map(id=>sets.find(set=>set.id===id)??{id}):sets.filter(set=>set.group!==except);
  return list.map(({id})=>({...shot,id:slug(id),map:id}));
 },
 arsenal({maps,squad,...shot}){
  const groups=Object.groupBy(Object.keys(arsenal),id=>arsenal[id].group??'Weapons'),battles=[];
  for(const [title,ids] of Object.entries(groups))for(let i=0;i<ids.length;i+=squad)battles.push([title,ids.slice(i,i+squad),i/squad+1]);
  return battles.map(([title,items,n],i)=>{
   const ticks=Math.round((items.length-1)*BEAT+TAIL),half=Math.round(Math.ceil(items.length/2)*BEAT);
   return {...shot,id:`${slug(title)}-${n}`,title:`${title} ${n}`,map:maps[i%maps.length],ticks,arsenal:items.map((id,k)=>({id,alien:k%2===1&&alienItems.includes(id)})),
    camera:{move:'cut',keys:[{tick:0,frame:'arena'},{tick:half,frame:'eye'}]}};
  });
 },
 craft(shot){
  // The Scout goes first, so that alien weapons are shown on an alien craft.
  const seen=new Set(),order=['scout','hawk','tank'].flatMap(model=>['weapons','devices'].flatMap(list=>CRAFT[model][list].map(item=>({model,item}))));
  return order.filter(({item})=>!seen.has(item)&&seen.add(item))
   .map(({model,item})=>({...shot,id:`craft-${slug(item)}`,title:item,ticks:TURN,craft:{model,item},camera:{move:'duel'}}));
 }
};

export function plan(tour,sets){
 return {...tour,scenes:tour.scenes.flatMap(scene=>scene.each?expand[scene.each]((({each,...rest})=>rest)(scene),sets):[scene])};
}
