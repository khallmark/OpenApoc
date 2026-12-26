// Carpets, curtains, cloth and leather. See index.js.
export default {
    finish: {fabric: [1,0,0,.42], leather: [.34,.09,0,.08]},
    grain: {
        leather: `
        at=mat3(p*2.6,p*6.1,vec3(0.));
        shows=vec3(near,near,0.);`
    },
    detail: {
        fabric: `
        // The art already shades cloth that hangs, and the light would do it again.
        // Pale cloth would wash out, so it stays.
        paint*=1.+.21*(1.-smoothstep(.2,.9,abs(n.z)))*(1.-smoothstep(.3,.65,dot(paint,vec3(.3,.59,.11))));
        // Threads pass over and under each other, each a little lighter or darker. They
        // fade out before one is narrower than three pixels, so they never shimmer.
        // Carpet pile is coarser than hanging cloth, which runs across the view.
        bool level=abs(n.z)>.7;
        vec2 cloth=level ? p.xy*1.2 : vec2(p.x-p.y,p.z)*1.8, thread=floor(cloth);
        float seen=1.-smoothstep(.14,.33,max(length(dFdx(cloth)),length(dFdy(cloth))));
        vec2 across=abs(fract(cloth)-.5);
        float over=mod(thread.x+thread.y,2.)<.5 ? across.x : across.y;
        paint*=1.+(.14*(grainAt(vec3(thread,1.))-.5)+.4*(.25-over))*(level ? 1. : .6)*seen;`,
        leather: `
        // Fine creases, which also break up the highlight.
        float crease=grain.x*.6+grain.y*.4-.5;
        paint*=1.+.12*crease*near;
        m.x+=.12*crease*near;`
    },
    // Speckled carpets keep each texel whole, since joining the specks makes streaks.
    speckled: ['01G46 01G96 02G49 03G70 04G15 06G17 07G70 08G99-100 08G102-103 12G18 12G21 12G27 12G30 12G40-41 '+
        '14G2 14G4 14G9 14G21 14G24 14G30 15G12-13 15G43 15G52 15G54 15G76-77 15G85 15G87 28G61-62 28G78 '+
        '36G62-63 50G46-47 50G52-53 50G76 01G9 01G65 04G47-48 06G10 12G90 12G94 15G14 15G81'],
    ground: {
        // Woven floors, and the mats of the gyms. Dark copies belong to unlit rooms.
        'fabric':'10G64-72 15G53 37G114 37G117 '+
            '01G40 01G46 01G96 01G113-114 02G49 03G70 04G15 06G17 06G74-76 07G70 08G30-37 08G80-87 08G99-100 08G102-103 '+
            '12G18 12G21 12G27 12G30 12G40-41 '+
            '01G9 01G65 04G47-48 06G10 10G10-18 10G6 10G61 12G90 12G94 15G14 15G81 '+
            '14G2-4 14G9 14G19 14G21-24 14G28 14G30 15G12-13 15G43 15G52 15G54 15G76-77 15G85 15G87 28G61-62 28G78 '+
            '36G40 36G62-63 37G111 37G115-116 37G118 37G133-137 50G46-48 50G51-53 50G76 '+
            // The curtains of the Temple.
            '36L79-87 36R69 36R71 36R73-75 36R77 36R79-83 '+
            // Seats, beds, clothes, tablecloths and the altar.
            '03F75-80 05F132-137 05F142-143 06F51-54 10F43-50 12F94 12F125-130 14F38-39 14F41 14F48-51 14F64-67 '+
            '14F77-78 14F83-86 14F100-101 14F110-111 15F40-43 15F102-103 15F117-118 15F135-138 15F147-148 15F187 '+
            '15F196-199 28F171-174 28F179-186 28F189-190 33F196-201 33F204-207 36F33 36F112-117 '+
            '50F103-105 50F113 50F126 '+
            // Carpeted stairs with thin stone edges, which a second material would dot.
            '37F39-40',
        'fabric 10:wood':'05F144-147 14F112-115 50F234',
        'fabric 10:wood 11:wood':'11F34 11F36',
        // The park's checked parasols, over wooden tables.
        'fabric 4:wood 5:wood 7:wood':'11F168-171',
        // Pool tables.
        'fabric 6:paint 12:paint 10:wood 11:wood 14:steel':'05F150-153 08F182-183 10F200-203',
        'fabric 6:paint 13:paint':'35F182-185',
        // Carpeted stairs between stone sides.
        'fabric 3:stone 4:stone 8:stone 15:stone':'01F100 01F102',
        'fabric 2:stone 3:stone 8:stone 15:stone':'36F118-123',
        'fabric 1:stone 4:stone 5:stone 7:stone 8:stone 15:stone':'01F103 01F105',
        'leather':'08F212-214 08F216-221 33F180 33F183-185',
        'leather 1:steel 14:steel':'07F56-57'
    }
};
