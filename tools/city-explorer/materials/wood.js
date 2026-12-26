// Floorboards, panelling, doors, wooden furniture and trim. See index.js.
// "wood" has its fibre along X on floors and upright on walls. "crosswood" is laid
// the other way: along Y on floors and level on walls. The art decides which.
// No City picture is mainly wood.

// The same fibre and contrast as the broken boards in ../ground/debris.js, so that
// a floor, its snapped edge and the splinters read as one wood. The noise fills the
// solid, so a cut across the boards shows end grain.
const place=at=>`
        at[0]=(${at})*vec3(.22,2.6,2.6);
        shows.x=near;`;
const fibre=`
        float fibre=grain.x-.5;
        paint*=1.+.32*fibre*near;
        // Lamps leave a faint worn sheen, but a mirrored room would gray dark boards.
        // Varnish is thinner over open grain.
        m.x=.8-.12*fibre*near;`;

export default {
    finish: {wood: [.4,.04,0,0], crosswood: [.4,.04,0,0]},
    grain: {
        wood: place('abs(n.z)>.7 ? p : p.zxy'),
        crosswood: place('abs(n.z)>.7 || abs(n.x)>abs(n.y) ? p.yxz : p')
    },
    detail: {wood: fibre, crosswood: fibre},
    ground: {
        // Floorboards and parquet.
        'wood':'02L53 02L55 04G34-35 04L76 06L92-93 06L139 11L40-41 22L34 23F226 27G29 28G68-69 28G72 28L5 28L39-40 28L62 28L74 28L81 '+
            '28L96 28R16 28R36 '+
            '01L65 01L67 01L69 01R48-49 01R53 02L95 02R60 04L69-70 04L77 04R21 04R55 04R62 05L54 05R43 06L108 06L116 06L121 06R100 '+
            '06R103 07L87-88 07R53 07R59 07R79 10L73 10R56 11L51 11L56-57 11L60-61 11R36 11R45-46 14L59 14L62 14R34 14R37 15L72 '+
            '15R56 19R45 28L88-89 28R57 28R61 28R67 32L45 32R38 36L118 36R101 50L70 50R47 '+
            '02G15 02G18-19 02G48 02G60-63 02G73-76 05G23-24 05G26 05G49-52 21G22-25 22G34-37 50G70 50G73 50G83 50G85 '+
            '07G52 28G172 01G15-16 01G73 01G117 02G69 12G31 14G1 28G67 28G70 50G13 50G87 '+
            // Boarded and veneered walls, wall bars, posts and doors.
            '03L17 03L19 03L32 03L34 03L57 03R17 03R19 03R31-32 03R34 04L14-15 04L35 04L44 04R17-18 04R37 '+
            '05L15-16 05L45 05R16-17 05R19 06L4-5 06L22-23 06L27 06L46-47 06L50-52 06L54 06L111 '+
            '06R4-5 06R24-25 06R43 06R48-49 06R52 06R78-81 07L23-24 07L64-65 07R24-25 07R29-30 '+
            '10L33 10L35 10L60 10R33 10R35 14L7 14L28 14R7 14R28 15L34-35 15L65 15R38-39 '+
            '28L6-8 28L13-14 28L27-29 28L61 28L66-69 28R10-11 28R33-35 28R37 28R62 '+
            '50L9-10 50L26 50L30-31 50L35-36 50L59 50L64 50L67-68 50R8-9 50R29-30 50R33-35 '+
            '11L36-37 11L62-63 11R41-42 11R47-48 '+
            // Doors with rays, and with an arch.
            '01L26 01R27 11L25 11R21 15L33 15R35 36L30 36L38 36R35 11L12-13 11L54-55 11L58-59 11R9-10 11R39-40 11R43-44 '+
            // Tables, shelves, benches, posts to climb and crates.
            '11F32 11L50 11R28 35F144 06L91 06L157 10F216 10F231 01F14 01F131 02F96-97 02F134-135 03F148 03F207-208 04F197-198 05F15 05F154-155 05F173 '+
            '06F2 06F18-19 06F74 07F58-62 07F64-65 07F69 10F4-9 10F11-12 10F16-18 10F20-22 10F204 14F120-121 14F125 '+
            '18F93-94 26F36 27F51 28F176 28F178 28F187-188 30F163 30F165 35F142-143 '+
            // Rims of round tables with a glass top.
            '01F67-70 05F138-141 14F44 15F173 15F175-176 28F26-29',
        // Benches on iron legs.
        'wood 1:steel 2:steel 13:steel 14:steel 15:steel':'06F11-12',
        // A floor of long streaks, with a dark version in the Hydro-Farm.
        'crosswood':'02G20-25 04G49-50 18G40 18G47-50 '+
            // Desks with level boards, and tables and benches whose boards run along Y.
            '01F132-135 02F36-43 04F22-29 07F70-73 14F116-119 14F122-124 28F175 28F177 35F145',
        // Bookcases. The books have inks of their own, except the few red and pink spines
        // of the second pair, which share the purple of its wooden doors.
        'crosswood 0:paper 6:paper 8:paper 9:paper 12:paper 14:paper':'05F124-125 14F30-31 15F184',
        'crosswood 0:paper 2:paper 6:paper 8:paper 9:paper 14:paper':'05F126-127 14F32-33',
        // The same with steel strips and rings let into it.
        'crosswood 2:steel':'02G26-35 18G41-43 18G55-59',
        'crosswood 3:steel 15:steel':'18G30-35 18G37-38',
        // Plaster above a rail and panelling: the Police Station, then the School's upright slats.
        'crosswood 2:paint 7:paint':'02L22 02L24-26',
        'crosswood 6:paint':'02L54 02R24-27',
        'wood 2:paint 6:paint 7:paint':'04L4 04L8-10 04L40 04L42',
        'wood 6:paint':'04R5 04R9-11 '+
            // Boards of the sports halls, with a blue skirting.
            '03L33 03L35 03L56 03R30 03R33 04L16 04L34 04L45 04R16 04R36 05L17 05L44 05R15 05R18 '+
            '10L34 10L36 10L59 10R32 10R34 15L36 15L64 15R37 15R43',
        'wood 12:paint':'03R35 05R20 10R36 15R40',
        // Doors of small panes, with a steel handle.
        'wood 1:steel 2:steel':'06L123 07L89 07R56 10R57 21L72 21R54 22L58 22R45 25L65 25R52 26L66 26R58 27L60 27R50 33L51 '+
            '02L31 02R28 04L25 07L39 07R40 10L25 10R24 21L23 21R23 22L20 22R21 23R23 25L19 25R20 26L18 26R20 27L18 27R19 33L20',
        // Panels beside a blue column.
        'wood 3:paint 14:paint':'11L14-16 11R11-13',
        // Stairs with painted railings.
        'wood 1:paint 2:paint':'02F19 02F22 04G91-94 '+
            '02F18 02F20 02F24-25 02F28-31 02F218-219 04F162 04F164 04F169 04F172-174 04F176 04F182-183',
        'crosswood 1:paint 2:paint':'02F21 02F23 02F27 02F32-33 04F165 04F167 04F177 04F179',
        // Climbing frames, and chairs on steel legs.
        'wood 1:steel 2:steel 14:steel':'05F2-7 08F245-246 28F40-49 50F134-136 50F138 10F212 10F217 10F222-223 10F226-227 15F96',
        // Desks with painted sides, benches with painted ends, and vaulting boxes.
        'wood 1:paint 2:paint 15:paint':'01F83 01F85-87 01F89-90',
        'crosswood 1:paint 2:paint 15:paint':'01F84 01F88',
        'wood 1:paint 2:paint 3:paint 14:paint':'06F15-16',
        'crosswood 1:paint 2:paint 3:paint 14:paint':'06F13-14',
        'crosswood 1:leather 14:leather':'02F68-69 04F40-41',
        'wood 14:marble':'15F149-150'
    }
};
