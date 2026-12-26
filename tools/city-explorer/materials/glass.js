// Window panes, domes, glazed tiles and water. Ordinary glass is smooth, and only a painted
// frame interrupts it. See index.js.
// The inks of glazing inside a City picture.
export const trim = '6-11:glass 124-135:glass 224-229:glass';
export default {
    finish: {glass: [.03,.26,0,0], glaze: [.05,.2,0,0], water: [.06,.12,0,0]},
    detail: {
        // The even mirror of the room would gray dark tiles, so they shine less.
        glaze: `
        m.xy=mix(vec2(.75,.08),m.xy,smoothstep(.3,.5,dot(paint,vec3(.3,.59,.11))));`,
        // A calm pool. Its sides mirror less, as they are cut through the water.
        water: `
        m.y*=.4+.6*abs(n.z);`
    },
    inks: {glass: '6-11 124-135 224-229'},
    city: {
        // The vaulted glass roof on its orange base.
        'glass 12-123:paint 136-223:paint':'144',
        // The blue glass hall, its plinth and its spire, with white ribs and stone walls.
        'glass 12-75:paint 76-87:stone 88-99:paint 101-123:paint 136-147:stone 148-223:paint':'634 654 656'
    },
    ground: {
        // Smoked walls, greenhouses, domes and the tubes' tunnels.
        'glass':'01L71-72 01R55-56 03G85 03L1-2 03R1-2 12L79-80 15F23-34 15G6-7 15G9-11 15L78 15L80 15R61 15R63 '+
            '18F143-144 18F147-150 18F153-170 18G98 18G121 18G123 20L30-31 20R30-31 35F89-96 35F108-135 35L21 35R21',
        'glass/paint 6:glass':'02L36-37 02L56-57 02R36-37 22L41 27L47',
        // A pane over the amber wall of the tubes.
        'glass/stone':'35L18 35R17',
        // Doors with a window. The pattern of bars in some of them is the artist's.
        'glass/wood':'01L14-15 01R14-15 02L23 02R23 04L7 04L21 04L33 04R8 04R22-23 05L14 05R14 06L14-15 06R15-16 07L32 07R33 '+
            '10L16 10R16 19R33 32L19 32R17',
        'glass/paint':'10L75-76 10R58-59 '+
            '01L50 01R35 02L32-33 02R32-33 03L36-37 03R36-37 04L17-18 04R19-20 08R9-14 10L7-8 10R8-9 12L28 12L49 12R26 12R45 '+
            '15L73 15L75 15L77 15L79 15R41-42 15R57 15R59-60 15R62 21L4 21R4 23R4 25L3 26L5-6 26L34 26R5 27L2-3 27R2-3 '+
            '32L49 32L53 32R42 32R45 35L4-9 35R4-9',
        // Water in tanks, basins and channels.
        'water':'10F1 18F71 18F73 20F215 '+
            '04F138-139 04F144 04F146 15F228 20F209 20F217 20F245-246 18F72 18F75',
        // Bathroom mosaic, tiles with grout lines, and the checks and rings of kitchens.
        'glaze':'04F147 05G44-45 10G38 10G88 15G40 33G6 33G10 33G16 '+
            '05G15 10G39 15G41 '+
            '01G13-14 01G53 01G69-70 01G111 02G78-79 03G12-16 03G18-19 03G28-29 03G41-42 03G61-62 03G64 02G65-66 04G10 05G20 05G46-47 '+
            '07G51 12G24 12G61 12G66 22G17-18 22G44 23G20 23G37 25G22 27G16-18 30G14 30G37 32G21-22 32G50 50G92 '+
            '03G30 03G65 04G12-14 07G83 10G34-37 15G36 15G70 28G80 20G1-4 20G47-54 19G1-4 19G47 19G51-52 33G7 33G9 33G11 33G13 33G15 33G17 '+
            '12G38 12G80 14G6-8 14G10-18 14G20 14G35 50G35-43 50G45 '+
            '01L20-21 01L31-33 01L35 01L48 01R21-22 01R32-34 01R40 02L1-3 02L34 02L44-45 02L50 02L67 02R1-2 02R44-45 02R50 03L38-39 '+
            '06L63 07L46 07R26 08L2 08L72 08R2 10L52 14L12-13 14L29-30 14L40-41 14L54-55 14R12-13 14R29-30 19L10-11 19L37 19R10-11 28L9 28L12 28L59-60 28R5-6 28R8-9'
    }
};
