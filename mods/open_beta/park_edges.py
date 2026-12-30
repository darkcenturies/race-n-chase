"""Ground the park benches and match the hedge beside the Portland court."""
import struct

from .added_roofs import _replace
from .callahan import CITY, chunks, get
from .recipes import digest

HEDGE = CITY + "ind_land105.dff"
CANOPY = "modloader/GTA III Beta/Canopy Shadows/files/ind_land105.dff"
PARK = CITY + "data/maps/fgport.ipl"
SECTOR = "files/data/maps/industsw/industsw.ipl"
STREETS = "modloader/GTA III Beta/Portland Final/Streets/" + SECTOR
CHINATOWN = "modloader/GTA III Beta/Beta Liberty City/Chinatown Streets/" + SECTOR
INPUTS = {
    HEDGE: "2444e1491a33af9cb681b19af277e35d6f9b2a98cbe840aef2ccac781f9786b1",
    CANOPY: "60e7fd0f65836654adb653f86bb8128843441c2da3447287ac1dc259171e5dcb",
    PARK: "58d395e176cfd74816ccf4ff05392a746be5a3f764a4887b90be458eaab633c0",
    STREETS: "6ee6ddb3224e0525bd66bc5fb653aba7f574a6d7afa5887aa3386091a9d26f98",
    CHINATOWN: "a5513818af34b404404250f3b70d2cdae2a4bf114ab6229f9d1e9a1a07e59c45",
}
OUTPUTS = {
    HEDGE: "d02d45e6e287d09aad8840e186758082c303a1ce7389075ef68df83192c6345a",
    CANOPY: "4f99b7b622d57f33ecf6d4db03876edbb1280b918e35b81a5cfe1e45824d8812",
    PARK: "77f3f4e8202127283732800abfdcf1eb752ede047eb3deeb7596c0ca5a04d0bf",
    STREETS: "beb1eb4891ff9d5fd4e2667b11730b9b044c9ce70438b654a1826810a077a4cc",
    CHINATOWN: "b9eb7fda83befd3533245db4790ff7c82e09ed177575c31b159e4c5a6d292d57",
}


# The ground and the court are separate models. Use the same light on
# either side of the three breaks along the bank below the ramp.
CREST = ((151, 165, 181), (171, 183, 197), (184, 197, 212))


def _lawn(geom, uv, points):
    # Continue the scale and phase of the grass beyond the benches. The
    # neighbouring islands wrap at different whole texture repeats.
    def coords(start, stride, i):
        return struct.unpack_from("<2f", geom, start+stride*i)

    x, y = coords(points, 12, 310)
    u, v = coords(uv, 8, 310)
    du = (u-coords(uv, 8, 311)[0]) / (x-coords(points, 12, 311)[0])
    dv = (coords(uv, 8, 12)[1]-coords(uv, 8, 6)[1]) / (y-coords(points, 12, 6)[1])
    for i in (2, 3, 210, 211, 212, 369, 370, 371, 372, 374, 375, 376):
        px, py = coords(points, 12, i)
        struct.pack_into("<2f", geom, uv+8*i, u+2+(px-x)*du, v+3+(py-y)*dv)
    for i, j, a, b in ((0, 7, 5, 0), (1, 6, 5, 0), (313, 310, 2, 3), (312, 311, 2, 3)):
        s, t = coords(uv, 8, j)
        struct.pack_into("<2f", geom, uv+8*i, s+a, t+b)


def _hedge(data):
    clump = get(data, 16)
    gl = get(clump, 26)
    geo = get(gl, 15)
    geom = bytearray(get(geo, 1))
    mats = get(geo, 8)
    _, nt, nv, _ = struct.unpack_from("<4I", geom)
    # Slot 6 covers four dark sections. Slot 4 has the same two-section
    # pattern with the correct shrub material and each variant's own light.
    surfaces = [value for tag, value in chunks(mats) if tag == 7]
    if ((nt, nv) != (491, 746) or len(surfaces) != 7 or mats.count(surfaces[6]) != 1 or
            b"shrub_64hva\0" not in surfaces[4] or b"Grass_128HV\0" not in surfaces[6]):
        raise ValueError("Unexpected Portland park hedge")
    mats = mats.replace(surfaces[6], surfaces[4], 1)
    # The first section has 20 vertices, then 12 per repeat. Repeat the
    # UVs and mirror the lighting across the last two sections so both
    # sides of every seam have identical vertex colours.
    uv = 28 + 4*nv
    _lawn(geom, uv, 28+12*nv+8*nt+24)
    geom[uv+8*690:uv+8*746] = geom[uv+8*646:uv+8*678] + geom[uv+8*666:uv+8*678]*2
    light = (*range(646, 678),
             647, 648, 647, 655, 656, 648, 655, 656, 667, 648, 647, 666,
             646, 649, 646, 650, 653, 649, 650, 653, 648, 649, 646, 647)
    geom[28+4*690:uv] = b"".join(geom[28+4*i:32+4*i] for i in light)
    # Keep the low grass border in shade without the nearly black band
    # up the end of the bank. Retain the difference between top and sides.
    for i in range(463, 599):
        red, green, blue, alpha = struct.unpack_from("<4B", geom, 28+4*i)
        struct.pack_into("<4B", geom, 28+4*i, red*5, green*4, blue*4, alpha)
    # Stitch the lighting where the lawn under the railway meets the path
    # and the bank. Retain the shade within the footprint of the tracks.
    for i, j in ((0, 7), (1, 6), (313, 310), (312, 311), (212, 214), (211, 215)):
        geom[28+4*i:32+4*i] = geom[28+4*j:32+4*j]
    for pair, rgb in zip(((234, 372), (231, 235), (227, 230)), CREST):
        for i in pair:
            geom[28+4*i:31+4*i] = bytes(rgb)
    rebuilt = _replace(geo, {1: geom, 8: mats})
    return _replace(data, {16: _replace(clump, {26: _replace(gl, {15: rebuilt})})})


# Fit the rigid seats to all four feet, keeping the approach to the ramp
# clear. Space the lawn row evenly and place the pair beside the path on
# the flat grass just south of the mound.
ROW = b", 14.3376, 1, 1, 1, 0, 0, -0.6979339, 0.7161622"
LAWN = {
    b"963.99, -832.85": b"971.6, -831.8" + ROW,
    b"955.38, -830.85": b"955.38, -830.85, 14.2748, 1, 1, 1, -0.004793, 0.017708, -0.706988, 0.706988",
}
COMMON = {
    b"975.769, -831.838": b"977.4755, -831.9515" + ROW,
    b"983.351, -832.103": b"983.351, -832.103" + ROW,
    b"925.114, -831.218": b"925.114, -831.218, 14.25456, 1, 1, 1, -0.0099113, 0.0098168, -0.7131898, 0.7008321",
    b"949.613, -830.939": b"949.613, -830.939, 14.25556, 1, 1, 1, -0.0140629, 0.0129302, -0.7131205, 0.7007811",
    b"921.244, -863.233": b"921.244, -863.233, 14.34652, 1, 1, 1, -0.0044755, -0.0067209, 0.7008859, 0.7132277",
    b"967.072, -838.681": b"967.45, -840.94, 14.3376, 1, 1, 1, 0, 0, -0.052336, 0.99863",
    b"967.577, -841.894": b"967.86, -844.86, 14.3376, 1, 1, 1, 0, 0, -0.052336, 0.99863",
    b"946.62, -862.966": b"946.62, -863.25, 14.53525, 1, 1, 1, -0.0585003, -0.0550134, 0.6986456, 0.7109469",
    b"911.997, -834.445": b"911.997, -834.445, 14.2653, 1, 1, 1, -0.011412, -0.004577, -0.870311, 0.492350",
    b"916.004, -831.622": b"916.004, -831.622, 14.2084, 1, 1, 1, -0.009680, 0.017284, -0.870206, 0.492290",
}
# The west bench exists in just one provider. Its backrest lies on local
# +X, so a half turn has the seat face east across the court.
WEST = {b"912.831, -847.138": b"912.831, -847.138, 14.3145, 1, 1, 1, 0.005261, 0.003047, 0.999982, 0"}


def _seats(name, data):
    positions = {PARK: LAWN, CHINATOWN: COMMON, STREETS: {**COMMON, **WEST}}[name]
    rows = data.splitlines(keepends=True)
    for xy, replacement in positions.items():
        prefix = b"1398, parkbench1, "
        idx, = [i for i, row in enumerate(rows) if row.startswith(prefix + xy + b",")]
        rows[idx] = prefix + replacement + b"\r\n"
    return b"".join(rows)


def repair(name, data, source):
    if digest(data) != INPUTS[name]:
        raise ValueError("Unexpected Portland park input " + name)
    result = _hedge(data) if name in (HEDGE, CANOPY) else _seats(name, data)
    if digest(result) != OUTPUTS[name]:
        raise ValueError("Unexpected Portland park output " + name)
    return result
