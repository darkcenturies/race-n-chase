"""Reattach the two Classic retaining-wall meshes to the Beta diner."""
import math
import struct

from .recipes import digest

CITY = "modloader/GTA III Beta/Portland Final/City/files/"
STREETS = ("modloader/GTA III Beta/Portland Final/Streets/files/"
           "collision-overlays/data/maps/industsw/industsw.col")
# This layer has already had the Chinatown overrides removed.
OVERLAY = "031b12835f8d19f6452bdbe6b9b2947e73ca50e8909704859b9728fb5c74c76a"

# IMG offset, clump size, stock and Beta hashes, wall triangle range, stock material.
WALL = {
    CITY + "dinerind02.dff": (153634816, 51976,
        "b870e40a6725018168d775b91657daba4056aeda8a0f4c974ef8ef26b7124d19",
        "de97f826618062caad51f384efe152136fff0a6cb5298634e92dcd2cfaaec545", 625, 14, 21),
    CITY + "loderind02.dff": (154642432, 4793,
        "581630fa8d1a20ee90089c7d51667a4c1f058d999e0012ead37ad39be40dad7b",
        "5cfcbb392f6de31eb57ca41c23f042a385a82d0320a3a3f4f7830c53664f772d", 0, 6, 0)
}


def checked(data, expected):
    if digest(data) != expected:
        raise ValueError("Unexpected Callahan Point input")
    return data


def chunks(data):
    p = 0
    while p < len(data):
        tag, size, stamp = struct.unpack_from("<III", data, p)
        if p + size + 12 > len(data):
            raise ValueError("Truncated RenderWare chunk")
        yield tag, data[p+12:p+12+size]
        p += size + 12


def chunk(tag, data):
    return struct.pack("<III", tag, len(data), 0x0C02FFFF) + data


def get(data, *tags):
    for tag in tags:
        data, = [payload for kind, payload in chunks(data) if kind == tag]
    return data


def join(beta, classic, first, count, slot):
    # Both reviewed clumps have one atomic. Preserve Beta frames, material
    # indices, lighting and every original vertex and triangle in order.
    old, src = [get(data, 16, 26, 15) for data in (beta, classic)]
    geom, mats, ext = (get(old, k) for k in (1, 8, 3))
    dst_flags, nt, nv, morphs = struct.unpack_from("<4I", geom)
    data = get(src, 1)
    _, ntri, nvert, _ = struct.unpack_from("<4I", data)
    colors, tex, faces = 28, 28 + nvert*4, 28 + nvert*12
    sphere = faces + ntri*8
    points = sphere + 24
    table = get(mats, 1)
    material = struct.unpack_from("<I", table)[0]
    table = struct.pack("<I", material+1) + table[4:] + b"\xff"*4
    wall = [p for k, p in chunks(get(src, 8)) if k == 7][slot]
    # Carry over the stock wall surface and texture name. Clear the
    # reserved field and empty mask padding from the old PC exporter.
    surface = get(wall, 1)
    surface = surface[:8] + bytes(4) + surface[12:]
    texture = list(chunks(get(wall, 6)))
    texture[2] = (2, bytes(4))
    wall = chunk(1, surface) + chunk(6, b"".join(chunk(*p) for p in texture)) + chunk(3, b"")
    mats_new = chunk(1, table) + mats[12+len(get(mats, 1)):] + chunk(7, wall)

    # The donor has no normals. Split only the new triangles for flat
    # wall faces and retain the donor UVs, winding and vertex colours.
    prelit, uv, tris, pos, normals = [bytearray() for _ in range(5)]
    for i in range(first, first+count):
        b, a, mat, c = struct.unpack_from("<4H", data, faces + 8*i)
        if mat != slot:
            raise ValueError("Unexpected wall texture index")
        ids = a, b, c
        verts = [struct.unpack_from("<3f", data, points+j*12) for j in ids]
        u, v = [[t-s for s, t in zip(verts[0], vertex)] for vertex in verts[1:]]
        normal = [u[j-2]*v[j-1] - u[j-1]*v[j-2] for j in range(3)]
        length = math.hypot(*normal)
        normals += struct.pack("<3f", *(x/length for x in normal))*3
        k = nv + 3*(i-first)
        tris += struct.pack("<4H", k+1, k, material, k+2)
        for j in ids:
            prelit += data[colors+4*j:colors+4*j+4]
            uv += data[tex+8*j:tex+8*j+8]
            pos += data[points+12*j:points+12*j+12]

    t, f = 28+4*nv, 28+12*nv
    s = f+8*nt
    p = s+24
    n = p+12*nv
    new = (struct.pack("<4I", dst_flags, nt+count, nv+3*count, morphs) +
           geom[16:t] + prelit + geom[t:f] + uv + geom[f:s] + tris +
           data[sphere:sphere+16] + geom[s+16:p] +
           geom[p:n] + pos + geom[n:] + normals)
    bins = get(ext, 0x50e)
    header = struct.pack("<III", 0, material+1, 3*(nt+count))
    bins = header + bins[12:] + struct.pack("<II", 3*count, material)
    bins += struct.pack("<%dI" % (3*count), *range(nv, nv+3*count))
    new_geom = chunk(1, new) + chunk(8, mats_new) + chunk(3, chunk(0x50e, bins))
    gl = get(beta, 16, 26)
    new_gl = b"".join(chunk(k, new_geom if k == 15 else v) for k, v in chunks(gl))
    return chunk(16, b"".join(chunk(k, new_gl if k == 26 else v)
                              for k, v in chunks(get(beta, 16))))


def repair(name, data, source):
    if name == STREETS:
        checked(data, OVERLAY)
        # Replace just the dinerind02 COLL record, including the 14 wall faces.
        donor = source("data/maps/industsw/industsw.col")
        record = checked(donor[142064:147592],
                         "75bb1041ca1a3125e24e94740e446a5c85afd98e139ab258e94cc186db6de59f")
        return data[:27204] + record + data[32364:]
    offset, size, original, expected, first, count, slot = WALL[name]
    checked(data, expected)
    donor = source("models/gta3.img")[offset:offset+size]
    return join(data, checked(donor, original), first, count, slot)
