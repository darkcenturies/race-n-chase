"""Finish the five stepped roof decks on the Beta Portland View hospital."""
import struct

from .added_roofs import _replace
from .callahan import CITY, get
from .recipes import digest

NEAR = CITY + "hospital_ind.dff"
FAR = CITY + "lodpital_ind.dff"
INPUTS = {
    NEAR: "cb3b46e6970c4591c3d6ff6ee7693ed4a78ea22011bc9789a763997d0cb10e07",
    FAR: "758f2065b233ad4471ce11d3366a0cc7a03b10573acd77e60bf03cf7f448bbee",
}
OUTPUTS = {
    NEAR: "2c88d7ec6d7001eb0e9281fdfb44876c1be415beea55ecf916a420b7cbf83402",
    FAR: "e2dd3e8fef361d0aa4e8800958ce37e86c1d481c2305f41f19c1a95c4b3c17d9",
}

# Each pair of triangles is a deck. Keep the recessed underside and the
# separate entrance canopy intact. In the distant mesh the upper and lower
# faces coincide, so both need identical UVs and lighting.
DECKS = {
    NEAR: (1114, 1138, 1162, 1186, 1210),
    FAR: (750, 756, 766, 772, 782, 788, 798, 804, 814, 820),
}


def _finish(name, data):
    clump = get(data, 16)
    geometries = get(clump, 26)
    geo = get(geometries, 15)
    geom = bytearray(get(geo, 1))
    ext = get(geo, 3)
    _, nt, nv, _ = struct.unpack_from("<4I", geom)
    uv, faces = 28 + 4 * nv, 28 + 12 * nv
    points = faces + 8 * nt + 24
    # Both files use the same material order in the face table and BinMesh.
    # Slot zero is the hospital's existing opaque tarmac_64HV material.
    flags, slots, total = struct.unpack_from("<3I", get(ext, 0x50e))
    if flags or total != nt * 3:
        raise ValueError("Unexpected hospital mesh format")
    batches = [bytearray() for _ in range(slots)]
    selected = {i for start in DECKS[name] for i in (start, start + 1)}
    roof, other = set(), set()
    for i in range(nt):
        offset = faces + 8 * i
        b, a, slot, c = struct.unpack_from("<4H", geom, offset)
        if i in selected:
            roof.update((a, b, c))
            slot = 0
            struct.pack_into("<H", geom, offset + 4, slot)
        else:
            other.update((a, b, c))
        batches[slot] += struct.pack("<3I", a, b, c)
    if len(roof) != len(selected) * 2 or roof & other:
        raise ValueError("Unexpected hospital deck vertices")

    for j in roof:
        x, y, z = struct.unpack_from("<3f", geom, points + 12 * j)
        # Match the nearby exposed tenement roof, with slightly less light
        # on the two lower tiers. Use the same 12 m tar repeats across decks.
        level = 91 if z > 18 else 82 if z > 10 else 74
        geom[28+4*j:31+4*j] = bytes([level]) * 3
        struct.pack_into("<2f", geom, uv + 8 * j, x / 12, -y / 12)

    bins = bytearray(struct.pack("<3I", flags, slots, total))
    for slot, batch in enumerate(batches):
        bins += struct.pack("<II", len(batch) // 4, slot) + batch
    geo = _replace(geo, {1: geom, 3: _replace(ext, {0x50e: bins})})
    clump = _replace(clump, {26: _replace(geometries, {15: geo})})
    return _replace(data, {16: clump})


def repair(name, data, source):
    if name not in INPUTS or digest(data) != INPUTS[name]:
        raise ValueError("Unexpected hospital roof input " + name)
    result = _finish(name, data)
    if digest(result) != OUTPUTS[name]:
        raise ValueError("Unexpected hospital roof output " + name)
    return result
