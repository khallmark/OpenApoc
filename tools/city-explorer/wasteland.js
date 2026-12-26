// What lies around Mega-Primus: the ground of old Toronto, its ruins and its lake. The live city
// paints its own bare land with this too, so nothing shows where the map ends.
// tools/bake_viewer_shaders.mjs adds it to the city shader. See tools/bake_toronto.py for the map.

// For the vertex shader, at the start of main().
export const outsideVertex=`
 if(outside>0){
  glazing=vec2(-1.);harm=vec3(0.);
  if(outside==1){
   // One triangle over the whole picture, at the height of the bare land.
   vec2 corner=vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,at=corner/scale;
   float depth=((level-center.z)*angle.w-at.y)/angle.z;
   world=vec3(center.xy+depth*angle.xy+at.x*vec2(angle.y,-angle.x),level);
   uv=vec2(32.,16.);tile=vec4(0.,169.,4.,1.);
   gl_Position=vec4(corner,.99999,1.);
   return;
  }
  // Corners come in quarter units from the middle of the city, see Toronto::Vertex.
  world=vec3(cell.xy*.25+1600.,cell.z*.25+level-sunk);uv=rect.xy/16.;
  glazing=vec2(0.,mod(cell.w,256.)/255.);tile=vec4(0.,-3.,floor(cell.w/256.),0.);
  if(outside==3){
   // Along the light, for ruinDepth.
   float high=cell.z*.25;
   gl_Position=vec4((world.xy-high*toSun.xy-1600.)/4096.,1.-high/500.,1.);
   return;
  }
  reach=world-center;gl_Position=project(world);
  // Ruins reach further than the depth range of the city. Squeeze what is near its ends.
  float z=abs(gl_Position.z);
  if(z>.9)gl_Position.z=sign(gl_Position.z)*(.9+.0999*(1.-exp((.9-z)*10.)));
  return;
 }`;

// How much of Mega-Primus lies behind a point of a ruin, from 0 to 1. This follows the line of sight
// down to the ground, over the height of the city in the blue of `dryness`: 16 more than the top of
// each tile, and 0 on bare land. The result changes slowly, so the ruins fade without an edge.
export const hidingGLSL=`
float hiding(vec3 at){
 // Never exactly along an axis, which would divide by zero.
 vec2 slant=1e-5-angle.xy*angle.w/angle.z;
 // Only the part of the line that is low enough and over the city matters.
 vec2 from=(vec2(-32.)-at.xy)/slant,to=(vec2(3232.)-at.xy)/slant;
 float start=max(max(min(from.x,to.x),min(from.y,to.y)),max(0.,at.z-200.)),end=min(min(max(from.x,to.x),max(from.y,to.y)),at.z-16.);
 if(start>=end)return 0.;
 int steps=int(min(32.,ceil((end-start)*length(slant)/28.)))+1;
 float most=0.;
 for(int i=0;i<steps&&most<1.;i++){
  float drop=mix(start,end,(float(i)+1.)/float(steps));
  vec2 p=at.xy+slant*drop,past=max(abs(p-1600.)-1600.,0.)/32.;
  float city=textureLod(dryness,p/3200.,0.).b*255.*max(0.,1.-max(past.x,past.y));
  most=max(most,smoothstep(0.,16.,city-at.z+drop));
 }
 return most;
}
// What is left of a ruin that hides the city.
float faint(float hidden){return mix(1.,.22,hidden);}
`;

export const wastelandGLSL=`
uniform int outside; // 0 the city, 1 the ground around it, 2 ruins, 3 ruins as the sun sees them
uniform highp sampler2DShadow ruinDepth;
uniform sampler2D toronto; // shore, streets and foundations
uniform bool surrounded; // whether there is such a map
uniform float sunk; // how far falling ruins have come down
uniform sampler2D dryness; // 1 on bare land, down to 0 a few tiles away. Then see hidingGLSL
// Paint of our own, which needs none of what the artist's sprites do.
bool plain=false;
vec2 slope=vec2(0.);
float wild(ivec2 p){
 uvec2 q=uvec2(p)*uvec2(1597334673u,3812015801u);
 uint n=(q.x^q.y)*1597334673u;
 n=(n^(n>>15))*2246822519u;
 return float((n^(n>>13))&0xffffffu)/16777215.;
}
float drift(vec2 p){
 ivec2 i=ivec2(floor(p));
 vec2 f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(wild(i),wild(i+ivec2(1,0)),f.x),mix(wild(i+ivec2(0,1)),wild(i+1),f.x),f.y);
}
// How far a point is from the nearest crack in dry mud, and a number for its plate.
vec2 plates(vec2 p){
 ivec2 i=ivec2(floor(p));
 vec2 f=fract(p),best=vec2(9.);
 float plate=0.;
 for(int k=0;k<9;k++){
  ivec2 o=ivec2(k%3-1,k/3-1);
  vec2 d=vec2(o)+vec2(wild(i+o),wild(i+o+ivec2(57,113)))-f;
  float far=dot(d,d);
  if(far<best.x){best=vec2(far,best.x);plate=wild(i+o+ivec2(31,7));}
  else best.y=min(best.y,far);
 }
 return vec2(sqrt(best.y)-sqrt(best.x),plate);
}
// Detail of this size fades before a pixel covers it.
float shown(float size,float pixel){return 1.-smoothstep(.25,.7,pixel/size);}
vec3 wasteland(vec2 at,float pixel){
 float tiles=length(max(abs(at-1600.)-1600.,0.))/32.;
 float broad=drift(at/420.),patchy=drift(at/130.+7.),mid=mix(.5,drift(at/37.),shown(37.,pixel));
 float small=mix(.5,drift(at/9.),shown(9.,pixel)),grit=mix(.5,drift(at/2.3),shown(2.3,pixel));
 float ash=smoothstep(1.,15.,tiles+7.*(broad-.5));
 vec3 soil=mix(vec3(.275,.266,.205),vec3(.300,.268,.222),ash);
 soil*=.74+.22*broad+.16*patchy+.10*mid+.06*small;
 soil=mix(soil,vec3(.33,.225,.145),.5*smoothstep(.62,.9,patchy)*ash);
 soil=mix(soil,vec3(.36,.345,.16),.38*smoothstep(.7,.92,drift(at/61.+31.))*ash);
 soil*=.88+.24*grit;

 vec2 map=(at-1600.)/16384.+.5;
 vec3 old=texture(toronto,map).rgb;
 // Past the end of the map only the shore goes on.
 float known=surrounded?1.-smoothstep(.485,.498,max(abs(map.x-.5),abs(map.y-.5))):0.;
 float street=old.g*255.-128.+5.*(mid-.5)+4.*(small-.5);
 float asphalt=known*(1.-smoothstep(-2.,3.+pixel,street))*(1.-.6*smoothstep(.55,.85,drift(at/83.+3.)));
 // Asphalt that has gone grey, with what is left of the sidewalks beside it.
 soil=mix(soil,vec3(.232,.234,.236)*(.80+.28*small+.12*grit),.9*asphalt);
 float walk=known*smoothstep(-1.,1.,street)*(1.-smoothstep(4.,6.+pixel,street))*(1.-smoothstep(.42,.66,drift(at/51.+23.)))*shown(12.,pixel);
 soil=mix(soil,vec3(.375,.36,.325)*(.72+.4*small+.15*grit),.62*walk);
 float slab=known*smoothstep(.35,.65,old.b+.3*(small-.5));
 vec3 rubble=mix(vec3(.37,.35,.315),vec3(.34,.235,.185),step(.55,drift(at/95.+13.)))*(.55+.5*small+.35*grit);
 soil=mix(soil,rubble,.72*slab);

 float shore=(old.r*255.-128.)*4.*step(.02,tiles)+(1.-step(.02,tiles))*500.;
 shore+=46.*(patchy-.5)+22.*(mid-.5);
 float bed=1.-smoothstep(-14.,10.,shore);
 // The lake has fallen. It left a rim of cracked mud, white with what was in the water.
 vec2 mud=plates(at/19.+.5*vec2(mid,small));
 vec3 silt=mix(vec3(.335,.305,.25),vec3(.50,.485,.43),smoothstep(-20.,-120.,shore)*(.45+.55*patchy));
 silt*=.86+.22*mud.y*shown(19.,pixel);
 soil=mix(soil,silt,bed);
 float cracked=max(bed,ash*(1.-asphalt)*(1.-slab)*smoothstep(.58,.74,drift(at/170.+19.)));
 float crack=(1.-smoothstep(.03,.10+pixel/19.,mud.x))*shown(19.,pixel*.6);
 soil*=1.-crack*cracked*mix(.26,.42,bed);
 float water=1.-smoothstep(-142.,-134.,shore);
 float scum=smoothstep(-172.,-142.,shore)*water;
 // Slow bands of sky and slick on still water.
 float sheen=drift(vec2(dot(at,vec2(.94,.34))/260.,dot(at,vec2(-.34,.94))/90.)+.6*broad);
 vec3 deep=mix(vec3(.066,.118,.122),vec3(.098,.142,.108),patchy)*(.92+.26*smoothstep(.3,1.,sheen));
 soil=mix(soil,deep,water);
 soil=mix(soil,vec3(.30,.33,.12),.6*scum*(.4+.6*small));

 // Relief of the same drifts that color it.
 vec2 e=vec2(1.5,0.);
 vec2 rise=vec2(drift((at+e.xy)/37.)-drift((at-e.xy)/37.),drift((at+e.yx)/37.)-drift((at-e.yx)/37.))*3.6*shown(37.,pixel);
 rise+=vec2(drift((at+e.xy)/9.)-drift((at-e.xy)/9.),drift((at+e.yx)/9.)-drift((at-e.yx)/9.))*(.7+.9*slab)*shown(9.,pixel);
 slope=-rise*(1.-water)*(1.-.6*asphalt);
 return soil;
}
// Concrete, brick and steel that nobody has kept for a century. Kinds: 0 outside walls, 1 torn open,
// 2 broken tops, 3 roofs, 4 rubble, 6 roads, 7 their concrete, 8 tracks, 9 trains, 10 streetcar tracks.
vec3 ruin(vec3 n,float pixel){
 float kind=tile.z,high=world.z-16.+sunk,grit=mix(.5,drift(world.xy/2.7+high/1.9),shown(2.7,pixel));
 bool tower=distance(world.xy,vec2(647.,3485.))<64.&&high>14.,dome=distance(world.xy,vec2(290.,3595.))<215.;
 float seed=drift(world.xy/140.+3.);
 // Along the wall, whichever way it faces.
 float along=abs(n.z)>.97?world.x:dot(world.xy,normalize(vec2(-n.y,n.x)));
 if(kind<3.5){
  vec3 wall=mix(vec3(.46,.44,.405),vec3(.385,.265,.20),smoothstep(.55,.72,seed));
  wall=mix(wall,vec3(.325,.35,.365),smoothstep(.42,.28,seed));
  if(tower||dome)wall=vec3(.475,.465,.44);
  wall*=.94-.3*smoothstep(.45,.95,drift(vec2(along/4.,high/34.)))-.18*drift(vec2(along/30.,high/50.))+.10*grit;
  if(kind<.5){
   if(tower)return wall;
   // Empty windows, one to a floor of 5 units. No two walls lost the same ones.
   float bay=dome?14.:4.6+2.*seed,soft=.05+.09*pixel,near=clamp(1.5-pixel/2.4,0.,1.);
   vec2 pane=vec2(along/bay,high/5.),f=abs(fract(pane)-.5);
   float hole=(1.-smoothstep(.36-soft,.36+soft,f.x))*(1.-smoothstep(.31-soft,.31+soft,f.y))*step(1.,pane.y)*(dome?.5:1.);
   ivec2 at=ivec2(floor(pane))+ivec2(int(seed*9.)*31,0);
   float kept=wild(at),patched=smoothstep(.62,.8,drift(vec2(along/23.,high/17.)+seed*40.));
   hole*=1.-.8*patched*step(.3,wild(at+7));
   vec3 dark=mix(vec3(.06,.058,.058),vec3(.11,.14,.15),step(.86,kept));
   return mix(wall*mix(.74,1.,near),dark,hole*near);
  }
  if(kind<1.5){
   // Floors and columns behind a wall that is gone.
   float f=fract(high/5.),soft=.04+.08*pixel,column=abs(fract(along/11.)-.5);
   float slab=max(1.-smoothstep(.17,.17+soft,min(f,1.-f)*1.6),1.-smoothstep(.07,.07+soft,column));
   if(tower)return vec3(.38,.365,.335);
   vec3 floors=mix(vec3(.075,.066,.058)+.07*drift(vec2(along/5.,high/3.)),vec3(.38,.355,.31)*(.75+.4*grit),slab);
   // From afar they are only a darker wall. Bare stripes of a few pixels would look like static.
   return mix(vec3(.245,.222,.19)*(.8+.4*drift(vec2(along/19.,high/13.))),floors,clamp(1.5-pixel/1.5,0.,1.));
  }
  if(kind<2.5)return mix(vec3(.36,.335,.29),vec3(.31,.21,.145),.6*smoothstep(.5,.9,drift(world.xy/9.)))*(.68+.5*grit);
  if(dome){
   // The stadium's turf, faded and torn, and rows of seats around it.
   float worn=drift(world.xy/17.+3.),row=distance(world.xy,vec2(290.,3595.))/3.2;
   if(high<9.)return mix(vec3(.215,.235,.14),vec3(.30,.255,.19),smoothstep(.36,.62,worn+.25*(grit-.5)))*(.7+.35*grit)*(.85+.3*drift(world.xy/47.));
   vec3 seats=mix(vec3(.17,.21,.28),vec3(.40,.385,.36),smoothstep(.34,.56,worn+.3*(grit-.5)));
   return seats*(.72+.35*grit)*(1.-.4*mix(.38,step(.62,fract(row)),clamp(1.5-pixel/1.2,0.,1.)));
  }
  // Roofs of tar and gravel in strips, with what is left of the plant on them. The rain came through.
  float stain=drift(world.xy/12.),sharp=clamp(1.5-pixel/1.8,0.,1.);
  vec3 top=mix(vec3(.31,.29,.255),vec3(.235,.23,.22),smoothstep(.35,.65,seed))*(.74+.36*stain)*(.9+.2*grit)*(.86+.3*drift(world.xy/47.));
  vec2 strip=abs(fract(world.xy/vec2(9.,54.)+.5)-.5)*vec2(9.,54.);
  top*=1.-.3*sharp*(1.-smoothstep(.12,.3+pixel*.5,min(strip.x,strip.y)));
  // Fans and boxes, one to a square of 26 units where one was at all.
  vec2 square=world.xy/26.,spot=(fract(square)-.5)*26.;
  ivec2 lot=ivec2(floor(square));
  vec2 size=vec2(2.2)+vec2(4.5,3.)*vec2(wild(lot+3),wild(lot+11));
  spot-=(vec2(wild(lot+19),wild(lot+23))-.5)*10.;
  float plant=step(.45,wild(lot))*shown(9.,pixel),inside=step(abs(spot.x),size.x)*step(abs(spot.y),size.y);
  vec2 shadowed=abs(spot-1.6);
  top*=1.-.45*plant*(1.-inside)*step(shadowed.x,size.x)*step(shadowed.y,size.y);
  vec3 metal=mix(vec3(.36,.37,.36),vec3(.29,.17,.11),smoothstep(.4,.7,stain))*(.7+.35*mix(.5,step(.5,fract(spot.x/1.4)),shown(1.4,pixel)));
  top=mix(top,metal,plant*inside);
  // Where the deck fell in, its beams cross the dark.
  float fallen=drift(world.xy/29.+41.)+.22*(mix(.5,drift(world.xy/6.),shown(6.,pixel))-.5);
  float pit=smoothstep(.765,.785+pixel*.025,fallen),rim=smoothstep(.72,.765,fallen)*(1.-pit)*sharp;
  vec2 beam=abs(fract(world.xy/vec2(4.,16.))-.5);
  vec3 below=mix(vec3(.10,.09,.08)*(.7+.7*grit),vec3(.27,.16,.105),max(step(.40,beam.x),step(.46,beam.y))*sharp);
  top=mix(top*(1.+.35*rim),below,pit);
  // Green has taken what stayed wet.
  return mix(top,vec3(.17,.185,.085)*(.7+.6*grit),.6*(1.-pit)*(1.-plant*inside)*smoothstep(.63,.82,drift(world.xy/21.+5.)));
 }
 if(kind<4.5){
  vec3 soil=wasteland(world.xy,length(fwidth(world.xy))*.7);
  slope=vec2(0.);
  float broken=.6*mix(.5,drift(world.xy/5.),shown(5.,pixel))+.4*mix(.5,drift(world.xy/1.6),shown(1.6,pixel));
  vec3 rubble=mix(vec3(.36,.335,.295),vec3(.315,.215,.16),smoothstep(.45,.75,drift(world.xy/33.+9.)));
  rubble=mix(rubble,vec3(.18,.125,.095),smoothstep(.72,.8,broken));
  return mix(soil,rubble*(.58+.95*broken),smoothstep(.2,1.8,high));
 }
 if(kind<6.5){
  float d=abs(uv.x),mark=step(.6,fract(uv.y/15.))*(1.-smoothstep(.3,.3+pixel,abs(abs(d-3.)-3.)));
  vec3 road=vec3(.235,.235,.235)*(.8+.35*grit);
  road=mix(road,vec3(.42),mark*.35*clamp(1.4-pixel/2.,0.,1.));
  road=mix(road,vec3(.285,.235,.185),.6*smoothstep(.45,.8,drift(world.xy/16.)));
  // The raised highway is a deck of concrete in slabs, worn down to it but for some asphalt.
  float slab=1.-smoothstep(.1,.25+pixel*.5,abs(fract(uv.y/15.+.5)-.5)*15.);
  vec3 deck=vec3(.44,.425,.395)*(.72+.3*grit+.16*drift(world.xy/23.))*(1.-.45*slab*clamp(1.5-pixel/1.8,0.,1.));
  deck=mix(deck,road,.8*smoothstep(.5,.62,drift(world.xy/19.+27.)));
  return mix(road,deck,smoothstep(.3,.8,high));
 }
 if(kind<7.5)return vec3(.49,.47,.435)*(.75+.3*grit)*(1.-.35*smoothstep(.5,.9,drift(vec2(along/5.,high/9.))));
 if(kind<8.5||kind>9.5){
  // Rusted rails on what is left of the ties, in gravel. Streetcars ran in the street itself.
  float d=abs(uv.x),show=clamp(1.5-pixel/1.3,0.,1.);
  bool street=kind>9.5;
  vec3 bed=(street?vec3(.21,.205,.20):vec3(.265,.24,.21))*(.65+.6*grit);
  if(!street)bed=mix(bed,vec3(.125,.092,.07),step(.5,fract(uv.y/1.2))*step(d,2.1)*step(.25,wild(ivec2(floor(uv.y/1.2),world.x/40.)))*show*.85);
  float rail=1.-smoothstep(.12+pixel*.35,.2+pixel*.7,abs(d-1.2));
  bed=mix(bed,vec3(.30,.185,.125),rail*max(.45,show));
  // The gravel has no straight edge.
  float edge=smoothstep(street?1.5:2.6,street?3.:4.3,d+1.4*(drift(world.xy/3.)-.5));
  return mix(bed,wasteland(world.xy,length(fwidth(world.xy))*.7),edge);
 }
 // Railway cars. The first number is 64 for each paint and the way along the car. The second is ten times
 // the height on its side, 12 on the roof, 14 at the ends and 16 below. An end lies right on a step of 64.
 float paint=floor(uv.x/64.+.1),at=uv.x-64.*paint,up=uv.y,rot=drift(world.xy/6.+high/3.),sharp=clamp(1.5-pixel/1.6,0.,1.);
 vec3 rust=mix(vec3(.27,.145,.085),vec3(.16,.095,.065),grit);
 if(up>15.)return vec3(.085,.075,.065)+.05*rust;
 vec3 body;
 if(paint>3.5){
  // What was left on the streets: burnt out, white, grey, red, blue or yellow. Glass above 4.
  if(paint<4.5)return mix(vec3(.10,.085,.075),rust,.35+.65*smoothstep(.35,.7,rot))*(.8+.4*grit);
  body=paint<5.5?vec3(.52,.52,.49):paint<6.5?vec3(.27,.28,.29):paint<7.5?vec3(.42,.12,.09):paint<8.5?vec3(.13,.21,.34):vec3(.50,.37,.10);
  body=mix(body,vec3(.045,.05,.055),step(abs(up-5.5),1.)*sharp);
  return mix(body*(.72+.3*grit),mix(rust,vec3(.33,.29,.23),step(11.,up)*.6),.8*smoothstep(.4,.75,rot));
 }
 if(paint<.5){
  // GO Transit's coaches: white, with green at the foot and the end, and two rows of windows.
  body=mix(vec3(.11,.33,.18),vec3(.60,.61,.57),step(3.1,up));
  body=mix(body,vec3(.11,.33,.18),step(abs(at-39.),2.2)*step(up,11.));
  float row=max(step(abs(up-4.3),.75),step(abs(up-7.2),.75))*step(3.,at)*step(at,36.)*step(.16,fract(at/3.3));
  vec3 pane=mix(vec3(.035,.035,.037),vec3(.10,.13,.14),step(.8,wild(ivec2(int(at/3.3),int(world.x/40.)))));
  body=mix(body,pane,row*sharp);
  if(up>11.)body=up<13.?vec3(.53,.54,.51):vec3(.42,.46,.42);
 }else{
  // Freight, with the ribs of its sides and a door in the middle.
  body=paint<1.5?vec3(.42,.175,.115):paint<2.5?vec3(.36,.37,.355):vec3(.14,.245,.35);
  float rib=step(up,11.)*step(.72,fract(at/2.))*sharp;
  body*=1.-.35*rib;
  body*=1.-.4*step(up,11.)*step(abs(abs(at-14.)-3.),.3)*sharp;
 }
 // Rust runs down from the roof, and fire has blackened some.
 float gone=smoothstep(.52,.86,rot+.12*(1.-up/14.));
 body=mix(body*(.78+.3*grit),rust,.85*gone);
 return body*mix(1.,.38,smoothstep(.68,.84,drift(world.xy/46.+17.)));
}
// The city's shadow map covers little more than the city. The ruins have one of their own.
float sunlit(vec3 p,float visible){
 if(outside==0)return visible;
 bool covered=all(greaterThan(p.xy,vec2(.001)))&&all(lessThan(p.xy,vec2(.999)))&&p.z>0.;
 float high=max(world.z-16.,0.);
 vec3 q=vec3((world.xy-high*toSun.xy-1600.)/8192.+.5,1.-(high+1.2)/1000.);
 if(any(lessThan(q.xy,vec2(.001)))||any(greaterThan(q.xy,vec2(.999))))return covered?visible:1.;
 float own=0.;
 for(int i=0;i<9;i++)own+=texture(ruinDepth,q+vec3(vec2(i%3-1,i/3-1)*1.2/4096.,0.));
 return (covered?visible:1.)*own/9.;
}
`;

// In main(), once the sprite's color is known.
export const outsidePaint=`
  float pixel=length(fwidth(world.xy))*.7;
  if(outside>=2){
   plain=true;
   // The windows of a wall sit at its direction times its place on the map, so round off the noise.
   sampleColor.rgb=ruin(round(normal*128.)/128.,max(length(fwidth(world))*.6,.001))*(tile.z<1.5?1.42:tile.z<3.5?1.18:1.);
  }else if(outside==1||(tile.y>=169.&&tile.y<=174.)){
   plain=true;sampleColor.rgb=wasteland(world.xy,pixel);
  }else if(normal.z>.3&&world.z<48.){
   // Grass dries out where it meets the bare land, also on the banks that lead down to it.
   float leaves=smoothstep(.01,.09,sampleColor.g-max(sampleColor.r,sampleColor.b));
   float bank=1.-smoothstep(.75,.95,normal.z);
   float dry=texture(dryness,world.xy/3200.).r*(1.-smoothstep(24.,48.,world.z));
   dry+=.45*bank*step(.2,dry)*(1.-smoothstep(16.,34.,world.z));
   if(leaves*dry>.0){
    float gone=smoothstep(.25,.8,dry+.5*(drift(world.xy/11.)-.5)+.35*(drift(world.xy/39.)-.5));
    vec3 straw=vec3(.40,.37,.17)*(.55+dot(sampleColor.rgb,vec3(.3,.6,.1)));
    vec3 parched=mix(straw,wasteland(world.xy,pixel),smoothstep(.45,1.,gone));
    slope=vec2(0.);
    sampleColor.rgb=mix(sampleColor.rgb,parched,leaves*smoothstep(0.,.5,gone));
   }
  }`;
