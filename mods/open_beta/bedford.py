"""Fit the Bedford Avenue walk to the recessed shop floors."""
import struct

from .recipes import digest

PREFIX = "modloader/GTA III Beta/Bedford Avenue E3/files/"
ROAD = PREFIX + "road_broadway02.dff"
SECTOR = PREFIX + "collision-overlays/data/maps/comsw/comsw.col"
INPUTS = {
    ROAD: "55e5c7143065436deb6d6fa8337dad0c78873949c41f406edabb42dbfdd57446",
    SECTOR: "ddd777c036579e3f31cb8d412e0658bc7b6860d49287651ac5a0690516a7d541",
}
OUTPUTS = {
    ROAD: "36d6bd81e2795fff8e2ff9d13950dc3cf471d5e0282fff7c29cb723e9677cbc4",
    SECTOR: "32cf34c1001cd99be2e5b7535e9d88f3e06c395cc080a56b1e6214f474fe4de9",
}

FRONT_EDGE = (1, 2, 4, 16, 17, 18, 29, 30, 41, 42, 44, 57, 58, 68, 73, 74)


def close_frontage(data):
    if digest(data) != INPUTS[ROAD]:
        raise ValueError("Unexpected Bedford Avenue sidewalk")
    # Local X runs north in this placement. Cover the 3-6 mm gap beneath
    # broadwaybuild2, including both UV splits. The shop floors sit 1.1 mm
    # above the walk. Keep the curb and road exactly where they are.
    out = bytearray(data)
    for index in FRONT_EDGE:
        pos = 4088 + 12 * index
        x, y, z = struct.unpack_from("<3f", data, pos)
        # The west tip stops 1.1 mm short of the building corner in world X.
        struct.pack_into("<3f", out, pos, x - .015, y + (.002 if index == 68 else 0), z + .002)
    return bytes(out)


def close_walk(data):
    if digest(data) != INPUTS[SECTOR]:
        raise ValueError("Unexpected Bedford Avenue collision")
    # Only the outer edge of road_broadway02 moves. Extend it two
    # compressed vertex units under the threshold, then refit the bounds.
    out = bytearray(data)
    start = 16344
    struct.pack_into("<f", out, start + 88, 4.984375)
    struct.pack_into("<f", out, start + 88 + 6*12, -35.015625)
    struct.pack_into("<f", out, start + 48, -35.015625)
    struct.pack_into("<f", out, start + 32, 59.22)
    return bytes(out)


def repair(name, data):
    if name not in INPUTS:
        raise ValueError("Unknown Bedford Avenue input " + name)
    result = close_frontage(data) if name == ROAD else close_walk(data)
    if digest(result) != OUTPUTS[name]:
        raise ValueError("Unexpected Bedford Avenue repair " + name)
    return result
