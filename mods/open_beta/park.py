"""Restore Portland's two courts using the surfaces already in basketballcrt.txd."""
from collections import Counter
import math
import struct

from .added_roofs import _replace
from .callahan import get
from .park_edges import CREST
from .recipes import digest

BANKED = "a06c47a8fe08a738f1dadc35703feb9c3b1be48548493bcefce92eed18f3545f"
TURF, CONCRETE, STRIPE, CIRCLE, METAL, BOARD, NET, BACK = range(1, 9)


def _turf(vertices):
    # Match the adjoining ind_land105 vertices in court-local space,
    # including duplicate positions at the asphalt texture seams.
    for ids, pos in (
            ((252,), (-25.152771, 6.89691162, -1.20657825)),
            ((18, 20, 108, 254), (-19.74273682, -3.59405518, -1.20657825)),
            ((105, 110), (-19.66876221, -11.49108887, -1.20657825)),
            ((34,), (-20.35974121, -17.93707275, -1.20657825)),
            ((35, 44), (-18.83477783, -17.7611084, -1.20657825)),
            ((38, 111), (16.51226807, -18.05310059, -1.20657825)),
            ((31,), (-1.84075928, -17.61505127, -1.20157719)),
            ((36,), (22.16021729, -18.25909424, -1.20657825)),
            ((40, 42), (-3.73272705, -17.63006592, -1.19257832)),
            ((39, 46), (-10.62176514, -17.7611084, -1.19957829)),
            ((115,), (25.14727783, 17.58990479, -1.20657825)),
            ((81, 114), (25.14727783, 10.64794922, -1.3485775)),
            ((61, 119), (25.14727783, -11.1640625, -1.3485775)),
            ((118,), (25.14727783, -16.46606445, -1.3485775))):
        for i in ids:
            vertices[i] = (pos, *vertices[i][1:])

    # Continue the west lawn behind the sideline bench. Shade the foot of
    # the east bank under the tracks, blending up into the sunlit crest.
    for i, uv, rgb in ((251, (3.200, 1.672), (55, 72, 126)),
                       (252, (2.746, 2.782), (54, 71, 125)),
                       (253, (3.417, 3.069), (63, 80, 134)),
                       (254, (3.999, 6.042), (83, 100, 154))):
        vertices[i] = vertices[i][0], uv, (*rgb, 255)
    for i, rgb in zip((81, 591, 592, 593, 61), ((90, 99, 107), *CREST, (255, 255, 255))):
        vertices[i] = (*vertices[i][:2], (*rgb, 255))


def _extend(vertices, faces):
    # The east slab stops 2.8 m short. Follow the actual grass boundary,
    # including a split at midcourt where the concrete UVs wrap.
    faces[TURF] = [t for t in faces[TURF] if not 126 <= t[0] <= 138]
    faces[TURF].remove((57, 58, 59))
    faces[TURF].extend([(57, 129, 59), (129, 58, 59)])
    x, y, z = vertices[129][0]
    a, b = vertices[58][0], vertices[57][0]
    x = a[0] + (b[0]-a[0]) * (y-a[1]) / (b[1]-a[1])
    vertices[129] = ((x, y, z), *vertices[129][1:])

    def edge(indices, left, pivot, right, v0, lo, hi):
        start, end = vertices[indices[0]][0][1], vertices[indices[-1]][0][1]
        strip = []
        for i in indices:
            point = vertices[i][0]
            t = (point[1]-start)/(end-start)
            light = round(lo+(hi-lo)*t)
            strip.append(len(vertices))
            uv = (10.994 + (point[0]-22.678)*.655, v0-8.992*t)
            vertices.append((point, uv, (light, light, light, 255)))
        faces[CONCRETE].append((left, strip[0], pivot))
        faces[CONCRETE].extend((pivot, i, j) for i, j in zip(strip, strip[1:]))
        faces[CONCRETE].append((pivot, strip[-1], right))

    edge([120, 60, 58, 129], 123, 124, 128, 11.991, 215, 255)
    edge([129, 57, 121, 113, 82, 83], 131, 132, 135, 8.999, 255, 205)


def _join_apron(vertices, faces):
    # The asphalt and concrete use different edge subdivisions. Millimetre
    # gaps show the sky through the court. Share every break in position
    # while interpolating UVs and lighting on each material independently.
    def split(slot, a, b, *breaks):
        triangles = faces[slot]
        tri, = [t for t in triangles if a in t and b in t]
        triangles.remove(tri)
        pivot, = set(tri) - {a, b}
        start, uv0, light0 = vertices[a]
        end, uv1, light1 = vertices[b]
        last = a
        for i in breaks:
            p = vertices[i][0]
            t = math.dist(start, p) / math.dist(start, end)
            uv = tuple(u+(v-u)*t for u, v in zip(uv0, uv1))
            light = tuple(round(u+(v-u)*t) for u, v in zip(light0, light1))
            triangles.append((last, len(vertices), pivot))
            last = len(vertices)
            vertices.append((p, uv, light))
        triangles.append((last, b, pivot))

    # Remove two slivers at the north ends. The cross-court strip also
    # cuts across the west corner, so route it through the corner itself.
    faces[0].remove((77, 78, 79))
    faces[0].remove((50, 51, 52))
    for edge in ((7, 4, 135), (13, 11, 125), (14, 15, 141), (56, 55, 123),
                 (104, 102, 142), (69, 70, 67)):
        split(0, *edge)
    for edge in ((122, 123, 26, 28), (125, 122, 13, 97, 63), (135, 136, 7, 49),
                 (136, 133, 53, 11), (139, 140, 47, 25, 21, 23), (141, 139, 14, 19, 106),
                 (140, 142, 65, 100), (143, 144, 10, 12, 54), (146, 145, 85, 15),
                 (144, 146, 3, 84, 89)):
        split(CONCRETE, *edge)

    # Compare positions, since the same edge can use separate indices
    # for texture wraps. Every slab edge must have a neighbour.
    def edges(slot):
        return Counter(tuple(sorted((vertices[i][0], vertices[j][0])))
                       for a, b, c in faces[slot] for i, j in ((a, b), (b, c), (c, a)))

    border = edges(0) + edges(TURF)
    if any(n + border[e] != 2 for e, n in edges(CONCRETE).items()):
        raise ValueError("Unmatched Portland court surface")


def _lines(vertices, faces, cx, cy, intercept):
    # Fit the lines to the original slope. Centre each end on its own hoop
    # pair. Paint follows the floor even where the two halves wrap their UVs.
    half_width, half_length = 6.62, 11.73
    half_paint = .045

    def point(x, y, u, v, color, lift=.012, alpha=255):
        x, y = x+cx, y+cy
        z = intercept - .003806*x - .008596*y + lift
        vertices.append(((x, y, z), (u, v), (*color, alpha)))
        return len(vertices)-1

    def stripe(samples):
        prev = None
        for n, (x, y, dx, dy) in enumerate(samples):
            # Two edges of one brush stroke. Keep the UVs inside the paint
            # in the original stripe texture instead of clipping the rings.
            light = 48 if cx < 0 else round(70+3*x)
            color = (light, light, light)
            v = .12 + .72*(n % 2)
            # Feather the edges so distant lines are still visible when
            # the opaque part is narrower than one pixel at street level.
            row = [point(x+d*dx, y+d*dy, u, v, color, alpha=alpha)
                   for d, u, alpha in ((-3, .16, 0), (-1, .22, 255),
                                       (1, .39, 255), (3, .45, 0))]
            if prev:
                for a, b, i, j in zip(prev, prev[1:], row, row[1:]):
                    faces[STRIPE].extend(((a, i, j), (a, j, b)))
            prev = row

    def horizontal(y, x0, x1):
        stripe([(x0, y, 0, half_paint), (x1, y, 0, half_paint)])

    def vertical(x, y0, y1):
        stripe([(x, y0, -half_paint, 0), (x, y1, -half_paint, 0)])

    def arc(y, radius, start, sweep, steps):
        def sample(t):
            c, s = math.cos(t), math.sin(t)
            return radius*c, y+radius*s, -half_paint*c, -half_paint*s
        stripe(sample(start+sweep*i/steps) for i in range(steps+1))

    def lane(y0, y1):
        # Continue the park's blue surround inside the two keys, keeping
        # the grain and texel density of the concrete beneath the paint.
        ids = [point(x, y, x*.655, -y*.703, (60, 98, 134) if cx < 0 else (109, 163, 205), .005)
               for y in (y0, y1) for x in (-1.83, 1.83)]
        a, b, c, d = ids
        faces[CONCRETE].extend(((a, b, c), (c, b, d)))

    for side in (-1, 1):
        vertical(side*half_width, -half_length, half_length)
        horizontal(side*half_length, -half_width-half_paint, half_width+half_paint)
        foul = side*(half_length-5.41)
        ends = sorted((side*half_length, foul))
        lane(*ends)
        for x in (-1.83, 1.83):
            vertical(x, *ends)
        horizontal(foul, -1.83, 1.83)
        start = math.pi if side > 0 else 0
        arc(foul, 1.83, start, math.pi, 16)
        # Three-point line centred on the rim with short straight corners.
        hoop = side*10.04
        arc(hoop, 6.10, start, math.pi, 32)
        for x in (-6.10, 6.10):
            vertical(x, *sorted((side*half_length, hoop)))
    horizontal(0, -half_width, half_width)
    arc(0, 1.83, 0, 2*math.pi, 32)


def _hoops(vertices, faces):
    # The original flat rings have only a bottom face. Add the upper side
    # and a shallow edge so they remain visible at basket height.
    rings = set()
    for h in range(4):
        base = 255+52*h
        light = 110 if h < 2 else 158
        for i in range(base, base+52):
            pos, uv, _ = vertices[i]
            rgb = (light,)*3
            if i >= base+36:
                rings.add(i)
                rgb = (211, 78, 42)
            vertices[i] = pos, uv, (*rgb, 255)
        for start, count in ((463, 4), (479, 24), (575, 4)):
            first = start+h*count
            for i in range(first, first+count):
                pos, uv, color = vertices[i]
                level = (color[0]+light*2)//3
                vertices[i] = pos, uv, (level, level, level, 255)

    top = {}
    for i in sorted(rings):
        (x, y, z), uv, color = vertices[i]
        top[i] = len(vertices)
        vertices.append(((x, y, z+.028), uv, color))
    boundary = set()
    for a, b, c in list(faces[METAL]):
        if a not in rings:
            continue
        faces[METAL].append((top[a], top[c], top[b]))
        for i, j in ((a, b), (b, c), (c, a)):
            if (j, i) in boundary:
                boundary.remove((j, i))
            else:
                boundary.add((i, j))
    for a, b in sorted(boundary):
        faces[METAL].extend(((b, a, top[a]), (b, top[a], top[b])))
    faces[NET] += [(a, c, b) for a, b, c in faces[NET]]


def _court(vertices, faces):
    faces[STRIPE].clear()
    faces[CIRCLE].clear()
    _turf(vertices)
    _extend(vertices, faces)
    _join_apron(vertices, faces)
    _lines(vertices, faces, -9.605, -1.7035, -1.324020)
    _lines(vertices, faces, 14.337, -2.1145, -1.305023)
    _hoops(vertices, faces)


def edit_mesh(data, slots, edit):
    """Edit a verified park mesh with prelighting, one UV set and no normals."""
    clump = get(data, 16)
    gl = get(clump, 26)
    geo = get(gl, 15)
    geom = get(geo, 1)
    flags, nt, nv, morphs = struct.unpack_from("<4I", geom)
    uv, start = 28+4*nv, 28+12*nv
    end = start+8*nt
    vertices = list(zip(struct.iter_unpack("<3f", geom[end+24:]),
                        struct.iter_unpack("<2f", geom[uv:start]),
                        struct.iter_unpack("<4B", geom[28:uv])))
    faces = [[] for _ in range(slots)]
    for j, i, mat, k in struct.iter_unpack("<4H", geom[start:end]):
        faces[mat].append((i, j, k))
    edit(vertices, faces)

    # Discard unused vertices. Generate both RenderWare
    # lists from the same triangles and preserve the original bounding sphere.
    used = sorted({i for group in faces for tri in group for i in tri})
    index = {i: n for n, i in enumerate(used)}
    count = sum(map(len, faces))
    header = struct.pack("<4I", flags, count, len(used), morphs)
    bins = bytearray(struct.pack("<3I", 0, sum(bool(g) for g in faces), count*3))
    triangles = bytearray()
    for slot, group in enumerate(faces):
        if group:
            bins += struct.pack("<2I", len(group)*3, slot)
            for tri in group:
                a, b, c = map(index.get, tri)
                triangles += struct.pack("<4H", b, a, slot, c)
                bins += struct.pack("<3I", a, b, c)

    def stream(field, fmt):
        return b"".join(struct.pack(fmt, *vertices[i][field]) for i in used)

    new = (header + geom[16:28] + stream(2, "<4B") + stream(1, "<2f") +
           triangles + geom[end:end+24] + stream(0, "<3f"))
    ext = _replace(get(geo, 3), {0x50e: bins})
    result = _replace(geo, {1: new, 3: ext})
    return _replace(data, {16: _replace(clump, {26: _replace(gl, {15: result})})})


def finish(data):
    if digest(data) != BANKED:
        raise ValueError("Unexpected Portland basketball court")
    return edit_mesh(data, 9, _court)
