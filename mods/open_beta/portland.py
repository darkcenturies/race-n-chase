"""Repair missing surfaces in the staged Open Beta map."""
import math
import struct

from . import added_roofs, callahan, hospital_roofs, park, park_edges, park_path, road_seams, stair_details
from .recipes import digest

HARWOOD = 'modloader/GTA III Beta/Portland Final/City/files/ind_land054.dff'
TERRAIN = '3437247f4f9e3abbe6112fe5fdf99ded1e7c275f2e7366b33eae59d26dcc9311'
CLASSIC = '1c230e38f491054bf91e80d8458326523e61ae22c3adfe02954a67e247924fa2'
COURT = callahan.CITY + "basketballcourt.dff"
COURT_INPUT = "4afb3ea896b4aa85a4e477a233c3379cceaf1e59c01e20d4c56383cf9d905d7d"


def court_bank(data):
    """Close the exposed east bank where the Beta court omits the mural."""
    if digest(data) != COURT_INPUT:
        raise ValueError("Unexpected Portland basketball court")
    clump = callahan.get(data, 16)
    gl = callahan.get(clump, 26)
    geo = callahan.get(gl, 15)
    geom = callahan.get(geo, 1)
    flags, nt, nv, morphs = struct.unpack_from("<4I", geom)
    uv, faces = 28 + 4*nv, 28 + 12*nv
    bounds = faces + 8*nt

    # ind_land105 vertices 234, 231 and 227 in court-local space. Both
    # lighting variants share the crest. Follow the six existing collision
    # triangles, reusing every vertex along the court's grass edge.
    crest = ((25.265259, 3.711914, .2004223),
             (25.259277, -1.347046, 1.0884218),
             (25.236267, -4.437073, .7214222))
    a, b, c = range(nv, nv+3)
    bank = ((80, 112, a), (a, 81, 80), (c, 59, 61),
            (c, b, 59), (112, 59, a), (59, b, a))
    # Continue Grass_128HV at one repeat per three metres up the slope.
    light = geom[28+4*80:28+4*81] * len(crest)
    tex = b"".join(struct.pack("<2f", 319.055 + (z+1.348)/3, (y-846.433)/3)
                   for x, y, z in crest)
    triangles = b"".join(struct.pack("<4H", j, i, 1, k) for i, j, k in bank)
    points = b"".join(struct.pack("<3f", *p) for p in crest)
    header = struct.pack("<4I", flags, nt+len(bank), nv+len(crest), morphs)
    new = (header + geom[16:uv] + light + geom[uv:faces] + tex +
           geom[faces:bounds] + triangles + geom[bounds:] + points)

    # The renderer uses the parallel BinMesh index list grouped by material.
    bins = callahan.get(geo, 3, 0x50e)
    mode, groups, total = struct.unpack_from("<3I", bins)
    indices = b"".join(struct.pack("<3I", *face) for face in bank)
    out = bytearray(struct.pack("<3I", mode, groups, total+3*len(bank)))
    p = 12
    for _ in range(groups):
        count, slot = struct.unpack_from("<2I", bins, p)
        p += 8
        extra = indices if slot == 1 else b""
        out += struct.pack("<2I", count+len(extra)//4, slot)
        out += bins[p:p+4*count] + extra
        p += 4*count
    ext = added_roofs._replace(callahan.get(geo, 3), {0x50e: out})
    result = added_roofs._replace(geo, {1: new, 3: ext})
    rebuilt = added_roofs._replace(gl, {15: result})
    return added_roofs._replace(data, {16: added_roofs._replace(clump, {26: rebuilt})})


def verge(data, classic_img):
    # These are reviewed offsets in the two supported PC clumps. Preserve the
    # FulGer landfill, its pre-lighting and the rest of the original BinMesh.
    stock = classic_img[144486400:144486400 + 52160]
    if digest(data) != TERRAIN or digest(stock) != CLASSIC:
        raise ValueError('Unexpected Harwood terrain or Classic PC source')
    out = bytearray(data)
    rgba, uv, faces, xyz, normals = (bytearray() for _ in range(5))
    batches = {0: bytearray(), 4: bytearray()}
    # Match the high lip of the bank to the collision. The two split UVs at
    # the middle corner stay separate. Vertex 363 also belongs to the next face.
    for i, j in ((359, 1), (360, 7), (362, 6)):
        src = 24264 + 12*j
        out[22128 + 12*i:22140 + 12*i] = stock[src:src+12]
    # The four triangles below the lip connect it to the actual edge of the
    # road. Keep the donor materials, UVs and vertex colours at these seams.
    for face in (786, 787, 845, 846):
        b, a, material, c = struct.unpack_from('<4H', stock, 17464 + face*8)
        index = 1277 + len(xyz)//12
        faces.extend(struct.pack('<4H', index+1, index, material, index+2))
        batches[material].extend(struct.pack('<3I', index, index+1, index+2))
        for j in (a, b, c):
            rgba.extend(stock[1000 + j*4:1004 + j*4])
            uv.extend(stock[6488 + j*8:6496 + j*8])
            xyz.extend(stock[24264 + j*12:24276 + j*12])
        x, y, z, p, q, r, u, v, w = struct.unpack_from('<9f', xyz, len(xyz)-36)
        p, q, r, u, v, w = p-x, q-y, r-z, u-x, v-y, w-z
        n = q*w-r*v, r*u-p*w, p*v-q*u
        normals.extend(struct.pack('<3f', *(t/math.hypot(*n) for t in n))*3)
    # Expand the bounding sphere to include the new lip.
    struct.pack_into('<f', out, 22116, 110.0)
    struct.pack_into('<II', out, 308, 810, 1289)
    # These are unstripped material groups. Insert from the end so offsets in
    # the original geometry and its child chunks remain valid during editing.
    struct.pack_into('<I', out, 53736, 2430)
    pos, inserts = 53740, []
    for _ in range(6):
        count, material = struct.unpack_from('<2I', out, pos)
        extra = batches.get(material, b'')
        struct.pack_into('<I', out, pos, count + len(extra)//4)
        pos += 8 + count*4
        inserts.append((pos, extra))
    for pos, more in ((0, 512), (252, 512), (280, 512), (292, 464), (53704, 48), (53716, 48)):
        size = struct.unpack_from('<I', out, pos+4)[0]
        struct.pack_into('<I', out, pos+4, size+more)
    inserts = [(5440, rgba), (15656, uv), (22104, faces), (37452, xyz), (52776, normals)] + inserts
    for pos, extra in reversed(inserts):
        out[pos:pos] = extra
    return bytes(out)


HEPBURN = 'modloader/GTA III Beta/Portland Final/Hepburn/files/data/maps/industnw/industnw.col'
HEPBURN_OVERLAY = ('modloader/GTA III Beta/Beta Liberty City/Hepburn Heights and Red Light District/'
                   'files/collision-overlays/data/maps/industnw/industnw.col')
COLLISION = {
    HEPBURN: (0, 'f72160ed5e8c9e8956f4f986219ce6269e74283f14f5e598fd5c0eb0209da4bf'),
    HEPBURN_OVERLAY: (154828, 'f9fa3c8698b2dd1dc319e997159993a00c2861a500f6ea66a1ac5f36ce308b7c'),
}


def close_pavement(name, data):
    start, expected = COLLISION[name]
    if digest(data) != expected:
        raise ValueError('Unexpected Hepburn collision provider')
    # Both providers contain the same ind_land101 record. Only add the corner
    # at (900.772, -138.823, 3.9328), where roads 046 and 1a10 meet.
    record = bytearray(data[start:start+5952])
    struct.pack_into('<I', record, 4, 5988)  # COLL length excludes its 8-byte header
    struct.pack_into('<f', record, 32, 68.4)
    struct.pack_into('<f', record, 64, 62.785)
    struct.pack_into('<I', record, 84, 152)
    struct.pack_into('<I', record, 1900, 255)
    record[1900:1900] = struct.pack('<3f', 27.470, 62.784, .17903)
    # Reverse the visible winding for classic COLL, retaining surface 0.
    record.extend(struct.pack('<8I', 151, 40, 39, 0, 151, 94, 40, 0))
    return data[:start] + record + data[start+5952:]


WATER = "modloader/GTA III Beta/Beta Water/files/data/"
TEXT = WATER + "water.dat"
GRID = WATER + "waterpro.dat"
SHORE = {
    TEXT: "06637cf5a8bc47a2937a750bd2efb97628dee31dd865a12689eb5f95f190e16c",
    GRID: "01f6ed8780ed636b81064d899f36d66347d41e3503242cd2cc84cdd578dc4a26",
}


def seawall(name, data, source):
    if digest(data) != SHORE[name]:
        raise ValueError("Unexpected Harwood water map")
    stock = source("data/waterpro.dat")
    if digest(stock) != "4db7620ed9b012ca0472e593dc7580b3d34c41efddddb8989e34574783d2095c":
        raise ValueError("Unexpected Classic water map")
    # Keep Beta's eight rectangles. Add the four steps along the north
    # seawall and just the exposed end of the east inlet. Both maps use
    # sea level zero. The east coast south of this inlet is unchanged.
    indices = {6: 8, 7: 9, 8: 10, 9: 11, 5: 12, 11: 13}
    rectangles = bytearray(stock[196+16*6:196+16*10])
    for i, low, high in ((5, 20, 91), (11, 0, 20)):
        left, top, right, bottom = struct.unpack_from("<4f", stock, 196+16*i)
        rectangles.extend(struct.pack("<4f", left, min(top, high), right, max(bottom, low)))
    if name == TEXT:
        extra = bytearray()
        for left, top, right, bottom in struct.iter_unpack("<4f", rectangles):
            extra += ("0.0,\t\t%.3f,\t%.3f,\t%.3f,\t%.3f\r\n" %
                      (left, bottom, right, top)).encode("ascii")
        return data.replace(b"* ;end of file", extra+b"* ;end of file")
    out = bytearray(data)
    struct.pack_into("<I", out, 0, 14)
    out[196+16*8:196+16*14] = rectangles
    # The renderer switches grids with distance. Only fill dry cells in
    # these inlets, keeping every existing water level and index intact.
    for start, count, expected in ((964, 64, 9), (5060, 128, 33)):
        changed = 0
        for offset in range(start, start+count*count):
            if data[offset] == 128 and stock[offset] in indices:
                out[offset] = indices[stock[offset]]
                changed += 1
        if changed != expected:
            raise ValueError("Unexpected Harwood water footprint")
    return bytes(out)


OUTPUTS = {
    COURT: "079591cea51f32a905462dd68b507d030d5d7128c66a1174dcd511e9a7a76885",
    park_edges.PARK: park_edges.OUTPUTS[park_edges.PARK],
    **park_path.OUTPUTS,
    **added_roofs.OUTPUTS,
    **added_roofs.TOWER_OUTPUTS,
    **hospital_roofs.OUTPUTS,
    **stair_details.OUTPUTS,
    road_seams.CAMPUS_OVERLAY: "04ffd67b6a765466d11a129d7c33d6412664971d689b1faa6b20dffdf961bf94",
    road_seams.ROAD: "c10fad55c978a0b98e3c513711d4bcf9ba981dc7119029aa15fec446894e07ee",
    road_seams.PARK_ROAD: "7681541f2623104a63a835ba61c65283363b9700428b17723fe201511089e0e7",
    road_seams.INDROADS_OVERLAY: "a9ec78603e16be4173fd5be140315b06ce937472aa959da29bb08555972b1821",
    road_seams.INDUSTSE_OVERLAY: "f906a630a25cfa237a5dd159218fb77bf878c12e0eecf45da6e4bb295a68d5ad",
    TEXT: "35b697217c0168e2d1f3315a0df88652baec50aca8170a032fbd8ccad5884a75",
    GRID: "6f80dd9bf49a975dbab76d4dbef4be3010909d810bc3ae0e367c1e7135517065",
    callahan.CITY + "dinerind02.dff": "3162c5ac6850bb548d47762bd04a5ed4473430ac27f9be4a1341a9f6c9b0e7f9",
    callahan.CITY + "loderind02.dff": "ddd7fb600331eb45c071aa7452b3792a2d8cd9574934ce34786a9b4ac1e573d5",
    HARWOOD: 'd3fd9044434e37fab94d69789aa6faa259b8b3c212e47c3aa6ec05aae0ba2ea8',
    HEPBURN: '506e42958269fe3c7e8340ee0b34cc25f909328b0b8411073e33fcaeff2be6a0',
    HEPBURN_OVERLAY: '3d3434942d6403b61b11650188b1c9f77006a639546019a6301f8c071d3280e0',
}


def repair(name, data, source):
    if name == COURT:
        # A previous in-place update may already have sealed the east bank.
        result = park.finish(court_bank(data) if digest(data) == COURT_INPUT else data)
    elif name in park_path.INPUTS:
        # A fresh build needs the earlier repairs. In-place updates can
        # already contain the corrected hedge, seats and diner collision.
        if digest(data) != park_path.INPUTS[name]:
            previous = callahan if name == callahan.STREETS else park_edges
            data = previous.repair(name, data, source)
        result = park_path.repair(name, data, source)
    elif name == park_edges.PARK:
        result = park_edges.repair(name, data, source)
    elif name in added_roofs.TOWER_INPUTS:
        result = added_roofs.tower(name, data, source)
    elif name in added_roofs.INPUTS:
        result = added_roofs.repair(name, data, source)
    elif name in hospital_roofs.INPUTS:
        result = hospital_roofs.repair(name, data, source)
    elif name in stair_details.INPUTS:
        result = stair_details.repair(name, data, source)
    elif name == HARWOOD:
        result = verge(data, source("models/gta3.img"))
    elif name in COLLISION:
        result = close_pavement(name, data)
    elif name == road_seams.INDROADS_OVERLAY:
        result = road_seams.close_road_seams(data, source("data/maps/indroads/indroads.col"))
    elif name == road_seams.INDUSTSE_OVERLAY:
        result = road_seams.close_embankment(data)
    elif name == road_seams.ROAD:
        result = road_seams.sidewalk(data)
    elif name == road_seams.PARK_ROAD:
        result = road_seams.park_road(data)
    elif name == road_seams.CAMPUS_OVERLAY:
        result = road_seams.close_campus_seam(data, source(road_seams.CAMPUS_SECTOR))
    elif name in SHORE:
        result = seawall(name, data, source)
    else:
        result = callahan.repair(name, data, source)
    if digest(result) != OUTPUTS[name]:
        raise ValueError("Unexpected map repair " + name)
    return result


def restore(root, layout, source):
    """Run after Chinatown so both edits to the southwest sector survive."""
    files = {f.get("path"): f for f in layout.findall("file")}
    for name, expected in OUTPUTS.items():
        row = files[name]
        path = root / row.get("src")
        data = path.read_bytes()
        if digest(data) != row.get("sha"):
            raise ValueError("Modified map staging input " + name)
        path.write_bytes(repair(name, data, source))
        row.set("sha", expected)
