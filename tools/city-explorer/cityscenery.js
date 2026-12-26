// Map parts that stand alone: rubble, sheds, road legs and single odd parts. Each
// has a node of its own in the City's GLB models, named after its number there.
const lone=new Set(),loners=new Map();
for(let p=0;p<layout.length;p++){
 const t=layout[p],name=`scenery-${t}`;
 if(!t||replaced.has(p)||!parts.has(name))continue;
 if(!loners.has(t))loners.set(t,clad(authored(name,{...paving,tile:texels(t)})));
 place(loners.get(t),p);
 lone.add(p);
}
