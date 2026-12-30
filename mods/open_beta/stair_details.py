"""Preserve Portland's two fire escape levels and restore the pump house stair finish."""
import struct

from .callahan import CITY
from .recipes import digest

TENEMENT = CITY + "iten_details7.dff"
PUMP = CITY + "pumpfirescape.dff"
INPUTS = {
    TENEMENT: "1d3013828797df1d0de09465d4937b187addbf25d1878a5f20ec0c09502aa6e0",
    PUMP: "558cefcf1dc5347e143b70f4e6f6dbf811a0b91969f0160885d1ece6536d099e",
}
OUTPUTS = {
    TENEMENT: INPUTS[TENEMENT],
    PUMP: "9e30ec7de2c545b362e4920be24700e09eba98fba296d33125008065f7f185b8",
}


def _replace(data, start, end, replacement, parents):
    """Resize only the enclosing RenderWare chunks in these reviewed clumps."""
    out = bytearray(data)
    out[start:end] = replacement
    change = len(replacement) - (end - start)
    for offset in parents:
        size = struct.unpack_from("<I", data, offset + 4)[0]
        struct.pack_into("<I", out, offset + 4, size + change)
    return bytes(out)


def repair(name, data, source):
    if name not in INPUTS or digest(data) != INPUTS[name]:
        raise ValueError("Unexpected stair model input " + name)
    if name == TENEMENT:
        # The 71 placements use a masked near model and an intentional black
        # far silhouette. Pin both as authored, including the distance switch.
        result = data
    else:
        # Only the treads lost their texture. Reuse the adjacent steel material's
        # sampler and point it at the existing pump house texture. The name
        # takes four fewer bytes after alignment. Leave both grille masks alone.
        steel = data[15298:15450]
        treads = _replace(steel, 92, 112, b"metal_stair_64H\0", (0, 52, 80))
        result = _replace(data, 15234, 15298, treads, (0, 254, 282, 15190))
    if digest(result) != OUTPUTS[name]:
        raise ValueError("Unexpected stair model output " + name)
    return result
