// The ground and the life of the Alien Dimension. Its models name these themselves,
// see material in ../alien/shapes.mjs, so no picture or ink maps to them. The inside of
// its buildings and of the UFOs is tissue, chitin and bone. See index.js.
export default {
    finish: {basalt: [.62,.05,0,0], magma: [.6,.04,0,0], crystal: [.17,.2,0,0], flesh: [.5,.07,0,.34], fungus: [.6,.03,0,.22],
        tissue: [.48,.06,0,.2], chitin: [.2,.09,0,0], bone: [.42,.05,0,0]},
    grain: {
        basalt: `
        at=mat3(p*.8,p*2.7,p*.055);
        shows=vec3(near,near,1.);`,
        crystal: `
        at[0]=p*.32+n*3.;
        shows.x=1.;`,
        flesh: `
        at[0]=p*.42;
        at[1]=p*2.3;
        shows.xy=vec2(1.,near);`,
        fungus: `
        at[0]=p*1.6;
        shows.x=near;`,
        tissue: `
        at[0]=p*1.9;
        at[1]=p*.31;
        shows.xy=vec2(near,1.);`
    },
    detail: {
        basalt: `
        // Pitted stone with damp patches that catch the light.
        float pits=grain.x*.55+grain.y*.45-.5, damp=smoothstep(.52,.72,grain.z);
        paint*=(1.+.5*pits*near)*mix(1.,.74,damp);
        m.x=mix(m.x,.24,damp)+.3*pits*near;
        m.y+=.09*damp;`,
        crystal: `
        // Cloudy inside, clear at the skin.
        paint*=.84+.34*grain.x;`,
        flesh: `
        // Wet skin over a net of veins.
        float vein=abs(grain.x-.5), pores=grain.y-.5;
        paint*=mix(.7,1.,smoothstep(0.,.07,vein))*(1.+.16*pores*near);
        m.x+=.14*pores*near;`,
        fungus: `
        paint*=1.+.22*(grain.x-.5)*near;`,
        // The art already paints every fold and vein. Only the damp is added.
        tissue: `
        float damp=smoothstep(.45,.7,grain.y);
        paint*=1.+.1*(grain.x-.5)*near;
        m.x+=.16*(grain.x-.5)*near-.14*damp;
        m.y+=.03*damp;`
    },
    ground: {
        // The sets 39 to 47 share one numbering. Flesh under a thin skin, floors, raw
        // meat, and the blotched hide of the UFOs.
        'tissue':'48F1-7 '+
            '48F9-12 '+
            '39F1 39F14-21 39F29-38 39F43-44 39F49-57 39F192-203 39G1 39G5 39G10 39G14 39G25 39G28 39G34-37 39G42-45 39G54-57 39G60 '+
            '39G65-67 39G69 39G73-74 39G76-78 39G146 39L1 39R1 40F14-20 40F33-37 40F40 40F43-44 40F57 40F192-203 '+
            '40G1 40G6 40G34-39 40G42-43 40G45 40G54-57 40G142-143 40G160-184 40G216-224 41F17-20 41F29 41F31-37 41F43-44 41F192-203 '+
            '41G23 41G25 41G35 41G37 41G40 41G44 41G55 41G60 41G64-65 41G67-75 41G82 41G86-87 41G89-94 41G109-112 41G143-151 '+
            '42F14-15 42F49-53 42F201 42G11 42G24 42G41 42G57 42G76-78 42G97 42G153 42G155-166 42G168 42G192-193 42L1 42R1 '+
            '43F1-3 43F5 43F8-11 43F14-21 43F27 43F29-37 43F39-47 43F49-57 43F192-203 43G1 43G6 43G10 43G12 43G27-30 43G34-37 '+
            '43G42-45 43G60 43G64 43G66-67 43G75-78 43G97 43L1 43R1 44F14-20 44F24-27 44F29 44F31-37 44F40 44F43-44 44F46-49 '+
            '44F58 44F192-203 44G1 44G5 44G23-26 44G29 44G34-37 44G42-45 44G60 44G64-65 44G67-68 44G73-74 44G76-82 44G86-87 44G89-90 '+
            '44G216-231 44L1 44R1 45F17-18 45F33 45F36-41 45F45 45F50-53 45F192-203 45G35 45G37-41 45G66-67 45G69-71 45G75 '+
            '45G145-146 46F3 46F37 46F59 46F192-202 46G23 46G25-26 46G54-57 46G72 46G88 46G111 46G113-116 46G118-120 46G123 '+
            '46G146 46R1 47F2 47F4-13 47F15 47F22-23 47F28 47F37 47F42 47F48 47F192-193 47F197-203 47G33 47G50-53 47G55 47G57 '+
            '47G108-110 47G112 47G216 47G220 47G222-223 47G228-229 51F1-24 51F43-46 51F48 51F53-56 51F58 51F62 51F64-69 51F86-93 '+
            '51G8 51G29-32 51G114-115 52F1-5 52F7-8 52F10 52F21-24 52F43 52G96 52G118-119 53F1-20 53F45 53F47 53F49 53F51 '+
            '53F53 53F55 53F57 53G37 53G110 54F1-2 54F4-12 54F14-24 54F45 54F47 54F55 54F57 54F86 54G114-115 55F1-20 '+
            '55F43-46 55F48 55F53-56 55F58 55G115-116 56F1 56F3-11 56F13-20 56F45-48 56F50-54 56F66-67 56F70 56F86-89 '+
            '56G114-115 57F1-24 57F26-27 57F50 57F52 57G106 57G115 58F1-20 58F49 58F55-56 58F59 58F64 58G52-66 58G114 48F143-146 '+
            // Organs, nets and the walls of UFOs.
            '39F160 39L6 39L19 39L28 39R19 39R28 40L19 40R19 41L19 41R19 41R28-29 42F204-216 42L23-25 42L28 42R2 42R23-25 43L19 43R19 '+
            '43R23 44L4 44L19 44R2 44R4 44R19 45L19 45R19 46F168 46F172 46L27 46R27 47L19 47L28 47R28 51F82-83 51L1-15 51L24-27 51L32 '+
            '51L34 51L45 51R1-15 51R25-26 51R40 52L1-7 52L9-11 52L24 52L32 52R1-11 52R24 52R40 53L8 53L12-21 53R12-21 53R25-27 54L25-27 '+
            '54R22-23 55L26 55L34 56F84-85 57R1 57R3 57R5 57R9 58F82-83 58F208 58L22-23 58R40-41',
        // Walls with teeth, and one with vertebrae.
        'tissue 1:bone 2:bone 14:bone':'51F85 51L28-31 51L33 51R38-39 52L28-31 52L33 52R28-31 52R38-39 53L43-44 58R31',
        // Spines and ribs.
        'bone':'39L5 39L10-12 40L9-12 40L14-16 40R9-12 40R14-16 40R18 42L9-11 42R9 42R11-12 43L9-12 43L15 43R9-12 43R14-16 43R18 44L7 44L9-11 '+
            '44L16 44R9-12 44R14-15 44R18 45L9-12 45L14-15 45R9-12 45R14-15 46L7 46L18 46R8 46R18 47L16 47R16',
        // Beds of hard, polished nodules, and single ones let into flesh or skin.
        'chitin':'39F76-79 39F81-85 39F88 39F90-96 39F98-100 39F103 39F109 39F111-115 39G127-128 39G131-137 39L13 39R13 40F76-79 40F81-85 '+
            '40F90-96 40F103 40F111-118 40G128 40L13 40R13 41F76-77 41F82-85 41F93-96 41F99 41F103 41F109 41F111-118 41G126-128 '+
            '41G134-135 41L13 41R13 42F79 42F81 42F86 42F88-89 42F91-92 42F97 42F100 42F102 42G126-128 42G130-137 43F77-79 43F81-85 '+
            '43F88 43F90-100 43F103 43F110-118 43G126-128 43G137 43L13 43R13 44F76-79 44F81-85 44F88 44F90-96 44F98-100 44F103 '+
            '44F109 44F111-118 44G127 44G130 44G132 44G134-137 44L13 44R13 45F76 45F82-85 45F91 45F93-96 45F103 45F111-115 45F117 '+
            '45G126 45G128-129 45G131 45L13 45R13 46F78-79 46F81 46F88 46F92 46F98 46F100 46F102 46F109 46F116 46F118 46G126 46G128 '+
            '47F77 47F87 47F90 47F99',
        'tissue 2:chitin 5:chitin 7:chitin 9:chitin 11:chitin 13:chitin 15:chitin':'39F104-108 40F104-108 41F104 43F104-108 44F104-108 45F104-105 45F108 46F106-107',
        // Floors of skin with nodules in them. The skin has other inks in each building.
        'tissue 3:chitin 5:chitin 7:chitin 10:chitin 2:chitin 11:chitin':'39G138-139',
        'tissue 3:chitin 4:chitin 5:chitin 7:chitin 10:chitin':'39G140-141',
        'tissue 2:chitin 3:chitin 8:chitin 9:chitin 11:chitin 15:chitin 4:chitin':'40G138-141 41G138-139',
        'tissue 2:chitin 3:chitin 7:chitin 14:chitin':'43G138-141',
        'tissue 2:chitin 3:chitin 4:chitin 7:chitin 9:chitin':'44G138-139',
        'tissue 2:chitin 3:chitin 4:chitin 9:chitin 15:chitin':'44G140-141'
    }
};
