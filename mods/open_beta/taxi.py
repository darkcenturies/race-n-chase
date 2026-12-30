"""Reshape the damaged E3 Alpha Taxi boot at both detail levels."""
import math
import struct

from .recipes import digest

MODEL = "modloader/GTA III Beta/Beta Vehicles/E3 Alpha Taxi/taxi.dff"
INPUT = "795f1f360f8b1bb653cbcd8b4b2d308d7c378b8aa5e46272cf9048d286f6e9d6"
OUTPUT = "6ecf7876acdc145d34d9250ff5166cbd1e7b945387b49a2cc6cff35e68f2a0a8"

# Position arrays in each reviewed (boot_dam, boot_ok) pair, low then high.
# Both use 36 vertices followed by 36 normals. Only the first 16 (the shell)
# change order. The plate, lamps and badges keep their own UV-split vertices.
PAIRS = ((68145, 70429), (72721, 75005))
SHELL = (0, 1, 2, 3, 15, 7, 5, 9, 4, 6, 10, 11, 8, 12, 13, 14)
COUNT = 36


def _dent(x):
    # Rearward view, metres. Push the right half further in and lift it
    # slightly. Keep both outer seams seated. The plate lies on the single
    # plane between the two inner creases, so it cannot fold at the centre.
    profile = ((-.7662, 0, 0), (-.37, .030, .018), (.37, .095, .052), (.7662, 0, 0))
    x = min(.7662, max(-.7662, x))
    for (a, depth, lift), (b, end_depth, end_lift) in zip(profile, profile[1:]):
        if x <= b:
            dy, dz = (end_depth - depth) / (b - a), (end_lift - lift) / (b - a)
            return depth + dy * (x - a), lift + dz * (x - a), dy, dz


def repair(data):
    if digest(data) != INPUT:
        raise ValueError("Unexpected E3 Alpha Taxi model")
    out = bytearray(data)
    for damaged, intact in PAIRS:
        for i in range(COUNT):
            j = SHELL[i] if i < len(SHELL) else i
            x, y, z = struct.unpack_from("<3f", data, intact + 12 * j)
            nx, ny, nz = struct.unpack_from("<3f", data, intact + 12 * (COUNT + j))
            if j not in (4, 5, 9, 11):  # Keep the four hinge vertices fixed.
                depth, lift, dy, dz = _dent(x)
                y += depth
                if i >= 32:  # Left badge intersects the panel by 0.05 mm at its outer edge.
                    y -= .002
                z += lift
                nx -= dy * ny + dz * nz  # Inverse transpose of the local shear.
            length = math.hypot(nx, ny, nz)
            struct.pack_into("<3f", out, damaged + 12 * i, x, y, z)
            struct.pack_into("<3f", out, damaged + 12 * (COUNT + i), nx / length, ny / length, nz / length)
    if digest(out) != OUTPUT:
        raise ValueError("Unexpected E3 Alpha Taxi repair")
    return bytes(out)
