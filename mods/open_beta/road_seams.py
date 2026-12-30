"""Seal road, pavement and wall seams in Portland and Staunton."""
import math
import struct
from xml.etree import ElementTree as ET

from .recipes import digest

INDROADS_OVERLAY = 'modloader/GTA III Beta/Portland Final/City/files/collision-overlays/data/maps/indroads/indroads.col'
INDUSTSE_OVERLAY = ('modloader/GTA III Beta/Beta Liberty City/Portland View Hospital and Streets/'
                    'files/collision-overlays/data/maps/industse/industse.col')

ROAD = "modloader/GTA III Beta/Mixed Lighting/files/ind_customroad047.dff"
PARK_ROAD = "modloader/GTA III Beta/Mixed Lighting/files/ind_customroad005.dff"
SIDEWALK = "4ccab59e043a3f7817723e7e8c7b44b68c3c7a80e2eac33ea1cd6996b2841df7"

CAMPUS_SECTOR = 'data/maps/comroad/comroad.col'
CAMPUS_OVERLAY = 'modloader/shared/Campus South/files/collision-overlays/' + CAMPUS_SECTOR
CAMPUS_RECORD = 'ac5e90bcdb0d955ba6e6c7d185bda1114c13030919077d79d2b716614490bf29'


INPUTS = {
    CAMPUS_OVERLAY: 'c80786dfbd5859390621456c7092cd19ed8924346f1bb31fd2fa40290814f2d3',
    ROAD: SIDEWALK,
    PARK_ROAD: "ce2a65abd72af7131d869aa2f35e7e943c14b9a5654d5a26dce499dca6986574",
    INDROADS_OVERLAY: '36ecba68e50f90103ed2167306a68619f20003d980bac59289712b91b3afc366',
    INDUSTSE_OVERLAY: '481bdabdf2fef95768ebbcdffa5e3001276fe94ac3a4256f02479c9a0fe9ebd3',
}


def _extend_road(record, points, faces):
    # These verified COLL records have no spheres, lines or boxes.
    vertices = struct.unpack_from('<I', record, 84)[0]
    end = 88 + vertices * 12
    triangles = struct.unpack_from('<I', record, end)[0]
    struct.pack_into('<I', record, 84, vertices + len(points))
    struct.pack_into('<I', record, end, triangles + len(faces))
    record[end:end] = b''.join(struct.pack('<3f', *point) for point in points)
    record.extend(b''.join(struct.pack('<4I', *face) for face in faces))
    struct.pack_into('<I', record, 4, len(record) - 8)
    return record


def close_road_seams(data, classic):
    if (digest(data) != INPUTS[INDROADS_OVERLAY]
            or digest(classic) != 'd71ff04083166f97aea1156026f65af64918bcf19b6c8fc94c9c9646fe94070c'):
        raise ValueError('Unexpected Portland road collision provider')
    # Split the outer edge of the Harwood sidewalk at the bend in ind_land039.
    # Preserve material 2 and the existing curb. Leave a small overlap for the
    # engine's compressed coordinates on the two independently placed meshes.
    harwood = bytearray(classic[41172:41172 + 432])
    struct.pack_into('<4I', harwood, 88 + 15 * 12 + 4 + 6 * 16, 10, 0, 15, 2)
    _extend_road(harwood, [(-19.185, -10.058, -.087)], [(15, 0, 11, 2)])
    # The road crossing 114/115 follows a bend omitted from the collision.
    # The opposite sidewalk beside ind_land026 also stops short at two points.
    callahan = bytearray(classic[124568:124568 + 3860])
    _extend_road(callahan,
                 [(-51.347, 31.188, -2.60317),
                  (11.145, -11.472, -2.44687), (19.832, -11.543, -1.47953)],
                 [(1, 102, 6, 1), (38, 103, 33, 1), (33, 103, 104, 1), (33, 104, 92, 1)])
    return data + harwood + callahan


def close_embankment(data):
    if digest(data) != INPUTS[INDUSTSE_OVERLAY]:
        raise ValueError('Unexpected Portland View collision provider')
    # Move only the y coordinate of ind_land157 vertex 3 to the visible
    # corner touching ind_land158. Both copies of the slope use this vertex.
    result = bytearray(data)
    struct.pack_into('<f', result, 32168 + 148, -68.934)
    return remove_invisible_sawdust(remove_invisible_dirt(bytes(result)))


def remove_invisible_dirt(data):
    # Runs after close_embankment. The stock ind_land098 collision still
    # contains five dirt faces absent from the Beta hillside beside road 1122.
    if digest(data) != '5d456525a6a6ab02ddce0cb9a6e348c99c3a8479c7ce6a205a4b45f5e3613d22':
        raise ValueError('Unexpected Portland View embankment collision')
    start = 86976
    record = bytearray(data[start:start + 18048])
    # Vertices 476..482 are exclusively referenced by the final five faces.
    struct.pack_into('<I', record, 4, 17876)
    struct.pack_into('<I', record, 84, 476)
    struct.pack_into('<I', record, 5884, 755)
    del record[17968:]
    del record[88 + 476 * 12:5884]
    return data[:start] + record + data[start + 18048:]


def remove_invisible_sawdust(data):
    # After the hillside fix. Beta's ind_land156 retains the ground but omits
    # all three sawdust piles. Their vertices and faces precede the floor.
    if digest(data) != 'b4be23d3f17fd748f60d09b7451fef29fe954274a8339076f99a72c60e313ada':
        raise ValueError('Unexpected Portland View hillside collision')
    start = 36672
    record = bytearray(data[start:start + 9212])
    floor = [(a - 123, b - 123, c - 123, surface)
             for a, b, c, surface in struct.iter_unpack('<4I', record[6188:])]
    record[88:] = record[88 + 123 * 12:3112] + struct.pack('<I', len(floor))
    record.extend(b''.join(struct.pack('<4I', *face) for face in floor))
    struct.pack_into('<I', record, 4, len(record) - 8)
    struct.pack_into('<I', record, 84, 129)
    return data[:start] + record + data[start + 9212:]


SECTOR = "models/coll/generic.col"
OVERLAY = "modloader/GTA III Beta/Bedford Avenue E3/files/collision-overlays/" + SECTOR
OUTPUT = "9e190940112487f6f991f99fd068e6e81921c1e54bdf9490aa5e0e339352b9f8"
CURVE_SHA = "11d2592f5602cb9ab1782db306681109a513fb4e59c62cd6390d2bdb61dc20cf"
JUNCTION_SHA = "1d8fd1f0d8b47bab3bf2493291e55b411a7b4f3392e108c05ecbafd0e0973df2"


def curve(sector):
    record = sector[54864:54864+596]
    if digest(record) != "22c0880effdab41fdd21a8d1649f7c8b54a906030629c5b4b28d2442f6aa806e":
        raise ValueError("Unexpected rd_Road2B50s collision")
    # Two long triangles cut across the inner bend and stop short of the
    # outer pavement. Split the tarmac at the existing curb bases 6 and 7.
    # Preserve all 18 vertices, the 16 curb faces and the surface types.
    tarmac = struct.pack("<16I", 7, 1, 0, 1, 7, 0, 6, 1, 3, 7, 6, 1, 3, 6, 2, 1)
    out = bytearray(record[:308] + tarmac + record[340:])
    struct.pack_into("<I", out, 4, len(out) - 8)
    struct.pack_into("<I", out, 304, 20)
    if digest(out) != CURVE_SHA:
        raise ValueError("Unexpected south curve repair")
    return bytes(out)


def generic_roads(sector):
    record = bytearray(sector[49392:49392 + 944])
    if digest(record) != JUNCTION_SHA:
        raise ValueError("Unexpected rd_TJunction22 collision")
    # Two corners of the shared T-junction tarmac stop 3 cm short of
    # the curb. Match its exact coordinates in all thirteen placements.
    struct.pack_into("<2f", record, 88, -15, 10)
    struct.pack_into("<2f", record, 100, -15, -15)
    struct.pack_into("<f", record, 128, -15)
    out = curve(sector) + record
    if digest(out) != OUTPUT:
        raise ValueError("Unexpected generic road repairs")
    return out


def park_road(data):
    if digest(data) != INPUTS[PARK_ROAD]:
        raise ValueError("Unexpected Portland park road")
    # Join both sidewalks, curbs and the road to ind_customroad006.
    # Their origins differ by 32.5 m. The old seam exposed 2 mm of sky.
    out = bytearray(data)
    for i in (*range(4), *range(24, 32), *range(72, 75)):
        struct.pack_into("<f", out, 2161 + 12*i, 19.999000549316406 - 32.5)
    return bytes(out)


def sidewalk(data):
    if digest(data) != SIDEWALK:
        raise ValueError("Unexpected Harwood tunnel mesh")
    out = bytearray(data)
    # Pairs of the inside curb and the wall-side edge, including UV splits.
    # Extend along the existing slope. The wall also starts up to 1.2 mm
    # above the sidewalk, so let the last few millimetres meet its face.
    for inner, *edge in ((5, 7, 346), (15, 18, 19), (28, 30, 31), (40, 42, 43),
                         (52, 53), (62, 64, 65), (76, 82, 83), (92, 94, 95),
                         (104, 105), (114, 116, 117), (126, 128, 129),
                         (143, 145, 146), (149, 151, 152), (155, 156)):
        a = struct.unpack_from("<3f", data, 6483 + 12 * inner)
        b = struct.unpack_from("<3f", data, 6483 + 12 * edge[0])
        distance = math.hypot(b[0] - a[0], b[1] - a[1])
        x, y, z = (v + .04 * (v - u) / distance for u, v in zip(a, b))
        for index in edge:
            struct.pack_into("<3f", out, 6483 + 12 * index, x, y, z + .009)
    return bytes(out)


WALL = "modloader/GTA III Beta/Mixed Lighting/files/indncoast6.dff"

WALL_HEIGHTS = tuple(3177 + 12 * i + 8 for i in (121, 125, 131, 132, 139, 143, 149))
WALL_STOCK = "d95fc8333e7c99e2ab29066d8426e631fc036bdd61cc1c64c1f662b8bd766dbb"
WALL_START = 147542016
WALL_SHA = "226b572e49c629857a7a945b04085aa54b35496c92161e456094d46ffb871dcb"


def seawall6(data):
    if digest(data) != WALL_STOCK:
        raise ValueError("Unexpected Harwood seawall")
    out = bytearray(data)
    # The long wall segment skips the bend in the road at x=916.7,
    # leaving its base up to 9 cm above the curb. Extend it below the
    # pavement, keeping the top edge, textures and collision unchanged.
    for offset, depth in zip(WALL_HEIGHTS, (.015, .015, .12, .12, .12, .015, .015)):
        z, = struct.unpack_from("<f", data, offset)
        struct.pack_into("<f", out, offset, z - depth)
    return bytes(out)


def add_seawall(recipes, dest, save):
    """Rebuild the wall locally from the player's IMG and seven edited heights."""
    key = "models/gta3.img"
    stock = recipes.source(key)[WALL_START:WALL_START + 8192]
    data = seawall6(stock)
    if digest(data) != WALL_SHA or any(f.get("path") == WALL for f in recipes.xml.findall("file")):
        raise ValueError("Unexpected Harwood seawall recipe")
    node = ET.SubElement(recipes.xml, "file", path=WALL, sha=WALL_SHA, size=str(len(data)))
    last = 0
    for pos in WALL_HEIGHTS:
        ET.SubElement(node, "copy", source=key, start=str(WALL_START + last), size=str(pos - last))
        recipes.literal_part(node, data[pos:pos+4])
        last = pos + 4
    ET.SubElement(node, "copy", source=key, start=str(WALL_START + last), size=str(len(data) - last))
    recipes.publish(node, dest, save)


CAMPUS_PREVIOUS = "6fa443972d8be191d73eae85a43521f6087a704c8c044ee8924a47fea9737014"


def close_campus_seam(data, classic):
    # The Campus South overlay already supplies com_cust_roads20. Append
    # only com_cust_roads29 so unrelated roads keep their current providers.
    record = bytearray(classic[38816:38816 + 1716])
    if digest(data) != INPUTS[CAMPUS_OVERLAY] or digest(record) != CAMPUS_RECORD:
        raise ValueError('Unexpected Staunton campus collision provider')
    # Split the long asphalt triangle at the existing curb base, vertex 22.
    # This leaves the original curb, material 1 and all 46 vertices in place.
    record[676:692] = struct.pack('<8I', 4, 22, 2, 1, 22, 1, 2, 1)
    struct.pack_into('<I', record, 4, len(record) - 8)
    struct.pack_into('<I', record, 640, 68)
    return finish_campus(data + record)


def finish_campus(data):
    if digest(data) != CAMPUS_PREVIOUS:
        raise ValueError('Unexpected Campus South road overlay')
    start = 3032
    record = bytearray(data[start:start + 1732])
    # Mirror the curb bases at the outer sidewalk edge, preserving the
    # five-unit width and height of each section of com_cust_roads29.
    points = bytearray()
    for vertex in (25, 23):
        x, y, z = struct.unpack_from('<3f', record, 88 + vertex * 12)
        points.extend(struct.pack('<3f', x, y + 5, z))
    faces = 88 + 46 * 12 + 4
    struct.pack_into('<4I', record, faces + 28 * 16, 47, 23, 25, 5)
    struct.pack_into('<4I', record, faces + 37 * 16, 29, 46, 25, 5)
    record.extend(struct.pack('<8I', 46, 47, 25, 5, 47, 20, 23, 5))
    struct.pack_into('<I', record, 84, 48)
    struct.pack_into('<I', record, faces - 4, 70)
    record[faces - 4:faces - 4] = points
    struct.pack_into('<I', record, 4, len(record) - 8)
    return data[:start] + record + data[start + 1732:]
