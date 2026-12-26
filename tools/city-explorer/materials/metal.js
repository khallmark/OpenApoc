// Steel, chrome, gold and brass. See index.js.
// Only bare metal is here. A blue door or an olive girder is metal too, but light
// meets its paint first, so it belongs to paint.js.
export default {
    finish: {steel: [.38,.42,1,0], chrome: [.1,.62,1,0], gold: [.24,.55,1,0]},
    detail: {
        steel: `
        // Brushed along the sheet, level on walls. Wide strokes show across a City roof
        // and hairlines up close. Each fades before it gets thinner than two pixels.
        vec2 brush=abs(n.z)>.7 ? p.xy : vec2(p.x+p.y,p.z);
        vec3 stroke=vec3(.4,1.7,5.3), shown=1.-smoothstep(.25,.6,stroke*length(fwidth(p)));
        vec3 along=vec3(.03,.11,.3), start=vec3(3.,0.,7.), hairs=vec3(.5);
        for (int i=0;i<3;i++) if (shown[i]>0.) hairs[i]=grain2(brush*vec2(along[i],stroke[i])+start[i]);
        float hair=dot(shown*vec3(.5,1.,.8),hairs-.5);
        paint*=1.+.17*hair;
        m.x=max(.24,m.x+.2*hair);
        m.y*=.7+.5*hair;`,
        // The art already has the shine painted in. A full mirror would shade it twice
        // and make walls dark and gray. Shots and lamps still mirror in full.
        chrome: `
        m.y*=.4;`,
        // The sun spreads wide on it, instead of burning a white spot into a dome.
        gold: `
        m.y*=.4;
        m.x=.7;`
    },
    inks: {steel: '20-27', gold: '65-75'},
    ground: {
        'steel':
            // Tread plates, gratings, ribbed decks and the rails that machines slide on.
            '04L49 05L52 19L38 25F92 25F95 37G14 37G27-28 37L8 37L108-109 '+
            '02G38 02G104 05G83 06G21 19G14 22G55-57 22L66 22L68 26G69 30L62 30R45 30R47 37L77-78 37L80 37L115 37R78-80 37R96 '+
            '01G1-5 01G60-61 02G46 02G64 02G77 05G27 05G31-33 05G53 05G80 06G4 06G43 06G109 '+
            '07G94 08G110 11G74 12G43 12G45-46 12G91 18G61 19G12-13 19G16 20G16 20G35 20G45 21G21 '+
            '21G38 22G3-6 22G8 22G10-11 22G25-26 22G28 23G38 25G27 26G19 27G19 27G30 27G42 27G46 30G18 '+
            '30G45 32G3-4 32G84 33G18-19 33G44-45 35G18-22 37G15-17 37G29-30 37G129-130 37G132 37G1-9 37G22-26 37G31-45 37G48-49 '+
            '37G52-53 37G56-57 37G60 37G125 37G13 37G18-19 02G9 22G50'+' '+
            // Lattices, struts and truss walls. The bars and the plate behind them are bare.
            '01F96 02F221-223 02L59 05F54 05L48-49 10F2 11L31 11R27 18F115-117 18F120-122 18L17 '+
            '18R17-18 19F92-93 19L40-42 19L50-51 19R37 20F221 20L39-41 21L42-43 25F5 27F45 '+
            '27F53 27L50 32F227 58L40 58R35 02L41-43 02R41-43 05L25-27 05R29-30 06L26 06R28 12F108-110 12L9 12L46 '+
            '12L50 12R42 12R46 15L2 15R1 21L25-27 21R25-27 22L27-28 23F232 '+
            '23L25-27 23R25-26 26L25-27 26R27-29 27L26-28 27R27-29 30R42 '+
            '30R44 30R48 35F172-174 37L1 37L3 37L6 37L10-11 37L35 37L81 37R1 37R3 37R7-12 37R35 37R82-83 37L12-14 37R13 37R15 37L2 37L16 37L73-76 37L82-89 37R2 37R16 37R74-77 37R84-91'+' '+
            // Stairs, railings and pipes.
            '06F149-152 22F84-85 22F88-89 '+
            '19F76-88 19F90-91 21F136 21F139-140 21F142-143 '+
            '22F45-48 22F50-52 22F54 22F174-175 23F160 25F129 26F118 27F124-125 28F76-87 37F196-198 06L48 '+
            '06L158-160 06R113-116 27L32 27L36-38 27R33-38'+' '+
            // Machines, furniture and wrecks.
            '25F91 25F93-94 37R14 37L100-101 37L106 22F183-184 23F237 26L35 01L51 11F46 11F48-49 01F16 01F19-20 02F70 03F34 04F14 04F45 04F188-189 05F12-13 05F60-63 06F31 06F114 07L6 07R6 '+
            '10F166 11F174 20F167 20F170 20F173 21F120-128 21F218 22F35-42 22F55 25F2-3 25F100-108 '+
            '26F155-172 26F174-188 26F239 27F111-116 30F100 30F102-107 30F167 33F156-164 35F33-35 35F37 '+
            '37F1-2 37F5 37F7-8 37F11-16 37F23-38 37F47 37F100 37F102-109 37F112 37F118 37F120-121 '+
            '37F140-141 37F146-147 37F192-193 37F199-202 50F200 50F233 51F192-200 52F201-202 54F193-208 '+
            '55F235-237 55F248-250 56F209-215 56F217-219 56F221 56F223 56F227 56F233-239 56F241-249 '+
            '56F252 56F254 57F159-161 57F166-167 58F189-192 58F194-200 58F226-228',
        'steel 9:paint 10:paint 13:paint':
            // Edged with painted rails or hazard stripes.
            '01L62 01L64 01R65-66 02G36-37 02L76 02R64 03R41 04L72 04R56 05G81-82 05L56 05R45 06L105 06R88 07L80 07R63 08R64 10L69 '+
            '10R53 11L48 11R33 12R56 15L66 19G37-38 19L58 19R44 20L59 21L74 22L59 22R46 27L59 27R46 32L44 32R35 33R39 35L52 35R44 '+
            '36R88 '+
            '02G7-8 10G31 19G25-26 20G26 21G11-14 21G30-33 21G55 21G57-60 26G50-51 '+
            '22L10-11 22L14-16 22L48 22R11-17 01L6 01R7 01R47 02L20 02R20 04L3 04R4 05L6 05R7 '+
            '06L21 06R23 07L12 07R13 08R28 10L6 11L11 11R8 15L6 19L6 19R7 20L6 20R7 21L7 22R10 23L7 23R8 '+
            '27L14 27R10 32L3 32R8 33R7 35L15 35R16 36R16 35L30 35R23 22F114-119 22F122-129 01F1-6',
        'steel 0:paint 6:paint 9:paint 10:paint 11:paint 12:paint':
            // Frames around painted insets.
            '19L17-19 19R17-19 20L17-19 20R17-19 21L32-34 21R32-34 22L31-33 22R32-34 23L33-34 23R32-34 '+
            '25L29-31 25R30-32 33L28-30 33R27-29',
        'steel 9:gold 10:gold':
            // Lift doors with brass edges.
            '06R96 26L2 '+
            '06R30 26L1',
        // Turquoise windows in ribbed steel.
        'steel 6:glaze 14:glaze':
            '28L31 28R21',
        'steel 7:gold 10:gold':
            // Copper pans on a steel table.
            '04F190',
        'chrome':
            // Polished poles, robots and taps.
            '04L36 '+
            '01F63 02F126-127 03F227-229 04F95-96 05F74-75 15F1 21F116-119 21F165-168 21F205-206 '+
            '21F211-214 23F66-67 23F142-144 25F21-22 26F27 27F108 33F153 33F214 35F12-13 37F142-144 50F57',
        'gold':
            // Gilded columns, brass rails, bronze urns and copper kettles.
            '06F39-40 07F12 07F15 07F17 07F20 07F31-32 08L45-46 21F181-183 21F215'
    },
    city: {
        // The ring wall with its red stripe and domes, first whole, then burnt out.
        'steel 28-39:paint 178-183:paint':'110-125',
        'steel 28-39:paint 178-183:paint 76-87:stone 136-147:stone':'126-133',
        // The terminal, with gold letters on its roof.
        'steel 64-75:gold 76-87:stone 136-143:stone':'474 476 498-499 511 517 519-521 523 525-527 533 535',
        // A plain deck over a ribbed wall.
        'steel 76-87:stone 146-147:stone':'936',
        // Decks with a painted hall on top, and the building with two stacks.
        'steel 28-39:paint 40-51:paint 64-75:paint 76-87:stone 104-111:paint':'350-353',
        'steel 28-39:paint 76-87:stone 112-123:paint 176-183:paint 224-229:glass':'667 671 683 685 688',
        // Lift pipes of the people tubes, and arches over them.
        'gold 16-27:steel 76-87:stone 144-147:stone 168-171:foliage':'74 91-93 485',
        // The dome over purple walls, and the tower with the leaves.
        'gold 88-99:paint 148-159:paint 160-171:foliage':'roof',
        'gold 40-63:paint 76-87:stone 104-111:paint 112-123:stone 144-147:stone 160-171:paint':'414-420 422-424 426-428 430-432 434-436 438-441'
    }
};
