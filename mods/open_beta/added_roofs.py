"""Match the St Mark's roofs and the Hepburn flats to nearby buildings."""
import math
import struct

from .callahan import CITY, chunks, get
from .recipes import digest

ROW1 = CITY + "ind_stmarksrow001.dff"
ROW3 = CITY + "ind_stmarksrow003.dff"
LOD1 = CITY + "lod_stmarksrow001.dff"
LOD3 = CITY + "lod_stmarksrow003.dff"
FLAT = CITY + "hpbrickflat.dff"
INPUTS = {
    ROW1: "5442dd895b7b5f21c38c48454856075ea5b88db2d63928a86c1264147614709b",
    ROW3: "c615b814d85aeb6c43e63640db0351436506fb3cb4bdab9590dc86caf7f74e1f",
    LOD1: "668a35c7ae0bfaffa1a1109c20e9de9861b765c78283928a2865f7a94841045f",
    LOD3: "570d2a492b3a99fa71ac45069f9adaf42cf766b1ca559ade6240adc324199096",
    FLAT: "62b9cc3e9f9e2f4b915860b2f33c7787f3e78415159dbc5e6fa7bf6d8a1d5b45",
}
OUTPUTS = {
    ROW1: "26918917db458d4dfea0ba058aa041227bd845700f1044fcb4416efb552e99e0",
    ROW3: "cb93e94f059653165752c60fa45c3467e8ba73540d52f8bc976dce57efa6a2c5",
    LOD1: "de203e4a16b2556773ca6022bc226db1b355fcdc035a84fd4e516c8ac3daa418",
    LOD3: "b748778722587bb78997baa93031037324bcf12ab2726b75edee9f38b14b52c8",
    FLAT: "5caf7809eff187c677582ea294e0d1c80afbd049acf2508a0c15e12eb2279926",
}
ROOF_FACES = {ROW1: 20, ROW3: 20, LOD1: 10, LOD3: 10, FLAT: 4}


def _replace(data, changes):
    """Preserve each chunk's original RenderWare version and its siblings."""
    out = bytearray()
    p = 0
    for tag, payload in chunks(data):
        value = changes.get(tag, payload)
        out += struct.pack("<II", tag, len(value)) + data[p+8:p+12] + value
        p += 12 + len(payload)
    return bytes(out)


def _material(texture, stamp):
    def chunk(tag, payload):
        return struct.pack("<II", tag, len(payload)) + stamp + payload

    surface = struct.pack("<4I3f", 0, 0xffffffff, 1, 1, 1.0, 0.05, 1.0)
    sampler = chunk(1, struct.pack("<I", 0x1106))
    name = chunk(2, texture.encode("ascii").ljust(16, b"\0"))
    tex = sampler + name + chunk(2, bytes(4)) + chunk(3, b"")
    return chunk(7, chunk(1, surface) + chunk(6, tex) + chunk(3, b""))


def _split(bins, roof, material, expected):
    """Move the same triangles in BinMesh without changing their winding."""
    flags, groups, total = struct.unpack_from("<3I", bins)
    if flags or groups != material:
        raise ValueError("Unexpected roof mesh layout")
    out = bytearray(struct.pack("<3I", flags, groups + 1, total))
    moved = bytearray()
    p = 12
    for _ in range(groups):
        count, slot = struct.unpack_from("<II", bins, p)
        p += 8
        kept = bytearray()
        for i in range(p, p + 4 * count, 12):
            ids = struct.unpack_from("<3I", bins, i)
            batch = moved if slot == 0 and roof.issuperset(ids) else kept
            batch += bins[i:i+12]
        out += struct.pack("<II", len(kept) // 4, slot) + kept
        p += 4 * count
    if p != len(bins) or len(moved) != expected * 12:
        raise ValueError("Unexpected roof mesh triangles")
    return bytes(out) + struct.pack("<II", expected * 3, material) + moved


def _finish(name, data):
    clump = get(data, 16)
    geometries = get(clump, 26)
    geo = get(geometries, 15)
    geom = bytearray(get(geo, 1))
    mats, ext = get(geo, 8), get(geo, 3)
    table = get(mats, 1)
    slot, = struct.unpack_from("<I", table)
    _, nt, nv, _ = struct.unpack_from("<4I", geom)
    uv, faces = 28 + 4 * nv, 28 + 12 * nv
    points = faces + 8 * nt + 24
    roof, other = set(), set()
    expected = ROOF_FACES[name]
    count = 0
    for i in range(faces, faces + 8 * nt, 8):
        b, a, mat, c = struct.unpack_from("<4H", geom, i)
        ids = a, b, c
        # Material zero also covers walls. Select upward panels over one
        # square metre above local Z=7, excluding ledges and stair landings.
        (x, y, z), (u, v, w), (r, s, t) = (
            struct.unpack_from("<3f", geom, points + 12 * j) for j in ids)
        if mat == 0 and min(z, w, t) > 7 and (u-x)*(s-y) - (v-y)*(r-x) > 2:
            roof.update(ids)
            struct.pack_into("<H", geom, i + 4, slot)
            count += 1
        else:
            other.update(ids)
    if count != expected or roof & other:
        raise ValueError("Unexpected roof vertices")

    # Match the adjacent ind_newtenement07 top deck at both draw distances.
    # The Hepburn wings already share towerflat's roof UVs and pjects TXD.
    texture, level = ("b26fdc0d5a31740", 138) if name == FLAT else ("concrete02_64HV", 91)
    for j in roof:
        geom[28+4*j:31+4*j] = bytes([level]) * 3
        if name != FLAT:
            x, y = struct.unpack_from("<2f", geom, points + 12 * j)
            struct.pack_into("<2f", geom, uv + 8 * j, x / 6, -y / 6)

    table = struct.pack("<I", slot + 1) + table[4:] + struct.pack("<i", -1)
    mats = _replace(mats, {1: table}) + _material(texture, mats[8:12])
    bins = _split(get(ext, 0x50e), roof, slot, expected)
    geo = _replace(geo, {1: geom, 8: mats, 3: _replace(ext, {0x50e: bins})})
    clump = _replace(clump, {26: _replace(geometries, {15: geo})})
    return _replace(data, {16: clump})


def repair(name, data, source):
    if name not in INPUTS or digest(data) != INPUTS[name]:
        raise ValueError("Unexpected Beta roof input " + name)
    result = _finish(name, data)
    if digest(result) != OUTPUTS[name]:
        raise ValueError("Unexpected Beta roof output " + name)
    return result


# Five Hepburn wings share one mesh and a single distant model with the
# central stairwell. A previous release already fixed the wings' roof.
CENTER = CITY + "towercenter.dff"
DISTANT = CITY + "lodercenter.dff"
TOWER_INPUTS = {
    FLAT: INPUTS[FLAT],
    CENTER: "f512afc57c33cef21a553d1b9cba7b44b3e389ad701ec1a970badf5757ec59da",
    DISTANT: "5ba6923b10c16800d0e312c6f591eef8ade0fcc53e7455e597a5a75d05a70ae1",
}
TOWER_OUTPUTS = {
    FLAT: "f24ce7528a1ec42c7102b285d006e1cac637cbd9265d5bbb160e2928e66d7bba",
    CENTER: "b326e7233014403215b64326fac406d5e371ed4603a92a3783ff4d76b849bc53",
    DISTANT: "f2e792e6dbe90220500d9af8316dc5d81e84c735d39e011db264ef8db288c687",
}
# Classic PC towerflat, towercenter and LODercenter. Only lighting and
# upper-window UVs are sampled. The five placements and mesh stay intact.
_TOWERS = {
    FLAT: (170215424, 23627, "5f98b557786c877d516b71b31ebbd136f879262635561f20cab0f292383e760c"),
    CENTER: (149352448, 10498, "d71e8ea4e54917a8cb316500841de8e8d8c1050f08a49c93302b5415fe31d138"),
    DISTANT: (148232192, 5810, "ea495250e645e139484cfb1973a9520a23b832d00ec3af69ae6eac9655c85cde"),
}


def _tower_vertices(geom):
    _, nt, nv, _ = struct.unpack_from("<4I", geom)
    uv, faces = 28 + 4 * nv, 28 + 12 * nv
    points = faces + 8 * nt + 24
    by_material = {}
    for b, a, slot, c in struct.iter_unpack("<4H", geom[faces:points-24]):
        by_material.setdefault(slot, set()).update((a, b, c))
    for slot, ids in by_material.items():
        for i in sorted(ids):
            yield slot, i, struct.unpack_from("<3f", geom, points + 12*i), uv + 8*i


def _tower_finish(name, data, reference):
    clump = get(data, 16)
    gl = get(clump, 26)
    geo = get(gl, 15)
    geom = bytearray(get(geo, 1))
    other = get(reference, 16, 26, 15, 1)
    samples = {}
    for slot, i, point, uv in _tower_vertices(other):
        samples.setdefault(slot, []).append((point, struct.unpack_from("<2f", other, uv), i, uv))

    for slot, i, point, uv in _tower_vertices(geom):
        # Keep the new roof and the recessed entrance below the central core.
        if (name == FLAT and slot == 6) or (name == CENTER and slot >= 2):
            continue
        windows = name == FLAT and slot == 4
        coord = struct.unpack_from("<2f", geom, uv)
        # Match split corners on the same side of each UV seam. The five-wing
        # model shifts some window vertices by up to 6.4 cm.
        tolerance = .43 if windows else .001
        matches = ((math.dist(point, p), j, src) for p, st, j, src in samples[slot]
                   if math.dist(coord, st) < tolerance)
        distance, j, src = min(matches, default=(math.inf, None, None))
        if distance >= .065:
            raise ValueError("Unexpected Hepburn tower seam")
        geom[28+4*i:31+4*i] = other[28+4*j:31+4*j]
        if windows:
            geom[uv:uv+8] = other[src:src+8]

    mats = get(geo, 8)
    if name == FLAT:
        # The same pjects dictionary contains both finishes. Keep the sampler,
        # mask, lower windows, concrete trim and all other models unchanged.
        for old, new in ((b"indmidbrownbrick64", b"b26fdc0d5a31740"),
                         (b"indmidbrwnten128", b"b260433a3e6700d")):
            key = old.ljust(20, b"\0")
            if mats.count(key) != 1:
                raise ValueError("Unexpected Hepburn tower material")
            mats = mats.replace(key, new.ljust(20, b"\0"))
    updated = _replace(geo, {1: geom, 8: mats})
    return _replace(data, {16: _replace(clump, {26: _replace(gl, {15: updated})})})


def tower(name, data, source):
    if name == FLAT and digest(data) == INPUTS[FLAT]:
        data = repair(name, data, source)
    expected = OUTPUTS[FLAT] if name == FLAT else TOWER_INPUTS.get(name)
    if digest(data) != expected:
        raise ValueError("Unexpected Hepburn tower input " + name)
    start, size, sha = _TOWERS[name]
    reference = source("models/gta3.img")[start:start+size]
    if digest(reference) != sha:
        raise ValueError("Unexpected Classic tower reference " + name)
    result = _tower_finish(name, data, reference)
    if digest(result) != TOWER_OUTPUTS[name]:
        raise ValueError("Unexpected Hepburn tower output " + name)
    return result
