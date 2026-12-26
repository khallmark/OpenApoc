// Lawns, crops, hedges, trees, and the soil under them. See index.js.
// Bare earth has the finish of stone: dull, dry and gritty.
export default {
    finish: {foliage: [1,0,0,.08], leaf: [.42,.05,0,.12]},
    grain: {
        // Tufts, with single blades between them. The art already paints the flecks. A
        // tuft is wide enough to stay longer than near, until it is two pixels across.
        foliage: `
        at=mat3(p*.5,p*2.1,vec3(0.));
        shows=vec3(1.-smoothstep(1.,2.2,wide),near,0.);`
    },
    detail: {
        foliage: `
        paint*=1.+.24*(grain.x-.5)*shows.x+.24*(grain.y-.5)*near;`
    },
    inks: {foliage: '41-51 160-171'},
    ground: {
        // Lawns, turf, playing fields and flower beds, then hedges, bushes and trees.
        'foliage':'01F225-229 04F130 04F132 04F137 07F211-212 11F142 11F144 11F148-149 18F222 18F224 18F226 18F228-229 '+
            '11G38-39 28G65 35F154 35G73 50F95 '+
            '04G30 04G33 04G78 07G10-13 07G23 07G25 07G35-39 07G42-45 07G104-106 10G47-52 10G54 11G44-45 '+
            '12G102-106 15G2-5 15G8 18G1 18G3-4 28G59 28G63-64 35G76-79 51G22 51G25 51G38-40 51G106-109 52G107 52G109 '+
            '11F167 35F155-166 35F168-171 50F89-90 51F74-79 57F57-62',
        // Golf bunkers. Their sand shares its yellow with the lawn.
        'foliage 6:stone':'07G1-8 07G31-34',
        // Crops stand in a bed of earth.
        'foliage 3:stone 4:stone 7:stone 10:stone':'18G14-29',
        // Banks and hills, with earth on the cut sides.
        'foliage 1:stone 2:stone 3:stone 4:stone 5:stone 7:stone 10:stone 11:stone 15:stone':'07F159-174 07F178-185',
        'foliage 1:stone 2:stone 3:stone 5:stone 7:stone 11:stone 15:stone':'51F119-142',
        // Lawn that ends at a road.
        'foliage 1:stone 2:stone 3:stone 4:stone 15:stone':'28G11 28G17-18 28G22',
        // Bare earth, and earth that the grass has started to cover.
        'stone':'01F245-246 01F248 01F250 01L82-86 01R67-71 02F232 02F236 02F239 02F242 02L102-106 02R82-86 03F5-6 03F8-9 03L80-84 '+
            '03R59-63 04F54-55 04F59 04F170 04F208-211 04F213-215 04L82-86 04R67-71 05F44-45 05L77-81 05R66-70 06L100 06L104 06L138 '+
            '06L161-165 06R117-121 07F222 07F226 07G112 08F3-4 10G107 10G109 10L92-96 10R71-75 11F236-237 11F247-248 11G6 11G8 '+
            '11L74-78 11R59-63 12F195 12F197-198 12F201-202 12F227 12F238-240 12L101-105 12R77-81 14F142-143 14F145 14F151 14L72-76 '+
            '14R51-55 15F231-233 15G92 15L84-88 15R66-69 18F65-66 18G11 18L51-55 18R45-49 19F193 19F196 19F204 19G5-6 19L71-75 '+
            '19R56-60 20L66-70 20R51-55 21F148-149 21F151-153 21L79-83 21R61-65 22F233 22F237 22F246 22L78-82 22R61-65 23L80-84 '+
            '23R56-60 25F222 25L70-74 25R63-67 26F203 26L73-77 26R59-63 27L82-86 27R67-71 28G76-77 28G123 28G152 28G158 28G160 '+
            '28G178 28L104-108 28R84-88 30F252 30L75-79 30R59-63 32F212-213 32F224-226 32L56-60 32R47-51 33F245 33F247 33L52-56 '+
            '33R41-45 35F195-196 35F208-210 35L57-61 35R49-53 36F127 36F129 36F131-132 36L134-138 36R107-111 37F227-228 37L116-120 '+
            '37R97-101 50F209-210 50L79-83 50R57-61 '+
            '01F241-244 01F255 01G124-127 02F229-231 02F237-238 02F240-241 02G85-88 02L79 02R61 03F7 03G80-83 04F207 04F212 '+
            '04G82-85 05F84-86 05F160-161 05G57-60 05R46 06F194 06F196 06G103-106 07F223-225 07F227-229 07G98-101 08F6-8 08G105-108 '+
            '10F249-254 10G106 10G108 11F238-243 11G89-92 12F225 12F230-234 12G98-101 14F148-150 14F152-153 14G64-67 15F229-230 '+
            '15F234 15G91 15G93-94 18F61-64 18G112-115 19F198-203 19F205 19G79-82 20F249-254 20G62-65 21F150 21G49-52 22F240-245 '+
            '22G46 22G48-49 23F241-246 23G50-53 25F109-111 25F116-118 25G62-65 26F249-254 27F249-254 27G54-57 28G159 28G161 '+
            '30F247-251 30F255 30G56-59 32F215-220 32G62 32G65 33F248-253 33G134-137 35F198-203 35G72 35G74-75 36F130 36F133-135 '+
            '36G80-83 37G143-147 50F213-218 50G55-58 '+
            '18G9-10 18G12-13',
        'stone 4:foliage 8:foliage 9:foliage':'28G66 51G1-4 51G18-21 51G110-111 52G1-4 52G112-113 52G115 52G117 53G19 55G1-3 56G1-2'
    },
    city: {
        // Lawns and slopes over bare soil.
        'foliage 75-87:stone 123:stone 143-147:stone':'2-12 60-71 171 952',
        // Rough open ground: grass between bare earth and rock.
        'foliage 25-27:stone 56:stone 75-87:stone 107-123:stone 142-147:stone 191-195:stone':'169-170 172-176',
        // Woods, and parks with paths, a pond and a statue. Trunks are wood.
        'foliage 25-27:wood 86-87:wood':'98-109',
        'foliage 19-26:steel 86-87:wood 129-134:glaze 136-147:stone':'94-97 plants'
    }
};
