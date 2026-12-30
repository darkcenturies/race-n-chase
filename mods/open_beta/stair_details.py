"""Keep Portland's distant fire escapes open and restore the pump house stair finish."""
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
    TENEMENT: "9f3abc67ea733c17a10a7d73ebf6caef585cae7c0dd9a4452cd9d57c95e43d6f",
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
        # Both levels have the same 80 triangles, winding and UVs. The distant
        # level merged ladder and platform faces into opaque batches. Copy the
        # intact geometry with its own material groups into the second slot.
        # Keep both frames and atomics so the existing draw distances still apply.
        result = _replace(data, 6068, 11568, data[368:6068], (0, 340))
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
