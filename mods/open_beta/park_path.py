"""Connect the Portland court path to the sidewalk and fit both lawns."""
import struct

from . import callahan, park, park_edges
from .recipes import digest

# These inputs include the earlier hedge, seat and diner fixes.
INPUTS = {
    callahan.STREETS: "ab3279e3506e339badfd578e9485a2cca635a106fc3033084eb85cec3a31c868",
    **{name: park_edges.OUTPUTS[name] for name in
       (park_edges.HEDGE, park_edges.CANOPY, park_edges.STREETS, park_edges.CHINATOWN)},
}
OUTPUTS = {
    callahan.STREETS: "905d5fab096f07797d6071996e1c6a4495256e55ba3f3dad3d359ae2f6ed0775",
    park_edges.HEDGE: "6285bbf469f69313fcad80daf8d87f9fc3696bfd2011768a563b7096f3cc458b",
    park_edges.CANOPY: "bec5ff7a7f9fb035a7bf47bf72706ca70179b549df8dc116f124d9fc6d48c072",
    park_edges.STREETS: "945773ad571345bd2c2f97eefb97ec6e2a3db71f2ac66089d842754610f15fad",
    park_edges.CHINATOWN: "eefda67769558d7cb0500a9f7f1662b8b73283129191ad7efc935b282d2c28e5",
}


def _bend(vertices, faces):
    # The last eight triangles of the lawn follow the pedestrian route.
    # Split the path UVs from the grass. Each half mirrors the existing
    # dirt texture about the centre, with three repeats between bends.
    path = faces[0][233:]
    del faces[0][233:]
    uv = {"A": (4.999, 0), "B": (1.999, 0), "C": (1.999, .999), "D": (4.999, .999)}
    pattern = ("ABC", "ACD", "BCD", "DAB", "CAB", "CDA", "DAB", "BCD")
    # Stitch the existing approach at the cut, including its prelighting.
    join = {212: 380, 376: 379, 312: 460}
    split = {}
    for tri, keys in zip(path, pattern, strict=True):
        indices = []
        for i, key in zip(tri, keys):
            if (i, key) not in split:
                split[i, key] = len(vertices)
                pos = vertices[i][0]
                color = vertices[join.get(i, i)][2]
                vertices.append((pos, uv[key], color))
            indices.append(split[i, key])
        faces[1].append(tuple(indices))

    # Continue the lawn lighting onto the grassy fringe of the dirt
    # texture along the entire path. Leave the dirt centre in shade.
    lawn = {vertices[i][0]: vertices[i][2] for tri in faces[0] for i in tri}
    for i in {i for tri in faces[1] for i in tri}:
        pos, tex, light = vertices[i]
        # Keep the bilinear filter away from the opposite edge of the
        # wrapping texture. Otherwise pale dirt bleeds into the grass.
        u, v = tex
        if pos in lawn:
            r, g, b, a = lawn[pos]
            light = (r*9//10, g*9//10, b*3//4, a)
        vertices[i] = pos, (u, max(.022, min(.978, v))), light


def _opening(vertices, faces):
    # Only the first two hedge sections cross the old exit. Keep an
    # opening a little wider than the path, with a closed end each side.
    del faces[4][:24]
    west, east = vertices[370][0][0]-.15, vertices[2][0][0]+.15
    for x0, x1, corners in ((vertices[667][0][0], west, (666, 615, 623, 669, 667, 616, 624, 670)),
                            (east, 14.51, (615, 634, 637, 623, 616, 635, 638, 624))):
        # Finish against the adjacent shrubs, stopping short of the rail.
        # Preserve the canopy variant's shading at the top and the root.
        for quad in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)):
            start = len(vertices)
            width = (x1-x0)/2.77 if quad[0] in (0, 2, 4) else 1
            for i, uv in zip(quad, ((0, 1), (width, 1), (width, 0), (0, 0))):
                (_, y, z), _, light = vertices[corners[i]]
                x = x0 if i in (0, 3, 4, 7) else x1
                vertices.append(((x, y, z), uv, light))
            faces[4].extend(((start, start+1, start+2), (start, start+2, start+3)))


def _north(vertices, faces):
    # Bring both UV copies of the sidewalk edge up to the exact pavement
    # coordinates in park-local space. The old gap was just over 1 mm.
    for i in (1, 2, 5, 6, 9, 10, 370, 375):
        (x, _, _), uv, light = vertices[i]
        vertices[i] = (x, 39.72302246, -2.16340065), uv, light
    _bend(vertices, faces)
    _opening(vertices, faces)
    # The continuous lawn below the raised strip already meets the court.
    # Remove the return on the hedge base and its double-sided grass fins.
    faces[5].clear()
    faces[2] = [t for i, t in enumerate(faces[2]) if i not in (0, 1, 21, 22, 41, 42, 66, 67)]
    faces[2].extend(((467, 469, 552), (552, 554, 467)))


def _corner(data):
    """Trim the matching raised strip from the ind_land105 COLL record."""
    if digest(data) != "97427eaf8bc0795bca3b41e3a16de8d8f60ab0a06cc3a2be7e7f4e86dfc2ce87":
        raise ValueError("Unexpected Portland park collision")
    start = len(data)-376*16
    faces = [t for n, t in enumerate(struct.iter_unpack("<4I", data[start:]))
             if n not in (302, 303, 323, 324, 343, 344, 368, 369)]
    # COLL uses the opposite winding. Keep the existing hedge surface.
    faces.extend(((195, 208, 197, 25), (208, 195, 219, 25)))
    out = bytearray(data[:start])
    # Keep the lawn touching the sidewalk even when the two collision
    # models are independently compressed to 1/128 m in local space.
    for i in (1, 3, 5, 7, 137, 153):
        struct.pack_into("<f", out, 200 + 12*i + 4, 39.734375)
    struct.pack_into("<I", out, start-4, len(faces))
    for t in faces:
        out += struct.pack("<4I", *t)
    struct.pack_into("<I", out, 4, len(out)-8)
    return bytes(out)


def _lawn(classic):
    # One Classic ind_land110 record. Retain all eight boxes and the bounds.
    record = bytearray(classic[39592:43564])
    if digest(record) != "fccd223cfb29fa223037dbec824038dc97a1aa869edde0f2ac8b8881758d197a":
        raise ValueError("Unexpected Portland south lawn")
    points = 312
    floor = -1.650055
    # Match render vertex 76. The old point was 58 cm too high and left
    # a triangular gap by the fence. Overlap the adjoining lot slightly
    # along the fence, allowing for independently compressed coordinates.
    struct.pack_into("<3f", record, points + 12*10, -32.22136, 24.905, floor)
    for i, y in ((0, 24.91), (11, 24.905), (12, 24.9), (13, 24.9)):
        struct.pack_into("<f", record, points + 12*i + 4, y)

    # At the other seat the bank continued across the flat. Split edge
    # 14-7 at render vertex 35 and stop the bank there. Preserve grass
    # surface 2 and the clockwise Classic COLL winding.
    end = points + 98*12
    struct.pack_into("<I", record, points - 4, 99)
    record[end:end] = struct.pack("<3f", -42.77336, 19.692825, floor)
    struct.pack_into("<I", record, end + 12, 156)
    faces = end + 16
    struct.pack_into("<4I", record, faces + 11*16, 86, 98, 14, 2)
    struct.pack_into("<4I", record, faces + 12*16, 98, 86, 12, 2)
    record.extend(struct.pack("<4I", 7, 98, 12, 2))
    struct.pack_into("<I", record, 4, len(record) - 8)
    return record


def repair(name, data, source):
    if digest(data) != INPUTS[name]:
        raise ValueError("Unexpected Portland path input " + name)
    if name == callahan.STREETS:
        classic = source("data/maps/industsw/industsw.col")
        return data[:5368] + _corner(data[5368:14408]) + data[14408:] + _lawn(classic)
    if name in (park_edges.HEDGE, park_edges.CANOPY):
        return park.edit_mesh(data, 7, _north)
    # Keep the south-facing seats where they are and raise the feet
    # onto the same ground level as the matching seats along the path.
    result = data
    for x in (b"925.839", b"933.426"):
        start = b"1398, parkbench1, " + x + b", -909.285, "
        result = result.replace(start + b"14.3134,", start + b"14.3376,")
    return result
