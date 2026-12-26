// Concrete, stone, masonry, roads and marble. Bare earth and rubble count as stone,
// because they are just as dull and rough. See index.js.
import {trim} from './glass.js';

export default {
    finish: {stone: [.85,.02,0,0], marble: [.12,.14,0,0]},
    grain: {
        // Broken concrete in ground/effects.js has this same grit, so a slab, its
        // broken edge and the rubble are one material. A City unit is far longer,
        // and grit of that size would be lost there. It gets broad stains instead.
        stone: `
#ifdef SURFACES
        at=mat3(p*1.7,p*4.1,p*13.);
        shows=vec3(near,near,near*(1.-smoothstep(.06,.2,wide)));
#else
        at=mat3(p*.45,p*1.3,vec3(0.));
        shows=vec3(near,near,0.);
#endif`
    },
    detail: {
        stone: `
#ifdef SURFACES
        float grit=grain.x*.55+grain.y*.45+(grain.z-.5)*.7*(1.-smoothstep(.06,.2,wide));
#else
        float grit=.25+grain.x*.25+grain.y*.25;
#endif
        paint*=mix(1.,.62+.76*grit,near);`
    },
    inks: {stone: '76-87 112-123 136-147 184-195'},
    ground: {
        // Slabs, paving and roads.
        'stone':'01G135 10G81 15G28 15G62 02G1-6 21G3 21G5 23G3-6 26G3-6 26G26 26G28-29 32G17-18 32G45-46 50G23 02G52-59 02G71-72 04G36-41 05G36 05G38-39 05G66-68 06G91 07G21-22 08G40-46 '+
            '11G70 11G72-73 11G75 11G80 12G32-33 12G35 12G72-75 18G78-79 19G17-22 19G33-34 19G39-44 20G17-24 20G33-34 20G39-40 20G42-44 '+
            '22G1-2 26G1 26G24 28G34-35 28G115-116 28G138 33G24 33G52 35G48-51 35G56-57 37G75-78 37G86 37G89-92 '+
            '50G27-34 50G101-107 54G7-8 54G10-17 57G9 58G47-50 '+
            // Pavements and streets of the slums.
            '28G3 28G5-7 28G9-10 28G12-13 28G15 28G19-21 28G23-25 28G27-28 28G84 28G90-91 28G94 28G99 28G101 28G104 28G108-109 '+
            // Bare earth, rubble and burnt ground.
            '03G22 04G16-19 05G10-11 05G40 07G95 10G77 10G80 11G82 15G30 19G7-10 19G31-32 32G43 32G63-64 51G5-7 51G9-10 51G12 51G33-36 51G44-46 51G49 '+
            '51G88-89 51G92-98 51G101 51G104 52G97 53G44-45 53G94 53G96 54G87 54G89-93 54G98-105 55G88 56G86 58G68-69 58G87-89 58G91 58G93-98 58G100-101 58G103-105 '+
            // Basalt under the gates.
            '48G60-63 48G65-70 48G74 48G79 48G82-83 48G86-93 48G97-103 48G105-106 48G109-116 '+
            // The dark shafts behind the walls.
            '02L17-19 02L63-64 02R16-19 03L3-4 03R3 03R5 04L2 04L57 04R2-3 04R41 05L3-5 05R2 05R4-6 06L18-20 06R19-22 07L9-11 07R9-12 08R24-25 08R27 '+
            '10L3-5 10R3-6 11L8-9 11R4-5 15L4 15L7-8 15R6-7 18L7-9 18R3-5 19L3-4 19R3-4 20L3 20L5 20R4-6 22R6-8 27L11-13 32L4 32L6 32L8 35L12-14 35R12-15 36L10 36R12 36R14 '+
            '37L39-41 37R37-38 37R40 37R43 '+
            // Walls of brick, block and rough stone, with their posts and low copings.
            '01L7-8 01L10 01L38 01R8-10 02L40 02R40 04L28 04L37 04R30 15L44-45 15R48 19L52 19R39 21L24 21R24 22L30 22R30 26L24 26L32 26L58-59 '+
            '26R26 26R34 26R45 27L39 28L44-51 28L78-80 28L82 28L84-85 28R41-48 28R76-83 37L52-63 37R53-64 51L36-38 51R33 52R34 52R36-37 58L39 58L41-42 '+
            // Pillars with a rough footing.
            '05F105-106 '+
            // Solid blocks, plain or with the reinforcement showing, and pale stairs.
            '06F124 07F216-217 14F134 21F131 27F219 01F108 01F110-112 01F114-125 15F210-219 15F221-225 37F41-44 '+
            // The amber rock of the tubes, concrete on building sites, and plain slabs.
            '35F38-39 35F41 35F44 35F85-86 35L19 35R18 25F161-165 25F167-171 27F31-44 27G22 27G31-36 27G39 32G66 48G17 11G10 11G16 '+
            '35F28 35F52-79 35L27 25F172-174 27F50 10F71-74 10F79-82 10F111-112 50F34-35 02F44-45 23F109-110 06F75-76 '+
            '01F142-143 28G151 36G6 48G84-85 48G107-108 48F87 48F101 48F107-110 48F115 48F118 11F59-60 15F72-73 01F113 '+
            // Rocks, heaps of rubble and burnt remains.
            '02F26 02F34-35 04F180-181 19F208-210 10F59-70 10F75-78 10F83-84 28F8-12 28F14 28F223-228 28F231-232 36F85 37F213-219 37F220-225 48F86 48F88-100 48F103-105 48F111-114 48F116-117 '+
            '51F94-102 51F105-106 51F108 51F115-116 51F118 52F107 52F116-117 55F116',
        // Red arrows and yellow edges painted on the landing decks.
        'stone 5:paint 9:paint 10:paint 13:paint':'25G50-61 25G66-68 25G73-78 25F221 25F223-236',
        // Grass beside a pavement.
        'stone 9:foliage':'28G1-2 28G4 28G8 28G26 28G29 28G31',
        // Stands of the stadium: a stone step, a blue side and wooden seats.
        'stone 5:wood 6:paint 10:wood':'10F213-215 10F225 10F218-221 10F224 10F228-230 10F232-234',
        // Rocks with pink flowers between them.
        'stone 11:foliage':'48G13-16',
        // Stone stairs under a red carpet.
        'stone 0:fabric 5:fabric 10:fabric':'01F106-107 37F45-46 01F109',
        // Polished floors, blocks and columns.
        'marble':'01G12 04G25-27 06R77 07G62 12G23 '+
            '04G24 01G50 06G52 07G90 12G22 06F160-167 07F3-4 07F6-11 07F13-14 07F16 07F18-19 07F21-22 06L78 06L81 06R73 06R76 06R83-84 01G6-8 01G10-11 01G19-32 01G34-36 01G38-39 01G62 01G66-67 01G75 01G116 04G42-43 04G77 06G1-3 06G14-15 06G61-62 06G69-70 06G72 10G19-20 '+
            '10G93 15G44-45 15G78 15G90 21G1-2 23G1-2 25G1-3 25G6-12 25G16-19 25G28 27G5-6 36G2-3 36G7-9 36G11-12 36G37 36G39 36G44 '+
            '01F21-36 01F38-58 01F61-62 06F24-25 06F32 07F89 11F176-189 15F204 27F30 27F78 27F129-136 '+
            '06L6-8 06L29-31 06L79-80 06L82-84 06L107 06L113-114 06L137 06L156 06R7-9 06R31-33 06R74 06R82 06R89'
    },
    city: {
        // Old blocks, burnt-out and lived in, the arched halls, pale stone and rubble.
        [`stone ${trim}`]:'1 195-210 212-225 253-258 356 waste 357 360 366 368-369 390 393 421 425 429 433 437 455-456 470 530 607-608 '+
            '655 657-658 662 689-691 693 719-750 752-775 777-781 834 890-899 901-908 947-951 '+
            '359 362-363',
        // A wrecked block with its red pipe and roof, and earth under orange tiles.
        'stone 16-27:steel 64-75:gold':'706',
        'stone 175-189:matte 16-27:steel':'234 672',
        // Brick halls, one with a steel canopy.
        [`stone ${trim} 20-27:steel`]:'364-365',
        // Roads, bridges, pavements and landing pads, with painted lines and grass verges.
        'stone 139:paint 73:paint 41-51:foliage 168-171:foliage':'14-59 178-183 186-194 776 875-883 933-935 937-946 953-956 street',
        'stone 16-27:steel 139-140:paint':'354-355',
        // Shafts sunk into the pavement.
        'stone 16-27:steel':'13',
        'stone 168-171:foliage':'177'
    }
};
